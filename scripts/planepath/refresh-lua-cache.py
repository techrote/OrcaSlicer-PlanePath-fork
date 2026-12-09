#!/usr/bin/env python3
"""Refresh only the pinned Lua component of an exact compatible deps cache."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess

BASE_COMMIT = "cb3cd23709f7e33fa2377d70fff7125387bfd13c"
DEPENDENCY_INPUTS = (
    "deps", "deps_src", "build_win.bat", "build_linux.sh",
    "cmake/modules/ClangClShowIncludes.cmake",
    ".github/workflows/build_deps.yml",
    ".github/workflows/build_check_cache.yml",
    ".github/actions/apt-install-deps", ".gitattributes",
)
LUA_DIRECTORIES = (
    "include/planepath-lua-5.5", "lib/cmake/PlanePathLua",
    "share/licenses/PlanePathLua",
)
LUA_ARCHIVES = (
    "lib/planepath_lua55.lib", "lib/planepath_lua55d.lib",
    "lib/libplanepath_lua55.a", "lib/libplanepath_lua55d.a",
)


def git(source: Path, *args: str) -> str:
    return subprocess.check_output(["git", "-C", str(source), *args], text=True).strip()


def source_revision(source: Path) -> str:
    recipe = (source / "deps/Lua/CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r'set\(PLANEPATH_LUA_REVISION\s+"([^"]+)"\)', recipe)
    if not match:
        raise ValueError("The source recipe has no explicit PlanePath Lua revision")
    return match.group(1)


def compatible_dependency_scope(source: Path, base: str) -> tuple[bool, str]:
    # A rename into deps/Lua must still expose deletion of the old non-Lua input.
    changed = git(source, "diff", "--no-renames", "--name-only", base, "HEAD",
                  "--", *DEPENDENCY_INPUTS).splitlines()
    outside = [path for path in changed if not path.startswith("deps/Lua/")]
    if outside:
        return False, "Non-Lua dependency inputs changed: " + ", ".join(outside)
    if not changed:
        return False, "The Lua dependency recipe has not changed"
    if source_revision(source) == "5.5.1-pp1":
        return False, "A changed private Lua recipe needs a new explicit revision"
    return True, "Only the private Lua recipe changed"


def is_link(path: Path) -> bool:
    info = path.lstat()
    return stat.S_ISLNK(info.st_mode) or bool(
        getattr(info, "st_file_attributes", 0) &
        getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)
    )


def lua_member(relative: str) -> bool:
    return relative in LUA_ARCHIVES or any(
        relative == directory or relative.startswith(directory + "/")
        for directory in LUA_DIRECTORIES
    )


def file_hash(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def other_dependency_inventory(prefix: Path) -> dict:
    if not prefix.is_dir() or is_link(prefix):
        raise ValueError("The restored dependency prefix must be a regular directory")
    result = {}
    for current, directories, files in os.walk(prefix, followlinks=False):
        directories.sort()
        files.sort()
        root = Path(current)
        for name in list(directories):
            path = root / name
            relative = path.relative_to(prefix).as_posix()
            if lua_member(relative):
                directories.remove(name)
            elif is_link(path):
                result[relative] = {"link": os.readlink(path)}
                directories.remove(name)
        for name in files:
            path = root / name
            relative = path.relative_to(prefix).as_posix()
            if lua_member(relative):
                continue
            result[relative] = ({"link": os.readlink(path)} if is_link(path) else
                                {"bytes": path.stat().st_size, "sha256": file_hash(path)})
    if not result:
        raise ValueError("The restored cache contains no non-Lua dependencies")
    return result


def reset_lua(prefix: Path, inventory_path: Path) -> None:
    for relative in (*LUA_ARCHIVES, *LUA_DIRECTORIES):
        parent = prefix
        for part in Path(relative).parts[:-1]:
            parent = parent / part
            if (parent.exists() or parent.is_symlink()) and is_link(parent):
                raise ValueError("A Lua installation ancestor cannot be linked: " + str(parent))
    inventory = other_dependency_inventory(prefix)
    inventory_path.write_text(json.dumps(inventory, sort_keys=True) + "\n", encoding="utf-8")
    for relative in (*LUA_ARCHIVES, *LUA_DIRECTORIES):
        path = prefix / relative
        if path.is_symlink():
            path.unlink()
        elif path.exists():
            if is_link(path):
                path.rmdir() if path.is_dir() else path.unlink()
            elif path.is_dir():
                shutil.rmtree(path)
            else:
                path.unlink()


def verify_refresh(prefix: Path, inventory_path: Path, source: Path) -> dict:
    before = json.loads(inventory_path.read_text(encoding="utf-8"))
    after = other_dependency_inventory(prefix)
    if before != after:
        changed = sorted(key for key in before.keys() | after.keys()
                         if before.get(key) != after.get(key))
        raise ValueError("Non-Lua installed files changed: " + ", ".join(changed[:32]))
    revision = source_revision(source)
    config = (prefix / "lib/cmake/PlanePathLua/PlanePathLuaConfig.cmake").read_text(encoding="utf-8")
    match = re.search(r'set\(PlanePathLua_REVISION\s+"([^"]+)"\)', config)
    if not match or match.group(1) != revision:
        raise ValueError("The installed Lua identity does not match the current source recipe")
    archives = [prefix / relative for relative in
                ("lib/planepath_lua55.lib", "lib/libplanepath_lua55.a")
                if (prefix / relative).is_file()]
    if len(archives) != 1 or is_link(archives[0]) or archives[0].stat().st_size == 0:
        raise ValueError("Expected one freshly installed regular Release Lua archive")
    proof = {
        "schema": 1, "base_commit": BASE_COMMIT,
        "source_commit": git(source, "rev-parse", "HEAD"),
        "lua_revision": revision,
        "lua_archive": archives[0].relative_to(prefix).as_posix(),
        "lua_archive_sha256": file_hash(archives[0]),
        "unchanged_non_lua_files": len(after),
    }
    (prefix / "lib/cmake/PlanePathLua/refresh-proof.json").write_text(
        json.dumps(proof, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return proof


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "reset", "verify"))
    parser.add_argument("--source", type=Path, default=Path("."))
    parser.add_argument("--prefix", type=Path)
    parser.add_argument("--inventory", type=Path)
    parser.add_argument("--outputs", type=Path)
    args = parser.parse_args()
    if args.action == "prepare":
        try:
            try:
                git(args.source, "cat-file", "-e", BASE_COMMIT + "^{commit}")
            except subprocess.CalledProcessError:
                subprocess.run(["git", "-C", str(args.source), "fetch", "--no-tags", "--depth=1",
                                "origin", BASE_COMMIT], check=True)
            eligible, reason = compatible_dependency_scope(args.source, BASE_COMMIT)
        except (OSError, ValueError, subprocess.CalledProcessError) as error:
            eligible, reason = False, "Exact baseline could not be verified: " + str(error)
        print(reason)
        if args.outputs is None:
            parser.error("prepare requires --outputs")
        with args.outputs.open("a", encoding="utf-8") as stream:
            stream.write("eligible=" + str(eligible).lower() + "\n")
        return 0
    if args.prefix is None or args.inventory is None:
        parser.error("reset and verify require --prefix and --inventory")
    if args.action == "reset":
        reset_lua(args.prefix, args.inventory)
    else:
        print(json.dumps(verify_refresh(args.prefix, args.inventory, args.source), sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Attach source custody and isolated launch tools to a Windows evaluator tree.

Runs on the build host after Orca's normal install step. Does not build, download,
modify the user's ordinary profiles, or claim a hardware acceptance.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys

MANIFEST = "PLANEPATH-EVALUATOR.json"
SOURCE_PATHS = (
    "src", "deps", "cmake", "CMakeLists.txt", "build_win.bat", "version.inc",
    "scripts/planepath", "resources/planepath", "examples/planepath",
)


def git(source: Path, *args: str) -> str:
    return subprocess.check_output(
        ["git", "-C", str(source), *args], text=True, encoding="utf-8"
    ).strip()


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def is_link(path: Path) -> bool:
    attributes = path.lstat()
    return stat.S_ISLNK(attributes.st_mode) or bool(
        getattr(attributes, "st_file_attributes", 0) &
        getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)
    )


def reject_linked_tree(root: Path) -> None:
    if is_link(root):
        raise ValueError(f"linked directory is not an evaluator input: {root}")
    # Check each directory before walking into it, including Windows junctions.
    for current, directories, files in os.walk(root, followlinks=False):
        for name in directories + files:
            path = Path(current) / name
            if is_link(path):
                raise ValueError(f"linked member is not an evaluator input: {path}")


def copy_tree(source: Path, target: Path) -> None:
    reject_linked_tree(source)
    shutil.copytree(source, target, dirs_exist_ok=True)


def package(source: Path, output: Path, expected_sha: str) -> dict:
    source = source.resolve(strict=True)
    output = output.resolve(strict=True)
    commit = git(source, "rev-parse", "HEAD")
    if commit != expected_sha:
        raise ValueError(f"source mismatch: expected {expected_sha}, found {commit}")
    # Orca's preset-cache step intentionally transforms resources/profiles.
    # Geometry, runtime, GUI, dependency and evaluator inputs must still match.
    # The installed profile cache is hashed as part of the delivered tree below.
    changed = git(source, "diff", "--name-only", "HEAD", "--", *SOURCE_PATHS)
    if changed:
        raise ValueError(f"tracked build inputs differ from {commit}:\n{changed}")
    untracked = git(source, "ls-files", "--others", "--exclude-standard", "--", *SOURCE_PATHS)
    if untracked:
        raise ValueError(f"untracked build inputs are not part of {commit}:\n{untracked}")
    executables = [p for p in output.iterdir() if p.is_file() and p.name.lower() in
                   {"orca-slicer.exe", "orcaslicer.exe"}]
    if len(executables) != 1:
        raise ValueError("expected exactly one OrcaSlicer executable in installed tree")
    if not (output / "resources").is_dir():
        raise ValueError("installed resources directory is missing")
    if (output / "userdata").exists():
        raise ValueError("refusing to package an evaluator with existing userdata")
    examples = source / "examples" / "planepath"
    templates = source / "scripts" / "planepath" / "evaluator"
    if not examples.is_dir():
        raise ValueError("PlanePath example projects are missing from source")
    if is_link(templates):
        raise ValueError("evaluator template directory cannot be linked")
    for name in ("START-HERE.md", "Verify-Evaluator.ps1"):
        template = templates / name
        if not template.is_file() or is_link(template):
            raise ValueError(f"evaluator template is missing or linked: {name}")
    reject_linked_tree(examples)
    reject_linked_tree(output)

    for name in ("START-HERE.md", "Verify-Evaluator.ps1"):
        shutil.copyfile(templates / name, output / name)
    launcher = (
        "@echo off\r\nsetlocal\r\n"
        "cd /d \"%~dp0\"\r\n"
        'if not exist "%~dp0userdata" mkdir "%~dp0userdata"\r\n'
        'if not exist "%~dp0userdata\\" (\r\n'
        '  echo Could not create the isolated PlanePath profile directory. 1>&2\r\n'
        '  exit /b 1\r\n'
        ')\r\n'
        f'"%~dp0{executables[0].name}" --datadir "%~dp0userdata" %*\r\n'
        "exit /b %errorlevel%\r\n"
    )
    (output / "000-PlanePath.bat").write_bytes(launcher.encode("utf-8"))
    copy_tree(examples, output / "PlanePath-examples")
    files = []
    for path in sorted(output.rglob("*")):
        if not path.is_file() or path == output / MANIFEST:
            continue
        files.append({"path": path.relative_to(output).as_posix(),
                      "bytes": path.stat().st_size, "sha256": sha256(path)})
    manifest = {
        "schema": 1,
        "product": "OrcaSlicer PlanePath experimental evaluator",
        "disposition": "Draft / HOLD; printing and manufacturing acceptance not established",
        "source_commit": commit,
        "source_tree": git(source, "rev-parse", "HEAD^{tree}"),
        "repository": os.environ.get("GITHUB_REPOSITORY", "techrote/OrcaSlicer-PlanePath-fork"),
        "workflow_run": os.environ.get("GITHUB_RUN_ID", ""),
        "workflow_attempt": os.environ.get("GITHUB_RUN_ATTEMPT", ""),
        "platform": "windows",
        "architecture": os.environ.get("PLANEPATH_ARCH", "x64"),
        "entrypoint": "000-PlanePath.bat",
        "profile_directory": "userdata",
        "files": files,
    }
    (output / MANIFEST).write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--package", type=Path, required=True)
    parser.add_argument("--expected-source", required=True)
    args = parser.parse_args()
    try:
        result = package(args.source, args.package, args.expected_source)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"PlanePath evaluator packaging failed: {error}", file=sys.stderr)
        return 1
    print(f"Bound {len(result['files'])} evaluator files to source {result['source_commit']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

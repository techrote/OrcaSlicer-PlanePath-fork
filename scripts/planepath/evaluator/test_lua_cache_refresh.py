"""Behavioral safeguards for reusing only unchanged native dependencies."""
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("lua_cache_refresh", HERE.parent / "refresh-lua-cache.py")
REFRESH = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(REFRESH)


class LuaCacheRefreshTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.source = root / "source"
        self.source.mkdir()
        (self.source / "deps/Lua").mkdir(parents=True)
        (self.source / "deps/Lua/CMakeLists.txt").write_text(
            'set(PLANEPATH_LUA_REVISION "5.5.1-pp1")\n', encoding="utf-8")
        (self.source / "deps/Other.cmake").write_text("unchanged dependency\n", encoding="utf-8")
        self.git("init", "-q")
        self.git("config", "user.name", "PlanePath cache fixture")
        self.git("config", "user.email", "fixture@example.invalid")
        self.commit("baseline")
        self.base = self.git("rev-parse", "HEAD")
        self.prefix = root / "prefix"
        (self.prefix / "lib").mkdir(parents=True)
        (self.prefix / "include").mkdir()
        (self.prefix / "lib/other.a").write_bytes(b"unchanged native dependency")
        (self.prefix / "include/other.h").write_text("unchanged header", encoding="utf-8")
        for directory in REFRESH.LUA_DIRECTORIES:
            (self.prefix / directory).mkdir(parents=True)
            (self.prefix / directory / "old.txt").write_text("old Lua", encoding="utf-8")
        for archive in REFRESH.LUA_ARCHIVES:
            (self.prefix / archive).write_bytes(b"old Lua archive")
        self.inventory = root / "before.json"

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.source), *args], text=True).strip()

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "-qm", message)

    def new_recipe(self):
        (self.source / "deps/Lua/CMakeLists.txt").write_text(
            'set(PLANEPATH_LUA_REVISION "5.5.1-pp2")\n', encoding="utf-8")
        self.commit("new private Lua profile")

    def synthetic_fresh_install(self, revision="5.5.1-pp2"):
        config = self.prefix / "lib/cmake/PlanePathLua"
        config.mkdir(parents=True)
        (config / "PlanePathLuaConfig.cmake").write_text(
            f'set(PlanePathLua_REVISION "{revision}")\n', encoding="utf-8")
        (self.prefix / "lib/libplanepath_lua55.a").write_bytes(
            b"synthetic archive for custody checks; never linked")

    def test_only_new_lua_recipe_is_eligible(self):
        self.assertFalse(REFRESH.compatible_dependency_scope(self.source, self.base)[0])
        self.new_recipe()
        self.assertTrue(REFRESH.compatible_dependency_scope(self.source, self.base)[0])
        (self.source / "deps/Other.cmake").write_text("changed unrelated dependency\n", encoding="utf-8")
        self.commit("unrelated change")
        self.assertFalse(REFRESH.compatible_dependency_scope(self.source, self.base)[0])

    def test_compiled_vendored_input_change_requires_full_build(self):
        self.new_recipe()
        (self.source / "deps_src").mkdir()
        (self.source / "deps_src/other.cpp").write_text("changed compiled input\n", encoding="utf-8")
        self.commit("vendored source")
        self.assertFalse(REFRESH.compatible_dependency_scope(self.source, self.base)[0])

    def test_moving_non_lua_input_into_lua_directory_requires_full_build(self):
        self.new_recipe()
        (self.source / "deps/Other.cmake").rename(self.source / "deps/Lua/Other.cmake")
        self.commit("move unrelated dependency into Lua")
        eligible, reason = REFRESH.compatible_dependency_scope(self.source, self.base)
        self.assertFalse(eligible)
        self.assertIn("deps/Other.cmake", reason)

    def test_reset_removes_release_debug_and_metadata_without_touching_other_dependencies(self):
        self.new_recipe()
        original = REFRESH.other_dependency_inventory(self.prefix)
        REFRESH.reset_lua(self.prefix, self.inventory)
        for path in (*REFRESH.LUA_ARCHIVES, *REFRESH.LUA_DIRECTORIES):
            self.assertFalse((self.prefix / path).exists())
        self.assertEqual(REFRESH.other_dependency_inventory(self.prefix), original)
        self.synthetic_fresh_install()
        proof = REFRESH.verify_refresh(self.prefix, self.inventory, self.source)
        self.assertEqual(proof["lua_revision"], "5.5.1-pp2")
        self.assertEqual(proof["unchanged_non_lua_files"], len(original))

    def test_changed_non_lua_file_prevents_publication(self):
        self.new_recipe()
        REFRESH.reset_lua(self.prefix, self.inventory)
        self.synthetic_fresh_install()
        (self.prefix / "lib/other.a").write_bytes(b"unexpected replacement")
        with self.assertRaises(ValueError):
            REFRESH.verify_refresh(self.prefix, self.inventory, self.source)
        self.assertFalse((self.prefix / "lib/cmake/PlanePathLua/refresh-proof.json").exists())

    def test_old_installed_identity_is_rejected(self):
        self.new_recipe()
        REFRESH.reset_lua(self.prefix, self.inventory)
        self.synthetic_fresh_install("5.5.1-pp1")
        with self.assertRaises(ValueError):
            REFRESH.verify_refresh(self.prefix, self.inventory, self.source)

    def test_linked_installation_ancestor_is_not_modified(self):
        outside = Path(self.temp.name) / "outside"
        outside.mkdir()
        archive = outside / "libplanepath_lua55.a"
        archive.write_bytes(b"must remain untouched")
        shutil.rmtree(self.prefix / "lib")
        try:
            (self.prefix / "lib").symlink_to(outside, target_is_directory=True)
        except OSError as error:
            self.skipTest(f"symlink privilege unavailable: {error}")
        with self.assertRaises(ValueError):
            REFRESH.reset_lua(self.prefix, self.inventory)
        self.assertEqual(archive.read_bytes(), b"must remain untouched")


if __name__ == "__main__":
    unittest.main()

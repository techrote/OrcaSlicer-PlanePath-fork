"""Source custody contracts, plus a synthetic Windows launcher process check."""
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("package_evaluator", HERE.parent / "package-evaluator.py")
PACKAGE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGE)


class EvaluatorPackagingTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.source = root / "source"
        self.output = root / "package"
        self.source.mkdir()
        self.output.mkdir()
        (self.output / "orca-slicer.exe").write_bytes(b"synthetic package fixture; never executed")
        (self.output / "resources").mkdir()
        (self.output / "resources" / "data.txt").write_text("fixture", encoding="utf-8")
        (self.source / "src").mkdir()
        (self.source / "src" / "fixture.cpp").write_text("int source_fixture = 1;\n", encoding="utf-8")
        (self.source / "examples" / "planepath").mkdir(parents=True)
        (self.source / "examples" / "planepath" / "README.md").write_text("geometry fixture", encoding="utf-8")
        templates = self.source / "scripts" / "planepath" / "evaluator"
        templates.mkdir(parents=True)
        for name in ("START-HERE.md", "Verify-Evaluator.ps1"):
            shutil.copyfile(HERE / name, templates / name)
        recipe = self.source / "deps/Lua"
        recipe.mkdir(parents=True)
        (recipe / "CMakeLists.txt").write_text('set(PLANEPATH_LUA_REVISION "5.5.1-pp2")\n', encoding="utf-8")
        (recipe / "Lua.cmake").write_text("URL_HASH SHA256=" + "a" * 64 + "\n", encoding="utf-8")
        self.lua_prefix = root / "lua-install"
        (self.lua_prefix / "lib/cmake/PlanePathLua").mkdir(parents=True)
        (self.lua_prefix / "lib/cmake/PlanePathLua/PlanePathLuaConfig.cmake").write_text(
            'set(PlanePathLua_REVISION "5.5.1-pp2")\n', encoding="utf-8")
        (self.lua_prefix / "lib/planepath_lua55.lib").write_bytes(
            b"synthetic static library fixture; never linked")
        self.git("init", "-q")
        self.git("config", "user.name", "PlanePath fixture")
        self.git("config", "user.email", "fixture@example.invalid")
        self.git("add", ".")
        self.git("commit", "-qm", "fixture")
        self.sha = self.git("rev-parse", "HEAD")

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.source), *args], text=True).strip()

    def build(self):
        return PACKAGE.package(self.source, self.output, self.sha, self.lua_prefix)

    def verifier(self):
        shell = shutil.which("pwsh") or shutil.which("powershell")
        if not shell:
            if os.name == "nt":
                self.fail("Windows packaging requires PowerShell verification")
            self.skipTest("PowerShell not installed; Windows matrix executes this contract")
        return subprocess.run([shell, "-NoProfile", "-NonInteractive", "-File",
                               str(self.output / "Verify-Evaluator.ps1")],
                              capture_output=True, text=True)

    def test_package_records_actual_source_and_all_delivered_files(self):
        manifest = self.build()
        self.assertEqual(manifest["source_commit"], self.sha)
        self.assertEqual(manifest["source_tree"], self.git("rev-parse", "HEAD^{tree}"))
        self.assertEqual(manifest["lua_profile"]["revision"], "5.5.1-pp2")
        self.assertEqual(manifest["lua_profile"]["static_archive_sha256"],
                         PACKAGE.sha256(self.lua_prefix / "lib/planepath_lua55.lib"))
        named = {item["path"] for item in manifest["files"]}
        delivered = {p.relative_to(self.output).as_posix() for p in self.output.rglob("*") if p.is_file()}
        self.assertEqual(named | {"PLANEPATH-EVALUATOR.json"}, delivered)
        self.assertIn("PlanePath-examples/README.md", named)
        self.assertFalse((self.output / "userdata").exists())


    @unittest.skipUnless(os.name == "nt", "Windows launcher process behavior")
    def test_launcher_contains_cli_log_preserves_arguments_and_exit_status(self):
        # Compile a tiny process fixture, not OrcaSlicer. The full application
        # workflow separately runs the actual packaged executable.
        compiler = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        self.assertTrue(compiler.is_file(), "Windows .NET Framework C# compiler is required")
        stub = Path(self.temp.name) / "launcher_stub.cs"
        stub.write_text("""using System;
using System.IO;
class LauncherFixture {
    static int Main(string[] args) {
        int log = Array.IndexOf(args, "--logfile");
        int data = Array.IndexOf(args, "--datadir");
        if (log < 0 || data < 0 || log + 1 >= args.Length || data + 1 >= args.Length)
            return 65;
        File.WriteAllText(args[log + 1], "synthetic CLI log fixture");
        File.WriteAllLines(Path.Combine(args[data + 1], "launcher-arguments.txt"), args);
        File.WriteAllText(Path.Combine(args[data + 1], "launcher-cwd.txt"), Environment.CurrentDirectory);
        return args[args.Length - 1] == "--exit=37" ? 37 : 0;
    }
}
""", encoding="utf-8")
        compiled = subprocess.run([str(compiler), "/nologo", "/target:exe", "/debug-",
                                   "/out:" + str(self.output / "orca-slicer.exe"), str(stub)],
                                  capture_output=True, text=True)
        self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
        self.build()
        launcher = self.output / "000-PlanePath.bat"
        comspec = os.environ["COMSPEC"]
        command = f'"{comspec}" /d /s /c ""{launcher}" "sentinel path" --exit=37"'
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(result.returncode, 37, result.stdout + result.stderr)
        isolated = self.output / "userdata"
        args = (isolated / "launcher-arguments.txt").read_text(encoding="utf-8").splitlines()
        self.assertEqual(args, ["--datadir", str(isolated), "--logfile", str(isolated / "cli.log"),
                                "sentinel path", "--exit=37"])
        observed_cwd = Path((isolated / "launcher-cwd.txt").read_text(encoding="utf-8"))
        self.assertTrue(observed_cwd.samefile(self.output), (observed_cwd, self.output))
        self.assertEqual((isolated / "cli.log").read_text(encoding="utf-8"),
                         "synthetic CLI log fixture")
        self.assertFalse((self.output / "00000.log").exists())
        verified = self.verifier()
        self.assertEqual(verified.returncode, 0, verified.stdout + verified.stderr)

    def test_source_mismatch_rejected_before_writing_helpers(self):
        with self.assertRaises(ValueError):
            PACKAGE.package(self.source, self.output, "0" * 40)
        self.assertFalse((self.output / "000-PlanePath.bat").exists())

    def test_dirty_geometry_source_rejected(self):
        (self.source / "src" / "fixture.cpp").write_text("int source_fixture = 2;\n", encoding="utf-8")
        with self.assertRaises(ValueError):
            self.build()

    def test_stale_installed_lua_profile_rejected(self):
        (self.lua_prefix / "lib/cmake/PlanePathLua/PlanePathLuaConfig.cmake").write_text(
            'set(PlanePathLua_REVISION "5.5.1-pp1")\n', encoding="utf-8")
        with self.assertRaises(ValueError):
            self.build()
        self.assertFalse((self.output / "000-PlanePath.bat").exists())

    def test_untracked_compiled_vendored_input_rejected(self):
        (self.source / "deps_src").mkdir()
        (self.source / "deps_src/extra.cpp").write_text("untracked compiled fixture\n", encoding="utf-8")
        with self.assertRaises(ValueError):
            self.build()

    def test_untracked_embedded_windows_icon_rejected(self):
        icon = self.source / "resources/images/OrcaSlicer.ico"
        icon.parent.mkdir(parents=True)
        icon.write_bytes(b"untracked resource compiler input")
        with self.assertRaises(ValueError):
            self.build()

    def test_staged_geometry_source_rejected(self):
        (self.source / "src" / "fixture.cpp").write_text("int source_fixture = 3;\n", encoding="utf-8")
        self.git("add", ".")
        with self.assertRaises(ValueError):
            self.build()

    def test_untracked_build_input_rejected(self):
        (self.source / "src" / "extra.h").write_text("untracked source fixture", encoding="utf-8")
        with self.assertRaises(ValueError):
            self.build()
        self.assertFalse((self.output / "000-PlanePath.bat").exists())

    def test_linked_source_examples_rejected_before_copying(self):
        examples = self.source / "examples" / "planepath"
        shutil.rmtree(examples)
        outside = Path(self.temp.name) / "outside-examples"
        outside.mkdir()
        (outside / "private.txt").write_text("outside source fixture", encoding="utf-8")
        try:
            examples.symlink_to(outside, target_is_directory=True)
        except OSError as error:
            self.skipTest(f"symlink privilege unavailable on this host: {error}")
        self.git("add", "-A")
        self.git("commit", "-qm", "linked fixture")
        self.sha = self.git("rev-parse", "HEAD")
        with self.assertRaises(ValueError):
            self.build()
        self.assertFalse((self.output / "000-PlanePath.bat").exists())
        self.assertFalse((self.output / "PlanePath-examples").exists())

    @unittest.skipUnless(os.name == "nt", "Windows junction behavior")
    def test_windows_junction_payload_is_rejected(self):
        outside = Path(self.temp.name) / "outside-junction"
        outside.mkdir()
        (outside / "private.txt").write_text("outside fixture", encoding="utf-8")
        junction = self.output / "linked-directory"
        result = subprocess.run(["cmd", "/c", "mklink", "/J", str(junction), str(outside)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        try:
            with self.assertRaises(ValueError):
                self.build()
            self.assertFalse((self.output / "000-PlanePath.bat").exists())
        finally:
            # Do not ask a recursive cleanup operation to follow the junction.
            junction.rmdir()

    def test_profile_data_cannot_enter_a_distributed_evaluator(self):
        (self.output / "userdata").mkdir()
        (self.output / "userdata" / "private.json").write_text("private fixture", encoding="utf-8")
        with self.assertRaises(ValueError):
            self.build()

    def test_missing_application_rejected(self):
        (self.output / "orca-slicer.exe").unlink()
        with self.assertRaises(ValueError):
            self.build()

    def test_linked_file_is_not_packaged(self):
        target = Path(self.temp.name) / "outside.txt"
        target.write_text("outside", encoding="utf-8")
        try:
            (self.output / "linked.txt").symlink_to(target)
        except OSError as error:
            self.skipTest(f"symlink privilege unavailable on this host: {error}")
        with self.assertRaises(ValueError):
            self.build()

    def test_windows_verifier_accepts_package_and_ignores_only_userdata(self):
        self.build()
        (self.output / "userdata").mkdir()
        (self.output / "userdata" / "local-profile.json").write_text("local", encoding="utf-8")
        result = self.verifier()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_windows_verifier_detects_changed_executable(self):
        self.build()
        (self.output / "orca-slicer.exe").write_bytes(b"changed synthetic fixture")
        result = self.verifier()
        self.assertNotEqual(result.returncode, 0)

    def test_windows_verifier_detects_added_library(self):
        self.build()
        (self.output / "unexpected.dll").write_bytes(b"synthetic extra file")
        result = self.verifier()
        self.assertNotEqual(result.returncode, 0)

    def test_windows_verifier_rejects_manifest_traversal(self):
        manifest = self.build()
        manifest["files"][0]["path"] = "../outside.txt"
        (self.output / "PLANEPATH-EVALUATOR.json").write_text(json.dumps(manifest), encoding="utf-8")
        result = self.verifier()
        self.assertNotEqual(result.returncode, 0)


if __name__ == "__main__":
    unittest.main()

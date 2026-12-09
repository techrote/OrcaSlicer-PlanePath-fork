"""Behavioral checks for accounting and custody; no simulated executable claim."""
from contextlib import redirect_stdout
import importlib.util
import io
import json
import os
from pathlib import Path
import tempfile
import unittest
import zipfile

SPEC = importlib.util.spec_from_file_location(
    "qualify_packaged_cli", Path(__file__).with_name("qualify-packaged-cli.py"))
CLI = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CLI)

SOURCE = "a" * 40
SELECTION = "org.planepath.seeded-ribbon@1.0.0#" + "b" * 64
PREFIXES = ("top_surface", "bottom_surface", "internal_solid_infill")


def invocation(seed=7):
    return {prefix: {"selection": SELECTION, "parameters": {"seed": seed}}
            for prefix in PREFIXES}


def configuration_comments(seed=7):
    lines = []
    for prefix, expected in invocation(seed).items():
        encoded = json.dumps(json.dumps(expected["parameters"], separators=(",", ":")))[1:-1]
        lines += [
            f"; {prefix}_pattern = scriptedplanepath",
            f"; {prefix}_script_pattern = {SELECTION}",
            f"; {prefix}_script_params = {encoded}",
        ]
    return "\n".join(lines)


def write_project(path, source=SOURCE, selection=SELECTION):
    config = {}
    for prefix in PREFIXES:
        config[prefix + "_pattern"] = "scriptedplanepath"
        config[prefix + "_script_pattern"] = selection
        config[prefix + "_script_params"] = '{"seed":7}'
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("Metadata/project_settings.config", json.dumps(config))
        archive.writestr("3D/3dmodel.model",
                        '<model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
                        f'<metadata name="planepath_source_commit">{source}</metadata>'
                        '<resources><object id="1"><mesh><vertices><vertex x="0" y="0" z="0"/>'
                        '<vertex x="1" y="0" z="0"/><vertex x="0" y="1" z="0"/></vertices>'
                        '<triangles><triangle v1="0" v2="1" v3="2"/></triangles></mesh></object></resources>'
                        '<build><item objectid="1" transform="1 0 0 0 1 0 0 0 1 0 0 0"/></build></model>')


class PackagedCliContracts(unittest.TestCase):
    def test_modal_retraction_and_relative_extrusion_are_counted_separately(self):
        metrics = CLI.gcode_metrics(
            "G90\nM82\nG1 X0 Y0\nG1 X3 Y4 E1\nG1 X6 Y8 E0.75\n"
            "M83\nG1 X9 Y12 E0.5\n")
        self.assertAlmostEqual(metrics["extruding_xy_mm"], 10)
        self.assertAlmostEqual(metrics["travel_xy_mm"], 5)
        self.assertAlmostEqual(metrics["forward_filament_mm"], 1.5)
        self.assertAlmostEqual(metrics["retracted_filament_mm"], .25)
        self.assertEqual(metrics["positive_extruding_xy_moves"], 2)
        self.assertEqual(metrics["unknown_origin_segments"], 1)

    def test_coordinate_and_extrusion_resets_do_not_create_fake_motion(self):
        metrics = CLI.gcode_metrics(
            "G92 X10 Y20 E100\nG91\nG1 X3 Y4 E101\nG92 E0\n"
            "M83\nG1 X0 Y0 E-0.2\nG1 X0 Y0 E0.2\n")
        self.assertAlmostEqual(metrics["extruding_xy_mm"], 5)
        self.assertAlmostEqual(metrics["forward_filament_mm"], 1.2)
        self.assertEqual(metrics["positive_extruding_xy_moves"], 1)

    def test_homing_invalidates_the_known_origin(self):
        metrics = CLI.gcode_metrics(
            "G92 X0 Y0 E0\nG1 X3 Y4 E1\nG28\nG1 X30 Y40\nG1 X33 Y44 E2\n")
        self.assertAlmostEqual(metrics["extruding_xy_mm"], 10)
        self.assertAlmostEqual(metrics["travel_xy_mm"], 0)
        self.assertEqual(metrics["unknown_origin_segments"], 1)
        self.assertEqual(metrics["homing_or_probe_commands"], 1)

    def test_unhandled_geometry_and_nonfinite_values_are_rejected(self):
        for code in ("G2 X1 Y2 E3", "G03 X1 Y2", "G20", "M200 D1.75",
                     "T1", "G1 Xnan", "G1 Yinf", "G1 E1e999",
                     "G1 X1 X2", "G1 A20", "G92 X1e308 Y0\nG1 X-1e308 E1"):
            with self.subTest(code=code), self.assertRaises(ValueError):
                CLI.gcode_metrics(code)

    def test_effective_gcode_configuration_must_keep_all_context_pins_and_seed(self):
        CLI.verify_gcode_invocation(configuration_comments(), invocation())
        with self.assertRaisesRegex(ValueError, "effective scripted parameters"):
            CLI.verify_gcode_invocation(configuration_comments(seed=8), invocation())
        with self.assertRaises(ValueError):
            CLI.verify_gcode_invocation(
                configuration_comments().replace("top_surface_pattern = scriptedplanepath",
                                                  "top_surface_pattern = rectilinear"),
                invocation())
        with self.assertRaises(ValueError):
            CLI.verify_gcode_invocation("", invocation())

    def test_native_project_source_and_all_package_pins_are_verified(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.3mf"
            write_project(path)
            self.assertEqual(CLI.project_identity(path, SOURCE, SELECTION), invocation())
            with self.assertRaisesRegex(ValueError, "native project source"):
                CLI.project_identity(path, "c" * 40, SELECTION)
            with self.assertRaisesRegex(ValueError, "script_pattern"):
                CLI.project_identity(path, SOURCE, SELECTION.replace("1.0.0", "1.0.1"))

    def test_placement_changes_only_build_translation_and_preserves_original_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            original, placed = root / "original.3mf", root / "placed.3mf"
            write_project(original)
            source_bytes = original.read_bytes()
            recipe = CLI.place_native_project(original, placed)
            self.assertEqual(original.read_bytes(), source_bytes)
            self.assertEqual(recipe["translation_mm"], [20.0, 20.0, 0.0])
            self.assertEqual(CLI.project_identity(placed, SOURCE, SELECTION), invocation())
            with zipfile.ZipFile(original) as before, zipfile.ZipFile(placed) as after:
                self.assertEqual(before.namelist(), after.namelist())
                for name in before.namelist():
                    expected = before.read(name)
                    if name == "3D/3dmodel.model":
                        expected = expected.replace(b'1 0 0 0 1 0 0 0 1 0 0 0',
                                                    b'1 0 0 0 1 0 0 0 1 20 20 0')
                    self.assertEqual(after.read(name), expected)

    def test_placement_rejects_an_already_moved_or_rotated_fixture(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            original = root / "original.3mf"
            write_project(original)
            moved = root / "moved.3mf"
            CLI.place_native_project(original, moved)
            with self.assertRaisesRegex(ValueError, "native origin instance"):
                CLI.place_native_project(moved, root / "twice.3mf")
            self.assertFalse((root / "twice.3mf").exists())
            with self.assertRaisesRegex(ValueError, "preserve the original"):
                CLI.place_native_project(original, original)

    def test_prepare_keeps_paths_valid_after_launcher_changes_working_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            package, evidence = root / "package", root / "native"
            package.mkdir()
            evidence.mkdir()
            (package / "orca-slicer.exe").write_bytes(b"synthetic custody fixture; never executed")
            (package / "000-PlanePath.bat").write_text("synthetic launcher fixture", encoding="utf-8")
            target = {"repository": "fixture/repository", "source_merge_sha": SOURCE,
                      "source_tree_sha": "c" * 40, "source_run_id": 1, "source_run_attempt": 1,
                      "lua_revision": "fixture-profile", "lua_static_archive_sha256": "d" * 64,
                      "project_recipe": {"build_instance_translation_mm": [20, 20, 0]}}
            manifest = {"schema": 1, "repository": target["repository"], "source_commit": SOURCE,
                        "source_tree": target["source_tree_sha"], "workflow_run": "1",
                        "workflow_attempt": "1", "architecture": "x64",
                        "entrypoint": "000-PlanePath.bat",
                        "lua_profile": {"revision": target["lua_revision"],
                                        "static_archive_sha256": target["lua_static_archive_sha256"]}}
            CLI.write_json(package / "PLANEPATH-EVALUATOR.json", manifest)
            rows = []
            for pattern in CLI.PATTERNS:
                selection = pattern + "@1.0.0#" + "b" * 64
                slug = pattern.rsplit(".", 1)[-1]
                write_project(evidence / (slug + "-project.3mf"), selection=selection)
                rows.append({"pattern": pattern, "selection": selection, "native_project_roundtrip": True})
            CLI.write_json(evidence / "gcode-metrics.json", {"source_commit": SOURCE, "rows": rows})
            target_path = root / "target.json"
            CLI.write_json(target_path, target)
            previous_cwd = Path.cwd()
            try:
                os.chdir(root)
                with redirect_stdout(io.StringIO()):
                    CLI.prepare(target_path, package, evidence, Path("relative-output"))
                plan = CLI.read_json(root / "relative-output/invocation.json")
                os.chdir(package)  # Reproduce the actual launcher's deliberate cwd change.
                self.assertTrue(Path(plan["entrypoint"]).is_absolute())
                for case in plan["cases"]:
                    for key in ("project", "output", "log"):
                        self.assertTrue(Path(case[key]).is_absolute(), (key, case[key]))
                    self.assertTrue(Path(case["project"]).is_file())
                    self.assertTrue(Path(case["output"]).is_dir())
                    self.assertTrue(Path(case["log"]).parent.is_dir())
            finally:
                os.chdir(previous_cwd)

    def test_collection_requires_successful_exit_and_real_positive_motion(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            project = root / "fixture.3mf"
            write_project(project)
            destination = root / "output"
            destination.mkdir()
            case = {"pattern": "org.planepath.seeded-ribbon", "project": str(project),
                    "project_sha256": CLI.sha256(project), "output": str(destination),
                    "invocation": invocation()}
            CLI.write_json(root / "invocation.json", {"cases": [case]})
            CLI.write_json(root / "cli-exits.json",
                           [{"pattern": case["pattern"], "exit_code": 0}])
            gcode = destination / "plate_1.gcode"
            gcode.write_text(configuration_comments() + "\nG92 X0 Y0 E0\nG1 X3 Y4\n",
                             encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "positive linear XY extrusion"):
                CLI.collect(root)
            gcode.write_text(configuration_comments() + "\nG92 X0 Y0 E0\nG1 X3 Y4 E1\n",
                             encoding="utf-8")
            with redirect_stdout(io.StringIO()):
                CLI.collect(root)
            evidence = CLI.read_json(root / "packaged-cli-evidence.json")
            self.assertEqual(evidence["status"], "passed")
            self.assertEqual(evidence["cases"][0]["gcode_sha256"], CLI.sha256(gcode))
            CLI.write_json(root / "cli-exits.json",
                           [{"pattern": case["pattern"], "exit_code": 1}])
            with self.assertRaisesRegex(ValueError, "did not exit successfully"):
                CLI.collect(root)

    def test_collection_rejects_changed_project_after_prepare(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            project = root / "fixture.3mf"
            write_project(project)
            case = {"pattern": "org.planepath.seeded-ribbon", "project": str(project),
                    "project_sha256": CLI.sha256(project), "output": str(root),
                    "invocation": invocation()}
            CLI.write_json(root / "invocation.json", {"cases": [case]})
            CLI.write_json(root / "cli-exits.json",
                           [{"pattern": case["pattern"], "exit_code": 0}])
            project.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "unchanged qualified project"):
                CLI.collect(root)


if __name__ == "__main__":
    unittest.main()

"""Contracts for an explicit one-field derivative; these fixtures never slice."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("spiral_recipe", HERE / "qualify-spiral-recipe.py")
RECIPE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RECIPE)


class SpiralRecipeContracts(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.config = {
            "solid_infill_direction": "45", "top_layer_direction": "-1",
            "bottom_layer_direction": "-1", "solid_infill_rotate_template": "",
            "align_infill_direction_to_model": "0",
            "top_surface_script_pattern": "fixture@1.0.1#" + "a" * 64,
            "top_surface_script_params": '{"seed":1729}',
        }

    def project(self, name="original.3mf", **changes):
        path = self.root / name
        config = dict(self.config, **changes)
        with zipfile.ZipFile(path, "x", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(RECIPE.CONFIG_MEMBER, json.dumps(config, indent=4) + "\n")
            archive.writestr("3D/3dmodel.model", b"<model>unchanged synthetic mesh fixture</model>")
            archive.writestr("Metadata/model_settings.config", b"<plate>unchanged fixture</plate>")
        return path

    def test_derivative_changes_only_one_scalar_and_preserves_model_and_pins(self):
        source = self.project()
        original_bytes = source.read_bytes()
        output = self.root / "angle0.3mf"
        change = RECIPE.derive_project(source, output)
        self.assertEqual(source.read_bytes(), original_bytes)
        self.assertEqual(change["changed_settings"],
                         [{"key": "solid_infill_direction", "before": "45", "after": "0"}])
        with zipfile.ZipFile(source) as before, zipfile.ZipFile(output) as after:
            self.assertEqual(before.namelist(), after.namelist())
            for name in before.namelist():
                expected = before.read(name)
                if name == RECIPE.CONFIG_MEMBER:
                    expected = expected.replace(b'"solid_infill_direction": "45"',
                                                b'"solid_infill_direction": "0"')
                self.assertEqual(after.read(name), expected)
        expected_config = dict(self.config, solid_infill_direction="0")
        self.assertEqual(RECIPE.config_from_project(output), expected_config)

    def test_overrides_cannot_be_hidden_in_a_one_field_recipe(self):
        for key, value in (("top_layer_direction", "30"), ("bottom_layer_direction", "90"),
                           ("solid_infill_rotate_template", "45,90"),
                           ("align_infill_direction_to_model", "1")):
            with self.subTest(key=key):
                source = self.project(name=key + ".3mf", **{key: value})
                destination = self.root / (key + "-derived.3mf")
                with self.assertRaises(ValueError):
                    RECIPE.derive_project(source, destination)
                self.assertFalse(destination.exists())

    def test_native_default_and_original_file_are_required(self):
        source = self.project(solid_infill_direction="0")
        with self.assertRaises(ValueError):
            RECIPE.derive_project(source, self.root / "derived.3mf")
        source45 = self.project(name="source45.3mf")
        with self.assertRaises(ValueError):
            RECIPE.derive_project(source45, source45)

    def test_effective_gcode_angle_must_match_the_authored_recipe(self):
        RECIPE.verify_effective_angle("; solid_infill_direction = 0\n", 0)
        for text in ("; solid_infill_direction = 45\n",
                     "; solid_infill_direction = nan\n",
                     "; solid_infill_direction = 0\n; solid_infill_direction = 45\n",
                     "; fill_angle = 0\n"):
            with self.subTest(text=text):
                with self.assertRaises(ValueError):
                    RECIPE.verify_effective_angle(text, 0)


if __name__ == "__main__":
    unittest.main()

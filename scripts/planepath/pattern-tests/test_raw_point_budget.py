import json
import math
from pathlib import Path
import shutil
import tempfile
import unittest

from raw_point_budget import PINS, ROOT, checked_manifest, estimate, unique_object


class RawPointBudget(unittest.TestCase):
    def test_every_exact_builtin_and_default_grid(self):
        # Independent hand-calculated 24 x 16 local grid fixture at .02.
        expected = {
            "bounded-edge-raster": 46, "chevron-meander": 204,
            "chirp-ribbon": 1207, "diagonal-zigzag": 60, "edge-bias": 34,
            "fan-meander": 34, "hilbert": 1024, "lattice-meander": 450,
            "layer-braid": 408, "long-axis-raster": 34, "moore": 1025,
            "peano": 729, "rectangular-spiral": 38, "seeded-ribbon": 493,
            "sine-ribbon": 459,
        }
        self.assertEqual(set(PINS), set(expected))
        for name, count in expected.items():
            with self.subTest(name=name):
                self.assertEqual(checked_manifest(name)["id"], "org.planepath." + name)
                self.assertEqual(estimate(name, 24, 16, .02)["point_budget_value"], count)

    def test_gui_limit_is_not_builtin_limit(self):
        width = 80 / .45
        hilbert = estimate("hilbert", width, width, .02)
        self.assertEqual(hilbert["point_budget_value"], 65536)
        self.assertIn("GUI sample point ceiling", hilbert["gate"])
        self.assertEqual(estimate("peano", width, width, .02)["point_budget_value"], 59049)
        self.assertIn("builtin point preflight", estimate("hilbert", 256, 256, .02)["gate"])
        self.assertEqual(estimate("hilbert", 255, 255, .02)["point_budget_value"], 65536)

    def test_orientation_and_tie(self):
        a = estimate("long-axis-raster", 16, 24, .02)
        self.assertEqual((a["resolved_axis"], a["point_budget_value"]), ("y", 34))
        a = estimate("long-axis-raster", 16, 24, .02, {"axis": "x"})
        self.assertEqual((a["resolved_axis"], a["point_budget_value"]), ("x", 50))
        self.assertEqual(estimate("lattice-meander", 16, 16, .02)["resolved_axis"], "x")
        a = estimate("bounded-edge-raster", 24, 16, .02, {"bias": 0})
        self.assertEqual(a["point_budget_value"], 34)
        a = estimate("bounded-edge-raster", 24, 16, .02, {"bias": .6})
        self.assertEqual(a["point_budget_value"], 54)

    def test_exact_vs_conservative_bound(self):
        a = estimate("chevron-meander", 250, 300, .02, {"wavelength": 2})
        self.assertEqual(a["point_budget_value"], 76454)
        self.assertIn("upper bound exceeds", a["gate"])
        self.assertIn("upper bound", a["count_kind"])
        # Explicit phase does not change its conservative source preflight.
        self.assertEqual(estimate("chevron-meander", 250, 300, .02,
                              {"wavelength": 2, "phase": .5})["point_budget_value"], 76454)

    def test_wave_resolution_and_seed(self):
        flat = estimate("sine-ribbon", 24, 16, .02, {"amplitude": 0})
        self.assertEqual(flat["point_budget_value"], 34)
        fine = estimate("sine-ribbon", 24, 16, .005)
        self.assertGreater(fine["point_budget_value"], 459)
        self.assertEqual(estimate("seeded-ribbon", 24, 16, .02,
                              {"seed": 1})["point_budget_value"], 493)

    def test_strict_overrides(self):
        for name, params in [("hilbert", {"axis": "x"}), ("moore", {"rotation": True}),
                             ("moore", {"rotation": 1.0}), ("peano", {"transpose": 1}),
                             ("sine-ribbon", {"amplitude": math.nan}),
                             ("sine-ribbon", {"amplitude": .46}),
                             ("long-axis-raster", {"axis": "north"}),
                             ("hilbert", [])]:
            with self.subTest(name=name, params=params):
                with self.assertRaises(ValueError):
                    estimate(name, 24, 16, .02, params)
        with self.assertRaises(ValueError):
            json.loads('{"seed":1,"seed":2}', object_pairs_hook=unique_object)

    def test_changed_bytes_and_invalid_grid_are_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            shutil.copytree(ROOT / "hilbert", root / "hilbert")
            path = root / "hilbert/main.lua"
            path.write_bytes(path.read_bytes() + b"\n")
            with self.assertRaisesRegex(ValueError, "bytes changed"):
                estimate("hilbert", 24, 16, .02, root=root)
        with self.assertRaises(ValueError):
            estimate("not-a-builtin", 24, 16, .02)
        for dims in ((-1, 1, .02), (1, 1, 0), (math.inf, 1, .02)):
            with self.assertRaises(ValueError):
                estimate("hilbert", *dims)


if __name__ == "__main__":
    unittest.main()

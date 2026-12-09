"""Check generated geometry, both interchange formats, and deterministic custody."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "scripts" / "planepath" / "create-example-projects.py"
SPEC = importlib.util.spec_from_file_location("create_example_projects", SCRIPT)
EXAMPLES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(EXAMPLES)
NS = {"m": "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"}


class ExampleProjectTests(unittest.TestCase):
    def test_generator_reproduces_checked_in_files_byte_for_byte(self):
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run([sys.executable, str(SCRIPT), "--output", directory], check=True,
                           stdout=subprocess.PIPE, text=True)
            for path in Path(directory).iterdir():
                self.assertEqual(path.read_bytes(), (ROOT / "examples" / "planepath" / path.name).read_bytes(),
                                 path.name)

    def test_core_3mf_geometry_matches_source_mesh_without_executable_payloads(self):
        for name, (vertices, triangles) in EXAMPLES.models().items():
            with self.subTest(model=name):
                path = ROOT / "examples" / "planepath" / (name + ".3mf")
                with zipfile.ZipFile(path) as archive:
                    self.assertEqual(set(archive.namelist()),
                                     {"[Content_Types].xml", "_rels/.rels", "3D/3dmodel.model"})
                    self.assertIsNone(archive.testzip())
                    model = ET.fromstring(archive.read("3D/3dmodel.model"))
                self.assertEqual(model.attrib["unit"], "millimeter")
                actual_vertices = [tuple(float(node.attrib[k]) for k in ("x", "y", "z"))
                                   for node in model.findall(".//m:vertices/m:vertex", NS)]
                actual_triangles = [tuple(int(node.attrib[k]) for k in ("v1", "v2", "v3"))
                                    for node in model.findall(".//m:triangles/m:triangle", NS)]
                self.assertEqual(actual_vertices, vertices)
                self.assertEqual(actual_triangles, triangles)
                result = EXAMPLES.validate(actual_vertices, actual_triangles)
                self.assertTrue(result["closed_manifold"])
                self.assertGreater(result["signed_volume_mm3"], 0)

    def test_binary_stl_faces_match_3mf_topology(self):
        for name, (vertices, triangles) in EXAMPLES.models().items():
            with self.subTest(model=name):
                data = (ROOT / "examples" / "planepath" / (name + ".stl")).read_bytes()
                count, = struct.unpack_from("<I", data, 80)
                self.assertEqual(count, len(triangles))
                self.assertEqual(len(data), 84 + 50 * count)
                for index, face in enumerate(triangles):
                    numbers = struct.unpack_from("<12fH", data, 84 + 50 * index)
                    for actual, expected in zip(numbers[3:12], (x for i in face for x in vertices[i])):
                        self.assertAlmostEqual(actual, expected, delta=3e-6)

    def test_manifold_validator_rejects_an_open_mesh(self):
        vertices, triangles = EXAMPLES.models()["rectangle-tile"]
        with self.assertRaises(ValueError):
            EXAMPLES.validate(vertices, triangles[:-1])

    def test_manifold_validator_rejects_reversed_face(self):
        vertices, triangles = EXAMPLES.models()["rectangle-tile"]
        broken = list(triangles)
        broken[0] = tuple(reversed(broken[0]))
        with self.assertRaises(ValueError):
            EXAMPLES.validate(vertices, broken)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Rebuild small, geometry-only PlanePath evaluation meshes without dependencies.

The 3MF files contain core model geometry only: no printer profile, executable
source, or scripted-pattern selection is embedded. STL companions aid comparison.
"""
from __future__ import annotations

import argparse
from collections import Counter
import json
import math
from pathlib import Path
import struct
import xml.etree.ElementTree as ET
import zipfile

HEIGHT = 2.4


def extrusion(polygon, caps, height=HEIGHT):
    count = len(polygon)
    vertices = [(x, y, z) for z in (0.0, height) for x, y in polygon]
    triangles = [(a, c, b) for a, b, c in caps]
    triangles += [(a + count, b + count, c + count) for a, b, c in caps]
    for a in range(count):
        b = (a + 1) % count
        triangles.extend(((a, b, b + count), (a, b + count, a + count)))
    return vertices, triangles


def ring(segments=64):
    polygon = [(round(22 + radius * math.cos(2 * math.pi * i / segments), 6),
                round(22 + radius * math.sin(2 * math.pi * i / segments), 6))
               for radius in (22, 9) for i in range(segments)]
    vertices = [(x, y, z) for z in (0.0, HEIGHT) for x, y in polygon]
    count = len(polygon)
    triangles = []
    for a in range(segments):
        b = (a + 1) % segments
        for cap in ((a, b, b + segments), (a, b + segments, a + segments)):
            triangles.extend(((cap[0], cap[2], cap[1]), tuple(v + count for v in cap)))
        for a_side, b_side in ((a, b), (b + segments, a + segments)):
            triangles.extend(((a_side, b_side, b_side + count),
                              (a_side, b_side + count, a_side + count)))
    return vertices, triangles


def models():
    rectangle = extrusion([(0, 0), (36, 0), (36, 28), (0, 28)], [(0, 1, 2), (0, 2, 3)])
    elbow = extrusion([(0, 0), (40, 0), (40, 12), (14, 12), (14, 34), (0, 34)],
                      [(0, 1, 2), (0, 2, 3), (0, 3, 5), (3, 4, 5)])
    vertices, triangles = extrusion([(0, 0), (18, 0), (18, 22), (0, 22)], [(0, 1, 2), (0, 2, 3)])
    other_vertices, other_triangles = extrusion([(26, 0), (44, 0), (44, 22), (26, 22)],
                                               [(0, 1, 2), (0, 2, 3)])
    islands = (vertices + other_vertices,
               triangles + [tuple(v + len(vertices) for v in face) for face in other_triangles])
    return {"rectangle-tile": rectangle, "annular-washer": ring(),
            "concave-elbow": elbow, "two-islands": islands}


def validate(vertices, triangles):
    edges = Counter()
    oriented = Counter()
    volume = 0.0
    for face in triangles:
        if len(set(face)) != 3:
            raise ValueError("repeated vertex within a triangle")
        a, b, c = (vertices[index] for index in face)
        ab = [b[i] - a[i] for i in range(3)]
        ac = [c[i] - a[i] for i in range(3)]
        cross = [ab[1] * ac[2] - ab[2] * ac[1],
                 ab[2] * ac[0] - ab[0] * ac[2],
                 ab[0] * ac[1] - ab[1] * ac[0]]
        if sum(value * value for value in cross) <= 1e-16:
            raise ValueError("degenerate triangle")
        volume += sum(a[i] * cross[i] for i in range(3)) / 6
        for i in range(3):
            edge = (face[i], face[(i + 1) % 3])
            edges[tuple(sorted(edge))] += 1
            oriented[edge] += 1
    if not all(count == 2 for count in edges.values()):
        raise ValueError("mesh is not a closed two-manifold")
    if any(oriented[(b, a)] != count for (a, b), count in oriented.items()):
        raise ValueError("mesh has inconsistent winding")
    if volume <= 0:
        raise ValueError("mesh has non-positive signed volume")
    return {"vertices": len(vertices), "triangles": len(triangles), "closed_manifold": True,
            "signed_volume_mm3": round(volume, 6), "height_mm": HEIGHT}


def stl_bytes(name, vertices, triangles):
    # Binary STL avoids locale-dependent text and has exact little-endian layout.
    output = bytearray(("PlanePath geometry fixture: " + name).encode("ascii").ljust(80, b" "))
    output.extend(struct.pack("<I", len(triangles)))
    for face in triangles:
        output.extend(struct.pack("<12fH", 0, 0, 0, *(v for i in face for v in vertices[i]), 0))
    return bytes(output)


def model_xml(name, vertices, triangles):
    namespace = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
    root = ET.Element("model", {"unit": "millimeter", "xml:lang": "en-US", "xmlns": namespace})
    ET.SubElement(root, "metadata", {"name": "Title"}).text = name
    ET.SubElement(root, "metadata", {"name": "Description"}).text = "PlanePath geometry fixture; no print or script settings."
    resources = ET.SubElement(root, "resources")
    obj = ET.SubElement(resources, "object", {"id": "1", "type": "model", "name": name})
    mesh = ET.SubElement(obj, "mesh")
    vertex_list = ET.SubElement(mesh, "vertices")
    for x, y, z in vertices:
        ET.SubElement(vertex_list, "vertex", {"x": format(x, ".6f"), "y": format(y, ".6f"), "z": format(z, ".6f")})
    triangle_list = ET.SubElement(mesh, "triangles")
    for a, b, c in triangles:
        ET.SubElement(triangle_list, "triangle", {"v1": str(a), "v2": str(b), "v3": str(c)})
    build = ET.SubElement(root, "build")
    ET.SubElement(build, "item", {"objectid": "1"})
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)


def write_3mf(path, name, vertices, triangles):
    parts = {
        "[Content_Types].xml": b'<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>',
        "_rels/.rels": b'<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>',
        "3D/3dmodel.model": model_xml(name, vertices, triangles),
    }
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as archive:
        for filename, content in parts.items():
            info = zipfile.ZipInfo(filename, (1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, content)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path,
                        default=Path(__file__).resolve().parents[2] / "examples" / "planepath")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report = {"schema": 1, "scope": "Geometry-only mesh validation; no slicing or print acceptance", "models": {}}
    for name, (vertices, triangles) in models().items():
        report["models"][name] = validate(vertices, triangles)
        (args.output / (name + ".stl")).write_bytes(stl_bytes(name, vertices, triangles))
        write_3mf(args.output / (name + ".3mf"), name, vertices, triangles)
    (args.output / "geometry-validation.json").write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()

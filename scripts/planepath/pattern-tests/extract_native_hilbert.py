#!/usr/bin/env python3
"""Compile the current native generator unchanged as a raw-path oracle.

This is a test-only extraction, not another production Hilbert implementation.
Only Point/output storage is replaced; the integer generator functions are
copied byte-for-byte from the source under test. Source/excerpt hashes identify
the oracle in the harness result.
"""
import hashlib
from pathlib import Path
import sys


def main() -> None:
    source_path, output_path = map(Path, sys.argv[1:])
    source = source_path.read_text(encoding="utf-8")
    start = source.index("static inline Point hilbert_n_to_xy(")
    end = source.index("// Rounds the corners of the generated path", start)
    excerpt = source[start:end]
    if excerpt.count("static inline Point hilbert_n_to_xy(") != 1:
        raise ValueError("ambiguous native Hilbert generator")
    if excerpt.count("static void generate_hilbert_curve(") != 1:
        raise ValueError("native Hilbert raw generator seam changed")
    header = """// Generated from current production source; do not edit.
namespace native_oracle {
using coord_t = std::int64_t;
struct Point {
    coord_t px, py;
    Point(coord_t x, coord_t y) : px(x), py(y) {}
    coord_t x() const { return px; }
    coord_t y() const { return py; }
};
struct Output {
    std::vector<Slic3r::PlanePath::ScriptPoint> points;
    void reserve(std::size_t n) { points.reserve(n); }
    void add_point(Point point) { points.push_back({double(point.x()), double(point.y())}); }
};
"""
    header += excerpt
    header += '\nconstexpr const char *source_sha256 = "' + hashlib.sha256(source_path.read_bytes()).hexdigest() + '";\n'
    header += 'constexpr const char *excerpt_sha256 = "' + hashlib.sha256(excerpt.encode()).hexdigest() + '";\n'
    header += "} // namespace native_oracle\n"
    output_path.write_text(header, encoding="utf-8")


if __name__ == "__main__":
    main()

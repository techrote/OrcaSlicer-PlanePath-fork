"""Focused host-only regression for OptionsGroup's extra-widget routing.

Compile the actual production loop against small checked stand-ins; this does
not launch wxWidgets or establish interactive GUI acceptance.
Run from a compiler shell: python scripts/planepath/test_strength_extra_widget.py
"""
import argparse
import pathlib
import subprocess
import tempfile


def run(source, compiler):
    text = source.read_text(encoding="utf-8")
    marker = "    // add extra sizers if any\n"
    block = text.split(marker, 1)[1].split(
        "\n}\n\n// create all controls", 1
    )[0]
    assert "line.extra_widget_sizer = extra_widget(this->ctrl_parent());" in block
    # Keep the production loop intact. CheckedPtr turns the null receiver into
    # an explicit failure instead of an access violation or OS crash dialog.
    code = r'''
#include <functional>
#include <stdexcept>
#include <vector>
#include <iostream>
constexpr int wxVERTICAL=1, wxEXPAND=2, wxALIGN_RIGHT=4,
              wxLEFT=8, wxALIGN_CENTER_VERTICAL=16;
struct Sizer {
    int adds=0;
    explicit Sizer(int = 0) {}
    void Add(Sizer*, int, int, int=0) { ++adds; }
};
using wxBoxSizer=Sizer;
struct CheckedPtr {
    Sizer* ptr;
    Sizer* operator->() const {
        if (!ptr) throw std::runtime_error("null ordinary sizer");
        return ptr;
    }
};
struct Line {
    Sizer* extra_widget_sizer=nullptr;
    std::vector<std::function<Sizer*(void*)>> widgets;
    const auto& get_extra_widgets() const { return widgets; }
};
struct Harness {
    bool custom_ctrl, staticbox;
    void* ctrl_parent() { return nullptr; }
    void append(Line& line, CheckedPtr sizer) {
        std::vector<int> option_set{1};
''' + block + r'''
    }
};
int main() {
    for (bool custom: {false,true}) {
        for (bool stat: {false,true}) {
            for (int count: {0,1,2}) {
                Line line;
                Sizer ordinary, extra;
                int calls=0;
                for (int i=0;i<count;++i)
                    line.widgets.push_back([&](void*) { ++calls; return &extra; });
                try {
                    Harness{custom,stat}.append(line, {custom?nullptr:&ordinary});
                } catch (const std::exception& e) {
                    std::cerr << "custom=" << custom << " static=" << stat
                              << " extras=" << count << ": " << e.what() << "\n";
                    return 1;
                }
                const bool right_aligned=!custom && !stat && count==1;
                if (calls!=count ||
                    ordinary.adds!=(custom?0:count) ||
                    line.extra_widget_sizer!=(count && !right_aligned?&extra:nullptr))
                    return 2;
            }
        }
    }
    std::cout << "12 extra-widget layout cases passed\n";
}
'''
    with tempfile.TemporaryDirectory(prefix="pp-extra-widget-") as temp:
        p = pathlib.Path(temp)
        cpp = p / "fixture.cpp"
        cpp.write_text(code, encoding="utf-8")
        exe = p / ("fixture.exe" if pathlib.Path(compiler).name.lower() in ("cl", "cl.exe") else "fixture")
        if exe.suffix == ".exe":
            args = [compiler, "/nologo", "/std:c++17", "/EHsc", str(cpp), "/Fe:" + str(exe)]
        else:
            args = [compiler, "-std=c++17", str(cpp), "-o", str(exe)]
        subprocess.run(args, cwd=p, check=True)
        subprocess.run([str(exe)], cwd=p, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[2] / "src/slic3r/GUI/OptionsGroup.cpp")
    parser.add_argument("--compiler", default="cl" if __import__("os").name == "nt" else "c++")
    args = parser.parse_args()
    run(args.source, args.compiler)


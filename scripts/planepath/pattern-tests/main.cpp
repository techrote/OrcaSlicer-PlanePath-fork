#include "ScriptRuntime.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "native_hilbert.inc"

using namespace Slic3r::PlanePath;

namespace {

std::string read_source(const std::string &path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open pattern source");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

int hilbert_parity(const std::string &path)
{
    const std::string source = read_source(path);
    std::size_t fixtures = 0, compared = 0;
    std::uint64_t peak_instructions = 0;
    const std::vector<std::pair<std::int64_t, std::int64_t>> extents{
        {0, 0}, {1, 1}, {2, 1}, {3, 3}, {6, 2}, {7, 7}, {8, 1},
        {14, 27}, {31, 31}, {47, 14}, {63, 63}, {127, 95}, {255, 255}};
    for (const auto &[max_x, max_y] : extents) {
        for (const auto &[dx, dy] : std::vector<std::pair<std::int64_t, std::int64_t>>{
                 {0, 0}, {-7, 11}, {23, -19}}) {
            for (double resolution : {0.001, 0.125, 1.0}) {
                ScriptContext context;
                context.min_x = double(dx); context.min_y = double(dy);
                context.max_x = double(dx + max_x); context.max_y = double(dy + max_y);
                context.resolution = resolution;
                std::int64_t side = 2;
                while (side < std::max(max_x + 1, max_y + 1)) side *= 2;
                context.output_bounds = ScriptOutputBounds{
                    double(dx), double(dy), double(dx + side - 1), double(dy + side - 1)};
                const ScriptResult result = ScriptRuntime().execute(source, context);
                if (!result.ok()) {
                    std::cerr << "Hilbert fixture " << max_x << 'x' << max_y
                              << " failed: " << result.diagnostic.message.data() << '\n';
                }
                require(result.ok(), "scripted Hilbert invocation failed");
                require(result.statistics.vm_live_blocks_after_close == 0,
                        "Lua allocation survived invocation");
                native_oracle::Output expected;
                native_oracle::generate_hilbert_curve(dx, dy, dx + max_x, dy + max_y, expected);
                require(result.points.size() == expected.points.size(), "Hilbert point count differs");
                for (std::size_t i = 0; i < result.points.size(); ++i) {
                    require(result.points[i].x == expected.points[i].x, "Hilbert x coordinate differs");
                    require(result.points[i].y == expected.points[i].y, "Hilbert y coordinate differs");
                    if (i != 0) {
                        require(std::abs(result.points[i].x - result.points[i - 1].x) +
                                    std::abs(result.points[i].y - result.points[i - 1].y) == 1,
                                "Hilbert contains a non-unit step");
                    }
                }
                compared += result.points.size();
                peak_instructions = std::max(peak_instructions, result.statistics.instructions_charged);
                ++fixtures;
            }
        }
    }
    ScriptContext excessive;
    excessive.max_x = 256; excessive.max_y = 256;
    excessive.output_bounds = ScriptOutputBounds{0, 0, 511, 511};
    const auto rejected = ScriptRuntime().execute(source, excessive);
    require(!rejected.ok(), "excessive Hilbert order was accepted");
    require(rejected.points.empty(), "rejected order retained partial output");
    require(rejected.statistics.vm_live_blocks_after_close == 0, "failed invocation leaked Lua blocks");
    std::cout << "{\"suite\":\"native_hilbert_raw_parity\",\"status\":\"pass\",\"fixtures\":"
              << fixtures << ",\"points_compared\":" << compared
              << ",\"peak_instructions\":" << peak_instructions
              << ",\"native_source_sha256\":\"" << native_oracle::source_sha256
              << "\",\"native_excerpt_sha256\":\"" << native_oracle::excerpt_sha256 << "\"}\n";
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    try {
        if (argc == 3 && std::string(argv[1]) == "--hilbert") return hilbert_parity(argv[2]);
        std::cerr << "Usage: planepath_pattern_tests --hilbert path/to/main.lua\n";
        return 2;
    } catch (const std::exception &error) {
        std::cerr << "PlanePath pattern test failed: " << error.what() << '\n';
        return 1;
    }
}

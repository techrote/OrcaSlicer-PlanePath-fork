#include "ScriptRuntime.hpp"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <iomanip>
#include <limits>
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


double parse_number(const char *text)
{
    std::size_t consumed = 0;
    const double value = std::stod(text, &consumed);
    if (text[consumed] != '\0' || !std::isfinite(value))
        throw std::runtime_error("Invalid finite numeric argument");
    return value;
}

std::string json_string(std::string_view text)
{
    std::string out = "\"";
    constexpr const char *hex = "0123456789abcdef";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
        else if (c < 0x20) {
            out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
        } else out += char(c);
    }
    out += '"';
    return out;
}

int generate_fixture(int argc, char **argv)
{
    if (argc < 10 || (argc - 10) % 3 != 0)
        throw std::runtime_error("Invalid raw fixture arguments");
    ScriptContext context;
    context.min_x = parse_number(argv[3]); context.min_y = parse_number(argv[4]);
    context.max_x = parse_number(argv[5]); context.max_y = parse_number(argv[6]);
    context.resolution = parse_number(argv[7]);
    const std::string domain = argv[8];
    const double layer = parse_number(argv[9]);
    if (layer < 0 || layer > std::numeric_limits<std::uint32_t>::max() || std::floor(layer) != layer)
        throw std::runtime_error("Invalid layer index");
    context.layer_index = std::uint32_t(layer);
    context.layer_z = (context.layer_index + 1.) * context.layer_height;
    if (domain == "rectangle") {
        const double margin = std::max(2., 2. * context.resolution);
        context.output_bounds = ScriptOutputBounds{context.min_x - margin, context.min_y - margin,
                                                   context.max_x + margin, context.max_y + margin};
    } else if (domain == "power2_square" || domain == "power3_square") {
        const double base = domain == "power2_square" ? 2. : 3.;
        double side = base;
        const double extent = std::max(context.max_x - context.min_x + 1.,
                                       context.max_y - context.min_y + 1.);
        while (side < extent && side < 1.e9) side *= base;
        context.output_bounds = ScriptOutputBounds{context.min_x, context.min_y,
                                                   context.min_x + side - 1., context.min_y + side - 1.};
    } else throw std::runtime_error("Unknown raw fixture domain");

    ScriptLimits limits;
    for (int i = 10; i < argc; i += 3) {
        const std::string_view type = argv[i], name = argv[i + 1], value = argv[i + 2];
        if (type == "limit" && name == "points") {
            const double count = parse_number(argv[i + 2]);
            if (count < 1 || count > 100000 || std::floor(count) != count)
                throw std::runtime_error("Invalid point limit");
            limits.points = std::size_t(count);
            continue;
        }
        ScriptParameter parameter;
        parameter.name = name;
        if (type == "number") {
            parameter.type = ScriptParameter::Type::Number;
            parameter.number = parse_number(argv[i + 2]);
        } else if (type == "boolean") {
            parameter.type = ScriptParameter::Type::Boolean;
            if (value != "true" && value != "false") throw std::runtime_error("Invalid Boolean parameter");
            parameter.boolean = value == "true";
        } else if (type == "enum") {
            parameter.type = ScriptParameter::Type::Enum;
            parameter.enumeration = value;
        } else throw std::runtime_error("Unknown parameter type");
        context.parameters.push_back(parameter);
    }
    std::sort(context.parameters.begin(), context.parameters.end(),
              [](const ScriptParameter &a, const ScriptParameter &b) { return a.name < b.name; });
    const std::string source = read_source(argv[2]);
    const auto start = std::chrono::steady_clock::now();
    const ScriptResult result = ScriptRuntime().execute(source, context, limits);
    const double elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    std::cout << std::setprecision(17)
              << "{\"ok\":" << (result.ok() ? "true" : "false")
              << ",\"error\":" << int(result.diagnostic.error)
              << ",\"diagnostic\":" << json_string(std::string_view(
                     result.diagnostic.message.data(), result.diagnostic.size))
              << ",\"elapsed_ms\":" << elapsed
              << ",\"instructions\":" << result.statistics.instructions_charged
              << ",\"native_work\":" << result.statistics.native_work_charged
              << ",\"vm_peak_bytes\":" << result.statistics.vm_peak_retained_bytes
              << ",\"vm_live_blocks\":" << result.statistics.vm_live_blocks_after_close
              << ",\"output_peak_bytes\":" << result.statistics.output_peak_reserved_bytes
              << ",\"points\":[";
    bool comma = false;
    for (const auto &point : result.points) {
        if (comma) std::cout << ',';
        std::cout << '[' << point.x << ',' << point.y << ']';
        comma = true;
    }
    std::cout << "]}\n";
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    try {
        if (argc == 3 && std::string(argv[1]) == "--hilbert") return hilbert_parity(argv[2]);
        if (argc >= 10 && std::string(argv[1]) == "--generate") return generate_fixture(argc, argv);
        std::cerr << "Usage: planepath_pattern_tests --hilbert source | --generate source min_x min_y max_x max_y resolution domain layer [type name value ...]\n";
        return 2;
    } catch (const std::exception &error) {
        std::cerr << "PlanePath pattern test failed: " << error.what() << '\n';
        return 1;
    }
}

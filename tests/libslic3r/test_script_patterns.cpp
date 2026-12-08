#include <catch2/catch_all.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "libslic3r/Fill/FillPlanePath.hpp"
#include "libslic3r/Script/PatternRegistry.hpp"

using namespace Slic3r;
using namespace Slic3r::PlanePath;

namespace {

class RawNativeHilbert : public FillHilbertCurve {
public:
    Points points(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, double resolution)
    {
        InfillPolylineOutput output(1.);
        FillParams params;
        params.smooth_factor = 0;
        FillHilbertCurve::generate(min_x, min_y, max_x, max_y, resolution, params, output);
        return std::move(output.result());
    }
};

ScriptResult generate_package(const std::shared_ptr<const PatternRegistrySnapshot> &snapshot,
                              const std::shared_ptr<const PatternDescriptor> &package,
                              ScriptContext context, const std::string &json = "{}",
                              const ScriptLimits &limits = {})
{
    auto invocation = snapshot->resolve(package->selection(), json);
    invocation.apply_parameters(context);
    prepare_pattern_context(*package, context);
    return ScriptRuntime().execute(package->source, context, limits);
}

double coordinate_difference(const std::vector<ScriptPoint> &first,
                             const std::vector<ScriptPoint> &second)
{
    double error = 0;
    for (std::size_t i = 0; i < first.size(); ++i) {
        error = std::max(error, std::abs(first[i].x - second[i].x));
        error = std::max(error, std::abs(first[i].y - second[i].y));
    }
    return error;
}

} // namespace

TEST_CASE("Scripted Hilbert matches the current native generator over covering domains",
          "[ScriptPatterns][PlanePathConformance]")
{
    const auto snapshot = PatternRegistry::instance().snapshot();
    const auto package = snapshot->find("org.planepath.hilbert");
    REQUIRE(package != nullptr);

    const std::vector<std::pair<coord_t, coord_t>> extents{
        {0, 0}, {1, 1}, {2, 1}, {3, 3}, {6, 2}, {7, 7},
        {8, 1}, {14, 27}, {31, 31}, {47, 14}, {63, 63}, {127, 95}, {255, 255}};
    for (const auto &[max_x, max_y] : extents) {
        for (const auto &[dx, dy] : std::vector<std::pair<coord_t, coord_t>>{{0, 0}, {-7, 11}, {23, -19}}) {
            for (double resolution : {0.001, 0.125, 1.0}) {
                CAPTURE(max_x, max_y, dx, dy, resolution);
                ScriptContext context;
                context.min_x = double(dx); context.min_y = double(dy);
                context.max_x = double(dx + max_x); context.max_y = double(dy + max_y);
                context.resolution = resolution;
                const auto actual = generate_package(snapshot, package, context);
                INFO(actual.diagnostic.message.data());
                REQUIRE(actual.ok());
                REQUIRE(actual.statistics.vm_live_blocks_after_close == 0);
                const Points expected = RawNativeHilbert().points(
                    dx, dy, dx + max_x, dy + max_y, resolution);
                REQUIRE(actual.points.size() == expected.size());
                double error = 0;
                for (std::size_t i = 0; i < expected.size(); ++i) {
                    error = std::max(error, std::abs(actual.points[i].x - double(expected[i].x())));
                    error = std::max(error, std::abs(actual.points[i].y - double(expected[i].y())));
                }
                // Raw integer lattice coordinates are exactly representable.
                REQUIRE_THAT(error, Catch::Matchers::WithinAbs(0., 0.));
            }
        }
    }
}

TEST_CASE("Built-in pattern defaults emit repeatable finite paths within host limits",
          "[ScriptPatterns][PlanePathConformance]")
{
    const auto snapshot = PatternRegistry::instance().snapshot();
    REQUIRE_FALSE(snapshot->patterns().empty());
    for (const auto &package : snapshot->patterns()) {
        if (!package->builtin) continue;
        CAPTURE(package->id);
        for (const auto &[width, height] : std::vector<std::pair<int, int>>{{24, 16}, {9, 33}, {41, 7}}) {
            CAPTURE(width, height);
            ScriptContext context;
            context.min_x = -3; context.min_y = 5;
            context.max_x = context.min_x + width; context.max_y = context.min_y + height;
            context.resolution = 0.05;
            const auto first = generate_package(snapshot, package, context);
            const auto second = generate_package(snapshot, package, context);
            INFO(first.diagnostic.message.data());
            REQUIRE(first.ok());
            REQUIRE(second.ok());
            REQUIRE(first.points.size() >= 2);
            REQUIRE(first.points.size() <= ScriptLimits{}.points);
            REQUIRE(first.points.size() == second.points.size());
            REQUIRE_THAT(coordinate_difference(first.points, second.points),
                         Catch::Matchers::WithinAbs(0., 0.));
            REQUIRE(first.statistics.vm_live_blocks_after_close == 0);
            REQUIRE(second.statistics.vm_live_blocks_after_close == 0);
            REQUIRE(first.statistics.instructions_charged <= ScriptLimits{}.instructions);
            REQUIRE(first.statistics.native_work_charged <= ScriptLimits{}.native_work);
            for (const auto &point : first.points) {
                REQUIRE(std::isfinite(point.x));
                REQUIRE(std::isfinite(point.y));
            }
            for (std::size_t i = 1; i < first.points.size(); ++i) {
                const double distance = std::hypot(first.points[i].x - first.points[i - 1].x,
                                                   first.points[i].y - first.points[i - 1].y);
                REQUIRE(distance > 0);
            }
        }
    }
}

TEST_CASE("Recursive pattern packages reject excessive covering orders atomically",
          "[ScriptPatterns][Security]")
{
    const auto snapshot = PatternRegistry::instance().snapshot();
    for (const std::string id : {"org.planepath.hilbert", "org.planepath.peano", "org.planepath.moore"}) {
        CAPTURE(id);
        const auto package = snapshot->find(id);
        REQUIRE(package != nullptr);
        ScriptContext context;
        context.max_x = 256; context.max_y = 256;
        const auto rejected = generate_package(snapshot, package, context);
        REQUIRE_FALSE(rejected.ok());
        REQUIRE(rejected.points.empty());
        REQUIRE(rejected.statistics.vm_live_blocks_after_close == 0);
    }
}

TEST_CASE("Host point quotas reject built-in output without partial path retention",
          "[ScriptPatterns][Security]")
{
    const auto snapshot = PatternRegistry::instance().snapshot();
    const auto package = snapshot->find("org.planepath.hilbert");
    REQUIRE(package != nullptr);
    ScriptContext context;
    context.max_x = 7; context.max_y = 7;
    ScriptLimits limits;
    limits.points = 16;
    const auto rejected = generate_package(snapshot, package, context, "{}", limits);
    REQUIRE_FALSE(rejected.ok());
    REQUIRE(rejected.diagnostic.error == ScriptError::OutputBudget);
    REQUIRE(rejected.points.empty());
    REQUIRE(rejected.statistics.vm_live_blocks_after_close == 0);
}

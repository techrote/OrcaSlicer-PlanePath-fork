// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_all.hpp>

#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/Exception.hpp"
#include "libslic3r/PrintBase.hpp"
#include "libslic3r/Script/OrderedPathClipper.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

using namespace Slic3r;
using namespace Slic3r::PlanePath;

namespace {
ExPolygon clip_rectangle(coord_t low=-20, coord_t high=120)
{
    return ExPolygon(Polygon(Points{{low,low},{high,low},{high,high},{low,high}}));
}

ExPolygon clip_hole()
{
    return ExPolygon(Polygon(Points{{0,0},{100,0},{100,100},{0,100}}),
                     Polygon(Points{{40,40},{40,60},{60,60},{60,40}}));
}

double clipped_length(const Polylines &paths)
{
    double value=0.;
    for (const auto &path : paths) value+=path.length();
    return value;
}

void require_sequence(const Polylines &paths, const std::vector<Points> &expected)
{
    REQUIRE(paths.size()==expected.size());
    for (std::size_t i=0; i<paths.size(); ++i)
        REQUIRE(paths[i].points==expected[i]);
}
} // namespace

TEST_CASE("Ordered scripted clipping retains source occurrences without nearest searches",
          "[ScriptedPathClipping][PlanePathConformance]")
{
    SECTION("Closed source repeats its first vertex only at the intended end") {
        const Points source{{0,0},{100,0},{100,100},{0,100},{0,0}};
        const auto result=clip_ordered_script_paths({Polyline(source)},clip_rectangle());
        require_sequence(result,{source});
    }
    SECTION("Repeated and retraced source occurrences retain every traversal") {
        const Points source{{10,50},{90,50},{10,50},{90,50}};
        const auto result=clip_ordered_script_paths({Polyline(source)},clip_rectangle());
        require_sequence(result,{source});
        REQUIRE_THAT(clipped_length(result),Catch::Matchers::WithinAbs(240.,1e-12));
    }
    SECTION("A transverse crossing does not change source order") {
        const Points source{{10,10},{90,90},{10,90},{90,10}};
        const auto result=clip_ordered_script_paths({Polyline(source)},clip_rectangle());
        require_sequence(result,{source});
    }
    SECTION("Hole fragments retain direction on both visits and never bridge the hole") {
        const auto result=clip_ordered_script_paths(
            {Polyline(Points{{-20,50},{120,50},{-20,50}})},clip_hole());
        require_sequence(result,{
            Points{{0,50},{40,50}},Points{{60,50},{100,50}},
            Points{{100,50},{60,50}},Points{{40,50},{0,50}}});
        REQUIRE_THAT(clipped_length(result),Catch::Matchers::WithinAbs(160.,1e-12));
    }
    SECTION("Separate source paths never acquire an implicit join") {
        const auto result=clip_ordered_script_paths(
            {Polyline(Points{{10,10},{20,20}}),Polyline(Points{{20,20},{30,10}})},
            clip_rectangle());
        require_sequence(result,{Points{{10,10},{20,20}},Points{{20,20},{30,10}}});
    }
}

TEST_CASE("Ordered clipping makes unsupported boundary coincidence explicit",
          "[ScriptedPathClipping][Regression]")
{
    const auto region=clip_rectangle(0,100);
    SECTION("Neighbor-dependent whole-path boundary run is rejected rather than dropped") {
        const Polyline source(Points{{10,10},{0,0},{100,0},{90,10}});
        const auto native=intersection_pl(source,region);
        REQUIRE_THAT(clipped_length(native),Catch::Matchers::WithinAbs(100.+20.*std::sqrt(2.),1e-9));
        REQUIRE_THROWS_WITH(clip_ordered_script_paths({source},region),
            Catch::Matchers::ContainsSubstring("boundary coincidence is unsupported"));
    }
    SECTION("An isolated point contact keeps the entering source segment") {
        const auto result=clip_ordered_script_paths(
            {Polyline(Points{{-10,10},{0,0},{50,50}})},region);
        require_sequence(result,{Points{{0,0},{50,50}}});
    }
    SECTION("An exterior point-only touch has no interior path") {
        const auto result=clip_ordered_script_paths(
            {Polyline(Points{{-10,10},{0,0},{-10,-10}})},region);
        REQUIRE(result.empty());
    }
}

TEST_CASE("Ordered clipping preserves ordinary native clipped geometry",
          "[ScriptedPathClipping][PlanePathConformance]")
{
    const auto region=clip_hole();
    for (const Points &source : {
        Points{{-20,20},{120,20},{120,50},{-20,50},{-20,80},{120,80}},
        Points{{10,-20},{30,120},{70,-20},{90,120}},
        Points{{-20,10},{120,90},{-20,70},{120,30}}
    }) {
        const auto native=intersection_pl(Polyline(source),region);
        const auto actual=clip_ordered_script_paths({Polyline(source)},region);
        REQUIRE_THAT(clipped_length(actual),Catch::Matchers::WithinAbs(clipped_length(native),1e-9));
        // Test both directions to expose accidental reversal or first-index reuse.
        Points reversed=source;
        std::reverse(reversed.begin(),reversed.end());
        auto backwards=clip_ordered_script_paths({Polyline(std::move(reversed))},region);
        std::reverse(backwards.begin(),backwards.end());
        for (auto &path : backwards) path.reverse();
        REQUIRE(backwards.size()==actual.size());
        for (std::size_t i=0; i<actual.size(); ++i)
            REQUIRE(backwards[i].points==actual[i].points);
    }
}

TEST_CASE("Ordered clipping bounds host work and retains no partial output",
          "[ScriptedPathClipping][Security]")
{
    const Polylines source{Polyline(Points{{-20,50},{120,50},{-20,50}})};
    const auto region=clip_hole();
    OrderedPathClipLimits limits;
    OrderedPathClipStatistics statistics;

    SECTION("Source point limit is checked before native work") {
        limits.source_points=2;
        REQUIRE_THROWS_AS(clip_ordered_script_paths(source,region,{},limits,&statistics),SlicingError);
        CHECK(statistics.native_calls==0);
    }
    SECTION("Boundary size is checked before native work") {
        limits.boundary_vertices=7;
        REQUIRE_THROWS_AS(clip_ordered_script_paths(source,region,{},limits,&statistics),SlicingError);
        CHECK(statistics.native_calls==0);
    }
    SECTION("Multiplication is checked against the pair-work limit before native work") {
        limits.segment_boundary_pairs=15;
        REQUIRE_THROWS_WITH(clip_ordered_script_paths(source,region,{},limits,&statistics),
            Catch::Matchers::ContainsSubstring("work limit exceeded"));
        CHECK(statistics.native_calls==0);
    }
    SECTION("Point expansion cannot expose a partially clipped path") {
        limits.output_points=3;
        Polylines retained{Polyline(Points{{1,2},{3,4}})};
        REQUIRE_THROWS_AS(retained=clip_ordered_script_paths(source,region,{},limits,&statistics),SlicingError);
        require_sequence(retained,{Points{{1,2},{3,4}}});
        CHECK(statistics.native_calls==1);
    }
    SECTION("Fragment expansion cannot expose a partially clipped path") {
        limits.output_fragments=1;
        Polylines retained{Polyline(Points{{1,2},{3,4}})};
        REQUIRE_THROWS_AS(retained=clip_ordered_script_paths(source,region,{},limits,&statistics),SlicingError);
        require_sequence(retained,{Points{{1,2},{3,4}}});
        CHECK(statistics.native_calls==1);
    }
    SECTION("Canceled native clipping stops between bounded calls") {
        const Polylines many{Polyline(Points{{10,10},{11,11},{12,10},{13,11},{14,10},{15,11}})};
        Polylines retained{Polyline(Points{{1,2},{3,4}})};
        const auto cancel=[&]() { if (statistics.native_calls>=3) throw CanceledException(); };
        REQUIRE_THROWS_AS(
            retained=clip_ordered_script_paths(many,clip_rectangle(),cancel,{},&statistics),
            CanceledException);
        require_sequence(retained,{Points{{1,2},{3,4}}});
        CHECK(statistics.native_calls==3);
        CHECK(statistics.cancellation_polls>3);
    }
}

TEST_CASE("Ordered clipping applies the actual vendored Clipper2 coordinate domain",
          "[ScriptedPathClipping][Security]")
{
    OrderedPathClipStatistics statistics;
    // Vendored Clipper2 documents MAX_COORD = INT64_MAX >> 2.
    // Keep its private include dependency out of this consumer test target.
    const coord_t excessive=(std::numeric_limits<std::int64_t>::max() >> 2)+1;
    const Polylines source{Polyline(Points{{0,0},{excessive,0}})};
    REQUIRE_THROWS_WITH(clip_ordered_script_paths(source,clip_rectangle(),{},{},&statistics),
        Catch::Matchers::ContainsSubstring("native clipping range"));
    CHECK(statistics.native_calls==0);
    const auto bad_boundary=clip_rectangle(0,excessive);
    REQUIRE_THROWS_WITH(clip_ordered_script_paths(
        {Polyline(Points{{10,10},{20,20}})},bad_boundary,{},{},&statistics),
        Catch::Matchers::ContainsSubstring("native clipping range"));
    CHECK(statistics.native_calls==0);
}

TEST_CASE("Quota-sized repeated hole crossings reject excessive clipped expansion atomically",
          "[ScriptedPathClipping][Security]")
{
    ExPolygon region(Polygon(Points{{0,0},{1000,0},{1000,100},{0,100}}));
    for (coord_t i=0; i<8; ++i) {
        const coord_t x=80+i*100;
        region.holes.emplace_back(Points{{x,40},{x,60},{x+40,60},{x+40,40}});
    }
    Points source;
    source.reserve(100000);
    for (std::size_t i=0; i<100000; ++i)
        source.emplace_back(i%2 ? 1020 : -20,50);

    OrderedPathClipStatistics statistics;
    Polylines retained{Polyline(Points{{1,2},{3,4}})};
    REQUIRE_THROWS_WITH(
        retained=clip_ordered_script_paths({Polyline(std::move(source))},region,{},{},&statistics),
        Catch::Matchers::ContainsSubstring("output point limit exceeded"));
    require_sequence(retained,{Points{{1,2},{3,4}}});
    CHECK(statistics.source_points==100000);
    CHECK(statistics.segment_boundary_pairs==3599964);
    CHECK(statistics.native_calls==11112);
    CHECK(statistics.output_points==200000);
    CHECK(statistics.output_fragments==100000);
}

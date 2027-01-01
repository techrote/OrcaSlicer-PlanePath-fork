// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_all.hpp>

#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/Exception.hpp"
#include "libslic3r/PrintBase.hpp"
#include "libslic3r/Script/OrderedPathClipper.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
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
    SECTION("Actual broad-phase and native work charge refuses before the first native call") {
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
        const Polylines many{Polyline(Points{{-30,10},{130,10},{-30,20},{130,20},{-30,30},{130,30}})};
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
    CHECK(statistics.segment_boundary_pairs ==
          statistics.index_node_tests+statistics.index_edge_tests+statistics.native_boundary_vertices);
    CHECK(statistics.segment_boundary_pairs <= OrderedPathClipLimits{}.segment_boundary_pairs);
    CHECK(statistics.native_boundary_vertices==11112*36);
    CHECK(statistics.native_calls==11112);
    CHECK(statistics.output_points==200000);
    CHECK(statistics.output_fragments==100000);
}

TEST_CASE("Ordered Peano clipping accepts a dense boundary without multiplying all pairs",
          "[ScriptedPathClipping][Regression][PlanePathConformance]")
{
    // Actual order-five Peano recurrence (the package's reflections), in a
    // 243x243 covering square. This is a synthetic analytic geometry fixture,
    // not a copy of an owner's model or a Lua runtime invocation.
    Points source;
    std::function<void(int,int,int,int,int)> visit=[&](int n,int x,int y,int dx,int dy) {
        if (n==1) { source.emplace_back(x*10,y*10); return; }
        const int h=n/3;
        for (int col=0;col<3;++col)
            for (int step=0;step<3;++step) {
                const int row=col%2==0 ? step : 2-step;
                const bool fx=row%2==1,fy=col%2==1;
                visit(h,x+(col*h+(fx?h-1:0))*dx,y+(row*h+(fy?h-1:0))*dy,
                      fx?-dx:dx,fy?-dy:dy);
            }
    };
    visit(243,0,0,1,1);
    REQUIRE(source.size()==59049);
    // 4,096 collinear contour edges plus one four-edge hole. The prior
    // unconditional all-pairs product was 242,096,800, above the unchanged
    // 33,554,432 ceiling. Both ring and hole boundaries sit off the source grid.
    Points contour;
    constexpr int N=1024;
    for (int i=0;i<N;++i) contour.emplace_back(-5+i*2430/N,-5);
    for (int i=0;i<N;++i) contour.emplace_back(2425,-5+i*2430/N);
    for (int i=0;i<N;++i) contour.emplace_back(2425-i*2430/N,2425);
    for (int i=0;i<N;++i) contour.emplace_back(-5,2425-i*2430/N);
    const ExPolygon region(Polygon(std::move(contour)),
        Polygon(Points{{235,615},{235,655},{275,655},{275,615}}));
    // Independent axis-interval oracle: every source vertex lies inside the
    // outer rectangle; remove exact hole overlap, preserving directed order
    // and joining only original consecutive retained endpoint occurrences.
    std::vector<Points> expected;
    bool reaches_previous=false;
    bool all_axis=true;
    for (std::size_t i=1;i<source.size();++i) {
        const Point &a=source[i-1],&b=source[i];
        const bool x=a.y()==b.y();
        all_axis=all_axis && (x ? a.x()!=b.x() : a.x()==b.x());
        const coord_t v0=x?a.x():a.y(),v1=x?b.x():b.y(),fixed=x?a.y():a.x();
        const coord_t low=x?235:615,high=x?275:655,other_low=x?615:235,other_high=x?655:275;
        const coord_t l=std::min(v0,v1),h=std::max(v0,v1);
        std::vector<std::pair<coord_t,coord_t>> pieces;
        if (fixed<other_low || fixed>other_high || h<=low || l>=high)
            pieces.emplace_back(l,h);
        else {
            if (l<low) pieces.emplace_back(l,std::min(h,low));
            if (h>high) pieces.emplace_back(std::max(l,high),h);
        }
        if (v0>v1) {
            std::reverse(pieces.begin(),pieces.end());
            for (auto &piece:pieces) std::swap(piece.first,piece.second);
        }
        const auto point=[&](coord_t t) { return x?Point(t,fixed):Point(fixed,t); };
        for (std::size_t j=0;j<pieces.size();++j) {
            const Point begin=point(pieces[j].first), end=point(pieces[j].second);
            if (j==0 && reaches_previous && begin==a && expected.back().back()==a)
                expected.back().push_back(end);
            else expected.emplace_back(Points{begin,end});
        }
        reaches_previous=!pieces.empty() && point(pieces.back().second)==b;
    }
    REQUIRE(all_axis);
    OrderedPathClipStatistics statistics;
    const auto result=clip_ordered_script_paths({Polyline(source)},region,{},{},&statistics);
    require_sequence(result,expected);
    CHECK(statistics.boundary_vertices==4100);
    CHECK(statistics.native_calls<1000);
    CHECK(statistics.fast_contained_segments>50000);
    CHECK(statistics.fast_exterior_segments>0);
    CHECK(statistics.output_points==59039);
    CHECK(statistics.output_fragments==4);
    CHECK(statistics.segment_boundary_pairs ==
          statistics.index_node_tests+statistics.index_edge_tests+statistics.native_boundary_vertices);
    CHECK(statistics.segment_boundary_pairs < OrderedPathClipLimits{}.segment_boundary_pairs);
}

TEST_CASE("Clear-segment winding and cancellation retain ordered path semantics",
          "[ScriptedPathClipping][Regression]")
{
    const auto region=clip_hole();
    SECTION("Clear hole-inside path is absent; independent adjacent paths do not merge") {
        const auto result=clip_ordered_script_paths({
            Polyline(Points{{45,45},{55,55}}),
            Polyline(Points{{10,10},{20,10}}),
            Polyline(Points{{20,10},{30,10}})},region);
        require_sequence(result,{Points{{10,10},{20,10}},Points{{20,10},{30,10}}});
    }
    SECTION("Clear-segment fast path still propagates cancellation atomically") {
        OrderedPathClipStatistics s;
        const Polylines source{Polyline(Points{{1,1},{2,1},{3,1},{4,1},{5,1},{6,1}})};
        Polylines retained{Polyline(Points{{1,2},{3,4}})};
        const auto cancel=[&]() { if (s.fast_contained_segments>=3) throw CanceledException(); };
        REQUIRE_THROWS_AS(retained=clip_ordered_script_paths(source,region,cancel,{},&s),CanceledException);
        require_sequence(retained,{Points{{1,2},{3,4}}});
        CHECK(s.native_calls==0);
        CHECK(s.fast_contained_segments==3);
    }
}

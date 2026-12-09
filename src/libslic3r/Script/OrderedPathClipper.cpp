// SPDX-License-Identifier: AGPL-3.0-or-later
#include "OrderedPathClipper.hpp"

#include "../ClipperUtils.hpp"
#include "../Exception.hpp"
#include <clipper2/clipper.core.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Slic3r::PlanePath {
namespace {

[[noreturn]] void reject(const char *message)
{
    throw SlicingError(std::string("Ordered PlanePath clipping: ") + message);
}

void charge(std::size_t &used, std::size_t amount, std::size_t limit, const char *message)
{
    if (used > limit || amount > limit - used)
        reject(message);
    used += amount;
}

void check_coordinate(const Point &point)
{
    // Native Clipper's exact integer predicates require its narrower domain,
    // including when differences are formed internally.
    if (point.x() < Clipper2Lib::MIN_COORD || point.x() > Clipper2Lib::MAX_COORD ||
        point.y() < Clipper2Lib::MIN_COORD || point.y() > Clipper2Lib::MAX_COORD)
        reject("coordinate exceeds the native clipping range");
}

struct Edge {
    Point a, b;
    coord_t min_x, max_x, min_y, max_y;
};

Edge edge(const Point &a, const Point &b)
{
    return {a,b,std::min(a.x(),b.x()),std::max(a.x(),b.x()),
                std::min(a.y(),b.y()),std::max(a.y(),b.y())};
}

bool boundary_overlap(const Edge &source, const Edge &boundary)
{
    if (source.max_x < boundary.min_x || boundary.max_x < source.min_x ||
        source.max_y < boundary.min_y || boundary.max_y < source.min_y)
        return false;
    const Clipper2Lib::Point64 a(source.a.x(),source.a.y());
    const Clipper2Lib::Point64 b(source.b.x(),source.b.y());
    const Clipper2Lib::Point64 c(boundary.a.x(),boundary.a.y());
    const Clipper2Lib::Point64 d(boundary.b.x(),boundary.b.y());
    if (!Clipper2Lib::IsCollinear(a,b,c) || !Clipper2Lib::IsCollinear(a,b,d))
        return false;
    // The source is nonzero. Any nonconstant coordinate suffices to distinguish
    // a positive-length overlap from an isolated shared endpoint.
    if (source.a.x() != source.b.x())
        return std::max(source.min_x,boundary.min_x) <
               std::min(source.max_x,boundary.max_x);
    return std::max(source.min_y,boundary.min_y) <
           std::min(source.max_y,boundary.max_y);
}

// Integer comparisons avoid a nearest-segment search and floating-point ties
// at large coordinates. Coordinate differences fit after check_coordinate().
struct AlongSegment {
    bool primary_x;
    bool x_increasing;
    bool y_increasing;

    AlongSegment(const Point &a, const Point &b) :
        primary_x(std::uint64_t(a.x() < b.x() ? b.x()-a.x() : a.x()-b.x()) >=
                  std::uint64_t(a.y() < b.y() ? b.y()-a.y() : a.y()-b.y())),
        x_increasing(a.x() <= b.x()), y_increasing(a.y() <= b.y()) {}

    bool operator()(const Point &a, const Point &b) const
    {
        if (primary_x) {
            if (a.x()!=b.x()) return x_increasing ? a.x()<b.x() : a.x()>b.x();
            return y_increasing ? a.y()<b.y() : a.y()>b.y();
        }
        if (a.y()!=b.y()) return y_increasing ? a.y()<b.y() : a.y()>b.y();
        return x_increasing ? a.x()<b.x() : a.x()>b.x();
    }
};

} // namespace

Polylines clip_ordered_script_paths(
    const Polylines &sources, const ExPolygon &region,
    const std::function<void()> &throw_if_canceled,
    const OrderedPathClipLimits &limits,
    OrderedPathClipStatistics *statistics)
{
    OrderedPathClipStatistics local;
    auto &stats = statistics ? *statistics : local;
    stats = {};
    const auto poll = [&]() {
        ++stats.cancellation_polls;
        if (throw_if_canceled) throw_if_canceled();
    };
    poll();

    std::size_t iterations = 0;
    for (const auto &source : sources) {
        if (source.points.size() < 2)
            reject("source path has fewer than two points");
        charge(stats.source_points,source.points.size(),limits.source_points,
               "source point limit exceeded");
        charge(stats.source_segments,source.points.size()-1,limits.source_points,
               "source segment limit exceeded");
        for (std::size_t i=0; i<source.points.size(); ++i) {
            if ((++iterations & 255u)==0) poll();
            check_coordinate(source.points[i]);
            if (i && source.points[i]==source.points[i-1])
                reject("source contains a zero-length segment");
        }
    }

    std::vector<Edge> boundary;
    const auto add_ring = [&](const Polygon &ring) {
        if (ring.points.size() < 3)
            reject("fill boundary has fewer than three vertices");
        charge(stats.boundary_vertices,ring.points.size(),limits.boundary_vertices,
               "boundary vertex limit exceeded");
        for (const auto &point : ring.points) {
            if ((++iterations & 255u)==0) poll();
            check_coordinate(point);
        }
        for (std::size_t i=0; i<ring.points.size(); ++i)
            boundary.push_back(edge(ring.points[i],ring.points[(i+1)%ring.points.size()]));
    };
    add_ring(region.contour);
    for (const auto &hole : region.holes) add_ring(hole);
    if (stats.boundary_vertices &&
        stats.source_segments > limits.segment_boundary_pairs / stats.boundary_vertices)
        reject("segment/boundary work limit exceeded");
    stats.segment_boundary_pairs = stats.source_segments * stats.boundary_vertices;

    Polylines result;
    for (const auto &source : sources) {
        bool previous_reaches_vertex = false;
        for (std::size_t i=1; i<source.points.size(); ++i) {
            poll();
            const Point &a=source.points[i-1], &b=source.points[i];
            const Edge segment=edge(a,b);
            for (const auto &candidate : boundary) {
                if ((++iterations & 255u)==0) poll();
                if (boundary_overlap(segment,candidate))
                    reject("positive-length boundary coincidence is unsupported; "
                           "change the pattern or its parameters");
            }

            const Polyline subject(Points{a,b});
            Polylines fragments = intersection_pl(subject,region);
            ++stats.native_calls;
            poll();
            if (fragments.size() > limits.output_fragments)
                reject("native fragment count exceeds the output fragment limit");
            const AlongSegment along(a,b);
            for (auto &fragment : fragments) {
                if ((++iterations & 255u)==0) poll();
                if (fragment.points.size() < 2)
                    reject("native clipping returned a degenerate fragment");
                for (std::size_t j=1; j<fragment.points.size(); ++j)
                    if (fragment.points[j]==fragment.points[j-1])
                        reject("native clipping returned a zero-length segment");
                if (along(fragment.last_point(),fragment.first_point()))
                    fragment.reverse();
                if (!along(fragment.first_point(),fragment.last_point()))
                    reject("native clipping returned a zero-length fragment");
            }
            std::sort(fragments.begin(),fragments.end(),[&](const Polyline &left,const Polyline &right) {
                if ((++iterations & 255u)==0) poll();
                return along(left.first_point(),right.first_point());
            });
            for (std::size_t n=1; n<fragments.size(); ++n)
                if (along(fragments[n].first_point(),fragments[n-1].last_point()))
                    reject("native clipping returned overlapping segment fragments");

            const bool reaches_end = !fragments.empty() && fragments.back().last_point()==b;
            for (std::size_t n=0; n<fragments.size(); ++n) {
                if ((++iterations & 255u)==0) poll();
                auto &fragment=fragments[n];
                const bool join = n==0 && previous_reaches_vertex &&
                                  fragment.first_point()==a && !result.empty() &&
                                  result.back().last_point()==a;
                const std::size_t added=fragment.points.size()-std::size_t(join);
                charge(stats.output_points,added,limits.output_points,
                       "output point limit exceeded");
                if (join) {
                    result.back().points.insert(result.back().points.end(),
                                                fragment.points.begin()+1,fragment.points.end());
                } else {
                    charge(stats.output_fragments,1,limits.output_fragments,
                           "output fragment limit exceeded");
                    result.emplace_back(std::move(fragment));
                }
            }
            previous_reaches_vertex = reaches_end;
        }
    }
    poll();
    return result;
}

} // namespace Slic3r::PlanePath

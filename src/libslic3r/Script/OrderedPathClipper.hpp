// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef slic3r_OrderedPathClipper_hpp_
#define slic3r_OrderedPathClipper_hpp_

#include "../Polyline.hpp"
#include "../ExPolygon.hpp"

#include <cstddef>
#include <functional>

namespace Slic3r::PlanePath {

// Trusted host limits, separate from the Lua generation quotas. Work measures
// actual spatial-index node/edge examinations and one full boundary pass per
// native fallback; the boundary cap bounds the one-time index and each native
// call between cancellation polls. No request is simplified to fit a limit.
struct OrderedPathClipLimits {
    std::size_t source_points = 100000;
    std::size_t boundary_vertices = 8192;
    std::size_t segment_boundary_pairs = 32 * 1024 * 1024;
    std::size_t output_points = 200000;
    std::size_t output_fragments = 100000;
};

struct OrderedPathClipStatistics {
    std::size_t source_points = 0;
    std::size_t source_segments = 0;
    std::size_t boundary_vertices = 0;
    std::size_t segment_boundary_pairs = 0;
    std::size_t index_node_tests = 0;
    std::size_t index_edge_tests = 0;
    std::size_t native_boundary_vertices = 0;
    std::size_t point_classifications = 0;
    std::size_t fast_contained_segments = 0;
    std::size_t fast_exterior_segments = 0;
    std::size_t native_calls = 0;
    std::size_t output_points = 0;
    std::size_t output_fragments = 0;
    std::size_t cancellation_polls = 0;
};

// Clip with native integer polygon intersection while retaining each directed
// source-segment occurrence, including repeated vertices and retraced segments.
// The returned polylines follow source order. A join is made only across adjacent
// source segments that both retain their exact shared source vertex.
//
// Positive-length source/boundary collinear overlap is an explicitly unsupported
// case: native whole-open-path inclusion depends on neighboring segments, so
// independent clipping would otherwise silently change that boundary run.
// Point-only boundary contacts are supported.
//
// All geometry is local until successful return. Limits/unsupported cases throw
// SlicingError; cancellation exceptions from throw_if_canceled propagate. An
// optional statistics object may describe completed work even after rejection.
Polylines clip_ordered_script_paths(
    const Polylines &sources,
    const ExPolygon &region,
    const std::function<void()> &throw_if_canceled = {},
    const OrderedPathClipLimits &limits = {},
    OrderedPathClipStatistics *statistics = nullptr);

} // namespace Slic3r::PlanePath
#endif

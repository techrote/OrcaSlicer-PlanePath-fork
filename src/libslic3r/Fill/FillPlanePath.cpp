#include "../ClipperUtils.hpp"
#include "../ShortestPath.hpp"
#include "../Surface.hpp"

#include "FillCornerSmoothing.hpp"
#include "FillPlanePath.hpp"
#include "FillPatternTraits.hpp"
#include "../Script/PatternRegistry.hpp"
#include "../Script/OrderedPathClipper.hpp"
#include "../PrintBase.hpp"
#include "../Exception.hpp"
#include <limits>
#include <clipper2/clipper.core.h>

namespace Slic3r {

class InfillPolylineClipper : public InfillPolylineOutput {
public:
    InfillPolylineClipper(const BoundingBox bbox, const double scale_out) : InfillPolylineOutput(scale_out), m_bbox(bbox) {}

    void            add_point(const Vec2d &pt);
    Points&&        result() { return std::move(m_out); }
    bool            clips() const override { return true; }

private:
    enum class Side {
        Left   = 1,
        Right  = 2,
        Top    = 4,
        Bottom = 8
    };

    int sides(const Point &p) const {
        return int(p.x() < m_bbox.min.x()) * int(Side::Left) +
               int(p.x() > m_bbox.max.x()) * int(Side::Right) +
               int(p.y() < m_bbox.min.y()) * int(Side::Bottom) +
               int(p.y() > m_bbox.max.y()) * int(Side::Top);
    };

    // Bounding box to clip the polyline with.
    BoundingBox m_bbox;

    // Classification of the two last points processed.
    int         m_sides_prev;
    int         m_sides_this;
};

void InfillPolylineClipper::add_point(const Vec2d &fpt)
{
    const Point pt{ this->scaled(fpt) };

    if (m_out.size() < 2) {
        // Collect the two first points and their status.
        (m_out.empty() ? m_sides_prev : m_sides_this) = sides(pt);
        m_out.emplace_back(pt);
    } else {
        // Classify the last inserted point, possibly remove it.
        int sides_next = sides(pt);
        if (// This point is inside. Take it.
            m_sides_this == 0 ||
            // Either this point is outside and previous or next is inside, or
            // the edge possibly cuts corner of the bounding box.
            (m_sides_prev & m_sides_this & sides_next) == 0) {
            // Keep the last point.
            m_sides_prev = m_sides_this;
        } else {
            // All the three points (this, prev, next) are outside at the same side.
            // Ignore the last point.
            m_out.pop_back();
        }
        // And save the current point.
        m_out.emplace_back(pt);
        m_sides_this = sides_next;
    }
}

void FillPlanePath::_fill_surface_single(
    const FillParams                &params, 
    unsigned int                     thickness_layers,
    const std::pair<float, Point>   &direction, 
    ExPolygon                        expolygon,
    Polylines                       &polylines_out)
{
    m_plane_path_angle = direction.first;
    expolygon.rotate(-direction.first);

    //FIXME Vojtech: We are not sure whether the user expects the fill patterns on visible surfaces to be aligned across all the islands of a single layer.
    // One may align for this->centered() to align the patterns for Archimedean Chords and Octagram Spiral patterns.
    // Orca: the old implementation became obsolete when it became possible to change the density of the top and bottom surfaces
    bool        align = params.extrusion_role == ExtrusionRole::erInternalInfill;
    BoundingBox bounding_box;
    BoundingBox snug_bounding_box = get_extents(expolygon).inflated(SCALED_EPSILON);

    // Expand the bounding box to avoid artifacts at the edges
    snug_bounding_box.offset(scale_(this->spacing)*params.multiline);

    // Sparse infill (or Internal where align == true) needs to be aligned across layers. Align infill across layers using the object's bounding box.
    // Solid infill does not need to be aligned across layers, generate the infill pattern around the clipping expolygon only.
    if (align)
        bounding_box = this->bounding_box.rotated(-direction.first);
    else if (params.center_of_surface_pattern == CenterOfSurfacePattern::Each_Surface)
        bounding_box = snug_bounding_box;
    else if (params.center_of_surface_pattern == CenterOfSurfacePattern::Each_Model)
        bounding_box = this->bounding_box.rotated(-direction.first);
    else
        bounding_box = extended_object_bounding_box();

    Point shift = this->centered() ? 
        bounding_box.center() :
        bounding_box.min;
    expolygon.translate(-shift.x(), -shift.y());
    bounding_box.translate(-shift.x(), -shift.y());

    Polyline polyline;
    {
        auto distance_between_lines = scaled<double>(this->spacing) * params.multiline / params.density;
        auto min_x = coord_t(ceil(coordf_t(bounding_box.min.x()) / distance_between_lines));
        auto min_y = coord_t(ceil(coordf_t(bounding_box.min.y()) / distance_between_lines));
        auto max_x = coord_t(ceil(coordf_t(bounding_box.max.x()) / distance_between_lines));
        auto max_y = coord_t(ceil(coordf_t(bounding_box.max.y()) / distance_between_lines));
        auto resolution = scaled<double>(params.resolution) / distance_between_lines;
        if (align) {
            // Filling in a bounding box over the whole object, clip generated polyline against the snug bounding box.
            snug_bounding_box.translate(-shift.x(), -shift.y());
            InfillPolylineClipper output(snug_bounding_box, distance_between_lines);
            this->generate(min_x, min_y, max_x, max_y, resolution, params, output);
            polyline.points = std::move(output.result());
        } else {
            // Filling in a snug bounding box, no need to clip.
            InfillPolylineOutput output(distance_between_lines);
            this->generate(min_x, min_y, max_x, max_y, resolution, params, output);
            polyline.points = std::move(output.result());
        }
    }

    Polylines polylines = {polyline};

    // Apply multiline offset if needed
    multiline_fill(polylines, params, spacing);

    if (polyline.size() >= 2) {
        const auto *scripted = dynamic_cast<const FillScriptedPlanePath *>(this);
        const bool bounded_script = scripted && scripted->uses_bounded_clipping();
        polylines = bounded_script ? scripted->clip_scripted_paths(polylines, expolygon) :
                                     intersection_pl(std::move(polylines), expolygon);
        if (polylines.empty() && this->reject_empty_fill())
            throw SlicingError("Scripted PlanePath produced no printable paths inside the fill boundary");
        if (!polylines.empty()) {
            Polylines chained;
            if (this->preserve_source_order()) {
                // Preserve the script's directed traversal after polygon clipping,
                // even at reduced top/bottom density. No manufactured join across voids.
                // Bounded scripted clipping retains segment occurrence order
                // directly; it needs no nearest-source restoration.
                if (!bounded_script) restore_source_path_order(polyline, polylines);
                chained = std::move(polylines);
            } else if (params.dont_connect() || params.density > 0.5) {
                // ORCA: special flag for flow rate calibration. The chords chained ahead of the
                // inside-out center spiral collide with it in opposing directions, raising a
                // tactile lip that the calibration reads. Only applies while the fill order is
                // Default, so it can be overridden from the calibration objects.
                auto is_flow_calib = params.fill_order == SurfaceFillOrder::Default &&
                                     params.extrusion_role == erTopSolidInfill &&
                                     this->print_object_config->has("calib_flowrate_topinfill_special_order") &&
                                     this->print_object_config->option("calib_flowrate_topinfill_special_order")->getBool() &&
                                     dynamic_cast<FillArchimedeanChords*>(this);
                if (is_flow_calib) {
                    // We want the spiral part to be printed inside-out
                    // Find the center spiral line first, by looking for the longest one
                    auto     it            = std::max_element(polylines.begin(), polylines.end(),
                                                              [](const Polyline& a, const Polyline& b) { return a.length() < b.length(); });
                    Polyline center_spiral = std::move(*it);

                    // Ensure the spiral is printed from inside to out
                    if (center_spiral.first_point().squaredNorm() > center_spiral.last_point().squaredNorm()) {
                        center_spiral.reverse();
                    }

                    // Chain the other polylines
                    polylines.erase(it);
                    chained = chain_polylines(std::move(polylines), nullptr);

                    // Then add the center spiral back
                    chained.push_back(std::move(center_spiral));
                } else if (params.fill_order != SurfaceFillOrder::Default) {
                    // Orca: print the fragments in the order they appear along the generated
                    // path, which runs from the center outwards. The Euclidean distance from
                    // the center cannot be used for this: along the Octagram Spiral the radius
                    // oscillates by far more than the ring spacing, so fragments of different
                    // rings would interleave.
                    if (!bounded_script) restore_source_path_order(polyline, polylines);
                    chained = std::move(polylines);
                    if (params.fill_order == SurfaceFillOrder::Inward) {
                        // The source path runs from the center outwards; flip everything for inward.
                        std::reverse(chained.begin(), chained.end());
                        for (Polyline &pl : chained)
                            pl.reverse();
                    }
                } else {
                    chained = chain_polylines(std::move(polylines), nullptr);
                }
            } else
                connect_infill(std::move(polylines), expolygon, chained, this->spacing, params);
            // paths must be repositioned and rotated back
            for (Polyline& pl : chained) {
                pl.translate(shift.x(), shift.y());
                pl.rotate(direction.first);
            }
            append(polylines_out, std::move(chained));
        }
    }
}


void FillScriptedPlanePath::configure(PlanePath::ResolvedPattern invocation, const PrintBase *print)
{
    if (!invocation.package)
        throw SlicingError("Scripted PlanePath package is unresolved");
    if (!invocation.package->builtin && !invocation.package->preserve_source_order)
        throw SlicingError("Scripted PlanePath user packages require preserve_source ordering");
    m_invocation = std::make_shared<const PlanePath::ResolvedPattern>(std::move(invocation));
    m_print = print;
}

const FillPatternTraits &FillScriptedPlanePath::traits() const
{
    if (!m_invocation)
        throw SlicingError("Scripted PlanePath package is unresolved");
    return m_invocation->package->traits;
}

bool FillScriptedPlanePath::no_sort() const { return traits().collection_no_sort; }
bool FillScriptedPlanePath::is_self_crossing() { return traits().self_crossing; }

bool FillScriptedPlanePath::uses_bounded_clipping() const
{
    (void)traits();
    // User packages require preserved source order and cannot enter unbounded
    // native chaining. The trusted optimizable Hilbert reference retains parity.
    return !m_invocation->package->builtin || m_invocation->package->preserve_source_order;
}

Polylines FillScriptedPlanePath::clip_scripted_paths(const Polylines &sources,
                                                   const ExPolygon &region) const
{
    (void)traits();
    try {
        return PlanePath::clip_ordered_script_paths(sources, region, [this] {
            if (m_print && m_print->canceled()) throw CanceledException();
        });
    } catch (const CanceledException &) {
        throw;
    } catch (const SlicingError &error) {
        throw SlicingError("PlanePath " + m_invocation->package->selection() + ": " + error.what());
    }
}
Polylines FillScriptedPlanePath::fill_surface(const Surface *surface, const FillParams &params)
{
    (void)traits();
    if (!surface) throw SlicingError("Scripted PlanePath surface is missing");
    return FillPlanePath::fill_surface(surface, params);
}
ThickPolylines FillScriptedPlanePath::fill_surface_arachne(const Surface *, const FillParams &)
{
    (void)traits();
    throw SlicingError("Scripted PlanePath does not support variable-width Arachne generation");
}
bool FillScriptedPlanePath::centered() const { return traits().plane_path_origin == PlanePathOrigin::Centered; }
bool FillScriptedPlanePath::preserve_source_order() const
{
    (void)traits();
    return m_invocation->package->preserve_source_order;
}

void FillScriptedPlanePath::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y,
                                    double resolution, InfillPolylineOutput &output)
{
    FillParams params;
    params.density = 1.0f;
    params.layer_height = 0.2;
    // Raw-generator tests supply no Flow. The geometry-only overload uses
    // explicit representative metadata; production uses the FillParams overload.
    generate(min_x, min_y, max_x, max_y, resolution, params, output);
}

void FillScriptedPlanePath::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y,
                                    double resolution, const FillParams &params, InfillPolylineOutput &output)
{
    (void)traits();
    if (m_print && m_print->canceled()) throw CanceledException();
    const double scale = output.scale_out();
    if (!std::isfinite(scale) || scale <= 0)
        throw SlicingError("Scripted PlanePath output scale is invalid");
    PlanePath::ScriptContext context;
    context.min_x = double(min_x); context.min_y = double(min_y);
    context.max_x = double(max_x); context.max_y = double(max_y);
    context.resolution = resolution;
    if (layer_id > std::numeric_limits<std::uint32_t>::max())
        throw SlicingError("Scripted PlanePath layer index is excessive");
    context.layer_index = static_cast<std::uint32_t>(layer_id);
    context.layer_z = z;
    context.layer_height = params.layer_height > 0 ? params.layer_height : 0.2;
    context.spacing = unscale<double>(scale);
    context.line_width = params.flow.width() > 0 ? params.flow.width() : context.spacing;
    context.density = params.density;
    context.angle = m_plane_path_angle;
    context.surface = params.extrusion_role == erTopSolidInfill ? PlanePath::ScriptSurface::Top :
                      params.extrusion_role == erBottomSurface ? PlanePath::ScriptSurface::Bottom :
                      PlanePath::ScriptSurface::InternalSolid;
    m_invocation->apply_parameters(context);
    try { PlanePath::prepare_pattern_context(*m_invocation->package, context); }
    catch (const std::exception &error) { throw SlicingError(error.what()); }
    PlanePath::ScriptCancellation cancellation;
    cancellation.user = m_print;
    cancellation.poll = [](const void *user) noexcept {
        return user && static_cast<const PrintBase *>(user)->canceled();
    };
    const auto result = PlanePath::ScriptRuntime().execute(m_invocation->package->source, context, {}, nullptr, cancellation);
    if (result.diagnostic.error == PlanePath::ScriptError::Cancelled || (m_print && m_print->canceled()))
        throw CanceledException();
    if (!result.ok())
        throw SlicingError("PlanePath " + m_invocation->package->selection() + ": " +
                           std::string(result.diagnostic.message.data(), result.diagnostic.size));

    // Validate all scaled points before any emission. Rounding matches the native
    // output, while the strict bound avoids conversion overflow on MSVC as well.
    const long double low = static_cast<long double>(Clipper2Lib::MIN_COORD);
    const long double high = static_cast<long double>(Clipper2Lib::MAX_COORD);
    Point previous;
    bool have_previous = false;
    std::size_t usable = 0;
    for (const auto &point : result.points) {
        // Validate the exact double expression used by output.scaled().
        // Extended-precision multiplication may round differently at the limit.
        const double x = std::floor(point.x * scale + 0.5);
        const double y = std::floor(point.y * scale + 0.5);
        if (!std::isfinite(x) || !std::isfinite(y) ||
            static_cast<long double>(x) <= low || static_cast<long double>(x) >= high ||
            static_cast<long double>(y) <= low || static_cast<long double>(y) >= high)
            throw SlicingError("Scripted PlanePath coordinate exceeds the clipping engine's scaled range");
        const Point snapped = output.scaled(Vec2d(point.x, point.y));
        if (!have_previous || snapped != previous) { ++usable; previous = snapped; have_previous = true; }
    }
    if (usable < 2)
        throw SlicingError("Scripted PlanePath produced fewer than two usable points for a nonempty fill");

    // add_point is nonvirtual: retain concrete InfillPolylineClipper dispatch.
    // Solid scripts deliberately do not inherit sparse-only smoothing state.
    auto emit = [&](auto &out) {
        bool have_point = false;
        Point last;
        for (const auto &point : result.points) {
            const Vec2d value(point.x, point.y);
            const Point snapped = output.scaled(value);
            if (!have_point || snapped != last) {
                out.add_point(value);
                last = snapped; have_point = true;
            }
        }
    };
    if (output.clips()) emit(static_cast<InfillPolylineClipper &>(output));
    else emit(output);
}

bool FillArchimedeanChords::centered() const
{
    return native_fill_pattern_traits(ipArchimedeanChords).plane_path_origin == PlanePathOrigin::Centered;
}

bool FillHilbertCurve::centered() const
{
    return native_fill_pattern_traits(ipHilbertCurve).plane_path_origin == PlanePathOrigin::Centered;
}

bool FillOctagramSpiral::centered() const
{
    return native_fill_pattern_traits(ipOctagramSpiral).plane_path_origin == PlanePathOrigin::Centered;
}

// Follow an Archimedean spiral, in polar coordinates: r=a+b\\theta
template<typename Output>
static void generate_archimedean_chords(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution, Output &output)
{
    // Radius to achieve.
    coordf_t rmax = std::sqrt(coordf_t(max_x)*coordf_t(max_x)+coordf_t(max_y)*coordf_t(max_y)) * std::sqrt(2.) + 1.5;
    // Now unwind the spiral.
    coordf_t a = 1.;
    coordf_t b = 1./(2.*M_PI);
    coordf_t theta = 0.;
    coordf_t r = 1;
    Pointfs out;
    //FIXME Vojtech: If used as a solid infill, there is a gap left at the center.
    output.add_point({ 0, 0 });
    output.add_point({ 1, 0 });
    while (r < rmax) {
        // Discretization angle to achieve a discretization error lower than resolution.
        theta += 2. * acos(1. - resolution / r);
        r = a + b * theta;
        output.add_point({ r * cos(theta), r * sin(theta) });
    }
}

void FillArchimedeanChords::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution, InfillPolylineOutput &output)
{
    if (output.clips())
        generate_archimedean_chords(min_x, min_y, max_x, max_y, resolution, static_cast<InfillPolylineClipper&>(output));
    else
        generate_archimedean_chords(min_x, min_y, max_x, max_y, resolution, output);
}

// Adapted from 
// http://cpansearch.perl.org/src/KRYDE/Math-PlanePath-122/lib/Math/PlanePath/HilbertCurve.pm
//
// state=0    3--2   plain
//               |
//            0--1
//
// state=4    1--2  transpose
//            |  |
//            0  3
//
// state=8
//
// state=12   3  0  rot180 + transpose
//            |  |
//            2--1
//
static inline Point hilbert_n_to_xy(const size_t n)
{
    static constexpr const int next_state[16] { 4,0,0,12, 0,4,4,8, 12,8,8,4, 8,12,12,0 };
    static constexpr const int digit_to_x[16] { 0,1,1,0, 0,0,1,1, 1,0,0,1, 1,1,0,0 };
    static constexpr const int digit_to_y[16] { 0,0,1,1, 0,1,1,0, 1,1,0,0, 1,0,0,1 };

    // Number of 2 bit digits.
    size_t ndigits = 0;
    {
        size_t nc = n;
        while(nc > 0) {
            nc >>= 2;
            ++ ndigits;
        }
    }
    int state = (ndigits & 1) ? 4 : 0;
    coord_t x = 0;
    coord_t y = 0;
    for (int i = (int)ndigits - 1; i >= 0; -- i) {
        int digit = (n >> (i * 2)) & 3;
        state += digit;
        x |= digit_to_x[state] << i;
        y |= digit_to_y[state] << i;
        state = next_state[state];
    }
    return Point(x, y);
}

template<typename Output>
static void generate_hilbert_curve(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, Output &output)
{
    // Minimum power of two square to fit the domain.
    size_t sz = 2;
    size_t pw = 1;
    {
        size_t sz0 = std::max(max_x + 1 - min_x, max_y + 1 - min_y);
        while (sz < sz0) {
            sz = sz << 1;
            ++ pw;
        }
    }

    size_t sz2 = sz * sz;
    output.reserve(sz2);
    for (size_t i = 0; i < sz2; ++ i) {
        Point p = hilbert_n_to_xy(i);
        output.add_point({ p.x() + min_x, p.y() + min_y });
    }
}

// Rounds the corners of the generated path on its way to the infill output.
template<typename Output>
class SmoothingPolylineOutput
{
public:
    SmoothingPolylineOutput(Output &output, const double smooth_factor, const double tolerance)
        : m_output(output), m_smoother(smooth_factor, tolerance) {}

    void reserve(size_t n) { m_output.reserve(n); }
    void add_point(const Vec2d &pt) { auto emit = emitter(); m_smoother.push(pt, emit); }
    // The smoother holds back the last point of the path until it knows there is no corner left to round.
    void finish() { auto emit = emitter(); m_smoother.flush(emit); }

private:
    // The curves of two adjacent corners meet at the midpoint of the segment they share, where they
    // may round to the very same output point. Drop those, they would be zero length extrusions.
    auto emitter()
    {
        return [this](const Vec2d &pt) {
            const Point snapped = m_output.scaled(pt);
            if (m_has_last_snapped && snapped == m_last_snapped)
                return;
            m_last_snapped     = snapped;
            m_has_last_snapped = true;
            m_output.add_point(pt);
        };
    }

    Output        &m_output;
    CornerSmoother m_smoother;
    Point          m_last_snapped { Point::Zero() };
    bool           m_has_last_snapped { false };
};

// Runs the path generator against the concrete output type, optionally through the corner smoother.
// The outputs do not share a virtual add_point(), so the type has to be resolved here.
template<typename GenerateFn>
static void generate_path(InfillPolylineOutput &output, const FillParams &params, const double resolution, GenerateFn generate)
{
    const double smooth_factor = sanitize_smooth_factor(params.smooth_factor);
    auto run = [smooth_factor, resolution, &generate](auto &out) {
        if (smooth_factor == 0.) {
            generate(out);
        } else {
            SmoothingPolylineOutput<std::remove_reference_t<decltype(out)>> smoothing(out, smooth_factor, resolution);
            generate(smoothing);
            smoothing.finish();
        }
    };

    if (output.clips())
        run(static_cast<InfillPolylineClipper&>(output));
    else
        run(output);
}

void FillHilbertCurve::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double /* resolution */, InfillPolylineOutput &output)
{
    if (output.clips())
        generate_hilbert_curve(min_x, min_y, max_x, max_y, static_cast<InfillPolylineClipper&>(output));
    else
        generate_hilbert_curve(min_x, min_y, max_x, max_y, output);
}

void FillHilbertCurve::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution,
    const FillParams &params, InfillPolylineOutput &output)
{
    generate_path(output, params, resolution,
        [min_x, min_y, max_x, max_y](auto &out) { generate_hilbert_curve(min_x, min_y, max_x, max_y, out); });
}

template<typename Output>
static void generate_octagram_spiral(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, Output &output)
{
    // Radius to achieve.
    coordf_t rmax = std::sqrt(coordf_t(max_x)*coordf_t(max_x)+coordf_t(max_y)*coordf_t(max_y)) * std::sqrt(2.) + 1.5;
    // Now unwind the spiral.
    coordf_t r = 0;
    coordf_t r_inc = sqrt(2.);
    output.add_point({ 0., 0. });
    while (r < rmax) {
        r += r_inc;
        coordf_t rx = r / sqrt(2.);
        coordf_t r2 = r + rx;
        output.add_point({ r,   0. });
        output.add_point({ r2,  rx });
        output.add_point({ rx,  rx });
        output.add_point({ rx,  r2 });
        output.add_point({ 0.,  r  });
        output.add_point({-rx,  r2 });
        output.add_point({-rx,  rx });
        output.add_point({-r2,  rx });
        output.add_point({- r,  0. });
        output.add_point({-r2, -rx });
        output.add_point({-rx, -rx });
        output.add_point({-rx, -r2 });
        output.add_point({ 0., -r  });
        output.add_point({ rx, -r2 });
        output.add_point({ rx, -rx });
        output.add_point({ r2+r_inc, -rx });
    }
}

void FillOctagramSpiral::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double /* resolution */, InfillPolylineOutput &output)
{
    if (output.clips())
        generate_octagram_spiral(min_x, min_y, max_x, max_y, static_cast<InfillPolylineClipper&>(output));
    else
        generate_octagram_spiral(min_x, min_y, max_x, max_y, output);
}

void FillOctagramSpiral::generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution,
    const FillParams &params, InfillPolylineOutput &output)
{
    generate_path(output, params, resolution,
        [min_x, min_y, max_x, max_y](auto &out) { generate_octagram_spiral(min_x, min_y, max_x, max_y, out); });
}

} // namespace Slic3r

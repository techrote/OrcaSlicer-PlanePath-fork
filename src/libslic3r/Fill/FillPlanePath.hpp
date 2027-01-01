#ifndef slic3r_FillPlanePath_hpp_
#define slic3r_FillPlanePath_hpp_

#include <map>
#include <memory>

#include "../libslic3r.h"

#include "FillBase.hpp"

namespace Slic3r {

class PrintBase;
struct FillPatternTraits;
namespace PlanePath { struct ResolvedPattern; }

// The original Perl code used path generators from Math::PlanePath library:
// http://user42.tuxfamily.org/math-planepath/
// http://user42.tuxfamily.org/math-planepath/gallery.html

class InfillPolylineOutput {
public:
    InfillPolylineOutput(const double scale_out) : m_scale_out(scale_out) {}

    void            reserve(size_t n) { m_out.reserve(n); }
    void            add_point(const Vec2d& pt) { m_out.emplace_back(this->scaled(pt)); }
    Points&& result() { return std::move(m_out); }
    virtual bool    clips() const { return false; }
    // The output grid the generated points are snapped to.
    double          scale_out() const noexcept { return m_scale_out; }
    const Point     scaled(const Vec2d& fpt) const { return { coord_t(floor(fpt.x() * m_scale_out + 0.5)), coord_t(floor(fpt.y() * m_scale_out + 0.5)) }; }

protected:
    // Output polyline.
    Points          m_out;

private:
    // Scaling coefficient of the generated points before tested against m_bbox and clipped by bbox.
    double          m_scale_out;
};

class FillPlanePath : public Fill
{
public:
    ~FillPlanePath() override = default;
    bool is_self_crossing() override { return false; }

protected:
    void _fill_surface_single(
        const FillParams                &params, 
        unsigned int                     thickness_layers,
        const std::pair<float, Point>   &direction, 
        ExPolygon                        expolygon,
        Polylines                       &polylines_out) override;

    float _layer_angle(size_t idx) const override { return 0.f; }
    virtual bool centered() const = 0;
    virtual bool preserve_source_order() const { return false; }
    virtual bool reject_empty_fill() const { return false; }
    double m_plane_path_angle = 0.; // Actual rotation including layer templates.

    friend class InfillPolylineClipper;
    
    virtual void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution, InfillPolylineOutput &output) = 0;
    virtual void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution,
                                      const FillParams & /* params */, InfillPolylineOutput &output)
    {
        this->generate(min_x, min_y, max_x, max_y, resolution, output);
    }
};

// Configured before any capability is queried; raw Lua output enters the same
// concrete output/Clipper path used by native PlanePath generators.
class FillScriptedPlanePath : public FillPlanePath
{
public:
    Fill *clone() const override { return new FillScriptedPlanePath(*this); }
    void configure(PlanePath::ResolvedPattern invocation, const PrintBase *print = nullptr);
    const FillPatternTraits &traits() const;
    bool no_sort() const override;
    bool is_self_crossing() override;
    bool uses_bounded_clipping() const;
    Polylines clip_scripted_paths(const Polylines &sources, const ExPolygon &region) const;
    Polylines fill_surface(const Surface *surface, const FillParams &params) override;
    ThickPolylines fill_surface_arachne(const Surface *, const FillParams &) override;

protected:
    bool centered() const override;
    bool preserve_source_order() const override;
    bool reject_empty_fill() const override { return true; }
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y,
                  double resolution, InfillPolylineOutput &output) override;
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y,
                  double resolution, const FillParams &params, InfillPolylineOutput &output) override;

private:
    std::shared_ptr<const PlanePath::ResolvedPattern> m_invocation;
    const PrintBase *m_print = nullptr;
};

class FillArchimedeanChords : public FillPlanePath
{
public:
    Fill* clone() const override { return new FillArchimedeanChords(*this); };
    ~FillArchimedeanChords() override = default;

protected:
    bool centered() const override;
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution, InfillPolylineOutput &output) override;
};

class FillHilbertCurve : public FillPlanePath
{
public:
    Fill* clone() const override { return new FillHilbertCurve(*this); };
    ~FillHilbertCurve() override = default;

protected:
    bool centered() const override;
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution, InfillPolylineOutput &output) override;
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution,
                              const FillParams &params, InfillPolylineOutput &output) override;
};

class FillOctagramSpiral : public FillPlanePath
{
public:
    Fill* clone() const override { return new FillOctagramSpiral(*this); };
    ~FillOctagramSpiral() override = default;

protected:
    bool centered() const override;
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution, InfillPolylineOutput &output) override;
    void generate(coord_t min_x, coord_t min_y, coord_t max_x, coord_t max_y, const double resolution,
                              const FillParams &params, InfillPolylineOutput &output) override;
};

} // namespace Slic3r

#endif // slic3r_FillPlanePath_hpp_

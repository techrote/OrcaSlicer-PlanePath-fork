#include <catch2/catch_all.hpp>

#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/Exception.hpp"
#include "libslic3r/Fill/FillPlanePath.hpp"
#include "libslic3r/Layer.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/Script/PatternRegistry.hpp"
#include "libslic3r/SVG.hpp"
#include "test_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

using namespace Slic3r;
using namespace Slic3r::PlanePath;
using Json = nlohmann::json;

namespace {
struct Fixture { std::string name; ExPolygons regions; };

Polygon polygon(std::initializer_list<Vec2d> points)
{
    Points scaled;
    for (const auto &point : points) scaled.push_back(Point::new_scale(point.x(), point.y()));
    return Polygon(std::move(scaled));
}

std::vector<Fixture> fixtures()
{
    const auto rectangle = polygon({{0,0},{24,0},{24,18},{0,18}});
    const auto hole = polygon({{8,6},{8,12},{16,12},{16,6}});
    return {
        {"rectangle", {ExPolygon(rectangle)}},
        {"hole", {ExPolygon(rectangle,hole)}},
        {"concave", {ExPolygon(polygon({{0,0},{24,0},{24,6},{8,6},{8,18},{0,18}}))}},
        {"islands", {ExPolygon(polygon({{0,0},{10,0},{10,18},{0,18}})),
                     ExPolygon(polygon({{14,0},{24,0},{24,18},{14,18}}))}}
    };
}

std::filesystem::path evidence_directory()
{
    const char *value = std::getenv("PLANEPATH_EVIDENCE_DIR");
    if (!value || !*value) return {};
    auto path = std::filesystem::u8path(value);
    std::filesystem::create_directories(path);
    return path;
}

std::string source_commit()
{
    const char *value = std::getenv("GITHUB_SHA");
    return value ? value : "local-build-see-build-manifest";
}

double region_area(const ExPolygons &regions)
{
    double result = 0.;
    for (const auto &region : regions) result += region.area();
    return result;
}

Json measure(const ExtrusionEntityCollection &extrusions, const Fixture &fixture)
{
    const Polylines paths = extrusions.as_polylines();
    double length = 0., longest = 0., travel = 0.;
    std::size_t points = 0;
    for (std::size_t i=0; i<paths.size(); ++i) {
        const auto &path = paths[i];
        REQUIRE(path.points.size() >= 2);
        for (std::size_t j=1; j<path.points.size(); ++j)
            REQUIRE(path.points[j] != path.points[j-1]);
        const double mm = unscale<double>(path.length());
        REQUIRE(std::isfinite(mm));
        REQUIRE(mm > 0);
        length += mm;
        longest = std::max(longest,mm);
        points += path.points.size();
        if (i) travel += unscale<double>((path.first_point()-paths[i-1].last_point()).cast<double>().norm());
    }
    // Centerlines must stay inside the source region, including holes and gaps.
    const auto outside = diff_pl(paths, offset(fixture.regions, float(scale_(0.002))));
    double outside_length = 0.;
    for (const auto &path : outside) outside_length += unscale<double>(path.length());
    CHECK(outside_length < 0.0001);
    const auto swept = extrusions.polygons_covered_by_width();
    const double covered = region_area(intersection_ex(swept,fixture.regions));
    const double area = region_area(fixture.regions);
    REQUIRE(area > 0);
    CHECK(covered <= area * 1.00001);
    CHECK(covered > 0);
    return {{"fragments",paths.size()},{"points",points},{"path_length_mm",length},
            {"ordered_fragment_travel_mm",travel},{"longest_contiguous_fraction",longest/length},
            {"extrusion_volume_mm3",extrusions.total_volume()},{"coverage_fraction",covered/area},
            {"region_area_mm2",unscale<double>(unscale<double>(area))},
            {"outside_centerline_mm",outside_length},{"geometrically_valid",outside_length<0.0001}};
}

void collect_paths(const ExtrusionEntity &entity, std::vector<const ExtrusionPath *> &paths)
{
    if (const auto *collection = dynamic_cast<const ExtrusionEntityCollection *>(&entity))
        for (const auto *child : collection->entities) collect_paths(*child, paths);
    else if (const auto *path = dynamic_cast<const ExtrusionPath *>(&entity))
        paths.push_back(path);
}

DynamicPrintConfig solid_config(const std::string &selection)
{
    auto config = DynamicPrintConfig::full_print_config();
    config.set_deserialize_strict({{"sparse_infill_density","100%"},{"top_shell_layers",2},
        {"bottom_shell_layers",2},{"top_shell_thickness",0},{"bottom_shell_thickness",0},
        {"layer_height",0.2},{"initial_layer_print_height",0.2},
        {"detect_narrow_internal_solid_infill",false},{"wall_loops",2}});
    for (const auto *key : {"top_surface_pattern","bottom_surface_pattern","internal_solid_infill_pattern"})
        config.set_deserialize_strict(key,"scriptedplanepath");
    for (const auto *key : {"top_surface_script_pattern","bottom_surface_script_pattern","internal_solid_infill_script_pattern"})
        config.set(key,selection);
    if (config.has("enable_arc_fitting"))
        config.set_key_value("enable_arc_fitting",new ConfigOptionBool(false));
    return config;
}

// Modal accounting of the single-tool, linear-motion evidence fixture. An arc
// is an explicit test failure; it is never silently approximated as a chord.
Json gcode_metrics(const std::string &gcode)
{
    bool absolute_xyz = true, absolute_e = true;
    double x=0.,y=0.,z=0.,e=0.,extruding_xy=0.,travel_xy=0.,forward_e=0.;
    std::size_t arcs=0,moves=0;
    std::istringstream input(gcode);
    std::string line;
    while (std::getline(input,line)) {
        line.resize(line.find(';') == std::string::npos ? line.size() : line.find(';'));
        std::istringstream tokens(line);
        std::string command,token;
        if (!(tokens>>command)) continue;
        if (command=="G90") { absolute_xyz=true; continue; }
        if (command=="G91") { absolute_xyz=false; continue; }
        if (command=="M82") { absolute_e=true; continue; }
        if (command=="M83") { absolute_e=false; continue; }
        if (command=="G2" || command=="G3") { ++arcs; continue; }
        if (command!="G0" && command!="G1" && command!="G92") continue;
        std::map<char,double> fields;
        while (tokens>>token) {
            if (token.size()>1 && (token[0]=='X'||token[0]=='Y'||token[0]=='Z'||token[0]=='E'))
                fields[token[0]]=std::stod(token.substr(1));
        }
        if (command=="G92") {
            if (fields.count('X')) x=fields['X'];
            if (fields.count('Y')) y=fields['Y'];
            if (fields.count('Z')) z=fields['Z'];
            if (fields.count('E')) e=fields['E'];
            continue;
        }
        const double nx=fields.count('X') ? fields['X']+(absolute_xyz?0:x) : x;
        const double ny=fields.count('Y') ? fields['Y']+(absolute_xyz?0:y) : y;
        const double nz=fields.count('Z') ? fields['Z']+(absolute_xyz?0:z) : z;
        const double ne=fields.count('E') ? fields['E']+(absolute_e?0:e) : e;
        const double distance=std::hypot(nx-x,ny-y), de=ne-e;
        if (de>1e-8) { extruding_xy+=distance; forward_e+=de; }
        else travel_xy+=distance;
        x=nx; y=ny; z=nz; e=ne; ++moves;
    }
    return {{"linear_moves",moves},{"unhandled_arc_moves",arcs},{"extruding_xy_mm",extruding_xy},
            {"travel_xy_mm",travel_xy},{"forward_filament_mm",forward_e}};
}

std::string slice_diagnostic(Print &print)
{
    try { print.process(); }
    catch (const SlicingError &error) { return error.what(); }
    catch (const SlicingErrors &errors) {
        std::string result;
        for (const auto &error : errors.errors_) result += error.what();
        return result;
    }
    return {};
}
} // namespace

TEST_CASE("Programmable surfaces retain boundaries and measured extrusion geometry",
          "[ScriptedPlanePath][PlanePathEvidence]")
{
    const auto snapshot=PatternRegistry::instance().snapshot();
    const auto output_dir=evidence_directory();
    Json rows=Json::array();
    std::vector<std::shared_ptr<const PatternDescriptor>> patterns;
    for (const auto &package : snapshot->patterns()) if (package->builtin) patterns.push_back(package);
    REQUIRE(patterns.size() >= 3);
    // Two native references go through the identical extrusion/measurement path.
    for (std::size_t pattern_index=0; pattern_index<patterns.size()+2; ++pattern_index) {
        const auto package=pattern_index<patterns.size() ? patterns[pattern_index] : nullptr;
        const auto native=pattern_index==patterns.size() ? ipHilbertCurve : ipRectilinear;
        const auto id=package ? package->id : (native==ipHilbertCurve ? "native.hilbert" : "native.rectilinear");
        for (const auto &fixture : fixtures()) {
            for (const auto angle : {0.,PI/6.}) {
                for (const double density : {1.,0.55}) {
                    CAPTURE(id,fixture.name,angle,density);
                    PrintObjectConfig object_config;
                    object_config.gap_fill_target.value=gftNowhere;
                    PrintRegionConfig region_config;
                    PrintConfig print_config;
                    const Flow flow(0.45f,0.2f,0.4f);
                    std::unique_ptr<Fill> filler(Fill::new_from_type(package ? ipScriptedPlanePath : native));
                    if (package)
                        static_cast<FillScriptedPlanePath *>(filler.get())->configure(snapshot->resolve(package->selection(),"{}"));
                    filler->layer_id=3; filler->z=0.8; filler->angle=float(angle);
                    filler->spacing=flow.spacing(); filler->print_config=&print_config;
                    filler->print_object_config=&object_config;
                    FillParams params;
                    params.density=float(density); params.flow=flow; params.layer_height=0.2;
                    params.resolution=0.0125; params.extrusion_role=erTopSolidInfill;
                    params.config=&region_config; params.pattern=package ? ipScriptedPlanePath : native;
                    params.can_reverse=!(package && package->preserve_source_order);
                    ExtrusionEntityCollection extrusion;
                    for (const auto &region : fixture.regions) {
                        filler->set_bounding_box(get_extents(region));
                        filler->spacing=flow.spacing();
                        Surface surface(stTop,region);
                        filler->fill_surface_extrusion(&surface,params,extrusion.entities);
                    }
                    REQUIRE_FALSE(extrusion.entities.empty());
                    if (package && package->preserve_source_order) {
                        for (const auto *entity : extrusion.entities) {
                            const auto *collection=dynamic_cast<const ExtrusionEntityCollection *>(entity);
                            REQUIRE(collection);
                            CHECK(collection->no_sort);
                            for (const auto *path : collection->entities) CHECK_FALSE(path->can_reverse());
                        }
                    }
                    auto row=measure(extrusion,fixture);
                    row["pattern"]=id; row["selection"]=package ? package->selection() : id;
                    row["fixture"]=fixture.name; row["requested_angle_radians"]=angle;
                    row["density"]=density; row["line_width_mm"]=0.45; row["layer_height_mm"]=0.2;
                    rows.push_back(row);
                    if (!output_dir.empty() && angle==0. && density==1.) {
                        const std::string name=id.substr(id.find_last_of('.')+1)+"-"+fixture.name+".svg";
                        SVG svg((output_dir/name).string(),get_extents(fixture.regions));
                        REQUIRE(svg.is_opened());
                        svg.draw(fixture.regions,"#e6ecec");
                        svg.draw(extrusion.as_polylines(),"#087f8c",scale_(0.12));
                        svg.Close();
                    }
                }
            }
        }
    }
    if (!output_dir.empty()) {
        const Json report{{"schema",1},{"source_commit",source_commit()},
            {"method","Native FillPlanePath clipping, normal extrusion entities, width-swept polygon coverage"},
            {"travel_definition","Straight XY distance between ordered clipped fragments; G-code routing is measured separately"},
            {"physical_manufacturing_acceptance",false},{"rows",rows}};
        std::ofstream file(output_dir/"geometry-metrics.json");
        file<<report.dump(2)<<'\n';
        REQUIRE(bool(file));
    }
}

TEST_CASE("Pinned scripts complete ordinary multilayer slicing and G-code export",
          "[ScriptedPlanePath][PlanePathEvidence]")
{
    const auto snapshot=PatternRegistry::instance().snapshot();
    const auto output_dir=evidence_directory();
    Json report=Json::array();
    for (const auto *id : {"org.planepath.hilbert","org.planepath.peano","org.planepath.long-axis-raster"}) {
        CAPTURE(id);
        const auto package=snapshot->find(id);
        REQUIRE(package);
        auto config=solid_config(package->selection());
        Print print;
        Model model;
        Test::init_print({make_cube(16,12,1.6)},print,model,config,nullptr,false);
        REQUIRE_NOTHROW(print.process());
        REQUIRE(print.planepath_snapshot());
        std::map<ExtrusionRole,std::size_t> roles;
        double native_volume=0.;
        for (const auto *object : print.objects())
            for (const auto *layer : object->layers())
                for (const auto *region : layer->regions()) {
                    std::vector<const ExtrusionPath *> paths;
                    collect_paths(region->fills,paths);
                    for (const auto *path : paths) {
                        ++roles[path->role()];
                        native_volume+=path->total_volume();
                    }
                }
        CHECK(roles[erTopSolidInfill]>0);
        CHECK(roles[erBottomSurface]>0);
        CHECK(roles[erSolidInfill]>0);
        CHECK(native_volume>0.);
        const auto gcode=Test::gcode(print);
        REQUIRE(gcode.find("G1 ")!=std::string::npos);
        auto metrics=gcode_metrics(gcode);
        CHECK(metrics["unhandled_arc_moves"].get<std::size_t>()==0);
        CHECK(metrics["extruding_xy_mm"].get<double>()>0);
        CHECK(metrics["travel_xy_mm"].get<double>()>0);
        metrics["pattern"]=id; metrics["selection"]=package->selection();
        metrics["fill_extrusion_volume_mm3"]=native_volume;
        metrics["layer_count"]=print.objects().front()->layers().size();
        report.push_back(metrics);
        if (!output_dir.empty()) {
            std::ofstream file(output_dir/(package->id.substr(package->id.find_last_of('.')+1)+"-slice.gcode"));
            file<<"; PlanePath qualification fixture, source "<<source_commit()<<"\n"<<gcode;
            REQUIRE(bool(file));
        }
    }
    if (!output_dir.empty()) {
        std::ofstream file(output_dir/"gcode-metrics.json");
        file<<Json{{"source_commit",source_commit()},{"physical_manufacturing_acceptance",false},
                   {"fixture_mm",{16,12,1.6}},{"rows",report}}.dump(2)<<'\n';
        REQUIRE(bool(file));
    }
}

TEST_CASE("Invalid scripted geometry aborts the normal slicing pipeline",
          "[ScriptedPlanePath][Regression]")
{
    auto &registry=PatternRegistry::instance();
    const auto reference=registry.snapshot()->find("org.planepath.hilbert");
    REQUIRE(reference);
    Json manifest=Json::parse(reference->canonical_manifest);
    manifest["id"]="org.planepath.test.invalid-output";
    manifest["domain"]="rectangle";
    const auto bad=registry.install(manifest.dump(),
        "function generate(ctx,out) out:point(ctx.min_x,ctx.min_y) out:point(0/0,0) end");
    auto config=solid_config(bad->selection());
    Print print;
    Model model;
    Test::init_print({make_cube(12,12,1.6)},print,model,config,nullptr,false);
    const auto diagnostic=slice_diagnostic(print);
    REQUIRE_FALSE(diagnostic.empty());
    CHECK(diagnostic.find("org.planepath.test.invalid-output")!=std::string::npos);
    CHECK_FALSE(print.finished());
}

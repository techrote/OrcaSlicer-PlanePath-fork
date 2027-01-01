#include <catch2/catch_all.hpp>

#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/Exception.hpp"
#include "libslic3r/Fill/FillPlanePath.hpp"
#include "libslic3r/Layer.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/Script/PatternRegistry.hpp"
#include "libslic3r/SVG.hpp"
#include "test_helpers.hpp"
#include "planepath_project_examples.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <limits>
#include <sstream>
#include <tuple>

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
                     ExPolygon(polygon({{14,0},{24,0},{24,18},{14,18}}))}},
        {"narrow-strip", {ExPolygon(polygon({{0,0},{24,0},{24,1.2},{0,1.2}}))}},
        {"thin-frame", {ExPolygon(rectangle,
            polygon({{1.2,1.2},{1.2,16.8},{22.8,16.8},{22.8,1.2}}))}}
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

void collect_paths(const ExtrusionEntity &entity, std::vector<const ExtrusionPath *> &paths);

Json measure(const ExtrusionEntityCollection &extrusions, const Fixture &fixture)
{
    const Polylines paths = extrusions.as_polylines();
    REQUIRE_FALSE(paths.empty());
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
    std::vector<const ExtrusionPath *> flow_paths;
    collect_paths(extrusions,flow_paths);
    REQUIRE_FALSE(flow_paths.empty());
    double minimum_width=std::numeric_limits<double>::infinity(),maximum_width=0.;
    double minimum_mm3_per_mm=std::numeric_limits<double>::infinity(),maximum_mm3_per_mm=0.;
    for (const auto *path : flow_paths) {
        REQUIRE(std::isfinite(path->width));
        REQUIRE(path->width>0.);
        REQUIRE(std::isfinite(path->height));
        REQUIRE(path->height>0.);
        REQUIRE(std::isfinite(path->mm3_per_mm));
        REQUIRE(path->mm3_per_mm>0.);
        minimum_width=std::min(minimum_width,double(path->width));
        maximum_width=std::max(maximum_width,double(path->width));
        minimum_mm3_per_mm=std::min(minimum_mm3_per_mm,path->mm3_per_mm);
        maximum_mm3_per_mm=std::max(maximum_mm3_per_mm,path->mm3_per_mm);
    }
    const double volume=extrusions.total_volume();
    REQUIRE(std::isfinite(volume));
    REQUIRE(volume>0.);
    const auto swept = extrusions.polygons_covered_by_width();
    const double covered = region_area(intersection_ex(swept,fixture.regions));
    const double area = region_area(fixture.regions);
    REQUIRE(area > 0);
    CHECK(covered <= area * 1.00001);
    CHECK(covered > 0);
    return {{"fragments",paths.size()},{"points",points},{"path_length_mm",length},
            {"ordered_fragment_travel_mm",travel},{"longest_contiguous_fraction",longest/length},
            {"extrusion_volume_mm3",volume},{"coverage_fraction",covered/area},
            {"actual_line_width_mm_range",{minimum_width,maximum_width}},
            {"actual_mm3_per_mm_range",{minimum_mm3_per_mm,maximum_mm3_per_mm}},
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
        {"use_relative_e_distances",true},{"layer_change_gcode","G92 E0"},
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
    bool known_x = false, known_y = false;
    double x=0.,y=0.,z=0.,e=0.,extruding_xy=0.,travel_xy=0.,forward_e=0.;
    std::size_t arcs=0,moves=0,unknown_origin_segments=0,homing_or_probe_commands=0;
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
        if (command=="G28" || command=="G29" || command=="G30") {
            // Homing/probing has firmware-dependent motion. The next absolute
            // XY position must re-establish location before distance is counted.
            known_x=false; known_y=false; ++homing_or_probe_commands; continue;
        }
        if (command!="G0" && command!="G1" && command!="G92") continue;
        std::map<char,double> fields;
        while (tokens>>token) {
            if (token.size()>1 && (token[0]=='X'||token[0]=='Y'||token[0]=='Z'||token[0]=='E'))
                fields[token[0]]=std::stod(token.substr(1));
        }
        if (command=="G92") {
            if (fields.count('X')) { x=fields['X']; known_x=true; }
            if (fields.count('Y')) { y=fields['Y']; known_y=true; }
            if (fields.count('Z')) z=fields['Z'];
            if (fields.count('E')) e=fields['E'];
            continue;
        }
        const double nx=fields.count('X') ? fields['X']+(absolute_xyz?0:x) : x;
        const double ny=fields.count('Y') ? fields['Y']+(absolute_xyz?0:y) : y;
        const double nz=fields.count('Z') ? fields['Z']+(absolute_xyz?0:z) : z;
        const double ne=fields.count('E') ? fields['E']+(absolute_e?0:e) : e;
        const bool next_known_x=known_x || (absolute_xyz && fields.count('X'));
        const bool next_known_y=known_y || (absolute_xyz && fields.count('Y'));
        const double distance=std::hypot(nx-x,ny-y), de=ne-e;
        if (de>1e-8) forward_e+=de;
        if (known_x && known_y && next_known_x && next_known_y) {
            if (de>1e-8) extruding_xy+=distance;
            else travel_xy+=distance;
        } else if (fields.count('X') || fields.count('Y')) ++unknown_origin_segments;
        x=nx; y=ny; z=nz; e=ne; ++moves;
        known_x=next_known_x; known_y=next_known_y;
    }
    return {{"linear_moves",moves},{"unhandled_arc_moves",arcs},{"extruding_xy_mm",extruding_xy},
            {"travel_xy_mm",travel_xy},{"forward_filament_mm",forward_e},
            {"unmeasured_unknown_origin_segments",unknown_origin_segments},
            {"homing_or_probe_commands_not_measured",homing_or_probe_commands},
            {"distance_scope","Parsed G0/G1 XY segments with established endpoints; firmware homing/probing and unknown-origin moves excluded"},
            {"forward_filament_scope","All positive commanded E, including priming and unretraction; not deposited volume"}};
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
    REQUIRE(patterns.size() == 15);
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
                    row["density"]=density; row["requested_line_width_mm"]=0.45; row["layer_height_mm"]=0.2;
                    rows.push_back(row);
                    if (!output_dir.empty() && angle==0. && density==1.) {
                        const std::string name=id+"-"+fixture.name+".svg";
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
    // Source-order preservation may change travel and fragment ordering. It must
    // not change the native Hilbert centerline geometry or its assigned volume.
    using CaseKey = std::tuple<std::string,double,double>;
    std::map<CaseKey,const Json *> native_hilbert;
    auto key = [](const Json &row) {
        return CaseKey{row["fixture"].get<std::string>(),
                       row["requested_angle_radians"].get<double>(),
                       row["density"].get<double>()};
    };
    for (const auto &row : rows)
        if (row["pattern"] == "native.hilbert") native_hilbert.emplace(key(row),&row);
    for (const auto &row : rows) {
        if (row["pattern"] != "org.planepath.hilbert") continue;
        const auto reference = native_hilbert.find(key(row));
        REQUIRE(reference != native_hilbert.end());
        CAPTURE(row["fixture"],row["requested_angle_radians"],row["density"]);
        for (const auto &[metric,tolerance] :
             std::vector<std::pair<const char *,double>>{{"path_length_mm",1e-5},
                  {"extrusion_volume_mm3",1e-6},{"coverage_fraction",1e-8}}) {
            CAPTURE(metric);
            CHECK_THAT(row[metric].get<double>(),
                       Catch::Matchers::WithinAbs((*reference->second)[metric].get<double>(),tolerance));
        }
    }
    if (!output_dir.empty()) {
        const Json report{{"schema",1},{"source_commit",source_commit()},
            {"method","Native FillPlanePath clipping, normal extrusion entities, width-swept polygon coverage"},
            {"geometry_checks",{"finite nonzero segments","no adjacent duplicate points",
                                "positive finite native flow","centerlines inside source region"}},
            {"case_count",rows.size()},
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
    for (const auto &package : snapshot->patterns()) {
        if (!package->builtin) continue;
        const auto &id=package->id;
        CAPTURE(id);
        auto config=solid_config(package->selection());
        Json context_parameters{
            {"top_surface",Json::object()},
            {"bottom_surface",Json::object()},
            {"internal_solid_infill",Json::object()}};
        if (id=="org.planepath.seeded-ribbon") {
            // Exercise authored values and independent role bindings through
            // the real Print, native project roundtrip and packaged CLI gates.
            context_parameters["top_surface"]={{"seed",1729},{"amplitude",0.23},
                                               {"wavelength",7.5},{"layer_shift",0.125}};
            context_parameters["bottom_surface"]={{"seed",27183},{"amplitude",0.31},
                                                  {"wavelength",5.5},{"layer_shift",0.25}};
            context_parameters["internal_solid_infill"]={{"seed",314159},{"amplitude",0.17},
                                                         {"wavelength",11.0},{"layer_shift",0.0625}};
        }
        for (const auto &[prefix,parameters] : context_parameters.items())
            config.set(prefix+"_script_params",parameters.dump());
        Print print;
        Model model;
        Test::init_print({make_cube(16,12,1.6)},print,model,config,nullptr,false);
        const auto validation=print.validate();
        INFO(validation.string);
        REQUIRE(validation.string.empty());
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
        metrics["context_parameters"]=context_parameters;
        metrics["parameter_fixture"]=id=="org.planepath.seeded-ribbon" ?
            "Distinct authored top/bottom/internal parameters" : "Package defaults";
        metrics["fill_extrusion_volume_mm3"]=native_volume;
        metrics["layer_count"]=print.objects().front()->layers().size();
        ScopedTemporaryFile temporary_project(".3mf");
        const auto project_path=output_dir.empty() ?
            std::filesystem::u8path(temporary_project.string()) :
            output_dir/(package->id.substr(package->id.find_last_of('.')+1)+"-project.3mf");
        const auto reloaded_gcode=Test::export_and_reload_planepath_project(
            project_path,model,config,source_commit());
        const auto reloaded_metrics=gcode_metrics(reloaded_gcode);
        CHECK(reloaded_metrics["unhandled_arc_moves"].get<std::size_t>()==0);
        for (const auto *metric : {"extruding_xy_mm","travel_xy_mm","forward_filament_mm"}) {
            CAPTURE(metric);
            CHECK_THAT(reloaded_metrics[metric].get<double>(),
                       Catch::Matchers::WithinAbs(metrics[metric].get<double>(),1e-6));
        }
        metrics["native_project_roundtrip"]=true;
        metrics["reloaded_project_metrics"]=reloaded_metrics;
        report.push_back(metrics);
        if (!output_dir.empty()) {
            std::ofstream file(output_dir/(package->id.substr(package->id.find_last_of('.')+1)+"-slice.gcode"));
            file<<"; PlanePath qualification fixture, source "<<source_commit()<<"\n"<<gcode;
            REQUIRE(bool(file));
            std::ofstream reloaded_file(output_dir/(package->id.substr(package->id.find_last_of('.')+1)+"-reloaded.gcode"));
            reloaded_file<<"; PlanePath native 3MF roundtrip, source "<<source_commit()<<"\n"<<reloaded_gcode;
            REQUIRE(bool(reloaded_file));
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
    manifest["traits"]["ordering"]="preserve_source";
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

TEST_CASE("Aligned scripted Hilbert uses concrete output clipping before polygon clipping",
          "[ScriptedPlanePath][PlanePathConformance]")
{
    const Fixture fixture=fixtures()[1];
    const auto snapshot=PatternRegistry::instance().snapshot();
    const auto package=snapshot->find("org.planepath.hilbert");
    REQUIRE(package);
    std::vector<Json> metrics;
    // This lower-level adapter gate deliberately exercises the aligned output
    // branch. The public configuration continues to reject scripted sparse fill.
    for (const auto pattern : {ipHilbertCurve,ipScriptedPlanePath}) {
        PrintObjectConfig object_config;
        object_config.gap_fill_target.value=gftNowhere;
        PrintRegionConfig region_config;
        PrintConfig print_config;
        const Flow flow(0.45f,0.2f,0.4f);
        std::unique_ptr<Fill> filler(Fill::new_from_type(pattern));
        if (pattern==ipScriptedPlanePath)
            static_cast<FillScriptedPlanePath *>(filler.get())->configure(
                snapshot->resolve(package->selection(),"{}"));
        filler->layer_id=3; filler->z=0.8; filler->angle=float(PI/6.);
        filler->spacing=flow.spacing();
        filler->print_config=&print_config;
        filler->print_object_config=&object_config;
        // The world bounding box exceeds the current surface: the concrete
        // InfillPolylineClipper must cull source points outside its snug bounds.
        filler->set_bounding_box(BoundingBox(Point::new_scale(-10,-8),
                                              Point::new_scale(40,30)));
        FillParams params;
        params.density=0.55f; params.flow=flow; params.layer_height=0.2;
        params.resolution=0.0125; params.extrusion_role=erInternalInfill;
        params.config=&region_config; params.pattern=pattern;
        params.can_reverse=pattern!=ipScriptedPlanePath;
        ExtrusionEntityCollection extrusion;
        Surface surface(stInternal,fixture.regions.front());
        filler->fill_surface_extrusion(&surface,params,extrusion.entities);
        REQUIRE_FALSE(extrusion.entities.empty());
        metrics.push_back(measure(extrusion,fixture));
    }
    CHECK_THAT(metrics[1]["path_length_mm"].get<double>(),
               Catch::Matchers::WithinAbs(metrics[0]["path_length_mm"].get<double>(),1e-5));
    CHECK_THAT(metrics[1]["extrusion_volume_mm3"].get<double>(),
               Catch::Matchers::WithinAbs(metrics[0]["extrusion_volume_mm3"].get<double>(),1e-6));
    CHECK_THAT(metrics[1]["coverage_fraction"].get<double>(),
               Catch::Matchers::WithinAbs(metrics[0]["coverage_fraction"].get<double>(),1e-8));
}

TEST_CASE("Scripted coordinate overflow is rejected before any native point emission",
          "[ScriptedPlanePath][Security]")
{
    PatternRegistry registry;
    const auto reference=registry.snapshot()->find("org.planepath.hilbert");
    REQUIRE(reference);
    Json manifest=Json::parse(reference->canonical_manifest);
    manifest["id"]="org.planepath.test.scaled-overflow";
    manifest["domain"]="rectangle";
    manifest["traits"]["ordering"]="preserve_source";
    const auto package=registry.install(manifest.dump(),
        "function generate(ctx,out) out:point(0,0) out:point(2305843.009213694,1) end");
    class Probe final : public FillScriptedPlanePath {
    public:
        void generate_for_test(InfillPolylineOutput &output) {
            layer_id=0;
            z=0.2;
            FillParams params;
            params.density=1.f;
            params.layer_height=0.2;
            params.flow=Flow(0.45f,0.2f,0.4f);
            FillScriptedPlanePath::generate(0,0,10000000,2,0.05,params,output);
        }
    } probe;
    probe.configure(registry.snapshot()->resolve(package->selection(),"{}"));
    // This exact double multiplication rounds to 2^61. It is representable
    // as coord_t, but exceeds the vendored Clipper2 MAX_COORD (2^61-1).
    // Extended-precision multiplication can fall below that bound, which is
    // why validation must use the native output's exact double expression.
    InfillPolylineOutput output(1e12);
    std::string diagnostic;
    try { probe.generate_for_test(output); }
    catch (const SlicingError &error) { diagnostic=error.what(); }
    REQUIRE(diagnostic.find("scaled range")!=std::string::npos);
    CHECK(output.result().empty());
    for (const double scale : {0.,-1.,std::numeric_limits<double>::infinity()}) {
        InfillPolylineOutput invalid_output(scale);
        REQUIRE_THROWS_AS(probe.generate_for_test(invalid_output),SlicingError);
        CHECK(invalid_output.result().empty());
    }
}


TEST_CASE("Normal slicing passes authored role parameters and layer context to Lua",
          "[ScriptedPlanePath][PlanePathConformance]")
{
    auto &registry=PatternRegistry::instance();
    const auto reference=registry.snapshot()->find("org.planepath.seeded-ribbon");
    REQUIRE(reference);
    Json manifest=Json::parse(reference->canonical_manifest);
    manifest["id"]="org.planepath.test.context-binding";
    const auto package=registry.install(manifest.dump(),reference->source+R"lua(

local seeded_generate = generate
function generate(ctx, out)
    local expected = ({top=1729, bottom=27183, internal_solid=314159})[ctx.surface]
    assert(expected ~= nil, "Unexpected surface context")
    assert(ctx.params.seed == expected and ctx.seed == expected,
           "Surface parameter or seed binding mismatch")
    assert(math.abs(ctx.layer_z - (ctx.layer_index + 1) * ctx.layer_height) < 0.00001,
           "Layer position, index or height binding mismatch")
    seeded_generate(ctx, out)
end
)lua");
    auto config=solid_config(package->selection());
    const std::map<std::string,int> seeds{
        {"top_surface",1729},{"bottom_surface",27183},{"internal_solid_infill",314159}};
    for (const auto &[prefix,seed] : seeds)
        config.set(prefix+"_script_params",Json{{"seed",seed},{"layer_shift",0.125}}.dump());

    Print print;
    Model model;
    Test::init_print({make_cube(16,12,1.6)},print,model,config,nullptr,false);
    const auto validation=print.validate();
    INFO(validation.string);
    REQUIRE(validation.string.empty());
    REQUIRE_NOTHROW(print.process());
    std::map<ExtrusionRole,std::size_t> roles;
    for (const auto *object : print.objects())
        for (const auto *layer : object->layers())
            for (const auto *region : layer->regions()) {
                std::vector<const ExtrusionPath *> paths;
                collect_paths(region->fills,paths);
                for (const auto *path : paths) ++roles[path->role()];
            }
    CHECK(roles[erTopSolidInfill]>0);
    CHECK(roles[erBottomSurface]>0);
    CHECK(roles[erSolidInfill]>0);
}

TEST_CASE("External project refresh retains explicitly active scripted binding triplets",
          "[PlanePathConformance][Regression]")
{
    PresetBundle bundle;
    const auto &defaults = bundle.prints.default_preset().config;
    DynamicPrintConfig system(defaults), project(defaults);
    const std::string active_role = GENERATE(std::string("top_surface"),
        std::string("bottom_surface"), std::string("internal_solid_infill"));
    const auto package = PatternRegistry::instance().snapshot()->find("org.planepath.seeded-ribbon");
    REQUIRE(package);
    for (const auto *prefix : {"top_surface", "bottom_surface", "internal_solid_infill"}) {
        const std::string role(prefix);
        system.set_deserialize_strict(role+"_pattern","monotonic");
        system.set(role+"_script_pattern",std::string());
        system.set(role+"_script_params",std::string("{}"));
        project.set_deserialize_strict(role+"_pattern",role==active_role ? "scriptedplanepath" : "monotonic");
        project.set(role+"_script_pattern",package->selection());
        project.set(role+"_script_params",std::string("{\"seed\":1729}"));
    }
    system.set_deserialize_strict("wall_loops","3");
    project.set_deserialize_strict("wall_loops","2");
    // Match the normal external project loader's nonempty sentinel metadata
    // even when a legacy file had an empty process override column.
    const auto mask = GENERATE(0,1,2,3,4,5,6,7);
    std::set<std::string> different{"print_settings_id"};
    if (mask&1) different.insert(active_role+"_pattern");
    if (mask&2) different.insert(active_role+"_script_pattern");
    if (mask&4) different.insert(active_role+"_script_params");
    int refresh_calls=0;
    const auto result = Preset::load_external_config(Preset::TYPE_PRINT,
        defaults,project,different,[&](const std::string &) -> DynamicPrintConfig* {
            ++refresh_calls;
            return &system;
        },nullptr);
    CHECK(refresh_calls==1);
    for (const auto *prefix : {"top_surface", "bottom_surface", "internal_solid_infill"}) {
        const std::string role(prefix);
        const auto &expected=role==active_role ? project : system;
        for (const auto *suffix : {"_pattern","_script_pattern","_script_params"}) {
            CAPTURE(role,suffix,mask);
            CHECK(result.option(role+suffix)->serialize()==expected.option(role+suffix)->serialize());
        }
    }
    // Ordinary unmarked process options still refresh; input stays intact.
    CHECK(result.option("wall_loops")->serialize()==system.option("wall_loops")->serialize());
    CHECK(project.option("wall_loops")->serialize()=="2");
}

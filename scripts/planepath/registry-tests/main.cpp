#include "libslic3r/Script/PatternRegistry.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace Slic3r::PlanePath;
using Json = nlohmann::json;
namespace fs = std::filesystem;
namespace {
unsigned assertions = 0;
void check(bool condition, const std::string &reason)
{
    ++assertions;
    if (!condition) throw std::runtime_error(reason);
}
template<class F> void rejects(F &&operation, const char *reason)
{
    bool rejected = false;
    try { operation(); } catch (const std::exception &) { rejected = true; }
    check(rejected, reason);
}
Json manifest(const std::string &id = "org.planepath.test.fixture")
{
    return {{"id",id},{"name","Registry fixture"},{"version","1.0.0"},{"api",1},
        {"entry","main.lua"},{"license","MIT"},{"domain","rectangle"},
        {"traits",{{"origin","bounds_min"},{"ordering","preserve_source"},
                   {"self_crossing",false},{"smoothable",false}}},
        {"parameters",Json::array({
            {{"name","count"},{"type","integer"},{"min",2},{"max",128},{"step",1},{"default",4}},
            {{"name","flag"},{"type","boolean"},{"default",true}},
            {{"name","mode"},{"type","enum"},{"values",{"slow","fast"}},{"default","slow"}},
            {{"name","stride"},{"type","number"},{"min",0.25},{"max",4},{"step",0.25},{"default",1.0}}
        })}};
}
const std::string source =
    "function generate(ctx,out) assert(type(ctx.params.flag)=='boolean') "
    "assert(ctx.params.mode=='slow' or ctx.params.mode=='fast') "
    "for i=1,ctx.params.count do out:point(i*ctx.params.stride,i) end end\n";

struct OwnedDirectory {
    fs::path path;
    explicit OwnedDirectory(fs::path value) : path(std::move(value))
    {
        if (!fs::create_directory(path)) throw std::runtime_error("test directory already exists");
    }
    ~OwnedDirectory() { std::error_code error; fs::remove_all(path,error); }
};
void write_file(const fs::path &path, const std::string &bytes)
{
    std::ofstream output(path,std::ios::binary|std::ios::trunc);
    output.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    output.close();
    if (!output) throw std::runtime_error("test file write failed");
}
Json envelope(const PatternDescriptor &package)
{
    return {{"manifest",Json::parse(package.canonical_manifest)},
            {"source",package.source},{"selection",package.selection()}};
}

void parser_checks()
{
    const auto good = manifest();
    const auto parsed = PatternRegistry::parse_package(good.dump(),source);
    check(parsed->content_hash.size()==64,"SHA-256 selection width");
    check(std::all_of(parsed->content_hash.begin(),parsed->content_hash.end(),[](char c) {
        return (c>='0'&&c<='9')||(c>='a'&&c<='f'); }),"lowercase hexadecimal content hash");
    check(PatternRegistry::parse_package(good.dump(3),source)->selection()==parsed->selection(),
          "manifest whitespace does not change identity");
    check(PatternRegistry::parse_package(good.dump(),source+"-- changed\n")->selection()!=parsed->selection(),
          "every source byte participates in identity");
    auto renamed=good; renamed["name"]="Changed name";
    check(PatternRegistry::parse_package(renamed.dump(),source)->selection()!=parsed->selection(),
          "manifest metadata participates in identity");
    check(!PatternRegistry::parse_package(good.dump(),"while true do end")->source.empty(),
          "metadata parsing does not execute source");

    for (const auto &bad : {std::string{},std::string("\x1bLua",4),std::string(65537,'x'),std::string("a\0b",3)})
        rejects([&] { PatternRegistry::parse_package(good.dump(),bad); },"invalid source rejected");
    for (const char *key : {"id","name","version","api","entry","license","traits","parameters"}) {
        auto bad=good; bad.erase(key);
        rejects([&] { PatternRegistry::parse_package(bad.dump(),source); },"missing required manifest field");
    }
    for (const auto &change : std::vector<std::pair<const char*,Json>>{
            {"id","../escape"},{"id","slash/name"},{"id","back\\slash"},{"api",2},{"api",1.0},
            {"entry","../main.lua"},{"entry","/main.lua"},{"entry","C:\\main.lua"},
            {"domain","unbounded"},{"command","shell"}}) {
        auto bad=good; bad[change.first]=change.second;
        rejects([&] { PatternRegistry::parse_package(bad.dump(),source); },"invalid manifest authority rejected");
    }
    for (int kind=0;kind<11;++kind) {
        auto bad=good;
        switch (kind) {
        case 0: bad["traits"]["smoothable"]=true; break;
        case 1: bad["traits"]["origin"]="world"; break;
        case 2: bad["traits"]["ordering"]="random"; break;
        case 3: bad["parameters"][0]["default"]=3.5; break;
        case 4: bad["parameters"][0]["min"]=129; break;
        case 5: bad["parameters"][0]["max"]=1.e100; break;
        case 6: bad["parameters"][0]["name"]="1starts_with_digit"; break;
        case 7: bad["parameters"][1]["name"]="count"; break;
        case 8: bad["parameters"][2]["values"]=Json::array({"slow","slow"}); break;
        case 9: bad["parameters"][2]["values"]=Json::array({"slow","a.b"}); break;
        case 10: bad["parameters"][0]["step"]=0; break;
        }
        rejects([&] { PatternRegistry::parse_package(bad.dump(),source); },"schema/runtime contract rejects invalid field");
    }
    for (const auto &text : {std::string("{\"a\":1,\"a\":2}"),
            std::string("{\"a\":1,\"\\u0061\":2}"),
            std::string("{\"nested\":[{\"a\":1,\"a\":2}]}"),
            std::string(32,'[')+"0"+std::string(32,']'),std::string(65537,' '),std::string("{bad}")})
        rejects([&] { parse_pattern_json(text,65536); },"malformed duplicate deep or oversized JSON rejected");
}

void resolution_checks()
{
    PatternRegistry registry;
    const auto package=registry.install(manifest().dump(),source);
    const auto snapshot=registry.snapshot();
    check(snapshot->find(package->id)==package,"metadata lookup accepts bare ID");
    for (const auto &selection : {package->id,package->selection()+"0",std::string("unknown")})
        rejects([&] { snapshot->resolve(selection,"{}"); },"execution requires exact package selection");
    const auto defaults=snapshot->resolve(package->selection(),"{}");
    check(defaults.values.at("count")==4 && defaults.values.at("mode")=="slow","typed defaults applied");
    const auto ordered=snapshot->resolve(package->selection(),"{\"count\":3,\"flag\":false,\"mode\":\"fast\",\"stride\":0.5}");
    const auto reordered=snapshot->resolve(package->selection(),"{\"stride\":0.5,\"mode\":\"fast\",\"flag\":false,\"count\":3}");
    check(ordered.canonical_params==reordered.canonical_params,"canonical invocation is independent of JSON key order");
    for (const char *bad : {"[]","","{\"unknown\":1}","{\"count\":3.5}","{\"count\":129}",
            "{\"count\":true}","{\"flag\":1}","{\"mode\":\"other\"}","{\"stride\":1e9999}",
            "{\"count\":3,\"count\":4}"})
        rejects([&] { snapshot->resolve(package->selection(),bad); },"malformed or out-of-range invocation rejected");
    try {
        snapshot->resolve(package->selection(),"{\"\\u001b[31m\\u0000\":1}");
        check(false,"hostile diagnostic key rejected");
    } catch (const std::invalid_argument &error) {
        const std::string message=error.what();
        check(std::all_of(message.begin(),message.end(),[](unsigned char c){return c>=32 && c!=127;}),
              "registry diagnostics exclude ASCII terminal controls");
    }
    ScriptContext context;
    context.max_x=1024; context.max_y=1024;
    ordered.apply_parameters(context);
    check(context.parameters.size()==4,"only validated typed parameters reach runtime");
    for (std::size_t i=1;i<context.parameters.size();++i)
        check(context.parameters[i-1].name<context.parameters[i].name,"runtime parameter names are strictly sorted");
#ifdef PLANEPATH_REGISTRY_RUNTIME
    const auto output=ScriptRuntime{}.execute(package->source,context);
    check(output.ok() && output.points.size()==3,"accepted registry schema executes in actual pinned Lua host");
#endif
    const auto generation=snapshot->generation();
    check(registry.install(manifest().dump(),source)==package,"identical package install is idempotent");
    check(registry.snapshot()->generation()==generation,"idempotent install does not publish a generation");
    rejects([&] { registry.install(manifest().dump(),source+"-- replacement"); },"same ID cannot be silently replaced");
    check(registry.snapshot()==snapshot,"failed install keeps previous immutable snapshot");
    const auto replacement=registry.install(manifest().dump(),source+"-- replacement",true);
    check(replacement->selection()!=package->selection(),"explicit replacement changes content identity");
    check(snapshot->resolve(package->selection(),"{}").package->source==source,"captured slice snapshot keeps old package bytes");
    rejects([&] { registry.snapshot()->resolve(package->selection(),"{}"); },"new snapshot does not silently rebind old hash");
    for (const auto &builtin : snapshot->patterns()) {
        if (!builtin->builtin) continue;
        auto candidate=Json::parse(builtin->canonical_manifest);
        candidate["traits"]["ordering"]="preserve_source";
        check(PatternRegistry::parse_package(candidate.dump(),builtin->source+"-- changed") != nullptr,
              "builtin replacement fixture satisfies imported ordering policy");
        rejects([&] { registry.install(candidate.dump(),builtin->source+"-- changed",true); },
                "built-ins cannot be shadowed by explicit local replacement");
        break;
    }
}

void builtin_corpus_checks()
{
    PatternRegistry registry;
    const auto snapshot=registry.snapshot();
    unsigned count=0;
    for(const auto &package:snapshot->patterns()) {
        if(!package->builtin) continue;
        ++count;
        const auto defaults=snapshot->resolve(package->selection(),"{}");
        const auto canonical=snapshot->resolve(package->selection(),defaults.canonical_params);
        check(canonical.canonical_params==defaults.canonical_params,
              package->id+": defaults survive canonical parameter round-trip");
        ScriptContext context;
        context.max_x=32; context.max_y=24; context.resolution=1;
        defaults.apply_parameters(context);
        prepare_pattern_context(*package,context);
#ifdef PLANEPATH_REGISTRY_RUNTIME
        const auto first=ScriptRuntime{}.execute(package->source,context);
        check(first.ok() && first.points.size()>=2,
              package->id+": production registry defaults generate a usable raw path");
        const auto second=ScriptRuntime{}.execute(package->source,context);
        check(second.ok() && first.points.size()==second.points.size(),
              package->id+": default generation repeats in a fresh VM");
        check(std::memcmp(first.points.data(),second.points.data(),
                          first.points.size()*sizeof(ScriptPoint))==0,
              package->id+": identical source and context reproduce raw path bytes");
        check(!first.statistics.vm_live_blocks_after_close &&
              !second.statistics.vm_live_blocks_after_close,
              package->id+": both registry-driven invocations release their VM");
#endif
    }
    check(count>0,"embedded catalogue contains built-in packages");
    std::printf("PlanePath production registry: all %u built-in packages parsed, defaults resolved",count);
#ifdef PLANEPATH_REGISTRY_RUNTIME
    std::printf(", generated and reproduced");
#endif
    std::printf("\n");
}

void transaction_and_seed_checks(const fs::path &root)
{
    auto definition=manifest("org.planepath.test.transaction");
    definition["parameters"].push_back(
        {{"name","seed"},{"type","integer"},{"min",0},{"max",999999999},{"default",12345}});
    PatternRegistry registry;
    const auto directory=root/"transaction";
    const auto package=registry.install_and_save(definition.dump(),source,directory);
    const auto frozen=registry.snapshot();
    const auto defaults=frozen->resolve(package->selection(),"{}");
    ScriptContext context;
    defaults.apply_parameters(context);
    check(context.seed==12345,"declared seed initializes explicit context seed");
    const auto chosen=frozen->resolve(package->selection(),"{\"seed\":999999999}");
    chosen.apply_parameters(context);
    check(context.seed==999999999,"canonical seed override initializes explicit context seed");
    const auto blocked=root/"file-blocks-directory";
    write_file(blocked,"deliberate failed-save fixture");
    rejects([&] {registry.install_and_save(definition.dump(),source+"-- replacement",blocked,true);},
            "transaction rejects failed package persistence");
    check(registry.snapshot()==frozen,"failed transaction publishes no registry generation");
    const std::string amplified="--"+std::string(50000,'\1')+"\n"+source;
    check(PatternRegistry::parse_package(definition.dump(),amplified)->source.size()<65536,
          "escaped-envelope fixture is valid bounded Lua package source");
    rejects([&] {registry.install_and_save(definition.dump(),amplified,directory,true);},
            "serialized envelope cannot exceed the bounded reload limit");
    check(registry.snapshot()==frozen,"excessive serialized envelope preserves the active snapshot");
    PatternRegistry restored;
    restored.load_user_directory(directory);
    check(restored.snapshot()->resolve(package->selection(),"{}").package->source==source,
          "failed transaction preserves previously committed package bytes");
}


void ordering_policy_checks(const fs::path &root)
{
    PatternRegistry registry;
    const auto before=registry.snapshot();
    const auto hilbert=before->find("org.planepath.hilbert");
    check(hilbert && hilbert->builtin && !hilbert->preserve_source_order,
          "trusted Hilbert retains native optimizable ordering");
    auto candidate=Json::parse(hilbert->canonical_manifest);
    candidate["id"]="org.planepath.test.imported-ordering";
    try {
        PatternRegistry::parse_package(candidate.dump(),hilbert->source);
        check(false,"imported optimizable package rejected before execution");
    } catch (const std::invalid_argument &error) {
        check(std::string(error.what()).find("require preserve_source ordering") != std::string::npos,
              "unsupported imported ordering has an explicit admission diagnostic");
    }
    rejects([&]{registry.install(candidate.dump(),hilbert->source);},
            "in-memory install cannot opt into unbounded native ordering");
    check(registry.snapshot()==before,"rejected ordering publishes no registry generation");
    const auto fresh=root/"rejected-ordering-write";
    rejects([&]{registry.install_and_save(candidate.dump(),hilbert->source,fresh);},
            "persistent install rejects unsupported ordering before staging");
    check(!fs::exists(fresh),"ordering rejection creates no package directory");

    // Reproduce a formerly accepted on-disk envelope, including its correct
    // content selection, so reload must enforce policy independently of hashing.
    const auto legacy=PatternRegistry::parse_package(candidate.dump(),hilbert->source,true);
    const auto legacy_directory=root/"legacy-ordering";
    fs::create_directory(legacy_directory);
    write_file(legacy_directory/"package.json",envelope(*legacy).dump());
    rejects([&]{registry.load_user_directory(legacy_directory);},
            "historical optimizable user package cannot bypass policy through reload");
    check(registry.snapshot()==before,"rejected disk policy leaves the snapshot intact");

    candidate["traits"]["ordering"]="preserve_source";
    const auto accepted=registry.install(candidate.dump(),hilbert->source);
    check(!accepted->builtin && accepted->preserve_source_order &&
          accepted->traits.collection_no_sort && accepted->traits.layer_forbids_reverse,
          "explicit source-order derivative has bounded downstream ordering traits");
    const auto retained=registry.snapshot();
    candidate["traits"]["ordering"]="optimizable";
    rejects([&]{registry.install(candidate.dump(),hilbert->source,true);},
            "explicit replacement cannot remove the imported ordering restriction");
    check(registry.snapshot()==retained &&
          retained->resolve(accepted->selection(),"{}").package==accepted,
          "rejected ordering replacement preserves the exact installed package");
}

void context_checks()
{
    auto m=manifest(); m["domain"]="power2_square";
    const auto package=PatternRegistry::parse_package(m.dump(),source);
    ScriptContext context; context.max_x=2; context.max_y=1; context.resolution=0.125;
    prepare_pattern_context(*package,context);
    check(context.max_x==2 && context.max_y==1,"cover preparation does not change requested rectangle");
    check(context.output_bounds && context.output_bounds->max_x==3 && context.output_bounds->max_y==3,
          "native power-two covering square is admitted");
    context.min_x=5; context.max_x=7; context.min_y=-3; context.max_y=-2;
    prepare_pattern_context(*package,context);
    check(context.output_bounds->min_x==5 && context.output_bounds->max_x==8 && context.output_bounds->max_y==0,
          "cover bounds preserve translated local origin");
    context.max_x=std::numeric_limits<double>::infinity();
    rejects([&]{prepare_pattern_context(*package,context);},"nonfinite requested domain rejected");
    for (const auto &domain : {std::pair<const char*,double>{"power2_square",2.0},
                              std::pair<const char*,double>{"power3_square",3.0}}) {
        auto tiny_manifest=manifest();
        tiny_manifest["domain"]=domain.first;
        const auto tiny=PatternRegistry::parse_package(tiny_manifest.dump(),source);
        for(double span : {0.0,1.e-6,0.25}) {
            ScriptContext small;
            small.min_x=5; small.min_y=-3;
            small.max_x=small.min_x+span; small.max_y=small.min_y+span;
            prepare_pattern_context(*tiny,small);
            check(small.output_bounds &&
                  small.output_bounds->max_x==small.min_x+domain.second-1 &&
                  small.output_bounds->max_y==small.min_y+domain.second-1,
                  "tiny covering domains retain the minimum native radix");
            check(small.max_x==5+span && small.max_y==-3+span,
                  "tiny domain guard does not alter requested bounds");
#ifdef PLANEPATH_REGISTRY_RUNTIME
            const auto covering="function generate(ctx,out) out:point(ctx.min_x,ctx.min_y) "
                "out:point(ctx.min_x+"+std::to_string(domain.second-1)+
                ",ctx.min_y+"+std::to_string(domain.second-1)+") end";
            check(ScriptRuntime{}.execute(covering,small).ok(),
                  "minimum-radix cover passes the production coordinate guard");
#endif
        }
    }
}

void concurrent_snapshots()
{
    PatternRegistry registry;
    const auto m=manifest("org.planepath.test.concurrent");
    const auto original=registry.install(m.dump(),source);
    const auto frozen=registry.snapshot();
    std::atomic<bool> start{false};
    std::atomic<unsigned> failures{0};
    std::vector<std::thread> workers;
    for (unsigned i=0;i<8;++i) workers.emplace_back([&] {
        while(!start.load(std::memory_order_acquire)) std::this_thread::yield();
        for (unsigned j=0;j<100;++j) {
            try {
                const auto snap=registry.snapshot();
                const auto current=snap->find(original->id);
                if(!current || snap->resolve(current->selection(),"{}").package!=current ||
                   frozen->resolve(original->selection(),"{}").package!=original) ++failures;
            } catch(...) { ++failures; }
        }
    });
    start.store(true,std::memory_order_release);
    for (unsigned i=0;i<60;++i) registry.install(m.dump(),source+"-- revision "+std::to_string(i),true);
    for (auto &worker:workers) worker.join();
    check(failures==0,"eight readers retain coherent snapshots across sixty replacements");
    check(frozen->find(original->id)==original,"retained snapshot remains immutable after writer completion");
}

void persistence_checks(const fs::path &root)
{
    const auto a=PatternRegistry::parse_package(manifest("org.planepath.test.saved").dump(),source);
    const auto b=PatternRegistry::parse_package(a->canonical_manifest,source+"-- explicit replacement");
    const auto saved=root/"saved";
    PatternRegistry::save_user_package(*a,saved);
    fs::path saved_file;
    for (const auto &entry:fs::directory_iterator(saved))
        if (entry.path().extension()==".json") {
            check(saved_file.empty(),"first explicit save writes one package envelope");
            saved_file=entry.path();
        }
    check(!saved_file.empty(),"saved package has a discoverable JSON envelope");
    PatternRegistry restored;
    restored.load_user_directory(saved);
    check(restored.snapshot()->resolve(a->selection(),"{}").package->source==a->source,"saved bytes and exact identity round-trip");
    const auto old=restored.snapshot();
    PatternRegistry::save_user_package(*b,saved);
    rejects([&]{restored.load_user_directory(saved);},"disk replacement does not silently replace an installed snapshot");
    check(restored.snapshot()==old,"failed disk reload preserves entire registry snapshot");
    auto corrupt=envelope(*a); corrupt["source"]=a->source+"-- corrupt";
    write_file(saved_file,corrupt.dump());
    PatternRegistry fresh;
    const auto before=fresh.snapshot();
    const auto another=PatternRegistry::parse_package(manifest("org.planepath.test.another").dump(),source);
    write_file(saved/(another->id+".json"),envelope(*another).dump());
    rejects([&]{fresh.load_user_directory(saved);},"tampered source cannot pass stored content hash");
    check(fresh.snapshot()==before,"failed multi-package reload is atomic");
    PatternRegistry::save_user_package(*a,saved);
    fresh.load_user_directory(saved);
    check(fresh.snapshot()->find(a->id)!=nullptr && fresh.snapshot()->find(another->id)!=nullptr,
          "valid package batch publishes together");
    write_file(saved/"duplicate.json",envelope(*a).dump());
    rejects([&]{fresh.load_user_directory(saved);},"duplicate disk package IDs are rejected deterministically");
    fs::remove(saved/"duplicate.json");
    std::atomic<unsigned> failures{0};
    std::thread first([&]{for(int i=0;i<10;++i) try{PatternRegistry::save_user_package(*a,saved);}catch(...){++failures;}});
    std::thread second([&]{for(int i=0;i<10;++i) try{PatternRegistry::save_user_package(*b,saved);}catch(...){++failures;}});
    first.join(); second.join();
    check(failures==0,"concurrent explicit saves retain complete independently staged files");
    PatternRegistry after;
    after.load_user_directory(saved);
    const auto current=after.snapshot()->find(a->id);
    check(current && (current->selection()==a->selection() || current->selection()==b->selection()),
          "concurrent save publishes one complete source/hash pair");
#ifndef _WIN32
    const auto link=root/"symlinked";
    fs::create_directory_symlink(saved,link);
    rejects([&]{after.load_user_directory(link);},"symlinked package root rejected");
    fs::create_symlink(saved_file,saved/"symlink.json");
    rejects([&]{after.load_user_directory(saved);},"symlinked package file rejected");
#endif
}
}

int main(int argc,char **argv)
{
    try {
        if(argc!=2) throw std::runtime_error("supply a unique test directory");
        OwnedDirectory root(argv[1]);
        parser_checks();
        resolution_checks();
        builtin_corpus_checks();
        transaction_and_seed_checks(root.path);
        ordering_policy_checks(root.path);
        context_checks();
        concurrent_snapshots();
        persistence_checks(root.path);
        std::printf("PlanePath registry: %u assertions passed\n",assertions);
        return 0;
    } catch(const std::exception &error) {
        std::fprintf(stderr,"PlanePath registry failure after %u assertions: %s\n",assertions,error.what());
        return 1;
    }
}

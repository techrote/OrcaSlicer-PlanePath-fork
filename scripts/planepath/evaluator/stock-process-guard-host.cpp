#include <cassert>
#include <map>
#include <iostream>
#include "libslic3r/PlanePathPresetIntent.hpp"
int main() {
    std::map<std::string,std::string> fields;
    auto read = [&](const std::string &k) { auto it=fields.find(k); return it==fields.end()?std::string():it->second; };
    auto refuses = [&](const std::string &origin) { return Slic3r::PlanePath::is_stock_process_with_authored_binding(origin, read); };
    unsigned n=0;
    for (const char *p: {"top_surface","bottom_surface","internal_solid_infill"}) {
        std::string k(p);
        for (const auto suffix : {"_pattern","_script_pattern","_script_params"}) {
            fields.clear();
            fields[k+"_pattern"]="monotonic";
            fields[k+"_script_pattern"]="";
            fields[k+"_script_params"]="{}";
            assert(!refuses("system")); ++n;
            fields[k+suffix]=std::string(suffix)=="_pattern"?"scriptedplanepath":std::string(suffix)=="_script_pattern"?"org.planepath.x":"{\\\"seed\\\":1729}";
            assert(refuses("system")); ++n;
            assert(!refuses("user")); ++n;
            assert(!refuses("User")); ++n;
        }
    }
    fields.clear();assert(!refuses("system"));++n;
    // Exercise every role and every subset of the old diff columns.
    for (const char *p: {"top_surface","bottom_surface","internal_solid_infill"}) {
        const std::string role(p);
        const std::string pattern=role+"_pattern", pin=role+"_script_pattern", params=role+"_script_params";
        for (unsigned mask=0; mask<8; ++mask) {
            fields={{pattern,"scriptedplanepath"},{pin,"org.planepath.x"},{params,"{}"}};
            std::set<std::string> keys={"wall_loops"};
            if (mask&1) keys.insert(pattern);
            if (mask&2) keys.insert(pin);
            if (mask&4) keys.insert(params);
            Slic3r::PlanePath::preserve_active_project_bindings(keys, read);
            assert((keys==std::set<std::string>{"wall_loops",pattern,pin,params}));++n;
            // Idempotence (already-correct project metadata).
            const auto expected=keys;
            Slic3r::PlanePath::preserve_active_project_bindings(keys, read);
            assert(keys==expected);++n;
            // Stale selection data on a native role must not become active.
            fields[pattern]="monotonic";
            keys={"wall_loops"};
            Slic3r::PlanePath::preserve_active_project_bindings(keys, read);
            assert((keys==std::set<std::string>{"wall_loops"}));++n;
            fields.erase(pattern);
            Slic3r::PlanePath::preserve_active_project_bindings(keys, read);
            assert((keys==std::set<std::string>{"wall_loops"}));++n;
        }
    }
    std::cout<<n<<" guard and project-binding contract assertions passed\n";
}

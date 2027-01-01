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
    std::cout<<n<<" guard contract assertions passed\n";
}

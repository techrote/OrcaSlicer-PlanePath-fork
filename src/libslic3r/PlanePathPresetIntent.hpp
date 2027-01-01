#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace Slic3r::PlanePath {

// Installed stock process profiles have native patterns. The project reload path
// intentionally refreshes unmodified keys of a named system preset; therefore a
// separately authored scripted binding must not be passed off as that preset.
// The accessor returns the option's serialized string, empty when absent.
template<class ReadOption>
bool is_stock_process_with_authored_binding(std::string_view origin, ReadOption read)
{
    if (origin != "system")
        return false;
    for (const char *prefix : {"top_surface", "bottom_surface", "internal_solid_infill"}) {
        const std::string role(prefix);
        if (read(role + "_pattern") == "scriptedplanepath" ||
            !read(role + "_script_pattern").empty())
            return true;
        const std::string params = read(role + "_script_params");
        if (!params.empty() && params != "{}")
            return true;
    }
    return false;
}

} // namespace Slic3r::PlanePath

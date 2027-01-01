#pragma once

#include <initializer_list>
#include <set>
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

// An explicitly selected scripted role is an authored project invocation, even
// if an older project omitted its keys from different_settings_to_system.
// Protect the full role triplet as one unit during system-preset refresh.
// Native roles and unrelated profile settings keep ordinary Orca behavior.
template<class ReadOption>
void preserve_active_project_bindings(std::set<std::string> &different_settings, ReadOption read)
{
    for (const char *prefix : {"top_surface", "bottom_surface", "internal_solid_infill"}) {
        const std::string role(prefix);
        if (read(role + "_pattern") != "scriptedplanepath")
            continue;
        different_settings.insert(role + "_pattern");
        different_settings.insert(role + "_script_pattern");
        different_settings.insert(role + "_script_params");
    }
}

} // namespace Slic3r::PlanePath

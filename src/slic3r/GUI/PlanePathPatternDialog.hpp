#pragma once

#include "GUI_Utils.hpp"
#include "libslic3r/Script/PatternRegistry.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

class wxChoice;
class wxNotebook;
class wxScrolledWindow;
class wxSpinCtrl;
class wxSpinCtrlDouble;
class wxStaticText;
class wxTextCtrl;

namespace Slic3r::GUI {

class PlanePathPreview;

// The picker edits one context. Cancel leaves its stored ID and JSON untouched,
// including missing package identities. A sample never writes printer settings.
class PlanePathPatternDialog final : public DPIDialog
{
public:
    PlanePathPatternDialog(wxWindow *parent, const std::string &selection,
                           const std::string &parameters, PlanePath::ScriptSurface surface);

    const std::string &selection() const { return m_selection; }
    const std::string &parameters() const { return m_parameters; }

    void on_dpi_changed(const wxRect &suggested_rect) override;

private:
    std::shared_ptr<const PlanePath::PatternRegistrySnapshot> m_snapshot;
    std::vector<std::shared_ptr<const PlanePath::PatternDescriptor>> m_patterns;
    std::map<std::string, wxWindow *> m_controls;
    PlanePath::ScriptSurface m_surface;
    std::string m_selection;
    std::string m_parameters;
    wxChoice *m_choice = nullptr;
    wxStaticText *m_description = nullptr;
    wxTextCtrl *m_identity = nullptr;
    wxNotebook *m_notebook = nullptr;
    wxScrolledWindow *m_form = nullptr;
    wxTextCtrl *m_json = nullptr;
    PlanePathPreview *m_preview = nullptr;
    wxStaticText *m_status = nullptr;
    wxSpinCtrlDouble *m_width = nullptr;
    wxSpinCtrlDouble *m_depth = nullptr;
    wxSpinCtrl *m_layer = nullptr;
    bool m_updating = false;

    std::shared_ptr<const PlanePath::PatternDescriptor> current_pattern() const;
    void select_pattern(const std::string &json);
    void build_parameters(const nlohmann::json &values);
    nlohmann::json form_parameters() const;
    PlanePath::ResolvedPattern resolve_parameters() const;
    void preview();
    void accept();
    void import_package();
    void export_package();
    void reload_packages();
    void refresh_catalogue(const std::string &selection);
    void set_error(const std::string &message);
};

} // namespace Slic3r::GUI

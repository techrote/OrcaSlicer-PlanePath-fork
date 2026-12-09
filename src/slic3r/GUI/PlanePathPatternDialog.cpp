#include "PlanePathPatternDialog.hpp"

#include "GUI_App.hpp"
#include "I18N.hpp"
#include "MsgDialog.hpp"
#include "libslic3r/Script/ScriptRuntime.hpp"
#include "libslic3r/libslic3r.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dcbuffer.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace Slic3r::GUI {

namespace PP = PlanePath;

namespace {
std::filesystem::path installed_package_directory()
{
    if (Slic3r::data_dir().empty())
        throw std::runtime_error("The application profile directory is not available.");
    return std::filesystem::u8path(Slic3r::data_dir()) / "planepath" / "installed";
}

std::string read_package_file(const std::filesystem::path &path)
{
    if (std::filesystem::is_symlink(path) || !std::filesystem::is_regular_file(path))
        throw std::invalid_argument("A package must contain regular manifest and main.lua files.");
    const auto size = std::filesystem::file_size(path);
    if (size > 65536) throw std::invalid_argument("Each package file is limited to 64 KiB.");
    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!file || !file.read(bytes.data(), static_cast<std::streamsize>(size)) ||
        file.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("The complete package file could not be read.");
    return bytes;
}

void write_package_file(const std::filesystem::path &path, const std::string &bytes)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file) throw std::runtime_error("The package file could not be saved.");
}
} // namespace

class PlanePathPreview final : public wxPanel
{
public:
    explicit PlanePathPreview(wxWindow *parent) : wxPanel(parent, wxID_ANY)
    {
        SetMinSize(FromDIP(wxSize(360, 300)));
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &PlanePathPreview::paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent &event) { Refresh(); event.Skip(); });
    }

    void set_path(std::vector<PP::ScriptPoint> points, double max_x, double max_y,
                  double min_x = 0.0, double min_y = 0.0)
    {
        m_points = std::move(points);
        m_min_x = min_x;
        m_min_y = min_y;
        m_max_x = max_x;
        m_max_y = max_y;
        Refresh();
    }

private:
    std::vector<PP::ScriptPoint> m_points;
    double m_min_x = 0.0;
    double m_min_y = 0.0;
    double m_max_x = 1.0;
    double m_max_y = 1.0;

    void paint(wxPaintEvent &)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetBackgroundColour()));
        dc.Clear();
        double min_x = m_min_x, min_y = m_min_y, max_x = m_max_x, max_y = m_max_y;
        for (const auto &point : m_points) {
            min_x = std::min(min_x, point.x);
            min_y = std::min(min_y, point.y);
            max_x = std::max(max_x, point.x);
            max_y = std::max(max_y, point.y);
        }
        const auto size = GetClientSize();
        const double margin = FromDIP(16);
        const double scale = std::max(0.0, std::min(
            (size.x - 2.0 * margin) / std::max(1.0, max_x - min_x),
            (size.y - 2.0 * margin) / std::max(1.0, max_y - min_y)));
        const double left = (size.x - (max_x - min_x) * scale) * 0.5;
        const double bottom = (size.y + (max_y - min_y) * scale) * 0.5;
        auto screen = [&](double x, double y) {
            return wxPoint(int(std::lround(left + (x - min_x) * scale)),
                           int(std::lround(bottom - (y - min_y) * scale)));
        };
        dc.SetPen(wxPen(wxColour(150, 155, 160), 1, wxPENSTYLE_SHORT_DASH));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRectangle(wxRect(screen(m_min_x, m_max_y), screen(m_max_x, m_min_y)));
        dc.SetPen(wxPen(wxColour(0, 155, 135), 1));
        for (std::size_t index = 1; index < m_points.size(); ++index)
            dc.DrawLine(screen(m_points[index - 1].x, m_points[index - 1].y),
                        screen(m_points[index].x, m_points[index].y));
        if (!m_points.empty()) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(wxColour(235, 145, 45)));
            dc.DrawCircle(screen(m_points.front().x, m_points.front().y), FromDIP(4));
            dc.SetBrush(wxBrush(wxColour(70, 130, 225)));
            dc.DrawCircle(screen(m_points.back().x, m_points.back().y), FromDIP(3));
        }
    }
};

PlanePathPatternDialog::PlanePathPatternDialog(wxWindow *parent, const std::string &selection,
                                               const std::string &parameters, PP::ScriptSurface surface)
    : DPIDialog(parent, wxID_ANY,
                surface == PP::ScriptSurface::Top ? _L("Top surface PlanePath laboratory") :
                surface == PP::ScriptSurface::Bottom ? _L("Bottom surface PlanePath laboratory") :
                _L("Internal solid PlanePath laboratory"), wxDefaultPosition,
                wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_snapshot(PP::PatternRegistry::instance().snapshot()),
      m_patterns(m_snapshot->patterns()), m_surface(surface),
      m_selection(selection), m_parameters(parameters)
{
    std::string installed_error;
    try {
        PP::PatternRegistry::instance().load_user_directory(installed_package_directory());
        m_snapshot = PP::PatternRegistry::instance().snapshot();
        m_patterns = m_snapshot->patterns();
    } catch (const std::exception &error) {
        // Keep the editor available so explicit import can repair an installed
        // package. A malformed external file never replaces a valid snapshot.
        installed_error = error.what();
    }
    SetFont(wxGetApp().normal_font());
    auto *main = new wxBoxSizer(wxVERTICAL);
    auto *catalogue = new wxBoxSizer(wxHORIZONTAL);
    m_choice = new wxChoice(this, wxID_ANY);
    int selected = wxNOT_FOUND;
    std::shared_ptr<const PP::PatternDescriptor> existing;
    try { existing = m_snapshot->find(selection); }
    catch (const std::exception &) { /* Missing selections stay visible and unchanged. */ }
    for (std::size_t index = 0; index < m_patterns.size(); ++index) {
        const auto &pattern = m_patterns[index];
        m_choice->Append(wxString::FromUTF8(pattern->name + "  —  " + pattern->category));
        if (existing && existing->selection() == pattern->selection())
            selected = int(index);
    }
    catalogue->Add(m_choice, 1, wxEXPAND);
    auto *import_button = new wxButton(this, wxID_ANY, _L("Import package"));
    auto *export_button = new wxButton(this, wxID_ANY, _L("Export source"));
    auto *reload_button = new wxButton(this, wxID_ANY, _L("Reload installed"));
    import_button->SetToolTip(_L("Explicitly install a manifest and its sibling main.lua. Project opening does not import source."));
    export_button->SetToolTip(_L("Export the selected manifest and Lua source to an empty directory for editing."));
    for (auto *button : {import_button, export_button, reload_button})
        catalogue->Add(button, 0, wxLEFT, FromDIP(6));
    main->Add(catalogue, 0, wxEXPAND | wxALL, FromDIP(10));
    m_description = new wxStaticText(this, wxID_ANY, wxEmptyString);
    main->Add(m_description, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));
    m_identity = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(selection),
                                wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
    m_identity->SetToolTip(_L("The saved selection includes the exact package version and content hash."));
    main->Add(m_identity, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    auto *body = new wxBoxSizer(wxHORIZONTAL);
    m_notebook = new wxNotebook(this, wxID_ANY);
    m_form = new wxScrolledWindow(m_notebook, wxID_ANY);
    m_form->SetScrollRate(0, FromDIP(12));
    m_json = new wxTextCtrl(m_notebook, wxID_ANY, wxString::FromUTF8(parameters),
                           wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_DONTWRAP);
    m_json->SetMaxLength(64 * 1024);
    m_notebook->AddPage(m_form, _L("Parameters"));
    m_notebook->AddPage(m_json, _L("JSON"));
    m_notebook->SetMinSize(FromDIP(wxSize(300, 300)));
    body->Add(m_notebook, 1, wxEXPAND | wxRIGHT, FromDIP(10));
    m_preview = new PlanePathPreview(this);
    body->Add(m_preview, 2, wxEXPAND);
    main->Add(body, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(10));

    auto *sample = new wxBoxSizer(wxHORIZONTAL);
    auto add_label = [&](const wxString &label) {
        sample->Add(new wxStaticText(this, wxID_ANY, label), 0,
                    wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, FromDIP(5));
    };
    add_label(_L("Sample width (mm)"));
    m_width = new wxSpinCtrlDouble(this, wxID_ANY, "24", wxDefaultPosition,
                                  FromDIP(wxSize(78, -1)), wxSP_ARROW_KEYS, 2, 80, 24, 1);
    sample->Add(m_width, 0);
    add_label(_L("Depth (mm)"));
    m_depth = new wxSpinCtrlDouble(this, wxID_ANY, "18", wxDefaultPosition,
                                  FromDIP(wxSize(78, -1)), wxSP_ARROW_KEYS, 2, 80, 18, 1);
    sample->Add(m_depth, 0);
    add_label(_L("Layer"));
    m_layer = new wxSpinCtrl(this, wxID_ANY, "0", wxDefaultPosition,
                            FromDIP(wxSize(75, -1)), wxSP_ARROW_KEYS, 0, 9999, 0);
    sample->Add(m_layer, 0);
    auto *preview_button = new wxButton(this, wxID_ANY, _L("Preview sample"));
    sample->Add(preview_button, 0, wxLEFT, FromDIP(10));
    main->Add(sample, 0, wxEXPAND | wxALL, FromDIP(10));
    auto *note = new wxStaticText(this, wxID_ANY,
        _L("Raw generator sample at 0.45 mm spacing and 0.20 mm layer height. Dashed outline: requested region. "
           "Orange: start; blue: end. Density sets nominal spacing; coverage can be incomplete, especially in narrow regions. "
           "Use OrcaSlicer's Preview after slicing to inspect clipped extrusion and travel."));
    note->Wrap(FromDIP(850));
    main->Add(note, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));
    m_status = new wxStaticText(this, wxID_ANY, wxEmptyString);
    m_status->Wrap(FromDIP(850));
    main->Add(m_status, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));
    auto *buttons = CreateStdDialogButtonSizer(wxOK | wxCANCEL);
    main->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(10));
    if (auto *accept_button = dynamic_cast<wxButton *>(FindWindow(wxID_OK)))
        accept_button->SetLabel(_L("Use pattern"));
    SetSizerAndFit(main);
    SetMinSize(FromDIP(wxSize(900, 650)));
    SetSize(GetMinSize());
    CentreOnParent();
    wxGetApp().UpdateDlgDarkUI(this);

    m_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { select_pattern("{}"); });
    preview_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { preview(); });
    import_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { import_package(); });
    export_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { export_package(); });
    reload_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { reload_packages(); });
    Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { accept(); }, wxID_OK);
    m_notebook->Bind(wxEVT_NOTEBOOK_PAGE_CHANGING, [this](wxBookCtrlEvent &event) {
        if (m_updating || !current_pattern()) return;
        try {
            const std::string json = event.GetOldSelection() == 1 ?
                std::string(m_json->GetValue().ToUTF8().data()) : form_parameters().dump();
            const auto resolved = m_snapshot->resolve(current_pattern()->selection(), json);
            m_json->ChangeValue(wxString::FromUTF8(resolved.canonical_params));
            if (event.GetSelection() == 0)
                build_parameters(nlohmann::json::parse(resolved.canonical_params));
        } catch (const std::exception &error) {
            set_error(error.what());
            event.Veto();
        }
    });
    if (selected != wxNOT_FOUND) {
        m_choice->SetSelection(selected);
        select_pattern(parameters);
    } else if (selection.empty() && !m_patterns.empty()) {
        m_choice->SetSelection(0);
        select_pattern(parameters);
    } else {
        m_description->SetLabel(_L("This package is unavailable or its content differs. Select a package explicitly to rebind it."));
        m_notebook->ChangeSelection(1);
        set_error("Unresolved PlanePath selection: " + selection);
    }
    if (!installed_error.empty()) set_error(installed_error);
}

std::shared_ptr<const PP::PatternDescriptor> PlanePathPatternDialog::current_pattern() const
{
    const int index = m_choice->GetSelection();
    return index >= 0 && std::size_t(index) < m_patterns.size() ? m_patterns[index] : nullptr;
}

void PlanePathPatternDialog::select_pattern(const std::string &json)
{
    const auto pattern = current_pattern();
    if (!pattern) return;
    m_description->SetLabel(wxString::FromUTF8(pattern->description));
    m_description->Wrap(FromDIP(850));
    m_identity->ChangeValue(wxString::FromUTF8(pattern->selection()));
    m_preview->set_path({}, 1.0, 1.0);
    m_updating = true;
    try {
        const auto resolved = m_snapshot->resolve(pattern->selection(), json);
        m_json->ChangeValue(wxString::FromUTF8(resolved.canonical_params));
        build_parameters(nlohmann::json::parse(resolved.canonical_params));
        m_notebook->ChangeSelection(0);
        m_status->SetLabel(_L("Choose parameters and generate a sample. The stored selection changes only when you choose Use pattern."));
        m_status->Wrap(FromDIP(850));
        m_status->SetForegroundColour(GetForegroundColour());
    } catch (const std::exception &error) {
        // Preserve malformed or obsolete JSON so the user can repair it.
        m_json->ChangeValue(wxString::FromUTF8(json));
        m_notebook->ChangeSelection(1);
        set_error(error.what());
    }
    m_updating = false;
    Layout();
}

void PlanePathPatternDialog::build_parameters(const nlohmann::json &values)
{
    m_controls.clear();
    if (m_form->GetSizer())
        m_form->GetSizer()->Clear(true);
    auto *grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(10));
    grid->AddGrowableCol(1);
    const auto pattern = current_pattern();
    if (pattern) for (const auto &parameter : pattern->parameters) {
        const auto name = parameter.at("name").get<std::string>();
        const auto type = parameter.at("type").get<std::string>();
        const auto value = values.contains(name) ? values.at(name) : parameter.at("default");
        std::string label = parameter.value("label", name);
        if (parameter.contains("min") && parameter.contains("max"))
            label += " [" + parameter.at("min").dump() + ", " + parameter.at("max").dump() + "]";
        grid->Add(new wxStaticText(m_form, wxID_ANY, wxString::FromUTF8(label)), 0, wxALIGN_CENTER_VERTICAL);
        wxWindow *control = nullptr;
        if (type == "boolean") {
            auto *checkbox = new wxCheckBox(m_form, wxID_ANY, wxEmptyString);
            checkbox->SetValue(value.get<bool>());
            control = checkbox;
        } else if (type == "enum") {
            auto *choice = new wxChoice(m_form, wxID_ANY);
            for (const auto &item : parameter.at("values"))
                choice->Append(wxString::FromUTF8(item.get<std::string>()));
            choice->SetStringSelection(wxString::FromUTF8(value.get<std::string>()));
            control = choice;
        } else {
            auto *text = new wxTextCtrl(m_form, wxID_ANY, wxString::FromUTF8(value.dump()));
            text->SetMaxLength(64);
            control = text;
        }
        control->SetToolTip(wxString::FromUTF8(parameter.value("description", std::string())));
        grid->Add(control, 1, wxEXPAND);
        m_controls.emplace(name, control);
    }
    auto *container = new wxBoxSizer(wxVERTICAL);
    if (m_controls.empty())
        container->Add(new wxStaticText(m_form, wxID_ANY, _L("This pattern has no editable parameters.")), 0, wxALL, FromDIP(10));
    container->Add(grid, 1, wxEXPAND | wxALL, FromDIP(10));
    m_form->SetSizer(container);
    m_form->FitInside();
    m_form->Layout();
}

nlohmann::json PlanePathPatternDialog::form_parameters() const
{
    nlohmann::json values = nlohmann::json::object();
    for (const auto &[name, control] : m_controls) {
        if (auto *checkbox = dynamic_cast<wxCheckBox *>(control))
            values[name] = checkbox->GetValue();
        else if (auto *choice = dynamic_cast<wxChoice *>(control))
            values[name] = choice->GetStringSelection().ToUTF8().data();
        else if (auto *text = dynamic_cast<wxTextCtrl *>(control)) {
            try {
                values[name] = nlohmann::json::parse(text->GetValue().ToUTF8().data());
            } catch (const nlohmann::json::exception &) {
                throw std::invalid_argument("Parameter '" + name + "' must be a valid number.");
            }
        }
    }
    return values;
}

PP::ResolvedPattern PlanePathPatternDialog::resolve_parameters() const
{
    const auto pattern = current_pattern();
    if (!pattern) throw std::invalid_argument("Choose an installed PlanePath package.");
    const std::string json = m_notebook->GetSelection() == 1 ?
        std::string(m_json->GetValue().ToUTF8().data()) : form_parameters().dump();
    return m_snapshot->resolve(pattern->selection(), json);
}

void PlanePathPatternDialog::preview()
{
    try {
        const auto resolved = resolve_parameters();
        PP::ScriptContext context;
        context.spacing = context.line_width = 0.45;
        context.max_x = m_width->GetValue() / context.spacing;
        context.max_y = m_depth->GetValue() / context.spacing;
        if (resolved.package->traits.plane_path_origin == PlanePathOrigin::Centered) {
            context.max_x *= 0.5;
            context.max_y *= 0.5;
            context.min_x = -context.max_x;
            context.min_y = -context.max_y;
        }
        context.resolution = 0.02;
        context.layer_index = std::uint32_t(m_layer->GetValue());
        context.layer_height = 0.20;
        context.layer_z = (context.layer_index + 1) * context.layer_height;
        context.surface = m_surface;
        PP::prepare_pattern_context(*resolved.package, context);
        resolved.apply_parameters(context);
        PP::ScriptLimits limits;
        limits.points = 50000;
        limits.output_bytes = limits.points * sizeof(PP::ScriptPoint);
        limits.instructions = 2000000;
        auto result = PP::ScriptRuntime{}.execute(resolved.package->source, context, limits);
        if (!result.ok())
            throw std::runtime_error(std::string(result.diagnostic.message.data(), result.diagnostic.size));
        if (result.points.size() < 2)
            throw std::runtime_error("The pattern did not produce a usable path.");
        double length = 0.0;
        for (std::size_t index = 1; index < result.points.size(); ++index)
            length += std::hypot(result.points[index].x - result.points[index - 1].x,
                                 result.points[index].y - result.points[index - 1].y);
        m_status->SetForegroundColour(GetForegroundColour());
        m_status->SetLabel(wxString::Format(_L("Raw sample: %zu points; %.2f mm path length. This includes any path outside the requested region."),
                                            result.points.size(), length * context.spacing));
        m_status->Wrap(FromDIP(850));
        m_preview->set_path(std::move(result.points), context.max_x, context.max_y,
                            context.min_x, context.min_y);
    } catch (const std::exception &error) {
        m_preview->set_path({}, 1.0, 1.0);
        set_error(error.what());
    }
    Layout();
}

void PlanePathPatternDialog::accept()
{
    try {
        const auto resolved = resolve_parameters();
        m_selection = resolved.package->selection();
        m_parameters = resolved.canonical_params;
        EndModal(wxID_OK);
    } catch (const std::exception &error) {
        set_error(error.what());
    }
}

void PlanePathPatternDialog::refresh_catalogue(const std::string &selection)
{
    m_snapshot = PP::PatternRegistry::instance().snapshot();
    m_patterns = m_snapshot->patterns();
    m_choice->Clear();
    int selected = wxNOT_FOUND;
    for (std::size_t index = 0; index < m_patterns.size(); ++index) {
        const auto &pattern = m_patterns[index];
        m_choice->Append(wxString::FromUTF8(pattern->name + "  —  " + pattern->category));
        if (pattern->selection() == selection) selected = int(index);
    }
    m_choice->SetSelection(selected);
}

void PlanePathPatternDialog::import_package()
{
    wxFileDialog choose(this, _L("Choose a PlanePath manifest (main.lua must be beside it)"),
                        wxEmptyString, "manifest.json", "JSON manifest (*.json)|*.json",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (choose.ShowModal() != wxID_OK) return;
    try {
        const auto path = std::filesystem::u8path(choose.GetPath().ToUTF8().data());
        const auto manifest = read_package_file(path);
        const auto source = read_package_file(path.parent_path() / "main.lua");
        const auto candidate = PP::PatternRegistry::parse_package(manifest, source);
        const auto existing = PP::PatternRegistry::instance().snapshot()->find(candidate->id);
        bool replace = false;
        if (existing && existing->selection() != candidate->selection()) {
            if (existing->builtin)
                throw std::invalid_argument("Built-in packages cannot be replaced. Give the edited package a new ID.");
            const auto message = _L("Replace the installed user package?") + "\n\n" +
                wxString::FromUTF8(candidate->id) + "\n\n" +
                _L("Existing projects keep their previous content hash and will require an explicit rebind. Active slices keep their original package.");
            MessageDialog confirm(this, message, _L("Replace PlanePath package"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
            if (confirm.ShowModal() != wxID_YES) return;
            replace = true;
        }
        const auto installed = PP::PatternRegistry::instance().install_and_save(
            manifest, source, installed_package_directory(), replace);
        refresh_catalogue(installed->selection());
        select_pattern("{}");
        m_status->SetLabel(_L("Package installed. Choose Use pattern to bind this context; Cancel leaves the project selection unchanged."));
        m_status->Wrap(FromDIP(850));
    } catch (const std::exception &error) {
        set_error(error.what());
    }
}

void PlanePathPatternDialog::export_package()
{
    const auto package = current_pattern();
    if (!package) { set_error("Choose a package to export."); return; }
    wxDirDialog choose(this, _L("Choose an empty directory for manifest.json and main.lua"));
    if (choose.ShowModal() != wxID_OK) return;
    try {
        const auto directory = std::filesystem::u8path(choose.GetPath().ToUTF8().data());
        if (std::filesystem::is_symlink(directory) || !std::filesystem::is_directory(directory) ||
            !std::filesystem::is_empty(directory))
            throw std::invalid_argument("Choose an empty, regular directory; existing files will not be overwritten.");
        write_package_file(directory / "manifest.json", package->canonical_manifest + "\n");
        write_package_file(directory / "main.lua", package->source);
        m_status->SetForegroundColour(GetForegroundColour());
        m_status->SetLabel(_L("Source exported. Give a derived built-in package a new ID; for Hilbert, change traits.ordering to preserve_source before importing."));
        m_status->Wrap(FromDIP(850));
    } catch (const std::exception &error) {
        set_error(error.what());
    }
}

void PlanePathPatternDialog::reload_packages()
{
    try {
        const auto current = current_pattern();
        const auto selection = current ? current->selection() : m_selection;
        PP::PatternRegistry::instance().load_user_directory(installed_package_directory());
        refresh_catalogue(selection);
        m_status->SetForegroundColour(GetForegroundColour());
        m_status->SetLabel(_L("Installed packages reloaded. Existing selections and parameters are unchanged."));
        m_status->Wrap(FromDIP(850));
    } catch (const std::exception &error) {
        set_error(error.what());
    }
}

void PlanePathPatternDialog::set_error(const std::string &message)
{
    m_status->SetForegroundColour(wxColour(190, 65, 55));
    m_status->SetLabel(wxString::FromUTF8(message.substr(0, 1024)));
    m_status->Wrap(FromDIP(850));
    Layout();
}

void PlanePathPatternDialog::on_dpi_changed(const wxRect &suggested_rect)
{
    SetMinSize(FromDIP(wxSize(900, 650)));
    GetSizer()->SetSizeHints(this);
    SetSize(suggested_rect);
    Layout();
}

} // namespace Slic3r::GUI

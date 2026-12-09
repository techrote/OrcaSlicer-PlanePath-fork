#include "PatternRegistry.hpp"
#include <openssl/evp.h>
#include <algorithm>
#include <atomic>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <cmath>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>
#include "PlanePathBuiltinPackages.hpp"

namespace Slic3r::PlanePath {
namespace {
using Json = nlohmann::json;
constexpr std::size_t max_packages = 256;
constexpr std::size_t max_installed_package_bytes = 256 * 1024;

[[noreturn]] void invalid(const std::string &message)
{
    std::string safe = message.substr(0, 384);
    for (char &byte : safe) if (static_cast<unsigned char>(byte) < 32 || byte == 127) byte = ' ';
    throw std::invalid_argument("PlanePath: " + safe);
}

bool identifier(const std::string &value, std::size_t limit, bool dotted)
{
    if (value.empty() || value.size() > limit) return false;
    for (unsigned char c : value)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || (dotted && (c == '.' || c == '-'))))
            return false;
    return true;
}

std::string text_field(const Json &object, const char *key, std::size_t limit, bool required = true)
{
    if (!object.contains(key)) {
        if (required) invalid(std::string("missing ") + key);
        return {};
    }
    const auto &value = object.at(key);
    if (!value.is_string()) invalid(std::string(key) + " must be text");
    const auto result = value.get<std::string>();
    if ((required && result.empty()) || result.size() > limit ||
        std::any_of(result.begin(), result.end(), [](unsigned char c) { return c < 32 && c != '\n' && c != '\t'; }))
        invalid(std::string(key) + " is empty, excessive, or contains control bytes");
    return result;
}

void keys(const Json &value, std::initializer_list<const char *> allowed)
{
    if (!value.is_object()) invalid("expected an object");
    for (const auto &item : value.items())
        if (std::none_of(allowed.begin(), allowed.end(), [&](const char *key) { return item.key() == key; }))
            invalid("unknown field " + item.key().substr(0, 80));
}

double finite_number(const Json &value, const std::string &name)
{
    if (!value.is_number()) invalid(name + " must be numeric");
    const double number = value.get<double>();
    if (!std::isfinite(number) || std::abs(number) > 1e9) invalid(name + " must be finite and within +/-1e9");
    return number;
}

void validate_parameter(const Json &definition, const Json &value)
{
    const std::string name = definition.at("name").get<std::string>();
    const std::string type = definition.at("type").get<std::string>();
    if (type == "number" || type == "integer") {
        const double number = finite_number(value, name);
        if (type == "integer" && std::floor(number) != number) invalid(name + " must be integral");
        if (number < finite_number(definition.at("min"), name) || number > finite_number(definition.at("max"), name))
            invalid(name + " is outside its declared range");
    } else if (type == "boolean") {
        if (!value.is_boolean()) invalid(name + " must be boolean");
    } else if (type == "enum") {
        if (!value.is_string() ||
            std::find(definition.at("values").begin(), definition.at("values").end(), value) == definition.at("values").end())
            invalid(name + " is not an allowed enum value");
    } else invalid("unsupported parameter type");
}

std::string content_hash(const std::string &manifest, const std::string &source)
{
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!ctx) throw std::bad_alloc();
    const char separator = '\0';
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int size = 0;
    if (EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1 ||
        EVP_DigestUpdate(ctx.get(), manifest.data(), manifest.size()) != 1 ||
        EVP_DigestUpdate(ctx.get(), &separator, 1) != 1 ||
        EVP_DigestUpdate(ctx.get(), source.data(), source.size()) != 1 ||
        EVP_DigestFinal_ex(ctx.get(), digest, &size) != 1 || size != 32)
        throw std::runtime_error("PlanePath: content digest failed");
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < size; ++i) out << std::setw(2) << unsigned(digest[i]);
    return out.str();
}

std::string read_bounded(const std::filesystem::path &path, std::size_t limit)
{
    if (std::filesystem::is_symlink(path) || !std::filesystem::is_regular_file(path))
        invalid("installed package must be a regular file");
    const auto size = std::filesystem::file_size(path);
    if (size > limit) invalid("installed package exceeds size limit");
    std::ifstream file(path, std::ios::binary);
    std::string result(static_cast<std::size_t>(size), '\0');
    if (!file || !file.read(result.data(), static_cast<std::streamsize>(size)) || file.peek() != std::char_traits<char>::eof())
        invalid("cannot read complete installed package");
    return result;
}
} // namespace

Json parse_pattern_json(const std::string &text, std::size_t byte_limit)
{
    if (text.size() > byte_limit) invalid("JSON exceeds size limit");
    std::vector<std::set<std::string>> objects;
    auto callback = [&](int depth, Json::parse_event_t event, Json &value) {
        if (depth > 16) invalid("JSON nesting exceeds 16 levels");
        if (event == Json::parse_event_t::object_start) objects.emplace_back();
        else if (event == Json::parse_event_t::object_end) objects.pop_back();
        else if (event == Json::parse_event_t::key && !objects.back().insert(value.get<std::string>()).second)
            invalid("duplicate JSON key");
        return true;
    };
    try { return Json::parse(text, callback); }
    catch (const Json::exception &) { invalid("malformed JSON"); }
}

std::string PatternDescriptor::selection() const { return id + "@" + version + "#" + content_hash; }

std::shared_ptr<const PatternDescriptor> PatternRegistry::parse_package(const std::string &manifest_text,
                                                                     const std::string &source,
                                                                     bool builtin)
{
    if (source.empty() || source.size() > 65536 || source.find('\0') != std::string::npos ||
        static_cast<unsigned char>(source.front()) == 0x1b)
        invalid("source must be bounded Lua text");
    const auto manifest = parse_pattern_json(manifest_text, 65536);
    keys(manifest, {"id","name","version","api","entry","traits","parameters","description","category","domain","license","author","homepage"});
    auto result = std::make_shared<PatternDescriptor>();
    result->id = text_field(manifest, "id", 128);
    result->name = text_field(manifest, "name", 128);
    result->version = text_field(manifest, "version", 32);
    if (!identifier(result->id, 128, true) || !identifier(result->version, 32, true)) invalid("invalid package ID or version");
    if (!manifest.contains("api") || !manifest.at("api").is_number_integer() || manifest.at("api") != 1) invalid("only ABI 1 is supported");
    if (text_field(manifest, "entry", 32) != "main.lua") invalid("entry must be main.lua");
    result->description = text_field(manifest, "description", 4096, false);
    result->category = text_field(manifest, "category", 64, false);
    if (manifest.contains("domain")) result->domain = text_field(manifest, "domain", 32);
    if (result->domain != "rectangle" && result->domain != "power2_square" && result->domain != "power3_square")
        invalid("unsupported domain policy");
    (void)text_field(manifest, "license", 128);
    (void)text_field(manifest, "author", 256, false);
    (void)text_field(manifest, "homepage", 1024, false);
    if (!manifest.contains("traits")) invalid("traits are required");
    const auto &traits = manifest.at("traits");
    keys(traits, {"origin","ordering","self_crossing","smoothable"});
    const auto origin = text_field(traits, "origin", 32), ordering = text_field(traits, "ordering", 32);
    if (origin != "bounds_min" && origin != "centered") invalid("unsupported origin");
    if (ordering != "preserve_source" && ordering != "optimizable") invalid("unsupported ordering");
    if (!builtin && ordering != "preserve_source")
        invalid("ABI 1 user packages require preserve_source ordering");
    if (!traits.contains("self_crossing") || !traits.at("self_crossing").is_boolean() ||
        !traits.contains("smoothable") || !traits.at("smoothable").is_boolean() || traits.at("smoothable").get<bool>())
        invalid("ABI 1 requires a boolean crossing trait and smoothable=false");
    if (origin == "centered" && result->domain != "rectangle") invalid("covering-square domains require bounds_min origin");
    result->traits.plane_path_origin = origin == "centered" ? PlanePathOrigin::Centered : PlanePathOrigin::BoundsMinimum;
    result->traits.separable = true;
    result->traits.surface_center_controls = origin == "centered";
    result->traits.self_crossing = traits.at("self_crossing").get<bool>();
    result->preserve_source_order = ordering == "preserve_source";
    result->traits.collection_no_sort = result->preserve_source_order;
    result->traits.layer_forbids_reverse = result->preserve_source_order;
    if (!manifest.contains("parameters") || !manifest.at("parameters").is_array() || manifest.at("parameters").size() > 32)
        invalid("parameters must be an array of at most 32 definitions");
    result->parameters = manifest.at("parameters");
    std::set<std::string> names;
    for (const auto &parameter : result->parameters) {
        keys(parameter, {"name","type","label","description","default","min","max","step","values"});
        const auto name = text_field(parameter, "name", 64);
        if (!identifier(name, 64, false) || (name.front() >= '0' && name.front() <= '9') || !names.insert(name).second) invalid("invalid or duplicate parameter name");
        (void)text_field(parameter, "label", 128, false);
        (void)text_field(parameter, "description", 1024, false);
        const auto type = text_field(parameter, "type", 16);
        if (name == "seed" && type != "integer") invalid("seed must be an integer parameter");
        if (!parameter.contains("default")) invalid("parameter default is required");
        if (type == "number" || type == "integer") {
            if (!parameter.contains("min") || !parameter.contains("max")) invalid("numeric bounds are required");
            const double low = finite_number(parameter.at("min"), name), high = finite_number(parameter.at("max"), name);
            if (low > high || (type == "integer" && (std::floor(low) != low || std::floor(high) != high))) invalid("invalid numeric bounds");
            if (name == "seed" && low < 0) invalid("seed bounds must be nonnegative");
            if (parameter.contains("step") && finite_number(parameter.at("step"), name) <= 0) invalid("step must be positive");
        } else if (type == "enum") {
            if (!parameter.contains("values") || !parameter.at("values").is_array() || parameter.at("values").empty() || parameter.at("values").size() > 32)
                invalid("enum requires 1..32 choices");
            std::set<std::string> choices;
            for (const auto &choice : parameter.at("values"))
                if (!choice.is_string() || !identifier(choice.get<std::string>(), 64, true) || choice.get<std::string>().find('.') != std::string::npos || !choices.insert(choice.get<std::string>()).second)
                    invalid("invalid or duplicate enum choice");
        } else if (type != "boolean") invalid("unsupported parameter type");
        validate_parameter(parameter, parameter.at("default"));
    }
    std::sort(result->parameters.begin(), result->parameters.end(), [](const Json &a, const Json &b) { return a.at("name") < b.at("name"); });
    result->canonical_manifest = manifest.dump();
    result->source = source;
    result->content_hash = content_hash(result->canonical_manifest, source);
    result->builtin = builtin;
    return result;
}

std::vector<std::shared_ptr<const PatternDescriptor>> PatternRegistrySnapshot::patterns() const
{
    std::vector<std::shared_ptr<const PatternDescriptor>> result;
    for (const auto &item : m_packages) result.push_back(item.second);
    return result;
}

std::shared_ptr<const PatternDescriptor> PatternRegistrySnapshot::find(const std::string &key) const
{
    const auto id = key.substr(0, key.find('@'));
    const auto found = m_packages.find(id);
    if (found == m_packages.end() || (key != id && key != found->second->selection())) return {};
    return found->second;
}

ResolvedPattern PatternRegistrySnapshot::resolve(const std::string &selection, const std::string &parameters) const
{
    auto package = find(selection);
    if (!package || selection != package->selection())
        invalid("Scripted PlanePath package is unresolved or changed (" + selection.substr(0,180) + "); select its exact version and SHA-256 in the PlanePath editor");
    auto supplied = parse_pattern_json(parameters, 65536);
    if (!supplied.is_object()) invalid("parameters must be a JSON object");
    Json values = Json::object();
    for (const auto &definition : package->parameters) {
        const auto name = definition.at("name").get<std::string>();
        const auto &value = supplied.contains(name) ? supplied.at(name) : definition.at("default");
        validate_parameter(definition, value);
        values[name] = value;
        supplied.erase(name);
    }
    if (!supplied.empty()) invalid("unknown parameter " + supplied.begin().key().substr(0,64));
    return {std::move(package), values.dump(), std::move(values)};
}

void ResolvedPattern::apply_parameters(ScriptContext &context) const
{
    // Set the explicit deterministic ctx.seed value from the saved parameter.
    // Keep this binding here so previews, native slicing and evaluators agree.
    if (const auto seed = values.find("seed"); seed != values.end()) {
        const double number = finite_number(*seed, "seed");
        if (number < 0 || std::floor(number) != number)
            invalid("seed must be an integer between 0 and 1e9");
        context.seed = static_cast<std::uint32_t>(number);
    }
    context.parameters.clear();
    for (auto it = values.begin(); it != values.end(); ++it) {
        ScriptParameter parameter;
        parameter.name = it.key();
        if (it->is_boolean()) {
            parameter.type = ScriptParameter::Type::Boolean;
            parameter.boolean = it->get<bool>();
        } else if (it->is_string()) {
            parameter.type = ScriptParameter::Type::Enum;
            parameter.enumeration = it->get_ref<const std::string &>();
        } else {
            parameter.type = ScriptParameter::Type::Number;
            parameter.number = it->get<double>();
        }
        context.parameters.push_back(parameter);
    }
}

void prepare_pattern_context(const PatternDescriptor &package, ScriptContext &context)
{
    if (!std::isfinite(context.min_x) || !std::isfinite(context.min_y) ||
        !std::isfinite(context.max_x) || !std::isfinite(context.max_y) ||
        context.max_x < context.min_x || context.max_y < context.min_y ||
        !std::isfinite(context.resolution) || context.resolution <= 0)
        invalid("invalid requested geometry domain");
    if (package.domain == "rectangle") {
        const double guard = std::max(2.0, 2.0 * context.resolution);
        context.output_bounds = ScriptOutputBounds{context.min_x-guard, context.min_y-guard,
                                                  context.max_x+guard, context.max_y+guard};
    } else {
        const double extent = std::max(context.max_x-context.min_x+1.0, context.max_y-context.min_y+1.0);
        const double radix = package.domain == "power2_square" ? 2.0 : 3.0;
        double side = radix;
        while (side < extent && side <= 1e9) side *= radix;
        if (!std::isfinite(side) || side > 1e9) invalid("covering domain is excessive");
        context.output_bounds = ScriptOutputBounds{context.min_x, context.min_y,
                                                  context.min_x+side-1.0, context.min_y+side-1.0};
    }
}

PatternRegistry::PatternRegistry()
{
    auto initial = std::make_shared<PatternRegistrySnapshot>();
    for (const auto &bytes : builtin_packages) {
        const auto package = parse_package(bytes.first, bytes.second, true);
        if (!initial->m_packages.emplace(package->id, package).second) invalid("duplicate built-in package ID");
    }
    m_snapshot = std::move(initial);
}

PatternRegistry &PatternRegistry::instance() { static PatternRegistry registry; return registry; }
std::shared_ptr<const PatternRegistrySnapshot> PatternRegistry::snapshot() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_snapshot;
}

std::shared_ptr<const PatternDescriptor> PatternRegistry::install(const std::string &manifest, const std::string &source, bool replace)
{
    auto package = parse_package(manifest, source);
    std::lock_guard<std::mutex> lock(m_mutex);
    auto next = std::make_shared<PatternRegistrySnapshot>(*m_snapshot);
    const auto old = next->m_packages.find(package->id);
    if (old != next->m_packages.end()) {
        if (old->second->selection() == package->selection()) return old->second;
        if (old->second->builtin || !replace) invalid("duplicate package ID; explicit user replacement is required");
    } else if (next->m_packages.size() >= max_packages) invalid("package limit exceeded");
    next->m_packages[package->id] = package;
    ++next->m_generation;
    m_snapshot = std::move(next);
    return package;
}

std::shared_ptr<const PatternDescriptor> PatternRegistry::install_and_save(const std::string &manifest,
                                                                          const std::string &source,
                                                                          const std::filesystem::path &directory,
                                                                          bool replace)
{
    auto package = parse_package(manifest, source);
    std::lock_guard<std::mutex> lock(m_mutex);
    auto next = std::make_shared<PatternRegistrySnapshot>(*m_snapshot);
    const auto old = next->m_packages.find(package->id);
    const bool unchanged = old != next->m_packages.end() && old->second->selection() == package->selection();
    if (old != next->m_packages.end()) {
        if (old->second->builtin) {
            if (unchanged) return old->second;
            invalid("built-in packages cannot be replaced");
        }
        if (!unchanged && !replace) invalid("duplicate package ID; explicit user replacement is required");
    } else if (next->m_packages.size() >= max_packages) invalid("package limit exceeded");
    // Finish every potentially allocating snapshot operation before replacing
    // the file. Publishing the prepared shared_ptr below is noexcept.
    next->m_packages[package->id] = package;
    if (!unchanged) ++next->m_generation;
    save_user_package(*package, directory);
    m_snapshot = std::move(next);
    return package;
}

void PatternRegistry::load_user_directory(const std::filesystem::path &directory)
{
    if (!std::filesystem::exists(directory)) return;
    if (std::filesystem::is_symlink(directory) || !std::filesystem::is_directory(directory)) invalid("invalid installed package directory");
    std::vector<std::filesystem::path> paths;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        if (entry.path().extension() != ".json") continue;
        if (paths.size() >= max_packages) invalid("installed package limit exceeded");
        paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    std::vector<std::shared_ptr<const PatternDescriptor>> parsed;
    std::set<std::string> ids;
    for (const auto &path : paths) {
        const auto envelope = parse_pattern_json(read_bounded(path, max_installed_package_bytes), max_installed_package_bytes);
        keys(envelope, {"manifest","source","selection"});
        if (!envelope.contains("manifest") || !envelope.contains("source") || !envelope.at("source").is_string())
            invalid("invalid installed package envelope");
        const auto package = parse_package(envelope.at("manifest").dump(), envelope.at("source").get<std::string>());
        if (text_field(envelope, "selection", 256) != package->selection()) invalid("installed package content hash mismatch");
        if (!ids.insert(package->id).second) invalid("duplicate installed package ID");
        parsed.push_back(package);
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    auto next = std::make_shared<PatternRegistrySnapshot>(*m_snapshot);
    bool changed = false;
    for (const auto &package : parsed) {
        const auto old = next->m_packages.find(package->id);
        if (old != next->m_packages.end() && old->second->selection() == package->selection()) continue;
        if (old != next->m_packages.end()) invalid("installed package changed; explicitly import the new version in the editor");
        if (next->m_packages.size() >= max_packages) invalid("package limit exceeded");
        next->m_packages[package->id] = package;
        changed = true;
    }
    if (changed) { ++next->m_generation; m_snapshot = std::move(next); }
}

void PatternRegistry::save_user_package(const PatternDescriptor &package, const std::filesystem::path &directory)
{
    if (package.builtin) invalid("built-ins are already packaged with OrcaSlicer");
    const Json envelope{{"manifest",Json::parse(package.canonical_manifest)},{"source",package.source},{"selection",package.selection()}};
    const auto bytes = envelope.dump(2) + "\n";
    if (bytes.size() > max_installed_package_bytes)
        invalid("installed package envelope exceeds size limit");
    std::filesystem::create_directories(directory);
    if (std::filesystem::is_symlink(directory)) invalid("installed directory cannot be a symlink");
    // A unique directory is an exclusive staging claim, including across
    // processes. No predictable temporary file can alias another writer.
    // Stable hashed IDs preserve identity on Windows case-insensitive filesystems
    // and avoid reserved device names without trusting user-controlled filenames.
    const auto filename_key = content_hash(package.id, std::string{});
    static std::atomic<std::uint64_t> serial{0};
    std::filesystem::path stage;
    for (unsigned int attempt = 0; attempt < 1024; ++attempt) {
        stage = directory / (".stage-" + filename_key + "-" + std::to_string(serial.fetch_add(1)));
        if (std::filesystem::create_directory(stage)) break;
        stage.clear();
    }
    if (stage.empty()) invalid("cannot reserve a package staging directory");
    const auto destination = directory / ("pp-" + filename_key + ".json"), temporary = stage / "package.json";
    try {
        if (std::filesystem::is_symlink(destination)) invalid("installed file cannot be a symlink");
        {
            std::ofstream file(temporary, std::ios::binary|std::ios::trunc);
            file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            file.close();
            if (!file) invalid("cannot save installed package");
        }
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            invalid("cannot atomically replace installed package");
#else
        std::error_code error;
        std::filesystem::rename(temporary, destination, error);
        if (error) invalid("cannot atomically replace installed package");
#endif
        std::error_code cleanup;
        std::filesystem::remove(stage, cleanup);
    } catch (...) {
        std::error_code cleanup;
        std::filesystem::remove_all(stage, cleanup);
        throw;
    }
}
} // namespace Slic3r::PlanePath

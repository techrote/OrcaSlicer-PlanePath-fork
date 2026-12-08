#pragma once

#include "ScriptRuntime.hpp"
#include "../Fill/FillPatternTraits.hpp"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Slic3r::PlanePath {

// Immutable package bytes; project selections include both version and SHA-256.
struct PatternDescriptor {
    std::string id, name, version, description, category, source, content_hash;
    std::string domain = "rectangle";
    std::string canonical_manifest;
    nlohmann::json parameters;
    FillPatternTraits traits;
    bool preserve_source_order = false;
    bool builtin = false;
    std::string selection() const;
};

struct ResolvedPattern {
    std::shared_ptr<const PatternDescriptor> package;
    std::string canonical_params;
    nlohmann::json values;
    // Parameter views are valid for this immutable invocation's lifetime.
    // A declared integer seed also sets the explicit deterministic ctx.seed value.
    void apply_parameters(ScriptContext &context) const;
};

class PatternRegistrySnapshot final {
public:
    std::vector<std::shared_ptr<const PatternDescriptor>> patterns() const;
    // Metadata lookup accepts a bare ID; execution always uses strict resolve().
    std::shared_ptr<const PatternDescriptor> find(const std::string &id_or_selection) const;
    ResolvedPattern resolve(const std::string &selection, const std::string &parameters) const;
    std::uint64_t generation() const noexcept { return m_generation; }
private:
    friend class PatternRegistry;
    std::map<std::string, std::shared_ptr<const PatternDescriptor>> m_packages;
    std::uint64_t m_generation = 0;
};

class PatternRegistry final {
public:
    static PatternRegistry &instance();
    PatternRegistry();
    std::shared_ptr<const PatternRegistrySnapshot> snapshot() const;
    // Explicit authoring/import only; no manifest or project paths are executed.
    std::shared_ptr<const PatternDescriptor> install(const std::string &manifest,
                                                    const std::string &source,
                                                    bool replace = false);
    // Publish only after the package has been saved successfully. The existing
    // immutable snapshot and installed file survive a failed replacement.
    std::shared_ptr<const PatternDescriptor> install_and_save(const std::string &manifest,
                                                             const std::string &source,
                                                             const std::filesystem::path &directory,
                                                             bool replace = false);
    void load_user_directory(const std::filesystem::path &directory);
    static void save_user_package(const PatternDescriptor &package,
                                  const std::filesystem::path &directory);
    static std::shared_ptr<const PatternDescriptor> parse_package(const std::string &manifest,
                                                                 const std::string &source,
                                                                 bool builtin = false);
private:
    mutable std::mutex m_mutex;
    std::shared_ptr<const PatternRegistrySnapshot> m_snapshot;
};

nlohmann::json parse_pattern_json(const std::string &text, std::size_t byte_limit);
// Validated domain policy sets host-only output bounds without changing the
// requested rectangle visible to Lua. Used by slicing and the raw-path preview.
void prepare_pattern_context(const PatternDescriptor &package, ScriptContext &context);

} // namespace Slic3r::PlanePath

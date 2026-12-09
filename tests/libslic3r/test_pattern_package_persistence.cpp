#include <catch2/catch_all.hpp>

#include "libslic3r/Script/PatternRegistry.hpp"
#include "test_utils.hpp"

#include <filesystem>
#include <fstream>
#include <string>

using namespace Slic3r::PlanePath;

namespace {
std::string manifest(const std::string &id = "org.planepath.persistence", const std::string &version = "1.0.0")
{
    return nlohmann::json{
        {"id", id}, {"name", "Persistence fixture"}, {"version", version},
        {"api", 1}, {"entry", "main.lua"}, {"domain", "rectangle"},
        {"description", "A bounded persistence test package"}, {"category", "test"},
        {"license", "AGPL-3.0-or-later"}, {"parameters", nlohmann::json::array()},
        {"traits", {{"origin", "bounds_min"}, {"ordering", "preserve_source"},
                    {"self_crossing", false}, {"smoothable", false}}}
    }.dump();
}

const std::string source_one = "function generate(ctx,out) out:point(0,0) out:point(1,0) end";
const std::string source_two = "function generate(ctx,out) out:point(0,0) out:point(0,1) end";
}

TEST_CASE("Installed package selection reloads with exact immutable content", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    ScopedTemporaryDir temporary("planepath-package");
    const auto directory = std::filesystem::u8path(temporary.string()) / std::filesystem::u8path(u8"installed-é");
    PatternRegistry author;
    const auto installed = author.install_and_save(manifest(), source_one, directory);
    REQUIRE_FALSE(installed->builtin);
    CHECK(author.snapshot()->resolve(installed->selection(), "{}").package->source == source_one);

    PatternRegistry reader;
    reader.load_user_directory(directory);
    const auto resolved = reader.snapshot()->resolve(installed->selection(), "{}");
    CHECK(resolved.package->source == source_one);
    CHECK(resolved.package->canonical_manifest == installed->canonical_manifest);
    CHECK(resolved.package->content_hash == installed->content_hash);
}

TEST_CASE("A failed package save does not publish a different snapshot", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    ScopedTemporaryDir temporary("planepath-package");
    const auto directory = std::filesystem::u8path(temporary.string());
    PatternRegistry registry;
    const auto old = registry.install_and_save(manifest(), source_one, directory / "installed");
    const auto before = registry.snapshot();
    const auto blocker = directory / "a-file-not-a-directory";
    {
        std::ofstream file(blocker);
        file << "The fixture prevents directory creation on every platform.";
    }
    REQUIRE_THROWS(registry.install_and_save(manifest("org.planepath.persistence", "1.1.0"), source_two, blocker, true));
    CHECK(registry.snapshot() == before);
    CHECK(registry.snapshot()->resolve(old->selection(), "{}").package->source == source_one);

    PatternRegistry reader;
    reader.load_user_directory(directory / "installed");
    CHECK(reader.snapshot()->resolve(old->selection(), "{}").package->source == source_one);
}

TEST_CASE("Replacing a user package requires explicit consent and retains active snapshots", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    ScopedTemporaryDir temporary("planepath-package");
    const auto directory = std::filesystem::u8path(temporary.string());
    PatternRegistry registry;
    const auto old = registry.install_and_save(manifest(), source_one, directory);
    const auto active = registry.snapshot();
    const auto next_manifest = manifest("org.planepath.persistence", "1.1.0");

    REQUIRE_THROWS(registry.install_and_save(next_manifest, source_two, directory));
    CHECK(registry.snapshot() == active);
    PatternRegistry unchanged;
    unchanged.load_user_directory(directory);
    CHECK(unchanged.snapshot()->resolve(old->selection(), "{}").package->source == source_one);

    const auto replacement = registry.install_and_save(next_manifest, source_two, directory, true);
    CHECK(replacement->selection() != old->selection());
    CHECK(active->resolve(old->selection(), "{}").package->source == source_one);
    CHECK_THROWS(registry.snapshot()->resolve(old->selection(), "{}"));
    CHECK(registry.snapshot()->resolve(replacement->selection(), "{}").package->source == source_two);
    PatternRegistry fresh;
    fresh.load_user_directory(directory);
    CHECK(fresh.snapshot()->resolve(replacement->selection(), "{}").package->source == source_two);
}

TEST_CASE("Built-in packages cannot be overwritten by imported source", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    ScopedTemporaryDir temporary("planepath-package");
    const auto directory = std::filesystem::u8path(temporary.string());
    PatternRegistry registry;
    const auto before = registry.snapshot();
    const auto packages = before->patterns();
    REQUIRE_FALSE(packages.empty());
    const auto builtin = packages.front();
    REQUIRE(builtin->builtin);
    auto candidate = nlohmann::json::parse(builtin->canonical_manifest);
    candidate["traits"]["ordering"] = "preserve_source";
    const auto candidate_manifest = candidate.dump();
    const auto candidate_source = builtin->source + "\n-- changed\n";
    // Reach the immutability check, rather than failing the user ordering policy.
    REQUIRE_NOTHROW(PatternRegistry::parse_package(candidate_manifest, candidate_source));
    CHECK_THROWS(registry.install_and_save(candidate_manifest, candidate_source, directory, true));
    CHECK(registry.snapshot() == before);
    CHECK(std::filesystem::is_empty(directory));
}

TEST_CASE("Package filenames preserve case-sensitive identity on Windows", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    ScopedTemporaryDir temporary("planepath-package");
    const auto directory = std::filesystem::u8path(temporary.string());
    PatternRegistry registry;
    const auto upper = registry.install_and_save(manifest("CON"), source_one, directory);
    const auto lower = registry.install_and_save(manifest("con"), source_two, directory);
    std::size_t files = 0;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        REQUIRE(entry.is_regular_file());
        CHECK(entry.path().filename().string().rfind("pp-", 0) == 0);
        ++files;
    }
    CHECK(files == 2);
    PatternRegistry reader;
    reader.load_user_directory(directory);
    CHECK(reader.snapshot()->resolve(upper->selection(), "{}").package->source == source_one);
    CHECK(reader.snapshot()->resolve(lower->selection(), "{}").package->source == source_two);
}

TEST_CASE("A declared seed initializes the host and Lua parameter consistently", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    auto definition = nlohmann::json::parse(manifest("org.planepath.seed"));
    definition["parameters"] = nlohmann::json::array({
        {{"name", "seed"}, {"type", "integer"}, {"default", 12345}, {"min", 0}, {"max", 999999999}}
    });
    PatternRegistry registry;
    const auto package = registry.install(definition.dump(), source_one);
    const auto defaults = registry.snapshot()->resolve(package->selection(), "{}");
    ScriptContext context;
    context.seed = 7;
    defaults.apply_parameters(context);
    CHECK(context.seed == 12345);
    REQUIRE(context.parameters.size() == 1);
    CHECK(context.parameters.front().number == 12345);

    const auto chosen = registry.snapshot()->resolve(package->selection(), "{\"seed\":999999999}");
    chosen.apply_parameters(context);
    CHECK(context.seed == 999999999);
    CHECK(context.parameters.front().number == 999999999);
    CHECK_THROWS(registry.snapshot()->resolve(package->selection(), "{\"seed\":-1}"));
    CHECK_THROWS(registry.snapshot()->resolve(package->selection(), "{\"seed\":1.5}"));
}

TEST_CASE("Seed schemas reject incompatible types and negative bounds", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    auto definition = nlohmann::json::parse(manifest("org.planepath.seed-schema"));
    definition["parameters"] = nlohmann::json::array({
        {{"name", "seed"}, {"type", "number"}, {"default", 0}, {"min", 0}, {"max", 100}}
    });
    CHECK_THROWS(PatternRegistry::parse_package(definition.dump(), source_one));
    definition["parameters"][0]["type"] = "integer";
    definition["parameters"][0]["min"] = -1;
    CHECK_THROWS(PatternRegistry::parse_package(definition.dump(), source_one));
    definition["parameters"][0]["min"] = 0;
    CHECK_NOTHROW(PatternRegistry::parse_package(definition.dump(), source_one));
}

TEST_CASE("An excessive serialized envelope cannot replace a reloadable package", "[PatternPackagePersistence][ScriptedPlanePath]")
{
    ScopedTemporaryDir temporary("planepath-package");
    const auto directory = std::filesystem::u8path(temporary.string());
    PatternRegistry registry;
    const auto old = registry.install_and_save(manifest(), source_one, directory);
    const auto before = registry.snapshot();
    // Lua comments may contain control bytes; JSON escaping makes their stored
    // representation much larger than the bounded source itself.
    const std::string source = "--" + std::string(50000, '\x01') + "\n" + source_two;
    REQUIRE(source.size() < 65536);
    const auto next_manifest = manifest("org.planepath.persistence", "1.1.0");
    REQUIRE_NOTHROW(PatternRegistry::parse_package(next_manifest, source));
    CHECK_THROWS(registry.install_and_save(next_manifest, source, directory, true));
    CHECK(registry.snapshot() == before);

    PatternRegistry reader;
    reader.load_user_directory(directory);
    CHECK(reader.snapshot()->resolve(old->selection(), "{}").package->source == source_one);
    std::size_t files = 0;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        REQUIRE(entry.is_regular_file());
        ++files;
    }
    CHECK(files == 1);
}

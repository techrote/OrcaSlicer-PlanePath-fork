// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_all.hpp>

#include "libslic3r/Script/PatternRegistry.hpp"

#include <stdexcept>

using namespace Slic3r::PlanePath;

TEST_CASE("ABI 1 imports cannot opt into native optimization",
          "[PatternRegistry][ScriptedPlanePath][Security]")
{
    PatternRegistry registry;
    const auto snapshot=registry.snapshot();
    const auto builtin=snapshot->find("org.planepath.hilbert");
    REQUIRE(builtin);
    REQUIRE(builtin->builtin);
    REQUIRE_FALSE(builtin->preserve_source_order);
    REQUIRE_FALSE(builtin->traits.collection_no_sort);

    auto manifest=nlohmann::json::parse(builtin->canonical_manifest);
    manifest["id"]="org.planepath.test.import-ordering";
    REQUIRE_THROWS_AS(PatternRegistry::parse_package(manifest.dump(),builtin->source),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(registry.install(manifest.dump(),builtin->source),
                      std::invalid_argument);
    REQUIRE(registry.snapshot()==snapshot);

    manifest["traits"]["ordering"]="preserve_source";
    const auto accepted=registry.install(manifest.dump(),builtin->source);
    REQUIRE_FALSE(accepted->builtin);
    REQUIRE(accepted->preserve_source_order);
    REQUIRE(accepted->traits.collection_no_sort);
    REQUIRE(accepted->traits.layer_forbids_reverse);
    REQUIRE(snapshot->find(builtin->id)==builtin);
}

TEST_CASE("Explicit user replacement cannot relax bounded ordering",
          "[PatternRegistry][ScriptedPlanePath][Security]")
{
    PatternRegistry registry;
    const auto builtin=registry.snapshot()->find("org.planepath.hilbert");
    REQUIRE(builtin);
    auto manifest=nlohmann::json::parse(builtin->canonical_manifest);
    manifest["id"]="org.planepath.test.replace-ordering";
    manifest["traits"]["ordering"]="preserve_source";
    const auto accepted=registry.install(manifest.dump(),builtin->source);
    const auto retained=registry.snapshot();
    const auto invocation=retained->resolve(accepted->selection(),"{}");

    manifest["traits"]["ordering"]="optimizable";
    REQUIRE_THROWS_AS(registry.install(manifest.dump(),builtin->source,true),
                      std::invalid_argument);
    REQUIRE(registry.snapshot()==retained);
    REQUIRE(registry.snapshot()->resolve(accepted->selection(),"{}").package==accepted);
    REQUIRE(invocation.package==accepted);
    REQUIRE(accepted->preserve_source_order);
}

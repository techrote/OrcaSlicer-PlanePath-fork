#include <catch2/catch_all.hpp>

#include "libslic3r/Script/ScriptRuntime.hpp"

#include <atomic>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using namespace Slic3r::PlanePath;

namespace {
ScriptContext context()
{
    ScriptContext ctx;
    ctx.max_x = 1000.0;
    ctx.max_y = 1000.0;
    ctx.resolution = 1.0;
    ctx.parameters = {{"step", ScriptParameter::Type::Number, 2.0, false, {}}};
    return ctx;
}
}

TEST_CASE("PP-005 Lua production host is deterministic and isolated", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    const auto ctx = context();
    const char *source =
        "function generate(ctx,out) for i=1,12 do "
        "out:point(i*ctx.params.step,math.floor(i/2)) end end";
    const auto a = runtime.execute(source, ctx);
    REQUIRE(a.ok());
    REQUIRE(a.points.size() == 12);
    REQUIRE(a.statistics.vm_live_blocks_after_close == 0);
    for (int i = 0; i < 4; ++i) {
        const auto b = runtime.execute(source, ctx);
        REQUIRE(b.ok());
        REQUIRE(b.points.size() == a.points.size());
        for (std::size_t j = 0; j < a.points.size(); ++j) {
            CHECK(b.points[j].x == a.points[j].x);
            CHECK(b.points[j].y == a.points[j].y);
        }
    }
}

TEST_CASE("PP-005 Lua capabilities and context are strictly restricted", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    const auto ctx = context();
    auto r = runtime.execute(
        "function generate(ctx,out) assert(io==nil and os==nil "
        "and package==nil and debug==nil and load==nil "
        "and pcall==nil and coroutine==nil) "
        "out:point(0,0) out:point(1,1) end", ctx);
    REQUIRE(r.ok());

    r = runtime.execute("function generate(ctx,out) ctx.params.step=7 end", ctx);
    CHECK(r.diagnostic.error == ScriptError::Sandbox);
    CHECK(r.points.empty());
    CHECK(r.statistics.vm_live_blocks_after_close == 0);

    r = runtime.execute("function generate(ctx,out) out:point(0/0,2) end", ctx);
    CHECK(r.diagnostic.error == ScriptError::Coordinate);
    CHECK(r.points.empty());
}

TEST_CASE("PP-005 C++ host exceptions cannot escape Lua frames", "[ScriptRuntime]")
{
    const ScriptRuntime runtime;
    ScriptLimits limits;
    limits.fail_output_reservation_at = 1;
    const auto ctx = context();
    auto result = runtime.execute(
        "function generate(ctx,out) out:point(1,1) out:point(2,2) end", ctx, limits);
    CHECK(result.diagnostic.error == ScriptError::Host);
    CHECK(result.points.empty());
    CHECK(result.statistics.vm_live_blocks_after_close == 0);

    limits = ScriptLimits{};
    result = runtime.execute(
        "function generate(ctx,out) out:point(1,1) out:point(2,2) end", ctx, limits);
    CHECK(result.ok());
    CHECK(result.points.size() == 2);
}

TEST_CASE("PP-005 Lua terminal budgets and cancellations clear output", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    const auto ctx = context();
    ScriptLimits limits;
    limits.instructions = 4096;
    limits.hook_interval = 16;
    auto r = runtime.execute("function generate(ctx,out) while true do end end", ctx, limits);
    CHECK(r.diagnostic.error == ScriptError::InstructionBudget);
    CHECK(r.statistics.instructions_charged <= limits.instructions);
    CHECK(r.statistics.vm_live_blocks_after_close == 0);

    limits = ScriptLimits{};
    limits.points = 3;
    r = runtime.execute("function generate(ctx,out) for i=1,100 do out:point(i,i) end end",
                        ctx, limits);
    CHECK(r.diagnostic.error == ScriptError::OutputBudget);
    CHECK(r.points.empty());

    std::atomic<bool> cancelled{true};
    r = runtime.execute("function generate(ctx,out) end", ctx, {}, &cancelled);
    CHECK(r.diagnostic.error == ScriptError::Cancelled);
}

TEST_CASE("Layer metadata is immutable and separate from the requested path domain", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    auto ctx = context();
    ctx.layer_index = 7;
    ctx.layer_z = 1.8;
    ctx.layer_height = 0.24;
    ctx.line_width = 0.48;
    ctx.spacing = 0.42;
    ctx.density = 0.75;
    ctx.angle = 1.25;
    ctx.seed = 4294967295u;
    ctx.surface = ScriptSurface::Bottom;
    const auto result = runtime.execute(
        "function generate(ctx,out) "
        "assert(ctx.layer_index==7 and ctx.layer_z==1.8 and ctx.layer_height==0.24) "
        "assert(ctx.line_width==0.48 and ctx.spacing==0.42 and ctx.density==0.75) "
        "assert(ctx.angle==1.25 and ctx.seed==4294967295 and ctx.surface=='bottom') "
        "assert(ctx.output_bounds==nil and ctx.machine==nil and ctx.printer==nil) "
        "out:point(ctx.min_x,ctx.min_y) out:point(ctx.min_x+1,ctx.min_y+1) end", ctx);
    REQUIRE(result.ok());
    REQUIRE(result.points.size() == 2);
    CHECK_THAT(result.points.back().x, Catch::Matchers::WithinAbs(ctx.min_x + 1, 1.e-12));
    CHECK_THAT(result.points.back().y, Catch::Matchers::WithinAbs(ctx.min_y + 1, 1.e-12));

    const auto field = GENERATE("layer_z", "layer_height", "line_width", "spacing",
                               "density", "angle", "seed", "surface", "layer_index");
    const auto rejected = runtime.execute(
        std::string("function generate(ctx,out) out:point(0,0) ctx.") + field + "=0 end", ctx);
    CHECK(rejected.diagnostic.error == ScriptError::Sandbox);
    CHECK(rejected.points.empty());
    CHECK(rejected.statistics.vm_live_blocks_after_close == 0);
}

TEST_CASE("Invalid physical metadata is rejected before creating a Lua state", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    auto ctx = context();
    const auto field = GENERATE(&ScriptContext::layer_z, &ScriptContext::layer_height,
        &ScriptContext::line_width, &ScriptContext::spacing, &ScriptContext::density,
        &ScriptContext::angle);
    ctx.*field = GENERATE(std::numeric_limits<double>::infinity(),
                          std::numeric_limits<double>::quiet_NaN());
    const auto result = runtime.execute("function generate(ctx,out) end", ctx);
    CHECK(result.diagnostic.error == ScriptError::InvalidContext);
    CHECK(result.statistics.vm_peak_retained_bytes == 0);
}

TEST_CASE("Physical dimensions and surface roles have bounded valid domains", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    auto ctx = context();
    const auto invalid = GENERATE(0, 1, 2, 3, 4, 5, 6);
    switch (invalid) {
    case 0: ctx.layer_height = 0; break;
    case 1: ctx.line_width = -0.1; break;
    case 2: ctx.spacing = 0; break;
    case 3: ctx.density = -0.001; break;
    case 4: ctx.density = 1.001; break;
    case 5: ctx.layer_z = 1000001; break;
    case 6: ctx.surface = static_cast<ScriptSurface>(255); break;
    }
    const auto result = runtime.execute("function generate(ctx,out) end", ctx);
    CHECK(result.diagnostic.error == ScriptError::InvalidContext);
    CHECK(result.statistics.vm_peak_retained_bytes == 0);
}

TEST_CASE("Trusted covering bounds preserve the requested rectangle and reject escape", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    auto ctx = context();
    ctx.max_x = 2;
    ctx.max_y = 1;
    ctx.resolution = 0.125;
    const char *cover =
        "function generate(ctx,out) assert(ctx.max_x==2 and ctx.max_y==1) "
        "assert(ctx.output_bounds==nil) out:point(0,0) out:point(3,3) end";
    CHECK(runtime.execute(cover, ctx).diagnostic.error == ScriptError::Coordinate);
    ctx.output_bounds = ScriptOutputBounds{0, 0, 3, 3};
    const auto covered = runtime.execute(cover, ctx);
    REQUIRE(covered.ok());
    REQUIRE(covered.points.size() == 2);
    CHECK_THAT(covered.points.back().x, Catch::Matchers::WithinAbs(3, 1.e-12));
    CHECK(runtime.execute(
        "function generate(ctx,out) out:point(0,0) out:point(3.001,3) end", ctx)
        .diagnostic.error == ScriptError::Coordinate);

    ctx.output_bounds = GENERATE(ScriptOutputBounds{0, 0, 1, 3},
        ScriptOutputBounds{1, 0, 3, 3}, ScriptOutputBounds{0, 0, 1.e10, 3},
        ScriptOutputBounds{0, 0, std::numeric_limits<double>::infinity(), 3});
    const auto invalid = runtime.execute(cover, ctx);
    CHECK(invalid.diagnostic.error == ScriptError::InvalidContext);
    CHECK(invalid.statistics.vm_peak_retained_bytes == 0);
}

TEST_CASE("Script diagnostics cannot inject embedded NUL or terminal controls", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    const auto result = runtime.execute(
        "function generate(ctx,out) out:point(0,0) out:point(1,1) "
        "error('bad\\0\\27[31m\\nmessage') end", context());
    REQUIRE(result.diagnostic.error == ScriptError::Runtime);
    CHECK(result.points.empty());
    CHECK(std::strlen(result.diagnostic.message.data()) == result.diagnostic.size);
    for (std::size_t i = 0; i < result.diagnostic.size; ++i) {
        const auto byte = static_cast<unsigned char>(result.diagnostic.message[i]);
        CHECK(byte >= 0x20);
        CHECK(byte != 0x7f);
    }
}

TEST_CASE("Instruction ceilings remain exact for unaligned hook intervals", "[ScriptRuntime]")
{
    ScriptRuntime runtime;
    ScriptLimits limits;
    limits.instructions = 2051;
    limits.hook_interval = GENERATE(1, 7, 128, 1024);
    const auto result = runtime.execute(
        "function generate(ctx,out) out:point(0,0) out:point(1,1) while true do end end",
        context(), limits);
    CHECK(result.diagnostic.error == ScriptError::InstructionBudget);
    CHECK(result.statistics.instructions_charged == limits.instructions);
    CHECK(result.points.empty());
    CHECK(result.statistics.vm_live_blocks_after_close == 0);
}

TEST_CASE("Live slicer cancellation interrupts generation and clears partial output", "[ScriptRuntime][Cancellation]")
{
    struct PollState { mutable unsigned checks = 0; unsigned stop_at = 32; } state;
    ScriptCancellation cancellation;
    cancellation.user = &state;
    cancellation.poll = [](const void *user) noexcept {
        const auto &s = *static_cast<const PollState *>(user);
        return ++s.checks >= s.stop_at;
    };
    ScriptLimits limits;
    limits.instructions = 1000000;
    limits.hook_interval = 16;
    ScriptRuntime runtime;
    const auto result = runtime.execute(
        "function generate(ctx,out) out:point(0,0) out:point(1,1) while true do end end",
        context(), limits, nullptr, cancellation);
    CHECK(result.diagnostic.error == ScriptError::Cancelled);
    CHECK(state.checks >= state.stop_at);
    CHECK(result.statistics.instructions_charged > 0);
    CHECK(result.points.empty());
    CHECK(result.statistics.vm_live_blocks_after_close == 0);
    state.checks = 0;
    state.stop_at = 1;
    const auto cancelled = runtime.execute(
        "function generate(ctx,out) out:point(0,0) out:point(1,1) end",
        context(), {}, nullptr, cancellation);
    CHECK(cancelled.diagnostic.error == ScriptError::Cancelled);
    CHECK(cancelled.statistics.vm_peak_retained_bytes == 0);
}

TEST_CASE("Lua pp2 uses bytewise strings and rejects implicit numeric coercions", "[ScriptRuntime][Determinism]")
{
    ScriptRuntime runtime;
    const auto valid=runtime.execute(
        "function generate(ctx,out) assert('B'<'a' and not('a'<'B')) "
        "assert('a\\0b'<'a\\0c') assert('left'..'right'=='leftright') "
        "out:point(0,0) out:point(1.5,0x1.4p1) end",context());
    REQUIRE(valid.ok());
    REQUIRE(valid.points.size()==2);
    CHECK(valid.points.back().x==1.5);
    CHECK(valid.points.back().y==2.5);
    const char *coercion=GENERATE(
        "local s=(1.5)..''",
        "for i='1.5',2.5,0.5 do local x=i end",
        "for i=0,'1,5',0.5 do local x=i end",
        "local n='1.5'+0",
        "local n='1,5'+0");
    const auto source=std::string(
        "function generate(ctx,out) out:point(0,0) out:point(1,1) ")+coercion+" end";
    const auto rejected=runtime.execute(source,context());
    CHECK_FALSE(rejected.ok());
    CHECK(rejected.points.empty());
    CHECK(rejected.statistics.vm_live_blocks_after_close==0);
}

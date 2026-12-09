#include "ScriptRuntime.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <thread>
#include <vector>
using namespace Slic3r::PlanePath;
static int cases = 0;
static void check(bool ok, const char *reason)
{
    ++cases;
    if (!ok) {
        std::fprintf(stderr, "PP-005 failed case %d: %s\n", cases, reason);
        std::exit(1);
    }
}
static ScriptContext context()
{
    ScriptContext c;
    c.max_x = 10000; c.max_y = 10000;
    c.parameters = {
        {"flag", ScriptParameter::Type::Boolean, 0, true, {}},
        {"step", ScriptParameter::Type::Number, 2, false, {}}
    };
    return c;
}
static ScriptResult run(std::string_view source, ScriptLimits limits = {},
                        const std::atomic<bool> *cancel = nullptr)
{
    ScriptRuntime r;
    const auto c = context();
    return r.execute(source, c, limits, cancel);
}
int main()
{
    constexpr const char *good =
        "function generate(ctx,out) assert(type(ctx.min_x)=='number' and ctx.params.flag)"
        " for i=1,32 do out:point(i*ctx.params.step,math.floor(i/2)) end end";
    auto a = run(good);
    check(a.ok(), "valid invocation");
    check(a.points.size() == 32 && a.points.front().x == 2 && a.points.back().x == 64,
          "emitted coordinates");
    check(a.statistics.vm_live_blocks_after_close == 0, "VM state freed");
    check(a.statistics.vm_peak_retained_bytes > 0, "retained memory counted");
    check(a.statistics.output_peak_reserved_bytes >= 32*sizeof(ScriptPoint),
          "host output capacity counted");
    for (int i=0; i<5; ++i) {
        auto b = run(good);
        check(b.ok() && b.points.size()==a.points.size(), "repeat size");
        for (std::size_t j=0; j<b.points.size(); ++j)
            check(b.points[j].x==a.points[j].x && b.points[j].y==a.points[j].y,
                  "repeat coordinates");
    }
    constexpr const char *deny =
        "function generate(ctx,out)"
        " assert(io==nil and os==nil and package==nil and require==nil)"
        " assert(debug==nil and load==nil and loadfile==nil and dofile==nil)"
        " assert(coroutine==nil and pcall==nil and xpcall==nil)"
        " assert(setmetatable==nil and getmetatable==nil and rawset==nil)"
        " assert(math.random==nil and math.randomseed==nil and _G==nil)"
        " out:point(0,0) out:point(1,1) end";
    check(run(deny).ok(), "forbidden ambient and indirect Lua capabilities absent");
    check(run("function generate(ctx,out) ctx.min_x=5 end").diagnostic.error ==
          ScriptError::Sandbox, "immutable context");
    check(run("function generate(ctx,out) ctx.params.step=100 end").diagnostic.error ==
          ScriptError::Sandbox, "immutable parameter proxy");
    check(run("function generate(ctx,out) out.point=0 end").diagnostic.error ==
          ScriptError::Sandbox, "immutable output proxy");
    check(run("function generate(ctx,out) out:point(0/0,0) end").diagnostic.error ==
          ScriptError::Coordinate, "NaN rejected");
    check(run("function generate(ctx,out) out:point(20000,0) end").diagnostic.error ==
          ScriptError::Coordinate, "out-of-bounds rejected");
    check(run("function generate(ctx,out) out:point(1,1) end").diagnostic.error ==
          ScriptError::Coordinate, "one-point path rejected");
    check(run("").diagnostic.error == ScriptError::InvalidSource, "empty source");
    check(run(std::string("\x1bLua",4)).diagnostic.error == ScriptError::InvalidSource,
          "binary header rejected");
    auto nul = std::string("local x=1"); nul.push_back('\0'); nul += "print(x)";
    check(run(nul).diagnostic.error == ScriptError::InvalidSource, "NUL rejected");
    check(run("function generate(").diagnostic.error == ScriptError::Syntax,
          "malformed source");
    check(run("local x=2").diagnostic.error == ScriptError::MissingGenerate,
          "missing entry point");
    {
        ScriptLimits l; l.source_bytes=10;
        check(run(good,l).diagnostic.error == ScriptError::InvalidSource, "source quota");
        l = ScriptLimits{}; l.instructions=4096; l.hook_interval=16;
        auto r = run("function generate(ctx,out) while true do end end",l);
        check(r.diagnostic.error==ScriptError::InstructionBudget, "infinite loop halted");
        check(r.statistics.instructions_charged<=l.instructions, "strict instruction accounting");
        check(r.statistics.vm_live_blocks_after_close==0, "loop VM teardown");
        check(run("function generate(ctx,out) local function f() return f() end f() end",l)
              .diagnostic.error == ScriptError::InstructionBudget, "tail recursion halted");
        l = ScriptLimits{}; l.vm_retained_bytes=96*1024; l.instructions=2000000;
        r = run("function generate(ctx,out) local a={} for i=1,50000 do a[i]={i,i,i,i} end end",l);
        check(r.diagnostic.error==ScriptError::MemoryBudget, "OOM/retained memory cap");
        check(r.statistics.vm_peak_retained_bytes<=l.vm_retained_bytes, "no VM budget overrun");
        check(r.statistics.vm_live_blocks_after_close==0, "OOM VM teardown");
        l=ScriptLimits{}; l.points=3;
        r=run("function generate(ctx,out) for i=0,20 do out:point(i,i) end end",l);
        check(r.diagnostic.error==ScriptError::OutputBudget && r.points.empty(),
              "point quota and rollback");
        l=ScriptLimits{}; l.output_bytes=sizeof(ScriptPoint)*2;
        check(run("function generate(ctx,out) for i=0,20 do out:point(i,i) end end",l)
              .diagnostic.error==ScriptError::OutputBudget, "host output bytes cap");
        l=ScriptLimits{}; l.native_work=8;
        check(run(good,l).diagnostic.error==ScriptError::NativeWorkBudget,
              "independent native helper work cap");
    }
    {
        std::atomic<bool> cancel{true};
        check(run(good,{},&cancel).diagnostic.error==ScriptError::Cancelled,
              "precancel avoids Lua state creation");
        cancel.store(false);
        ScriptLimits l; l.instructions=100000000;
        std::thread stopper([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            cancel.store(true);
        });
        const auto r=run("function generate(ctx,out) while true do end end",l,&cancel);
        stopper.join();
        check(r.diagnostic.error==ScriptError::Cancelled, "async hook cancellation");
        check(r.statistics.vm_live_blocks_after_close==0, "cancel VM teardown");
    }
    auto err=run("function generate(ctx,out) error({danger=true}) end");
    check(err.diagnostic.error==ScriptError::Runtime && err.diagnostic.size<=255,
          "non-string error diagnostic bounded");
    err=run("function generate(ctx,out) local s='x' for i=1,13 do s=s..s end error(s) end");
    check(err.diagnostic.error==ScriptError::Runtime && err.diagnostic.size<=255,
          "large error diagnostic bounded");
    for(std::size_t i=1;i<=100;++i) {
        ScriptLimits l; l.fail_allocation_at=i;
        auto r=run(good,l);
        check(r.statistics.vm_live_blocks_after_close==0, "injected allocator fault cleanup");
        check(r.ok() || r.points.empty(), "no partial result after allocator fault");
    }
    {
        // C++ bad_alloc must unwind entirely inside the host callback, then
        // translate to a terminal Lua error without C++/Lua cross-frame unwind.
        ScriptLimits l;
        l.fail_output_reservation_at = 1;
        const auto r = run(good, l);
        check(r.diagnostic.error == ScriptError::Host,
              "injected native output allocator exception classified");
        check(r.points.empty() && !r.statistics.vm_live_blocks_after_close,
              "native allocation failure discards points and tears down VM");
        check(run(good).ok(), "native allocator fault does not taint next VM");
    }
    {
        ScriptLimits l;
        l.instructions = 1000000;
        auto r = run(
          "function generate(ctx,out) local function f(n) return 1+f(n+1) end f(0) end", l);
        check(!r.ok() && r.statistics.vm_live_blocks_after_close == 0,
              "non-tail recursive stack overflow terminates safely");
        check(run(good).ok(), "fresh state after deep recursion");
    }
    {
        // Even a large generated callback sequence must remain native-work
        // bounded, independent from VM instructions and output point quota.
        ScriptLimits l;
        l.native_work = 50;
        l.points = 100000;
        const auto r = run(
          "function generate(ctx,out) for i=1,100000 do out:point(1,1) end end", l);
        check(r.diagnostic.error == ScriptError::NativeWorkBudget,
              "native callback quota terminates tight output loop");
        check(r.points.empty(), "native-work violation never commits partial path");
    }
    check(run(good).ok(), "fresh state recovers after fault injection");
    {
        std::vector<std::thread> workers;
        std::atomic<int> passed{0};
        for(int i=0;i<8;++i)
            workers.emplace_back([&]{
                auto r=run(good);
                if(r.ok() && r.points.size()==32 && !r.statistics.vm_live_blocks_after_close)
                    ++passed;
            });
        for(auto &w:workers)w.join();
        check(passed==8, "eight independent concurrent VM executions");
    }
    {
        ScriptRuntime runtime; auto c=context();
        c.parameters[1].name="flag";
        check(runtime.execute(good,c).diagnostic.error==ScriptError::InvalidContext,
              "duplicate/out-of-order parameters");
        c=context(); c.max_x=std::numeric_limits<double>::infinity();
        check(runtime.execute(good,c).diagnostic.error==ScriptError::InvalidContext,
              "nonfinite domain validation");
    }
    {
        // Fill-local grid coordinates stay independent of physical metadata.
        ScriptRuntime runtime;
        auto c = context();
        c.layer_index = 17;
        c.layer_z = 3.6;
        c.layer_height = 0.24;
        c.line_width = 0.48;
        c.spacing = 0.42;
        c.density = 0.65;
        c.angle = 1.25;
        c.seed = 4294967295u;
        c.surface = ScriptSurface::Top;
        constexpr const char *metadata =
            "function generate(ctx,out) "
            "assert(ctx.layer_index==17 and ctx.layer_z==3.6) "
            "assert(ctx.layer_height==0.24 and ctx.line_width==0.48) "
            "assert(ctx.spacing==0.42 and ctx.density==0.65 and ctx.angle==1.25) "
            "assert(ctx.seed==4294967295 and ctx.surface=='top') "
            "assert(ctx.machine==nil and ctx.printer==nil and ctx.break_path==nil) "
            "out:point(ctx.min_x,ctx.min_y) out:point(ctx.min_x+1,ctx.min_y+1) end";
        check(runtime.execute(metadata, c).ok(), "validated physical metadata and explicit seed");
        for (const char *field : {"layer_z", "layer_height", "line_width", "spacing",
                                 "density", "angle", "seed", "surface", "layer_index"}) {
            const auto source = std::string("function generate(ctx,out) ctx.") + field + "=0 end";
            const auto r = runtime.execute(source, c);
            check(r.diagnostic.error == ScriptError::Sandbox, "layer metadata remains immutable");
            check(r.points.empty() && !r.statistics.vm_live_blocks_after_close,
                  "metadata mutation discards output and frees state");
        }
        for (auto surface : {ScriptSurface::Top, ScriptSurface::Bottom, ScriptSurface::InternalSolid}) {
            c.surface = surface;
            check(runtime.execute(
                "function generate(ctx,out) assert(ctx.surface=='top' or "
                "ctx.surface=='bottom' or ctx.surface=='internal_solid') "
                "out:point(0,0) out:point(1,1) end", c).ok(), "all supported surface roles");
        }
        c.surface = static_cast<ScriptSurface>(255);
        check(runtime.execute(metadata, c).diagnostic.error == ScriptError::InvalidContext,
              "invalid surface role is rejected before VM allocation");
        for (double ScriptContext::*field : {&ScriptContext::layer_z, &ScriptContext::layer_height,
                &ScriptContext::line_width, &ScriptContext::spacing, &ScriptContext::density,
                &ScriptContext::angle}) {
            for (double bad : {std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()}) {
                c = context();
                c.*field = bad;
                const auto r = runtime.execute(good, c);
                check(r.diagnostic.error == ScriptError::InvalidContext,
                      "nonfinite layer metadata rejected");
                check(r.statistics.vm_peak_retained_bytes == 0,
                      "invalid context is rejected before Lua state creation");
            }
        }
        for (double ScriptContext::*field : {&ScriptContext::layer_height,
                &ScriptContext::line_width, &ScriptContext::spacing}) {
            c = context(); c.*field = 0;
            check(runtime.execute(good, c).diagnostic.error == ScriptError::InvalidContext,
                  "nonpositive physical dimension rejected");
        }
        for (double bad_density : {-0.001, 1.001}) {
            c = context(); c.density = bad_density;
            check(runtime.execute(good, c).diagnostic.error == ScriptError::InvalidContext,
                  "density must be a fraction");
        }
    }
    {
        // Explicit integer arithmetic can be seeded without an ambient RNG.
        ScriptRuntime runtime;
        auto c = context();
        c.seed = 123456789u;
        constexpr const char *seeded =
            "function generate(ctx,out) local s=ctx.seed "
            "for i=1,32 do s=(1664525*s+1013904223)&0xffffffff "
            "out:point(i,s%1024) end end";
        const auto first = runtime.execute(seeded, c);
        check(first.ok(), "seeded integer pattern runs within sandbox");
        for (int i = 0; i < 8; ++i) {
            const auto repeated = runtime.execute(seeded, c);
            check(repeated.ok() && repeated.points.size() == first.points.size(),
                  "seeded pattern repeats in a fresh VM");
            check(std::memcmp(first.points.data(), repeated.points.data(),
                              first.points.size() * sizeof(ScriptPoint)) == 0,
                  "seeded output bytes reproduce on this build");
        }
        ++c.seed;
        const auto other = runtime.execute(seeded, c);
        check(other.ok() && other.points.size() == first.points.size(),
              "different seed remains valid");
        check(other.points.front().y != first.points.front().y,
              "explicit seed affects output");
    }
    {
        ScriptRuntime runtime;
        auto c = context();
        c.max_x = 2; c.max_y = 1; c.resolution = 0.125;
        constexpr const char *cover =
            "function generate(ctx,out) assert(ctx.max_x==2 and ctx.max_y==1) "
            "assert(ctx.output_bounds==nil) out:point(0,0) out:point(3,3) end";
        check(runtime.execute(cover, c).diagnostic.error == ScriptError::Coordinate,
              "original coordinate guard remains strict by default");
        c.output_bounds = ScriptOutputBounds{0, 0, 3, 3};
        check(runtime.execute(cover, c).ok(),
              "trusted covering bounds do not change script-visible requested bounds");
        check(runtime.execute(
            "function generate(ctx,out) out:point(0,0) out:point(3.001,3) end", c)
            .diagnostic.error == ScriptError::Coordinate, "trusted envelope is strict");
        for (const auto &bounds : {ScriptOutputBounds{0, 0, 1, 3},
                ScriptOutputBounds{1, 0, 3, 3}, ScriptOutputBounds{0, 0, 1.e10, 3},
                ScriptOutputBounds{0, 0, std::numeric_limits<double>::infinity(), 3}}) {
            c.output_bounds = bounds;
            const auto r = runtime.execute(cover, c);
            check(r.diagnostic.error == ScriptError::InvalidContext,
                  "invalid covering envelope is rejected before Lua execution");
            check(r.statistics.vm_peak_retained_bytes == 0, "invalid envelope allocates no VM");
        }
    }
    {
        for (std::uint32_t interval : {1u, 7u, 128u, 1024u}) {
            ScriptLimits l;
            l.instructions = 2051;
            l.hook_interval = interval;
            const auto r = run(
                "function generate(ctx,out) out:point(0,0) out:point(1,1) while true do end end", l);
            check(r.diagnostic.error == ScriptError::InstructionBudget,
                  "unaligned terminal instruction budget is enforced");
            check(r.statistics.instructions_charged == l.instructions && r.points.empty(),
                  "instruction ceiling is exact and partial points are rolled back");
        }
        const auto r = run(
            "function generate(ctx,out) out:point(0,0) out:point(1,1) "
            "error('bad\\0\\27[31m\\nmessage') end");
        check(!r.ok() && r.points.empty(), "diagnostic failure is atomic");
        bool printable = true;
        for (std::size_t i = 0; i < r.diagnostic.size; ++i) {
            const auto ch = static_cast<unsigned char>(r.diagnostic.message[i]);
            printable = printable && ch >= 0x20 && ch != 0x7f;
        }
        check(printable && std::strlen(r.diagnostic.message.data()) == r.diagnostic.size,
              "script diagnostics cannot inject terminal control or embedded NUL");
    }
    {
        struct PollState { mutable unsigned checks = 0; unsigned stop_at = 32; } state;
        ScriptCancellation cancellation;
        cancellation.user = &state;
        cancellation.poll = [](const void *user) noexcept {
            const auto &s = *static_cast<const PollState *>(user);
            return ++s.checks >= s.stop_at;
        };
        ScriptRuntime runtime;
        ScriptLimits limits; limits.instructions = 1000000; limits.hook_interval = 16;
        auto result = runtime.execute(
            "function generate(ctx,out) out:point(0,0) out:point(1,1) while true do end end",
            context(), limits, nullptr, cancellation);
        check(result.diagnostic.error == ScriptError::Cancelled,
              "live host cancellation is observed during a busy script");
        check(state.checks >= state.stop_at && result.statistics.instructions_charged > 0,
              "cancellation callback polls ongoing execution");
        check(result.points.empty() && result.statistics.vm_live_blocks_after_close == 0,
              "host cancellation rolls back geometry and closes the VM");
        state.checks = 0; state.stop_at = 1;
        result = runtime.execute(good, context(), {}, nullptr, cancellation);
        check(result.diagnostic.error == ScriptError::Cancelled &&
              result.statistics.vm_peak_retained_bytes == 0,
              "live host pre-cancel avoids Lua state allocation");
        state.checks = 0;
        std::atomic<bool> atomic_cancel{true};
        result = runtime.execute(good, context(), {}, &atomic_cancel, cancellation);
        check(result.diagnostic.error == ScriptError::Cancelled && state.checks == 0,
              "existing atomic cancellation retains priority");
    }
    std::printf("PP-005 production runtime: %d assertions passed\n",cases);
    return 0;
}

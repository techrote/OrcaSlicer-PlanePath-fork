#include "ScriptRuntime.hpp"

#include <atomic>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <locale.h>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace Slic3r::PlanePath;

namespace {
std::atomic<unsigned> checks{0};
void check(bool condition, const char *reason)
{
    ++checks;
    if (!condition) throw std::runtime_error(reason);
}

// Test fixture only. The production runtime never changes any locale.
// Every mutation here is thread-local and restores the previous thread state.
class ThreadLocale {
public:
    explicit ThreadLocale(const char *name)
    {
#ifdef _WIN32
        mode = _configthreadlocale(_ENABLE_PER_THREAD_LOCALE);
        if (mode == -1) return;
        const char *old = std::setlocale(LC_ALL, nullptr);
        if (!old) {
            _configthreadlocale(mode);
            mode = -1;
            return;
        }
        try { previous = old; }
        catch (...) { _configthreadlocale(mode); mode = -1; throw; }
        active = std::setlocale(LC_ALL, name) != nullptr;
#else
        current = newlocale(LC_ALL_MASK, name, nullptr);
        if (!current) return;
        previous = uselocale(current);
        if (!previous) { freelocale(current); current = nullptr; return; }
        active = true;
#endif
    }
    ~ThreadLocale()
    {
#ifdef _WIN32
        if (mode != -1) {
            if (active && !std::setlocale(LC_ALL, previous.c_str())) std::abort();
            if (_configthreadlocale(mode) == -1) std::abort();
        }
#else
        if (active) {
            if (!uselocale(previous)) std::abort();
            freelocale(current);
        }
#endif
    }
    ThreadLocale(const ThreadLocale &) = delete;
    ThreadLocale &operator=(const ThreadLocale &) = delete;
    bool valid() const noexcept { return active; }
private:
    bool active = false;
#ifdef _WIN32
    int mode = -1;
    std::string previous;
#else
    locale_t current = nullptr;
    locale_t previous = nullptr;
#endif
};

constexpr const char *valid_script = R"lua(
function generate(ctx,out)
    assert("B" < "a" and not ("a" < "B"))
    assert("ab\0b" < "ab\0c" and "ab" < "ab\0")
    assert("\127" < "\128" and "\255" > "\254")
    assert("left" .. "right" == "leftright")
    assert(1.5 == 0x1.8p0)
    local sum = 0
    for i=0.5,2.5,0.5 do sum=sum+i end
    out:point(0,0)
    out:point(sum,0x1.4p1)
end
)lua";

struct Probe {
    bool available = false;
    bool comma_decimal = false;
    bool nonbyte_collation = false;
};

Probe exercise(const char *name)
{
    ThreadLocale locale(name);
    if (!locale.valid()) return {};
    Probe probe;
    probe.available = true;
    probe.comma_decimal = std::strcmp(std::localeconv()->decimal_point, ".") != 0;
    probe.nonbyte_collation = std::strcoll("a", "B") < 0;
    ScriptContext context;
    context.max_x=10; context.max_y=10;
    ScriptRuntime runtime;
    const auto first = runtime.execute(valid_script,context);
    check(first.ok() && first.points.size()==2,
          "bytewise string order and numeric literals remain valid in each locale");
    check(first.points.back().x==7.5 && first.points.back().y==2.5,
          "decimal and hexadecimal literals have locale-independent values");
    const auto repeated = runtime.execute(valid_script,context);
    check(repeated.ok() && repeated.points.size()==first.points.size(),
          "locale invocation repeats in a fresh VM");
    check(std::memcmp(first.points.data(),repeated.points.data(),
                      first.points.size()*sizeof(ScriptPoint))==0,
          "same locale produces identical raw path bytes");
    check(!first.statistics.vm_live_blocks_after_close &&
          !repeated.statistics.vm_live_blocks_after_close,
          "locale invocations close all retained Lua allocations");

    // Emit valid geometry first: every incompatible coercion must invalidate
    // the entire invocation rather than return the preceding partial path.
    for (const char *coercion : {
            "local x=(1.5)..''",
            "for i='1.5',2.5,0.5 do local x=i end",
            "for i=0,'1,5',0.5 do local x=i end",
            "local x='1.5'+0",
            "local x='1,5'+0"}) {
        const auto source=std::string("function generate(ctx,out) out:point(0,0) out:point(1,1) ")+coercion+" end";
        const auto result=runtime.execute(source,context);
        check(!result.ok(),"implicit string/number coercion is rejected in every locale");
        check(result.points.empty() && !result.statistics.vm_live_blocks_after_close,
              "coercion rejection clears geometry and frees the VM");
    }
    return probe;
}
} // namespace

int main()
{
    try {
#ifdef _WIN32
        const std::vector<const char *> candidates={"C","de-DE","en-US"};
#else
        const std::vector<const char *> candidates={"C","de_DE.UTF-8","en_US.UTF-8"};
#endif
        const std::string original_decimal=std::localeconv()->decimal_point;
        const int original_collation=std::strcoll("a","B");
        unsigned available=0,comma=0,collated=0;
        const char *different=nullptr;
        for(const char *name:candidates) {
            const auto result=exercise(name);
            if(!result.available) {
                std::printf("Locale fixture unavailable: %s\n",name);
                continue;
            }
            ++available;
            comma+=result.comma_decimal;
            collated+=result.nonbyte_collation;
            if(result.comma_decimal && result.nonbyte_collation) different=name;
            std::printf("Locale fixture %s: decimal_variation=%d collation_variation=%d passed\n",
                        name,int(result.comma_decimal),int(result.nonbyte_collation));
            check(original_decimal==std::localeconv()->decimal_point &&
                  original_collation==std::strcoll("a","B"),
                  "locale test restores its caller's thread locale");
        }
        check(available>=1,"C locale fixture is available");
#ifdef PLANEPATH_REQUIRE_LOCALE_VARIATION
        check(comma>0 && collated>0,
              "qualification requires actual decimal and collation variation, not only C locale");
#endif
        if(different) {
            std::atomic<unsigned> failures{0};
            std::vector<std::thread> workers;
            for(const char *name:{"C",different})
                workers.emplace_back([&failures,name] {
                    try {
                        for(unsigned i=0;i<8;++i)
                            if(!exercise(name).available) ++failures;
                    } catch(...) { ++failures; }
                });
            for(auto &worker:workers) worker.join();
            check(failures==0,"concurrent workers with different locales reproduce the same path");
            check(original_decimal==std::localeconv()->decimal_point &&
                  original_collation==std::strcoll("a","B"),
                  "worker locale fixtures do not modify the parent thread");
        }
        std::printf("PlanePath pp2 locale policy: %u assertions; %u locales, %u decimal variations, %u collation variations\n",
                    checks.load(),available,comma,collated);
        return 0;
    } catch(const std::exception &error) {
        std::fprintf(stderr,"PlanePath locale policy failed after %u assertions: %s\n",
                     checks.load(),error.what());
        return 1;
    }
}

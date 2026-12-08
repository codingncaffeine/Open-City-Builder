// platform::Hook<"Struct::member", Signature>: a std::function member of a ...Services struct that reports through
// SC4_UNWIRED (platform/Unwired.h) whenever the game asks it while it is empty. The ...Services structs are the hosts'
// answers to calls the original makes directly; their callers keep a quiet fallback (`hook ? hook() : 0`), so an empty
// hook used to show nowhere. Testing the hook (`if (hook)`, `!hook`) on an empty hook counts as a hit, and so does a call;
// isSet() asks without reporting, for set-up code that only fills a hook another host has not filled.
#pragma once
#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>

#include "platform/Unwired.h"

namespace platform {

template <std::size_t N>
struct HookName {
    char value[N]{};
    constexpr HookName(const char (&text)[N]) {
        for (std::size_t i = 0; i < N; ++i) value[i] = text[i];
    }
};

template <HookName Name, class Signature>
class Hook;

template <HookName Name, class R, class... Args>
class Hook<Name, R(Args...)> {
public:
    using Function = std::function<R(Args...)>;

    Hook() = default;
    Hook(std::nullptr_t) {}
    template <class F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, Hook> && std::is_constructible_v<Function, F>)
    Hook(F&& f) : function_(std::forward<F>(f)) {}

    Hook& operator=(std::nullptr_t) { function_ = nullptr; return *this; }
    template <class F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, Hook> && std::is_constructible_v<Function, F>)
    Hook& operator=(F&& f) { function_ = std::forward<F>(f); return *this; }

    explicit operator bool() const {
        if (function_) return true;
        Report();
        return false;
    }
    R operator()(Args... args) const {
        if (!function_) Report();
        return function_(std::forward<Args>(args)...);
    }
    bool isSet() const { return static_cast<bool>(function_); }
    const Function& function() const { return function_; }

private:
    static void Report() {
        static UnwiredSite site{Name.value, "empty hook", 0};
        ReportUnwired(site);
    }
    Function function_;
};

}  // namespace platform

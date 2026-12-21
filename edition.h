#pragma once
namespace edition {
enum class Tier { Free, Pro };
struct Policy {
    Tier tier;
    const wchar_t* label;
    bool activationEnabled;
};
// Informational only. All existing features remain available without activation.
inline constexpr Policy current{Tier::Free, L"Free", false};
}

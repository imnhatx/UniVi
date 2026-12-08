#pragma once

#include <windows.h>

#include <cstdint>

namespace univni::readiness {

enum class InputState {
    Pending,
    Text,
    Password,
};

struct FocusTarget {
    HWND foreground = nullptr;
    HWND focus = nullptr;
    bool nativeTextKnown = false;
    bool nativePassword = false;
};

struct FocusUpdate {
    bool invalidated = false;
    bool requestAccessibility = false;
    std::uint64_t generation = 0;
};

struct FocusSnapshot {
    HWND foreground = nullptr;
    HWND focus = nullptr;
    std::uint64_t generation = 0;
    InputState state = InputState::Password;
};

// Owned by the UI thread. Accessibility requests only start when the physical
// focus changes, a relevant logical-focus event invalidates the same HWND, or
// a native password state changes. Unknown fields remain blocked.
class FocusGate {
public:
    FocusUpdate Observe(const FocusTarget& target, bool logicalFocusEvent);
    bool Apply(std::uint64_t generation, HWND foreground, HWND focus,
               bool password);
    bool TextInputAllowed() const noexcept;
    const FocusSnapshot& Current() const noexcept;

private:
    FocusSnapshot current_{};
    FocusTarget target_{};
    bool initialized_ = false;
};

bool IsRelevantFocusObject(LONG object_id) noexcept;
bool IsRelevantFocusWindow(HWND event_window, HWND foreground,
                           HWND event_root) noexcept;

}  // namespace univni::readiness

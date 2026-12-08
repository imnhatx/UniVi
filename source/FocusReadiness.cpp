#include "FocusReadiness.h"

namespace univni::readiness {

FocusUpdate FocusGate::Observe(const FocusTarget& target,
                               bool logicalFocusEvent) {
    const bool changed =
        !initialized_ || target.foreground != target_.foreground ||
        target.focus != target_.focus ||
        target.nativeTextKnown != target_.nativeTextKnown ||
        target.nativePassword != target_.nativePassword || logicalFocusEvent;
    if (!changed) {
        return {};
    }

    initialized_ = true;
    target_ = target;
    ++current_.generation;
    current_.foreground = target.foreground;
    current_.focus = target.focus;
    current_.state =
        !target.nativeTextKnown
            ? InputState::Pending
            : (target.nativePassword ? InputState::Password
                                     : InputState::Text);
    return FocusUpdate{true, !target.nativeTextKnown,
                       current_.generation};
}

bool FocusGate::Apply(std::uint64_t generation, HWND foreground, HWND focus,
                      bool password) {
    if (generation != current_.generation ||
        foreground != current_.foreground || focus != current_.focus) {
        return false;
    }
    current_.state =
        password ? InputState::Password : InputState::Text;
    return true;
}

bool FocusGate::TextInputAllowed() const noexcept {
    return current_.state == InputState::Text;
}

const FocusSnapshot& FocusGate::Current() const noexcept {
    return current_;
}

bool IsRelevantFocusObject(LONG object_id) noexcept {
    return object_id == OBJID_CLIENT || object_id == OBJID_WINDOW;
}

bool IsRelevantFocusWindow(HWND event_window, HWND foreground,
                           HWND event_root) noexcept {
    return foreground != nullptr &&
           (event_window == foreground || event_root == foreground);
}

}  // namespace univni::readiness

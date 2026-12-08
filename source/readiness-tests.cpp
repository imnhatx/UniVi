#include "FocusReadiness.h"

#include <iostream>

namespace {

using univni::readiness::FocusGate;
using univni::readiness::FocusTarget;
using univni::readiness::InputState;

int failures = 0;

void Expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

FocusTarget Target(bool native_text, bool native_password = false) {
    return FocusTarget{reinterpret_cast<HWND>(1),
                       reinterpret_cast<HWND>(2), native_text,
                       native_password};
}

void TestNativeTextIsReadyWithoutUia() {
    FocusGate gate;
    const auto update = gate.Observe(Target(true), false);
    Expect(update.invalidated, "first native focus invalidates old state");
    Expect(!update.requestAccessibility,
           "native text does not request accessibility");
    Expect(gate.TextInputAllowed(), "native text input is immediately ready");
    Expect(gate.Current().state == InputState::Text,
           "native text state is explicit");
}

void TestNativePasswordStaysProtected() {
    FocusGate gate;
    const auto update = gate.Observe(Target(true, true), false);
    Expect(!update.requestAccessibility,
           "native password does not wait for accessibility");
    Expect(!gate.TextInputAllowed(), "native password blocks composition");
    Expect(gate.Current().state == InputState::Password,
           "native password state is preserved");
}

void TestSlowProviderKeepsUnknownFieldClosed() {
    FocusGate gate;
    const auto update = gate.Observe(Target(false), false);
    Expect(update.requestAccessibility,
           "unknown editor field requests accessibility");
    Expect(!gate.TextInputAllowed(),
           "unknown field blocks input while UIA is pending");
    Expect(gate.Current().state == InputState::Pending,
           "pending UIA state is not guessed as text");

    const auto timed = gate.Observe(Target(false), false);
    Expect(!timed.invalidated,
           "periodic timer does not restart an unchanged pending request");
    const auto target = Target(false);
    Expect(gate.Apply(update.generation, target.foreground, target.focus,
                      false),
           "current asynchronous UIA text result is accepted");
    Expect(gate.TextInputAllowed(),
           "non-password UIA result makes input ready");
}

void TestAccessibilityPasswordStaysProtected() {
    FocusGate gate;
    const auto update = gate.Observe(Target(false), false);
    const auto target = Target(false);
    Expect(gate.Apply(update.generation, target.foreground, target.focus,
                      true),
           "current UIA password result is accepted");
    Expect(!gate.TextInputAllowed(),
           "UIA password field remains protected");
    Expect(gate.Current().state == InputState::Password,
           "UIA password state is explicit");
}

void TestFailedProviderRecoversOnFreshFocusEvent() {
    FocusGate gate;
    const auto failed = gate.Observe(Target(false), false);
    // A failed probe is represented by not applying its result.
    Expect(!gate.TextInputAllowed(),
           "failed provider keeps unknown field protected");

    const auto retry = gate.Observe(Target(false), true);
    Expect(retry.invalidated && retry.generation != failed.generation,
           "fresh logical focus creates a retry generation");
    const auto target = Target(false);
    Expect(!gate.Apply(failed.generation, target.foreground, target.focus,
                       false),
           "late result from failed generation is rejected");
    Expect(!gate.TextInputAllowed(),
           "late failed result cannot open the retry gate");
    Expect(gate.Apply(retry.generation, target.foreground, target.focus,
                      false),
           "fresh recovery result is accepted");
    Expect(gate.TextInputAllowed(), "recovered provider enables text input");
}

void TestSameHwndLogicalFocusRejectsAbaResult() {
    FocusGate gate;
    const auto first = gate.Observe(Target(false), true);
    const auto second = gate.Observe(Target(false), true);
    const auto third = gate.Observe(Target(false), true);
    Expect(first.generation != second.generation &&
               second.generation != third.generation,
           "same-HWND logical focus changes create distinct generations");
    const auto target = Target(false);
    Expect(!gate.Apply(first.generation, target.foreground, target.focus,
                       false),
           "A-to-B-to-A rejects the original same-HWND result");
    Expect(!gate.TextInputAllowed(),
           "A-to-B-to-A remains pending until the fresh result");
    Expect(gate.Apply(third.generation, target.foreground, target.focus,
                      false),
           "fresh A result is accepted");
}

void TestNativeRefreshRejectsOlderUiaResult() {
    FocusGate gate;
    const auto uia = gate.Observe(Target(false), false);
    const auto native = gate.Observe(Target(true, true), true);
    const auto uia_target = Target(false);
    Expect(native.invalidated && !native.requestAccessibility,
           "native password refresh supersedes pending UIA");
    Expect(!gate.Apply(uia.generation, uia_target.foreground,
                       uia_target.focus, false),
           "older UIA text result cannot override native password");
    Expect(!gate.TextInputAllowed(),
           "native password remains protected after stale UIA result");
    Expect(gate.Current().state == InputState::Password,
           "native password owns the final state");
}

void TestFocusEventFiltering() {
    using univni::readiness::IsRelevantFocusObject;
    using univni::readiness::IsRelevantFocusWindow;
    Expect(IsRelevantFocusObject(OBJID_CLIENT),
           "OBJID_CLIENT is a relevant logical focus object");
    Expect(IsRelevantFocusObject(OBJID_WINDOW),
           "OBJID_WINDOW is a relevant physical focus object");
    Expect(!IsRelevantFocusObject(OBJID_CARET),
           "caret events do not invalidate the input gate");
    const auto foreground = reinterpret_cast<HWND>(10);
    Expect(IsRelevantFocusWindow(reinterpret_cast<HWND>(11), foreground,
                                 foreground),
           "child focus in the foreground root is relevant");
    Expect(!IsRelevantFocusWindow(reinterpret_cast<HWND>(11), foreground,
                                  reinterpret_cast<HWND>(12)),
           "background focus is ignored");
}

}  // namespace

int main() {
    TestNativeTextIsReadyWithoutUia();
    TestNativePasswordStaysProtected();
    TestSlowProviderKeepsUnknownFieldClosed();
    TestAccessibilityPasswordStaysProtected();
    TestFailedProviderRecoversOnFreshFocusEvent();
    TestSameHwndLogicalFocusRejectsAbaResult();
    TestNativeRefreshRejectsOlderUiaResult();
    TestFocusEventFiltering();
    if (failures == 0) {
        std::cout << "All focus readiness tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}

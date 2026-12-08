#include "RemoteInputBackend.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace {

using univni::remoteinput::BackendStatus;
using univni::remoteinput::ConfigStage;
using univni::remoteinput::ForegroundClass;
using univni::remoteinput::ForegroundIdentity;
using univni::remoteinput::InputRoute;
using univni::remoteinput::KeyEvent;
using univni::remoteinput::ManualKeyScope;
using univni::remoteinput::RegistryBackend;
using univni::remoteinput::RemoteInputBackend;

int failures = 0;

void Expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

ForegroundIdentity Identity(const wchar_t* name, const wchar_t* window_class,
                            const wchar_t* path, std::uintptr_t window_id) {
    ForegroundIdentity identity;
    identity.window = reinterpret_cast<HWND>(window_id);
    identity.process_id = static_cast<DWORD>(1000 + window_id);
    identity.process_name = name ? name : L"";
    identity.window_class = window_class ? window_class : L"";
    identity.process_path = path ? path : L"";
    identity.process_known = !identity.process_name.empty();
    identity.window_class_known = !identity.window_class.empty();
    return identity;
}

KeyEvent Key(UINT virtual_key = 'A', DWORD flags = 0) {
    return KeyEvent{virtual_key, 0, flags, 0};
}

class FakeRegistry final : public RegistryBackend {
public:
    LONG ReadMultiString(std::vector<std::wstring>& output) override {
        ++read_calls;
        if (read_error != ERROR_SUCCESS) {
            return read_error;
        }
        output = values;
        return ERROR_SUCCESS;
    }

    LONG WriteMultiString(const std::vector<std::wstring>& input) override {
        ++write_calls;
        if (write_error != ERROR_SUCCESS) {
            return write_error;
        }
        values = input;
        return ERROR_SUCCESS;
    }

    std::vector<std::wstring> values;
    LONG read_error = ERROR_SUCCESS;
    LONG write_error = ERROR_SUCCESS;
    int read_calls = 0;
    int write_calls = 0;
};

void TestLoadAndGateOnCachedTarget() {
    FakeRegistry registry;
    registry.values = {L"name:customviewer.exe=1"};
    RemoteInputBackend backend;
    Expect(backend.LoadInitial(registry).ok(),
           "initial configuration loads from the injected backend");

    const ForegroundIdentity custom =
        Identity(L"CustomViewer.exe", L"Viewer",
                 L"C:\\Apps\\CustomViewer.exe", 1);
    const auto decision = backend.ObserveForeground(custom);
    Expect(decision.bypass, "configured custom viewer enables raw routing");
    Expect(backend.Gate(custom.window, Key()).decision.route ==
               InputRoute::PassRaw,
           "backend gate passes physical keys raw for configured viewer");
    Expect(backend.target_matches(custom.window),
           "backend caches the observed foreground window");
}

void TestForegroundMismatchPassesRawWithoutCapture() {
    RemoteInputBackend backend;
    const ForegroundIdentity first =
        Identity(L"local.exe", L"Local", L"C:\\Apps\\local.exe", 2);
    backend.ObserveForeground(first);
    const auto mismatch = backend.Gate(
        reinterpret_cast<HWND>(3), Key());
    Expect(mismatch.needs_foreground_refresh,
           "foreground mismatch requests a message-thread refresh");
    Expect(mismatch.decision.route == InputRoute::PassRaw,
           "foreground mismatch conservatively passes the raw key");
    Expect(mismatch.decision.reset_composition,
           "foreground mismatch resets stale composition");
}

void TestUncachedGateFailsClosedToCompose() {
    RemoteInputBackend backend;
    const auto result =
        backend.Gate(reinterpret_cast<HWND>(4), Key());
    Expect(!result.needs_foreground_refresh,
           "no cached target does not enter the mismatch path");
    Expect(result.decision.route == InputRoute::Compose,
           "uninitialized policy keeps the current composition path");
}

void TestUniPcSameWindowRemoteFocus() {
    constexpr wchar_t property[] = L"UniPC.RemoteKeyboardActive";
    const HWND window = CreateWindowExW(0, L"STATIC", L"UniPC fixture",
        WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
    Expect(window != nullptr, "create a window for the remote focus property");
    if (!window) return;

    FakeRegistry registry;
    RemoteInputBackend backend;
    backend.LoadInitial(registry);
    auto launcher = Identity(L"UniPC.exe", L"Launcher", L"C:\\Apps\\UniPC.exe", 10);
    launcher.window = window;
    backend.ObserveForeground(launcher);
    Expect(backend.Gate(window, Key()).decision.route == InputRoute::Compose,
           "UniPC without remote focus composes locally");

    const HANDLE marker = reinterpret_cast<HANDLE>(1);
    Expect(SetPropW(window, property, marker), "publish the remote focus property");
    const auto enter = backend.Gate(window, Key()).decision;
    Expect(enter.route == InputRoute::PassRaw && enter.reset_composition,
           "remote focus in the same window passes raw and resets");
    const auto stay = backend.Gate(window, Key()).decision;
    Expect(stay.route == InputRoute::PassRaw && !stay.reset_composition,
           "subsequent remote keys pass raw without another reset");
    Expect(backend.Gate(window, Key(VK_PACKET)).decision.route == InputRoute::PassUnicode,
           "remote focus preserves the Unicode packet route");

    const auto local = Identity(L"local.exe", L"Local", L"C:\\Apps\\local.exe", 11);
    backend.ObserveForeground(local);
    Expect(backend.Gate(local.window, Key()).decision.route == InputRoute::Compose,
           "the UniPC marker does not apply to another foreground window");
    backend.ObserveForeground(launcher);
    Expect(backend.Gate(window, Key()).decision.route == InputRoute::PassRaw,
           "return to the marked window passes raw again");
    Expect(RemovePropW(window, property) == marker, "clear the remote focus property");
    const auto leave = backend.Gate(window, Key()).decision;
    Expect(leave.route == InputRoute::Compose && leave.reset_composition,
           "moving to a local field in the same window composes and resets");
    Expect(!backend.Gate(window, Key()).decision.reset_composition,
           "subsequent local keys keep the current composition");

    registry.values = {L"name:unipc.exe=0"};
    backend.Reload(registry);
    Expect(SetPropW(window, property, marker), "republish the remote focus property");
    Expect(backend.Gate(window, Key()).decision.route == InputRoute::Compose,
           "an explicit compose override takes precedence over the marker");
    RemovePropW(window, property);
    DestroyWindow(window);
}

void TestHostAndUnicodeRulesThroughBackend() {
    FakeRegistry registry;
    registry.values = {L"name:skypc-host.exe=1"};
    RemoteInputBackend backend;
    backend.LoadInitial(registry);
    const ForegroundIdentity host =
        Identity(L"skypc-host.exe", L"Host",
                 L"C:\\Program Files\\skyPC\\bin\\skypc-host.exe", 5);
    const auto host_decision = backend.ObserveForeground(host);
    Expect(host_decision.classification == ForegroundClass::HostService,
           "backend preserves the host-service guard");
    Expect(backend.Gate(host.window, Key()).decision.route ==
               InputRoute::Compose,
           "host service remains on destination composition");

    const auto packet =
        backend.Gate(host.window, Key(VK_PACKET, LLKHF_INJECTED)).decision;
    Expect(packet.route == InputRoute::PassUnicode,
           "VK_PACKET passes through instead of being composed again");
    Expect(packet.reset_composition,
           "VK_PACKET clears stale composition");
}

void TestReloadFailureFailsClosed() {
    FakeRegistry registry;
    registry.values = {L"name:viewer.exe=1"};
    RemoteInputBackend backend;
    backend.LoadInitial(registry);
    const ForegroundIdentity viewer =
        Identity(L"viewer.exe", L"Viewer", L"C:\\Apps\\viewer.exe", 6);
    Expect(backend.ObserveForeground(viewer).bypass,
           "initial viewer override is active");

    registry.read_error = ERROR_ACCESS_DENIED;
    const auto reloaded = backend.Reload(registry);
    Expect(!reloaded.ok() && reloaded.stage == ConfigStage::Read &&
               reloaded.code == ERROR_ACCESS_DENIED,
           "reload reports a stable read failure");
    const auto decision = backend.ObserveForeground(viewer);
    Expect(!decision.bypass, "reload failure clears all bypass overrides");
    Expect(backend.Gate(viewer.window, Key()).decision.route ==
               InputRoute::Compose,
           "reload failure falls back to composition");
}

void TestToggleProcessOverrideAndStatus() {
    FakeRegistry registry;
    RemoteInputBackend backend;
    backend.LoadInitial(registry);
    const ForegroundIdentity viewer =
        Identity(L"Viewer.exe", L"Viewer", L"C:\\Apps\\viewer.exe", 7);
    backend.ObserveForeground(viewer);

    const auto enabled = backend.ToggleManualOverride(
        registry, viewer, ManualKeyScope::ProcessName);
    Expect(enabled.config.ok() && enabled.enabled,
           "first process toggle enables give-keys-to-app");
    Expect(enabled.foreground.bypass,
           "toggle reconfigures the current foreground immediately");
    const BackendStatus on = backend.QueryStatus();
    Expect(on.override_configured && on.override_bypass,
           "status reports the enabled process override");
    Expect(on.classification == ForegroundClass::ManualOverride && on.bypass,
           "status reports classification and effective bypass");
    Expect(std::find(registry.values.begin(), registry.values.end(),
                     L"name:viewer.exe=1") != registry.values.end(),
           "process toggle writes only to the fake registry");

    const auto disabled = backend.ToggleManualOverride(
        registry, viewer, ManualKeyScope::ProcessName);
    Expect(disabled.config.ok() && !disabled.enabled,
           "second process toggle disables the override");
    Expect(!disabled.foreground.bypass,
           "disabled override restores local composition");
    Expect(registry.write_calls == 2,
           "toggle operations use the injected registry backend only");
}

void TestToggleExactPathOverride() {
    FakeRegistry registry;
    RemoteInputBackend backend;
    backend.LoadInitial(registry);
    const ForegroundIdentity viewer =
        Identity(L"viewer.exe", L"Viewer", L"C:\\Tools\\viewer.exe", 8);
    backend.ObserveForeground(viewer);

    const auto result = backend.ToggleManualOverride(
        registry, viewer, ManualKeyScope::ExecutablePath);
    Expect(result.config.ok() && result.enabled,
           "current-foreground path toggle succeeds through fake registry");
    Expect(std::find(registry.values.begin(), registry.values.end(),
                     L"path:c:\\tools\\viewer.exe=1") !=
               registry.values.end(),
           "exact executable path token is normalized and written");
}

}  // namespace

int main() {
    TestLoadAndGateOnCachedTarget();
    TestForegroundMismatchPassesRawWithoutCapture();
    TestUncachedGateFailsClosedToCompose();
    TestUniPcSameWindowRemoteFocus();
    TestHostAndUnicodeRulesThroughBackend();
    TestReloadFailureFailsClosed();
    TestToggleProcessOverrideAndStatus();
    TestToggleExactPathOverride();

    if (failures == 0) {
        std::cout << "All remote input backend integration tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}

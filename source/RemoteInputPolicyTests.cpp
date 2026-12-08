#include "RemoteInputPolicy.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace {

using univni::remoteinput::ConfigResult;
using univni::remoteinput::ConfigStage;
using univni::remoteinput::ForegroundClass;
using univni::remoteinput::ForegroundIdentity;
using univni::remoteinput::InputRoute;
using univni::remoteinput::KeyEvent;
using univni::remoteinput::ManualKeyScope;
using univni::remoteinput::ManualOverride;
using univni::remoteinput::PolicyConfig;
using univni::remoteinput::PolicyEngine;
using univni::remoteinput::RegistryBackend;

int failures = 0;

void Expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

ForegroundIdentity Identity(const wchar_t* name, const wchar_t* window_class,
                            const wchar_t* path, std::uintptr_t window_id,
                            DWORD process_id) {
    ForegroundIdentity identity;
    identity.window = reinterpret_cast<HWND>(window_id);
    identity.process_id = process_id;
    identity.process_name = name ? name : L"";
    identity.window_class = window_class ? window_class : L"";
    identity.process_path = path ? path : L"";
    identity.process_known = !identity.process_name.empty();
    identity.window_class_known = !identity.window_class.empty();
    return identity;
}

KeyEvent Key(UINT virtual_key = 'A', DWORD flags = 0,
             ULONG_PTR extra_info = 0) {
    return KeyEvent{virtual_key, 0, flags, extra_info};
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

void TestKnownViewerPassesRawAndLocalComposes() {
    PolicyEngine policy;
    const ForegroundIdentity viewer = Identity(
        L"MSTSC.EXE", L"TscShellContainerClass",
        L"C:\\Windows\\System32\\mstsc.exe", 1, 101);
    const auto entered = policy.ObserveForeground(viewer);
    Expect(entered.classification == ForegroundClass::KnownViewer,
           "verified mstsc session window is a known viewer");
    Expect(entered.bypass, "known viewer enables raw-key bypass");
    Expect(entered.reset_composition,
           "viewer entry requests composition reset");
    Expect(policy.Gate(Key()).route == InputRoute::PassRaw,
           "viewer physical key passes through raw");

    const ForegroundIdentity local = Identity(
        L"notepad.exe", L"Notepad", L"C:\\Windows\\notepad.exe", 2, 102);
    const auto exited = policy.ObserveForeground(local);
    Expect(exited.classification == ForegroundClass::Local,
           "ordinary application remains local");
    Expect(!exited.bypass, "ordinary application composes");
    Expect(exited.reset_composition,
           "viewer exit requests composition reset");
    Expect(policy.Gate(Key()).route == InputRoute::Compose,
           "ordinary application uses UniVNI composition");
}

void TestMstscSettingsDoesNotAutoBypass() {
    PolicyEngine policy;
    const auto decision = policy.ObserveForeground(Identity(
        L"mstsc.exe", L"#32770", L"C:\\Windows\\System32\\mstsc.exe", 3,
        103));
    Expect(decision.classification ==
               ForegroundClass::KnownViewerUnverified,
           "mstsc settings dialog is only a client hint");
    Expect(!decision.bypass, "mstsc settings dialog does not auto-bypass");
    Expect(policy.Gate(Key()).route == InputRoute::Compose,
           "mstsc settings dialog still composes");
}

void TestManualDisableOverridesKnownViewer() {
    PolicyConfig config;
    config.overrides.push_back(ManualOverride{
        ManualKeyScope::ProcessName, L"MSTSC.EXE", false});
    PolicyEngine policy(config);
    const auto decision = policy.ObserveForeground(Identity(
        L"mstsc.exe", L"TscShellContainerClass",
        L"C:\\Windows\\System32\\mstsc.exe", 16, 116));
    Expect(decision.classification == ForegroundClass::ManualOverride,
           "manual disable overrides the built-in viewer rule");
    Expect(!decision.bypass,
           "manual disable keeps mstsc on destination IME composition");
    Expect(policy.Gate(Key()).route == InputRoute::Compose,
           "manually disabled viewer composes instead of passing raw");
}

void TestInjectedRawKeyStillComposes() {
    PolicyEngine policy;
    policy.ObserveForeground(Identity(
        L"notepad.exe", L"Notepad", L"C:\\Windows\\notepad.exe", 4, 104));
    const auto decision = policy.Gate(Key('A', LLKHF_INJECTED));
    Expect(decision.route == InputRoute::Compose,
           "injected raw key in local app still composes");
    Expect(!decision.viewer_bypass,
           "injected flag does not enable viewer bypass");
}

void TestUnicodePacketDoesNotDoubleCompose() {
    PolicyEngine policy;
    policy.ObserveForeground(Identity(
        L"notepad.exe", L"Notepad", L"C:\\Windows\\notepad.exe", 5, 105));
    const auto decision = policy.Gate(Key(VK_PACKET, LLKHF_INJECTED));
    Expect(decision.route == InputRoute::PassUnicode,
           "VK_PACKET is passed without composition");
    Expect(decision.reset_composition,
           "VK_PACKET clears stale composition state");
}

void TestHostServiceCannotBeBypassed() {
    PolicyConfig config;
    config.overrides.push_back(
        ManualOverride{ManualKeyScope::ProcessName, L"skypc-host.exe", true});
    PolicyEngine policy(config);
    const auto decision = policy.ObserveForeground(Identity(
        L"SkyPC-HOST.EXE", L"TscShellContainerClass",
        L"C:\\Program Files\\skyPC\\bin\\skypc-host.exe", 6, 106));
    Expect(decision.classification == ForegroundClass::HostService,
           "host process takes precedence over manual override");
    Expect(!decision.bypass, "host process never enables raw bypass");
    Expect(policy.Gate(Key()).route == InputRoute::Compose,
           "inbound host input uses destination IME");
}

void TestUnknownCustomAppOverride() {
    PolicyConfig config;
    config.overrides.push_back(ManualOverride{
        ManualKeyScope::ProcessName, L"CUSTOMVIEWER.EXE", true});
    PolicyEngine policy(config);
    const ForegroundIdentity custom = Identity(
        L"CustomViewer.EXE", L"CustomViewerWindow",
        L"C:\\Tools\\CustomViewer.exe", 7, 107);

    const auto enabled = policy.ObserveForeground(custom);
    Expect(enabled.classification == ForegroundClass::ManualOverride,
           "custom viewer is classified by manual override");
    Expect(enabled.bypass, "manual process override enables bypass");
    Expect(policy.Gate(Key()).route == InputRoute::PassRaw,
           "manual custom viewer passes raw keys");

    const auto disabled = policy.Reconfigure(PolicyConfig{});
    Expect(disabled.classification == ForegroundClass::Local,
           "removing override returns custom viewer to local");
    Expect(!disabled.bypass, "removing override composes");
    Expect(disabled.reset_composition,
           "override removal requests composition reset");
    Expect(policy.Gate(Key()).route == InputRoute::Compose,
           "disabled custom viewer composes");
}

void TestResetOnlyOnViewerBoundaries() {
    PolicyEngine policy;
    const ForegroundIdentity local = Identity(
        L"notepad.exe", L"Notepad", L"C:\\Windows\\notepad.exe", 8, 108);
    const ForegroundIdentity viewer = Identity(
        L"mstsc.exe", L"TscShellContainerClass",
        L"C:\\Windows\\System32\\mstsc.exe", 9, 109);

    Expect(policy.ObserveForeground(local).reset_composition,
           "initial foreground establishes a reset boundary");
    Expect(policy.ObserveForeground(viewer).reset_composition,
           "entering viewer resets composition");
    Expect(!policy.ObserveForeground(viewer).reset_composition,
           "unchanged viewer does not reset on every poll");
    Expect(policy.ObserveForeground(local).reset_composition,
           "leaving viewer resets composition");
    Expect(!policy.ObserveForeground(local).reset_composition,
           "unchanged local target does not reset on every poll");
}

void TestSwitchDropsPreviousTargetState() {
    PolicyConfig config;
    config.overrides.push_back(ManualOverride{
        ManualKeyScope::ProcessName, L"viewer-a.exe", true});
    PolicyEngine policy(config);
    const ForegroundIdentity viewer_a = Identity(
        L"viewer-a.exe", L"ViewerA", L"C:\\Apps\\viewer-a.exe", 10, 110);
    const ForegroundIdentity local = Identity(
        L"notepad.exe", L"Notepad", L"C:\\Windows\\notepad.exe", 11, 111);

    const auto first = policy.ObserveForeground(viewer_a);
    const auto second = policy.ObserveForeground(local);
    const auto third = policy.ObserveForeground(viewer_a);
    Expect(first.generation < second.generation &&
               second.generation < third.generation,
           "each foreground switch creates a newer generation");
    Expect(second.reset_composition && third.reset_composition,
           "every switch resets stale composition state");
    Expect(policy.Gate(Key()).route == InputRoute::PassRaw,
           "returning to viewer re-applies only current target policy");
}

void TestPathOverrideIsExact() {
    PolicyConfig config;
    config.overrides.push_back(ManualOverride{
        ManualKeyScope::ExecutablePath,
        L"C:\\Program Files\\Remote\\Viewer.EXE", true});
    PolicyEngine policy(config);

    const auto matching = policy.ObserveForeground(Identity(
        L"viewer.exe", L"Viewer",
        L"c:/PROGRAM FILES/remote/viewer.exe", 12, 112));
    Expect(matching.classification == ForegroundClass::ManualOverride,
           "path override is case and separator insensitive");

    const auto different = policy.ObserveForeground(Identity(
        L"viewer.exe", L"Viewer", L"C:\\Other\\viewer.exe", 13, 113));
    Expect(different.classification == ForegroundClass::Local,
           "path override does not match a different executable path");
}

void TestConfigRegistryRoundTrip() {
    FakeRegistry registry;
    registry.values = {
        L"name:AnyDesk.EXE=1",
        L"path:C:/Program Files//SkyPC/./bin/../bin/SkyPC.EXE=0",
    };
    PolicyConfig config;
    const ConfigResult loaded =
        univni::remoteinput::LoadPolicyConfig(registry, config);
    Expect(loaded.ok(), "valid fake registry configuration loads");
    Expect(config.overrides.size() == 2,
           "valid configuration keeps two normalized overrides");
    Expect(config.overrides[0].value == L"anydesk.exe",
           "process override is normalized to lowercase basename");
    Expect(config.overrides[1].value ==
               L"c:\\program files\\skypc\\bin\\skypc.exe",
           "path override is normalized lexically");

    const ForegroundIdentity skypc = Identity(
        L"SkyPC.exe", L"SkyPC",
        L"C:\\Program Files\\skyPC\\bin\\skypc.exe", 14, 114);
    ConfigResult written = univni::remoteinput::SetManualOverride(
        registry, skypc, ManualKeyScope::ProcessName, true, config);

    Expect(written.ok(), "manual override writes through fake backend");
    Expect(registry.write_calls == 1,
           "configuration write stays in isolated test backend");
    Expect(std::find_if(
               config.overrides.begin(), config.overrides.end(),
               [](const ManualOverride& item) {
                   return item.scope == ManualKeyScope::ProcessName &&
                          item.value == L"skypc.exe" && item.bypass;
               }) != config.overrides.end(),
           "written configuration contains enabled SkyPC process key");
}

void TestMalformedConfigurationFailsClosed() {
    FakeRegistry registry;
    registry.values = {L"name:=1"};
    PolicyConfig config;
    const ConfigResult loaded =
        univni::remoteinput::LoadPolicyConfig(registry, config);
    Expect(!loaded.ok(), "malformed registry data is rejected");
    Expect(loaded.stage == ConfigStage::Parse,
           "malformed registry data is classified as parse failure");
    Expect(loaded.code == ERROR_INVALID_DATA,
           "malformed registry data reports invalid data");
    Expect(config.overrides.empty(),
           "malformed registry data cannot enable a bypass");
}

void TestNormalizationAndKnownHints() {
    Expect(univni::remoteinput::NormalizeProcessName(
               L"\"C:/Program Files/skyPC/bin/SkyPC.EXE\"") ==
               L"skypc.exe",
           "process normalization is exact and case-insensitive");
    Expect(univni::remoteinput::NormalizeExecutablePath(
               L"C:/Program Files//SkyPC/./bin/../bin/SkyPC.EXE") ==
               L"c:\\program files\\skypc\\bin\\skypc.exe",
           "path normalization removes redundant components");
    Expect(univni::remoteinput::IsKnownHostService(L"SKYPC-HOST.EXE"),
           "known host basename is case-insensitive");
    Expect(univni::remoteinput::IsKnownRemoteClientHint(L"RustDesk.exe"),
           "RustDesk is exposed as a known client hint");
    Expect(univni::remoteinput::IsKnownRemoteClientHint(L"msrdc.exe"),
           "Windows App client is exposed as a known client hint");
}

void TestSameWindowIdentityChangeResets() {
    PolicyEngine policy;
    auto identity = Identity(
        L"viewer.exe", L"Viewer", L"C:\\Apps\\viewer.exe", 15, 115);
    Expect(policy.ObserveForeground(identity).reset_composition,
           "initial metadata establishes a reset boundary");
    identity.process_name = L"different.exe";
    identity.process_path = L"C:\\Apps\\different.exe";
    const auto changed = policy.ObserveForeground(identity);
    Expect(changed.reset_composition,
           "pid-stable metadata change still resets composition");
}

}  // namespace

int main() {
    TestKnownViewerPassesRawAndLocalComposes();
    TestMstscSettingsDoesNotAutoBypass();
    TestManualDisableOverridesKnownViewer();
    TestInjectedRawKeyStillComposes();
    TestUnicodePacketDoesNotDoubleCompose();
    TestHostServiceCannotBeBypassed();
    TestUnknownCustomAppOverride();
    TestResetOnlyOnViewerBoundaries();
    TestSwitchDropsPreviousTargetState();
    TestPathOverrideIsExact();
    TestConfigRegistryRoundTrip();
    TestMalformedConfigurationFailsClosed();
    TestNormalizationAndKnownHints();
    TestSameWindowIdentityChangeResets();

    if (failures == 0) {
        std::cout << "All remote input policy tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}
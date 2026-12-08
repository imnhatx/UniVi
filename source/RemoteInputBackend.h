#pragma once

#include "RemoteInputPolicy.h"

#include <string>

namespace univni::remoteinput {

struct GateResult {
    KeyDecision decision{};
    bool needs_foreground_refresh = false;
};

struct BackendStatus {
    bool policy_initialized = false;
    HWND target_window = nullptr;
    ForegroundClass classification = ForegroundClass::Local;
    bool bypass = false;
    bool override_configured = false;
    ManualKeyScope override_scope = ManualKeyScope::ProcessName;
    std::wstring override_value;
    bool override_bypass = false;
    DWORD capture_error = ERROR_SUCCESS;
};

struct OverrideResult {
    ConfigResult config{};
    bool enabled = false;
    ForegroundDecision foreground{};
};

// Owns the long-lived policy engine used by the tray process. Foreground
// capture is restricted to the message/timer thread; Gate() is the only method
// intended for the keyboard hook and performs no process or UIA queries.
class RemoteInputBackend {
public:
    ConfigResult LoadInitial(RegistryBackend& registry);
    ConfigResult Reload(RegistryBackend& registry);

    ForegroundDecision ObserveForeground(const ForegroundIdentity& identity);
    ForegroundDecision RefreshForeground(HWND foreground);

    GateResult Gate(HWND foreground, const KeyEvent& event) noexcept;
    bool target_matches(HWND foreground) const noexcept;
    bool target_cached() const noexcept;
    HWND target_window() const noexcept;

    OverrideResult ToggleManualOverride(RegistryBackend& registry,
                                        const ForegroundIdentity& identity,
                                        ManualKeyScope scope);
    OverrideResult ToggleManualOverrideForCurrentForeground(
        RegistryBackend& registry, HWND foreground, ManualKeyScope scope);
    BackendStatus QueryStatus() const;

private:
    ConfigResult ApplyLoadedConfig(const PolicyConfig& config,
                                   ConfigResult load_result);
    OverrideResult ToggleForCurrentIdentity(RegistryBackend& registry,
                                            ManualKeyScope scope);

    PolicyConfig config_{};
    PolicyEngine policy_{};
    HWND target_window_ = nullptr;
    bool remote_keyboard_active_ = false;
    DWORD capture_error_ = ERROR_SUCCESS;
};

// Defined by main.cpp for the tray process. Future tray UI code can use this
// backend without owning the policy engine or touching registry from a hook.
RemoteInputBackend& AppRemoteInputBackend();

}  // namespace univni::remoteinput

#include "RemoteInputBackend.h"

namespace univni::remoteinput {

ConfigResult RemoteInputBackend::ApplyLoadedConfig(
    const PolicyConfig& loaded_config, ConfigResult load_result) {
    if (load_result.ok()) {
        config_ = loaded_config;
    } else {
        // Fail closed: an unreadable or malformed configuration never retains
        // an earlier bypass. The destination remains on normal composition.
        config_ = {};
    }
    policy_.Reconfigure(config_);
    return load_result;
}

ConfigResult RemoteInputBackend::LoadInitial(RegistryBackend& registry) {
    PolicyConfig loaded;
    const ConfigResult result = LoadPolicyConfig(registry, loaded);
    return ApplyLoadedConfig(loaded, result);
}

ConfigResult RemoteInputBackend::Reload(RegistryBackend& registry) {
    PolicyConfig loaded;
    const ConfigResult result = LoadPolicyConfig(registry, loaded);
    return ApplyLoadedConfig(loaded, result);
}

ForegroundDecision RemoteInputBackend::ObserveForeground(
    const ForegroundIdentity& identity) {
    target_window_ = identity.window;
    return policy_.ObserveForeground(identity);
}

ForegroundDecision RemoteInputBackend::RefreshForeground(HWND foreground) {
    const ForegroundCapture capture = CaptureForeground(foreground);
    capture_error_ = capture.error;
    return ObserveForeground(capture.identity);
}

GateResult RemoteInputBackend::Gate(HWND foreground,
                                    const KeyEvent& event) noexcept {
    if (target_window_ && foreground != target_window_) {
        // Metadata refresh must stay off the keyboard hook. Conservatively let
        // this key reach the actual foreground and ask the message thread to
        // classify it before the next key.
        return GateResult{KeyDecision{InputRoute::PassRaw, true, false}, true};
    }
    KeyDecision decision = policy_.Gate(event);
    const auto classification = policy_.current_class();
    const bool remote_keyboard_active = foreground &&
        classification != ForegroundClass::ManualOverride &&
        classification != ForegroundClass::HostService &&
        GetPropW(foreground, L"UniPC.RemoteKeyboardActive") != nullptr;
    decision.reset_composition |= remote_keyboard_active != remote_keyboard_active_;
    remote_keyboard_active_ = remote_keyboard_active;
    if (remote_keyboard_active) {
        if (decision.route == InputRoute::Compose) {
            decision.route = InputRoute::PassRaw;
        }
        decision.viewer_bypass = true;
    }
    return GateResult{decision, false};
}

bool RemoteInputBackend::target_matches(HWND foreground) const noexcept {
    return target_window_ == nullptr || target_window_ == foreground;
}

bool RemoteInputBackend::target_cached() const noexcept {
    return target_window_ != nullptr;
}

HWND RemoteInputBackend::target_window() const noexcept {
    return target_window_;
}

OverrideResult RemoteInputBackend::ToggleManualOverride(
    RegistryBackend& registry, const ForegroundIdentity& identity,
    ManualKeyScope scope) {
    OverrideResult result;
    result.foreground = ObserveForeground(identity);
    result.enabled = false;
    result.config =
        ConfigResult{ConfigStage::Write, ERROR_INVALID_PARAMETER};

    const std::optional<ManualOverride> current = policy_.current_override();
    const bool current_enabled =
        current && current->scope == scope && current->bypass;
    const bool next_enabled = !current_enabled;

    PolicyConfig updated;
    result.config =
        SetManualOverride(registry, identity, scope, next_enabled, updated);
    if (!result.config.ok()) {
        return result;
    }

    config_ = std::move(updated);
    result.foreground = policy_.Reconfigure(config_);
    result.enabled = next_enabled;
    return result;
}

OverrideResult RemoteInputBackend::ToggleManualOverrideForCurrentForeground(
    RegistryBackend& registry, HWND foreground, ManualKeyScope scope) {
    const ForegroundCapture capture = CaptureForeground(foreground);
    capture_error_ = capture.error;
    ObserveForeground(capture.identity);
    return ToggleForCurrentIdentity(registry, scope);
}

OverrideResult RemoteInputBackend::ToggleForCurrentIdentity(
    RegistryBackend& registry, ManualKeyScope scope) {
    return ToggleManualOverride(registry, policy_.current_identity(), scope);
}

BackendStatus RemoteInputBackend::QueryStatus() const {
    BackendStatus status;
    status.policy_initialized = policy_.initialized();
    status.target_window = target_window_;
    status.classification = policy_.current_class();
    const std::optional<ManualOverride> current = policy_.current_override();
    status.bypass =
        status.classification == ForegroundClass::KnownViewer ||
        (status.classification == ForegroundClass::ManualOverride &&
         current && current->bypass);
    if (current) {
        status.override_configured = true;
        status.override_scope = current->scope;
        status.override_value = current->value;
        status.override_bypass = current->bypass;
    }
    status.capture_error = capture_error_;
    return status;
}

}  // namespace univni::remoteinput

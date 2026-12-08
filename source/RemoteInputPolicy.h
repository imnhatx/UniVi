#pragma once

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace univni::remoteinput {

inline constexpr wchar_t kPolicySubkey[] =
    L"Software\\UniVNI\\RemoteInputPolicy";
inline constexpr wchar_t kManualOverridesValue[] = L"ManualOverrides";
inline constexpr ULONG_PTR kInjectionTag = 0x554e49564e49ULL;

enum class ManualKeyScope {
    ProcessName,
    ExecutablePath,
};

enum class InputRoute {
    Compose,
    PassRaw,
    PassUnicode,
};

enum class ForegroundClass {
    Local,
    KnownViewer,
    KnownViewerUnverified,
    ManualOverride,
    HostService,
};

enum class ConfigStage {
    None,
    Read,
    Parse,
    Write,
    Verify,
};

struct ForegroundIdentity {
    HWND window = nullptr;
    DWORD process_id = 0;
    std::wstring window_class;
    std::wstring process_name;
    std::wstring process_path;
    bool process_known = false;
    bool window_class_known = false;
};

struct KeyEvent {
    UINT virtual_key = 0;
    UINT scan_code = 0;
    DWORD flags = 0;
    ULONG_PTR extra_info = 0;
};

struct ManualOverride {
    ManualKeyScope scope = ManualKeyScope::ProcessName;
    std::wstring value;
    bool bypass = false;
};

struct PolicyConfig {
    std::vector<ManualOverride> overrides;
};

struct ForegroundDecision {
    ForegroundClass classification = ForegroundClass::Local;
    bool bypass = false;
    bool reset_composition = false;
    std::uint64_t generation = 0;
    bool process_known = false;
    bool window_class_known = false;
    std::wstring process_name;
};

struct KeyDecision {
    InputRoute route = InputRoute::Compose;
    bool reset_composition = false;
    bool viewer_bypass = false;
};

struct ConfigResult {
    ConfigStage stage = ConfigStage::None;
    DWORD code = ERROR_SUCCESS;

    bool ok() const noexcept {
        return stage == ConfigStage::None;
    }
};

class RegistryBackend {
public:
    virtual ~RegistryBackend() = default;
    virtual LONG ReadMultiString(std::vector<std::wstring>& values) = 0;
    virtual LONG WriteMultiString(const std::vector<std::wstring>& values) = 0;
};

RegistryBackend& WindowsRegistry();

std::wstring NormalizeProcessName(std::wstring_view input);
std::wstring NormalizeExecutablePath(std::wstring_view input);
std::wstring ProcessOverrideValue(const ForegroundIdentity& identity);
std::wstring PathOverrideValue(const ForegroundIdentity& identity);
std::wstring BuildOverrideToken(const ManualOverride& override_value);
bool IsKnownHostService(std::wstring_view process_name);
bool IsKnownRemoteClientHint(std::wstring_view process_name);

std::vector<std::wstring> SerializeManualOverrides(
    const PolicyConfig& config);
ConfigResult ParseManualOverrides(
    const std::vector<std::wstring>& tokens, PolicyConfig& config);
ConfigResult LoadPolicyConfig(RegistryBackend& registry, PolicyConfig& config);
ConfigResult SetManualOverride(RegistryBackend& registry,
                               const ForegroundIdentity& identity,
                               ManualKeyScope scope, bool bypass,
                               PolicyConfig& updated_config);

class PolicyEngine {
public:
    explicit PolicyEngine(PolicyConfig config = {});

    ForegroundDecision ObserveForeground(const ForegroundIdentity& identity);
    ForegroundDecision Reconfigure(PolicyConfig config);
    KeyDecision Gate(const KeyEvent& event) const noexcept;

    bool initialized() const noexcept;
    const ForegroundIdentity& current_identity() const noexcept;
    ForegroundClass current_class() const noexcept;
    std::optional<ManualOverride> current_override() const;
    std::uint64_t generation() const noexcept;

private:
    ForegroundDecision Classify(const ForegroundIdentity& identity) const;
    const ManualOverride* FindOverride(
        const ForegroundIdentity& identity) const;

    PolicyConfig config_;
    ForegroundIdentity current_{};
    ForegroundDecision decision_{};
    bool initialized_ = false;
    std::uint64_t generation_ = 0;
};

struct ForegroundCapture {
    ForegroundIdentity identity{};
    DWORD error = ERROR_SUCCESS;

    bool ok() const noexcept {
        return error == ERROR_SUCCESS;
    }
};

// Call only on foreground changes or a low-frequency fallback timer, never from
// WH_KEYBOARD_LL. This performs bounded Win32 metadata queries only.
ForegroundCapture CaptureForeground(HWND foreground);

}  // namespace univni::remoteinput

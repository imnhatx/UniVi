#include "RemoteInputPolicy.h"

#include <algorithm>
#include <cwctype>
#include <iterator>
#include <utility>

namespace univni::remoteinput {
namespace {

std::wstring_view Trim(std::wstring_view value) {
    while (!value.empty() && std::iswspace(value.front())) {
        value.remove_prefix(1);
    }
    while (!value.empty() && std::iswspace(value.back())) {
        value.remove_suffix(1);
    }
    return value;
}

std::wstring_view TrimAndUnquote(std::wstring_view value) {
    value = Trim(value);
    if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"') {
        value.remove_prefix(1);
        value.remove_suffix(1);
        value = Trim(value);
    }
    return value;
}

wchar_t LowerAscii(wchar_t value) {
    if (value >= L'A' && value <= L'Z') {
        return static_cast<wchar_t>(value - L'A' + L'a');
    }
    return value;
}

std::wstring Lower(std::wstring value) {
    for (wchar_t& character : value) {
        character = LowerAscii(character);
    }
    return value;
}

bool EqualsNoCase(std::wstring_view left, std::wstring_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (LowerAscii(left[index]) != LowerAscii(right[index])) {
            return false;
        }
    }
    return true;
}

bool StartsWithNoCase(std::wstring_view value, std::wstring_view prefix) {
    return value.size() >= prefix.size() &&
           EqualsNoCase(value.substr(0, prefix.size()), prefix);
}

bool EndsWithNoCase(std::wstring_view value, std::wstring_view suffix) {
    return value.size() >= suffix.size() &&
           EqualsNoCase(value.substr(value.size() - suffix.size()), suffix);
}

bool IsSeparator(wchar_t character) {
    return character == L'\\' || character == L'/';
}

std::wstring NormalizePolicyValue(ManualKeyScope scope,
                                  std::wstring_view value) {
    return scope == ManualKeyScope::ProcessName
               ? NormalizeProcessName(value)
               : NormalizeExecutablePath(value);
}

ManualOverride NormalizeOverride(const ManualOverride& input) {
    return ManualOverride{input.scope,
                          NormalizePolicyValue(input.scope, input.value),
                          input.bypass};
}

bool SameOverride(const ManualOverride& left, const ManualOverride& right) {
    return left.scope == right.scope &&
           EqualsNoCase(left.value, right.value);
}

PolicyConfig NormalizeConfig(const PolicyConfig& input) {
    PolicyConfig result;
    for (const ManualOverride& raw : input.overrides) {
        ManualOverride item = NormalizeOverride(raw);
        if (item.value.empty()) {
            continue;
        }
        auto found = std::find_if(
            result.overrides.begin(), result.overrides.end(),
            [&](const ManualOverride& existing) {
                return SameOverride(existing, item);
            });
        if (found == result.overrides.end()) {
            result.overrides.push_back(std::move(item));
        } else {
            found->bypass = item.bypass;
        }
    }
    return result;
}

bool ParseToken(std::wstring_view token, ManualOverride& result) {
    token = Trim(token);
    if (token.empty()) {
        return true;
    }

    ManualKeyScope scope;
    std::size_t prefix_length = 0;
    if (StartsWithNoCase(token, L"name:")) {
        scope = ManualKeyScope::ProcessName;
        prefix_length = 5;
    } else if (StartsWithNoCase(token, L"path:")) {
        scope = ManualKeyScope::ExecutablePath;
        prefix_length = 5;
    } else {
        return false;
    }

    const std::size_t equals = token.find_last_of(L'=');
    if (equals == std::wstring_view::npos || equals <= prefix_length) {
        return false;
    }
    const std::wstring_view flag = Trim(token.substr(equals + 1));
    if (flag != L"0" && flag != L"1") {
        return false;
    }

    std::wstring value = NormalizePolicyValue(
        scope, token.substr(prefix_length, equals - prefix_length));
    if (value.empty()) {
        return false;
    }
    result = ManualOverride{scope, std::move(value), flag == L"1"};
    return true;
}

class WindowsRegistryAccess final : public RegistryBackend {
public:
    LONG ReadMultiString(std::vector<std::wstring>& values) override {
        values.clear();
        DWORD bytes = 0;
        DWORD type = 0;
        LONG status = RegGetValueW(
            HKEY_CURRENT_USER, kPolicySubkey, kManualOverridesValue,
            RRF_RT_REG_MULTI_SZ, &type, nullptr, &bytes);
        if (status != ERROR_SUCCESS) {
            return status;
        }
        if (bytes < sizeof(wchar_t)) {
            return ERROR_SUCCESS;
        }

        std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
        DWORD capacity = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
        status = RegGetValueW(HKEY_CURRENT_USER, kPolicySubkey,
                              kManualOverridesValue, RRF_RT_REG_MULTI_SZ,
                              &type, buffer.data(), &capacity);
        if (status != ERROR_SUCCESS) {
            return status;
        }

        std::size_t index = 0;
        while (index < buffer.size() && buffer[index] != L'\0') {
            const std::size_t start = index;
            while (index < buffer.size() && buffer[index] != L'\0') {
                ++index;
            }
            values.emplace_back(buffer.data() + start, index - start);
            if (index < buffer.size()) {
                ++index;
            }
        }
        return ERROR_SUCCESS;
    }

    LONG WriteMultiString(const std::vector<std::wstring>& values) override {
        std::vector<wchar_t> data;
        if (values.empty()) {
            data.assign(2, L'\0');
        } else {
            for (const std::wstring& value : values) {
                data.insert(data.end(), value.begin(), value.end());
                data.push_back(L'\0');
            }
            data.push_back(L'\0');
        }
        const DWORD bytes =
            static_cast<DWORD>(data.size() * sizeof(wchar_t));
        HKEY key = nullptr;
        LONG status = RegCreateKeyExW(
            HKEY_CURRENT_USER, kPolicySubkey, 0, nullptr, 0, KEY_SET_VALUE,
            nullptr, &key, nullptr);
        if (status != ERROR_SUCCESS) {
            return status;
        }
        status = RegSetValueExW(
            key, kManualOverridesValue, 0, REG_MULTI_SZ,
            reinterpret_cast<const BYTE*>(data.data()), bytes);
        RegCloseKey(key);
        return status;
    }
};

bool SameIdentity(const ForegroundIdentity& left,
                  const ForegroundIdentity& right) {
    return left.window == right.window &&
           left.process_id == right.process_id &&
           EqualsNoCase(left.window_class, right.window_class) &&
           EqualsNoCase(left.process_name, right.process_name) &&
           EqualsNoCase(left.process_path, right.process_path);
}

}  // namespace

RegistryBackend& WindowsRegistry() {
    static WindowsRegistryAccess registry;
    return registry;
}

std::wstring NormalizeProcessName(std::wstring_view input) {
    std::wstring value(TrimAndUnquote(input));
    std::replace(value.begin(), value.end(), L'/', L'\\');
    const std::size_t last_separator = value.find_last_of(L"\\/");
    if (last_separator != std::wstring::npos) {
        value.erase(0, last_separator + 1);
    }
    return Lower(std::move(value));
}

std::wstring NormalizeExecutablePath(std::wstring_view input) {
    std::wstring value(TrimAndUnquote(input));
    if (value.empty()) {
        return {};
    }
    std::replace(value.begin(), value.end(), L'/', L'\\');

    if (StartsWithNoCase(value, L"\\\\?\\UNC\\")) {
        value = L"\\\\" + value.substr(8);
    } else if (StartsWithNoCase(value, L"\\\\?\\")) {
        value.erase(0, 4);
    }

    std::wstring prefix;
    std::size_t index = 0;
    if (value.size() >= 2 && value[0] == L'\\' && value[1] == L'\\') {
        prefix = L"\\\\";
        index = 2;
    } else if (value.size() >= 2 && value[1] == L':') {
        prefix.assign(1, LowerAscii(value[0]));
        prefix += L":\\";
        index = 2;
        while (index < value.size() && IsSeparator(value[index])) {
            ++index;
        }
    } else if (!value.empty() && IsSeparator(value[0])) {
        prefix = L"\\";
        index = 1;
        while (index < value.size() && IsSeparator(value[index])) {
            ++index;
        }
    }

    std::vector<std::wstring> components;
    while (index <= value.size()) {
        const std::size_t separator = value.find(L'\\', index);
        const std::size_t end =
            separator == std::wstring::npos ? value.size() : separator;
        std::wstring component = value.substr(index, end - index);
        if (!component.empty() && component != L".") {
            if (component == L"..") {
                if (!components.empty()) {
                    components.pop_back();
                }
            } else {
                components.push_back(std::move(component));
            }
        }
        if (separator == std::wstring::npos) {
            break;
        }
        index = separator + 1;
    }

    std::wstring result = prefix;
    for (std::size_t component_index = 0;
         component_index < components.size(); ++component_index) {
        if (!result.empty() && result.back() != L'\\') {
            result.push_back(L'\\');
        }
        result += components[component_index];
    }
    if (result.empty() && value.size() >= 2 && value[1] == L':') {
        result = Lower(value.substr(0, 2)) + L"\\";
    }
    return Lower(std::move(result));
}

std::wstring ProcessOverrideValue(const ForegroundIdentity& identity) {
    if (!identity.process_name.empty()) {
        return NormalizeProcessName(identity.process_name);
    }
    return NormalizeProcessName(identity.process_path);
}

std::wstring PathOverrideValue(const ForegroundIdentity& identity) {
    return NormalizeExecutablePath(identity.process_path);
}

std::wstring BuildOverrideToken(const ManualOverride& override_value) {
    const ManualOverride normalized = NormalizeOverride(override_value);
    if (normalized.value.empty()) {
        return {};
    }
    std::wstring token =
        normalized.scope == ManualKeyScope::ProcessName ? L"name:" : L"path:";
    token += normalized.value;
    token += normalized.bypass ? L"=1" : L"=0";
    return token;
}

bool IsKnownHostService(std::wstring_view process_name) {
    const std::wstring normalized = NormalizeProcessName(process_name);
    return normalized == L"skypc-host.exe";
}

bool IsKnownRemoteClientHint(std::wstring_view process_name) {
    const std::wstring normalized = NormalizeProcessName(process_name);
    return normalized == L"skypc.exe" || normalized == L"mstsc.exe" ||
           normalized == L"msrdc.exe" || normalized == L"anydesk.exe" ||
           normalized == L"teamviewer.exe" || normalized == L"rustdesk.exe";
}

std::vector<std::wstring> SerializeManualOverrides(
    const PolicyConfig& config) {
    std::vector<std::wstring> result;
    for (const ManualOverride& item : NormalizeConfig(config).overrides) {
        result.push_back(BuildOverrideToken(item));
    }
    std::sort(result.begin(), result.end());
    return result;
}

ConfigResult ParseManualOverrides(
    const std::vector<std::wstring>& tokens, PolicyConfig& config) {
    PolicyConfig parsed;
    for (const std::wstring& token : tokens) {
        if (Trim(token).empty()) {
            continue;
        }
        ManualOverride item;
        if (!ParseToken(token, item)) {
            config = {};
            return ConfigResult{ConfigStage::Parse, ERROR_INVALID_DATA};
        }
        parsed.overrides.push_back(std::move(item));
    }
    config = NormalizeConfig(parsed);
    return {};
}

ConfigResult LoadPolicyConfig(RegistryBackend& registry,
                              PolicyConfig& config) {
    std::vector<std::wstring> tokens;
    LONG status = registry.ReadMultiString(tokens);
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
        config = {};
        return {};
    }
    if (status != ERROR_SUCCESS) {
        config = {};
        return ConfigResult{ConfigStage::Read, static_cast<DWORD>(status)};
    }
    return ParseManualOverrides(tokens, config);
}

ConfigResult SetManualOverride(RegistryBackend& registry,
                               const ForegroundIdentity& identity,
                               ManualKeyScope scope, bool bypass,
                               PolicyConfig& updated_config) {
    PolicyConfig config;
    ConfigResult loaded = LoadPolicyConfig(registry, config);
    if (!loaded.ok()) {
        return loaded;
    }

    const std::wstring value =
        scope == ManualKeyScope::ProcessName ? ProcessOverrideValue(identity)
                                            : PathOverrideValue(identity);
    if (value.empty()) {
        return ConfigResult{ConfigStage::Write, ERROR_INVALID_PARAMETER};
    }

    ManualOverride item{scope, value, bypass};
    auto found = std::find_if(
        config.overrides.begin(), config.overrides.end(),
        [&](const ManualOverride& existing) {
            return SameOverride(existing, item);
        });
    if (found == config.overrides.end()) {
        config.overrides.push_back(item);
    } else {
        found->bypass = bypass;
    }

    const std::vector<std::wstring> serialized =
        SerializeManualOverrides(config);
    const LONG write_status = registry.WriteMultiString(serialized);
    if (write_status != ERROR_SUCCESS) {
        return ConfigResult{ConfigStage::Write,
                            static_cast<DWORD>(write_status)};
    }

    PolicyConfig verified;
    ConfigResult verify = LoadPolicyConfig(registry, verified);
    if (!verify.ok()) {
        return ConfigResult{ConfigStage::Verify, verify.code};
    }
    const bool present = std::any_of(
        verified.overrides.begin(), verified.overrides.end(),
        [&](const ManualOverride& existing) {
            return SameOverride(existing, item) &&
                   existing.bypass == item.bypass;
        });
    if (!present) {
        return ConfigResult{ConfigStage::Verify, ERROR_INVALID_DATA};
    }
    updated_config = std::move(verified);
    return {};
}

PolicyEngine::PolicyEngine(PolicyConfig config)
    : config_(NormalizeConfig(config)) {}

ForegroundDecision PolicyEngine::Classify(
    const ForegroundIdentity& identity) const {
    ForegroundDecision result;
    result.process_known = identity.process_known;
    result.window_class_known = identity.window_class_known;
    result.process_name = NormalizeProcessName(identity.process_name);

    const std::wstring process_name =
        result.process_name.empty()
            ? NormalizeProcessName(identity.process_path)
            : result.process_name;
    result.process_name = process_name;

    if (identity.process_known && IsKnownHostService(process_name)) {
        result.classification = ForegroundClass::HostService;
        return result;
    }

    if (const ManualOverride* override_value = FindOverride(identity)) {
        result.classification = ForegroundClass::ManualOverride;
        result.bypass = override_value->bypass;
        return result;
    }

    if (identity.process_known && identity.window_class_known &&
        process_name == L"mstsc.exe" &&
        EqualsNoCase(Trim(identity.window_class),
                     L"TscShellContainerClass")) {
        result.classification = ForegroundClass::KnownViewer;
        result.bypass = true;
        return result;
    }

    if (identity.process_known && IsKnownRemoteClientHint(process_name)) {
        result.classification = ForegroundClass::KnownViewerUnverified;
        return result;
    }

    result.classification = ForegroundClass::Local;
    return result;
}

const ManualOverride* PolicyEngine::FindOverride(
    const ForegroundIdentity& identity) const {
    const std::wstring path = PathOverrideValue(identity);
    if (!path.empty()) {
        for (const ManualOverride& item : config_.overrides) {
            if (item.scope == ManualKeyScope::ExecutablePath &&
                EqualsNoCase(item.value, path)) {
                return &item;
            }
        }
    }

    const std::wstring name = ProcessOverrideValue(identity);
    if (!name.empty()) {
        for (const ManualOverride& item : config_.overrides) {
            if (item.scope == ManualKeyScope::ProcessName &&
                EqualsNoCase(item.value, name)) {
                return &item;
            }
        }
    }
    return nullptr;
}

ForegroundDecision PolicyEngine::ObserveForeground(
    const ForegroundIdentity& identity) {
    const bool identity_changed =
        !initialized_ || !SameIdentity(current_, identity);
    const ForegroundClass previous_class = decision_.classification;
    const bool previous_bypass = decision_.bypass;

    current_ = identity;
    decision_ = Classify(identity);
    decision_.generation = generation_;

    const bool changed = !initialized_ || identity_changed ||
                         previous_class != decision_.classification ||
                         previous_bypass != decision_.bypass;
    decision_.reset_composition = changed;
    if (changed) {
        decision_.generation = ++generation_;
    }
    initialized_ = true;
    return decision_;
}

ForegroundDecision PolicyEngine::Reconfigure(PolicyConfig config) {
    config_ = NormalizeConfig(config);
    if (!initialized_) {
        return {};
    }

    const ForegroundClass previous_class = decision_.classification;
    const bool previous_bypass = decision_.bypass;
    decision_ = Classify(current_);
    decision_.generation = generation_;
    const bool changed = previous_class != decision_.classification ||
                         previous_bypass != decision_.bypass;
    decision_.reset_composition = changed;
    if (changed) {
        decision_.generation = ++generation_;
    }
    return decision_;
}

KeyDecision PolicyEngine::Gate(const KeyEvent& event) const noexcept {
    if (event.extra_info == kInjectionTag) {
        return KeyDecision{InputRoute::PassRaw, false, false};
    }
    if (event.virtual_key == VK_PACKET) {
        return KeyDecision{InputRoute::PassUnicode, true,
                           initialized_ && decision_.bypass};
    }
    if (!initialized_) {
        return KeyDecision{};
    }
    return KeyDecision{decision_.bypass ? InputRoute::PassRaw
                                        : InputRoute::Compose,
                       false, decision_.bypass};
}

bool PolicyEngine::initialized() const noexcept {
    return initialized_;
}

const ForegroundIdentity& PolicyEngine::current_identity() const noexcept {
    return current_;
}

ForegroundClass PolicyEngine::current_class() const noexcept {
    return decision_.classification;
}

std::optional<ManualOverride> PolicyEngine::current_override() const {
    if (!initialized_) {
        return std::nullopt;
    }
    const ManualOverride* found = FindOverride(current_);
    if (!found) {
        return std::nullopt;
    }
    return *found;
}

std::uint64_t PolicyEngine::generation() const noexcept {
    return generation_;
}

ForegroundCapture CaptureForeground(HWND foreground) {
    ForegroundCapture capture;
    capture.identity.window = foreground;
    if (!foreground) {
        capture.error = ERROR_INVALID_HANDLE;
        return capture;
    }

    DWORD process_id = 0;
    GetWindowThreadProcessId(foreground, &process_id);
    if (!process_id) {
        capture.error = ERROR_INVALID_HANDLE;
        return capture;
    }
    capture.identity.process_id = process_id;

    DWORD first_error = ERROR_SUCCESS;
    wchar_t window_class[256]{};
    const int class_length =
        GetClassNameW(foreground, window_class,
                      static_cast<int>(std::size(window_class)));
    if (class_length > 0) {
        capture.identity.window_class.assign(
            window_class, static_cast<std::size_t>(class_length));
        capture.identity.window_class_known = true;
    } else {
        first_error = GetLastError();
        if (first_error == ERROR_SUCCESS) {
            first_error = ERROR_INVALID_DATA;
        }
    }

    HANDLE process =
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
    if (!process) {
        capture.error =
            first_error == ERROR_SUCCESS ? GetLastError() : first_error;
        return capture;
    }

    wchar_t path[32768]{};
    DWORD path_length = static_cast<DWORD>(std::size(path));
    const BOOL queried =
        QueryFullProcessImageNameW(process, 0, path, &path_length);
    const DWORD query_error = queried ? ERROR_SUCCESS : GetLastError();
    CloseHandle(process);

    if (!queried) {
        capture.error =
            first_error == ERROR_SUCCESS ? query_error : first_error;
        return capture;
    }

    capture.identity.process_path.assign(path, path_length);
    capture.identity.process_name =
        NormalizeProcessName(capture.identity.process_path);
    capture.identity.process_known =
        !capture.identity.process_name.empty();
    if (!capture.identity.process_known) {
        first_error = ERROR_INVALID_DATA;
    }
    capture.error = first_error;
    return capture;
}

}  // namespace univni::remoteinput

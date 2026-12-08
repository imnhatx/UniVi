#include "StartupPolicy.h"

#include <shellapi.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

namespace univni::startup {
namespace {

constexpr DWORD kMaximumLogBytes = 512 * 1024;

class WindowsRegistryAccess final : public RegistryAccess {
public:
    LONG ReadString(HKEY root, const wchar_t* subkey, const wchar_t* value,
                    std::wstring& result) override {
        DWORD bytes = 0;
        DWORD type = 0;
        LONG status = RegGetValueW(
            root, subkey, value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, &type,
            nullptr, &bytes);
        if (status != ERROR_SUCCESS) {
            return status;
        }
        if (bytes < sizeof(wchar_t)) {
            result.clear();
            return ERROR_SUCCESS;
        }

        std::wstring buffer(bytes / sizeof(wchar_t), L'\0');
        DWORD actual = bytes;
        status = RegGetValueW(
            root, subkey, value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, &type,
            buffer.data(), &actual);
        if (status != ERROR_SUCCESS) {
            return status;
        }
        buffer.resize(actual / sizeof(wchar_t));
        while (!buffer.empty() && buffer.back() == L'\0') {
            buffer.pop_back();
        }
        result = std::move(buffer);
        return ERROR_SUCCESS;
    }

    LONG ReadBinary(HKEY root, const wchar_t* subkey, const wchar_t* value,
                    std::vector<BYTE>& result) override {
        DWORD bytes = 0;
        DWORD type = 0;
        LONG status = RegGetValueW(root, subkey, value, RRF_RT_REG_BINARY,
                                   &type, nullptr, &bytes);
        if (status != ERROR_SUCCESS) {
            return status;
        }

        std::vector<BYTE> buffer(bytes);
        DWORD actual = bytes;
        status = RegGetValueW(root, subkey, value, RRF_RT_REG_BINARY, &type,
                              buffer.data(), &actual);
        if (status != ERROR_SUCCESS) {
            return status;
        }
        buffer.resize(actual);
        result = std::move(buffer);
        return ERROR_SUCCESS;
    }

    LONG WriteString(HKEY root, const wchar_t* subkey, const wchar_t* value,
                     const std::wstring& data) override {
        HKEY key = nullptr;
        LONG status = RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_SET_VALUE,
                                      nullptr, &key, nullptr);
        if (status != ERROR_SUCCESS) {
            return status;
        }
        const DWORD bytes =
            static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t));
        status = RegSetValueExW(
            key, value, 0, REG_SZ, reinterpret_cast<const BYTE*>(data.c_str()),
            bytes);
        RegCloseKey(key);
        return status;
    }

    LONG DeleteValue(HKEY root, const wchar_t* subkey,
                     const wchar_t* value) override {
        const LONG status = RegDeleteKeyValueW(root, subkey, value);
        return status == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : status;
    }
};

std::wstring TrimAsciiWhitespace(std::wstring value) {
    const auto notSpace = [](wchar_t character) {
        return std::iswspace(character) == 0;
    };
    const auto first = std::find_if(value.begin(), value.end(), notSpace);
    const auto last = std::find_if(value.rbegin(), value.rend(), notSpace).base();
    if (first >= last) {
        return {};
    }
    return std::wstring(first, last);
}

bool ApprovalDisablesStartup(const std::vector<BYTE>& approval) {
    if (approval.empty()) {
        return false;
    }
    // Task Manager's binary flag uses 0x03/0x07 for disabled. An absent value
    // or an enabled marker (0x02/0x06) permits the HKCU Run entry.
    return approval.front() == 0x03 || approval.front() == 0x07;
}

Failure MakeFailure(Stage stage, LONG code) {
    return Failure{stage, code == ERROR_SUCCESS ? ERROR_GEN_FAILURE
                                                : static_cast<DWORD>(code)};
}

std::wstring Timestamp() {
    SYSTEMTIME local{};
    GetLocalTime(&local);
    wchar_t buffer[64]{};
    swprintf_s(buffer, L"%04u-%02u-%02uT%02u:%02u:%02u.%03u",
               local.wYear, local.wMonth, local.wDay, local.wHour,
               local.wMinute, local.wSecond, local.wMilliseconds);
    return buffer;
}

bool AppendUtf8(const std::wstring& path, const std::wstring& text) {
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                          static_cast<int>(text.size()), nullptr,
                                          0, nullptr, nullptr);
    if (bytes <= 0) {
        return false;
    }
    std::string utf8(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(),
                        static_cast<int>(text.size()), utf8.data(), bytes,
                        nullptr, nullptr);

    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok =
        WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written,
                  nullptr) &&
        written == utf8.size();
    CloseHandle(file);
    return ok != FALSE;
}

}  // namespace

RegistryAccess& WindowsRegistry() {
    static WindowsRegistryAccess registry;
    return registry;
}

std::wstring CurrentExecutablePath(Failure& failure) {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        SetLastError(ERROR_SUCCESS);
        const DWORD length =
            GetModuleFileNameW(nullptr, buffer.data(),
                               static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            failure = MakeFailure(Stage::ResolveExecutable, GetLastError());
            return {};
        }
        if (length < buffer.size()) {
            failure = {};
            return std::wstring(buffer.data(), length);
        }
        if (buffer.size() >= 32768) {
            failure = MakeFailure(Stage::ResolveExecutable,
                                  ERROR_INSUFFICIENT_BUFFER);
            return {};
        }
        buffer.resize(std::min<size_t>(buffer.size() * 2, 32768));
    }
}

std::wstring BuildStartupCommand(const std::wstring& executablePath) {
    return L"\"" + executablePath + L"\" " + kStartupArgument;
}

bool HasStartupArgument(const std::wstring& commandLine) {
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(commandLine.c_str(), &argumentCount);
    if (!arguments) {
        return false;
    }

    bool found = false;
    for (int index = 0; index < argumentCount; ++index) {
        if (_wcsicmp(arguments[index], kStartupArgument) == 0) {
            found = true;
            break;
        }
    }
    LocalFree(arguments);
    return found;
}

bool IsExpectedStartupCommand(const std::wstring& command,
                              const std::wstring& executablePath) {
    const std::wstring expected = BuildStartupCommand(executablePath);
    return _wcsicmp(TrimAsciiWhitespace(command).c_str(), expected.c_str()) == 0;
}

State QueryStartupState(const std::wstring& executablePath,
                        RegistryAccess& registry) {
    State state;
    std::wstring command;
    LONG status =
        registry.ReadString(HKEY_CURRENT_USER, kRunSubkey, kValueName, command);
    if (status == ERROR_FILE_NOT_FOUND) {
        return state;
    }
    if (status != ERROR_SUCCESS) {
        state.failure = MakeFailure(Stage::ReadRun, status);
        return state;
    }
    if (!IsExpectedStartupCommand(command, executablePath)) {
        return state;
    }

    std::vector<BYTE> approval;
    status = registry.ReadBinary(HKEY_CURRENT_USER, kApprovalSubkey, kValueName,
                                 approval);
    if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
        state.failure = MakeFailure(Stage::ReadApproval, status);
        return state;
    }
    state.enabled = !ApprovalDisablesStartup(approval);
    return state;
}

Failure SetStartupEnabled(bool enabled, const std::wstring& executablePath,
                          RegistryAccess& registry) {
    LONG status = ERROR_SUCCESS;
    if (enabled) {
        status = registry.DeleteValue(HKEY_CURRENT_USER, kApprovalSubkey,
                                      kValueName);
        if (status != ERROR_SUCCESS) {
            return MakeFailure(Stage::ClearApproval, status);
        }
        status = registry.WriteString(HKEY_CURRENT_USER, kRunSubkey, kValueName,
                                      BuildStartupCommand(executablePath));
        if (status != ERROR_SUCCESS) {
            return MakeFailure(Stage::WriteRun, status);
        }
    } else {
        status =
            registry.DeleteValue(HKEY_CURRENT_USER, kRunSubkey, kValueName);
        if (status != ERROR_SUCCESS) {
            return MakeFailure(Stage::DeleteRun, status);
        }
        status = registry.DeleteValue(HKEY_CURRENT_USER, kApprovalSubkey,
                                      kValueName);
        if (status != ERROR_SUCCESS) {
            return MakeFailure(Stage::ClearApproval, status);
        }
    }

    const State state = QueryStartupState(executablePath, registry);
    if (!state.failure.ok()) {
        return Failure{Stage::VerifyState, state.failure.code};
    }
    if (state.enabled != enabled) {
        return MakeFailure(Stage::VerifyState, ERROR_INVALID_STATE);
    }
    return {};
}

const wchar_t* FailureStageLabel(Stage stage) {
    switch (stage) {
        case Stage::None:
            return L"None";
        case Stage::InstanceLock:
            return L"InstanceLock";
        case Stage::ResolveExecutable:
            return L"ResolveExecutable";
        case Stage::ReadRun:
            return L"ReadRun";
        case Stage::ReadApproval:
            return L"ReadApproval";
        case Stage::ClearApproval:
            return L"ClearApproval";
        case Stage::WriteRun:
            return L"WriteRun";
        case Stage::DeleteRun:
            return L"DeleteRun";
        case Stage::VerifyState:
            return L"VerifyState";
        case Stage::RegisterWindowClass:
            return L"RegisterWindowClass";
        case Stage::CreateWindow:
            return L"CreateWindow";
        case Stage::TrayEvent:
            return L"TrayEvent";
        case Stage::PasswordEvent:
            return L"PasswordEvent";
        case Stage::PasswordThread:
            return L"PasswordThread";
        case Stage::PasswordFactory:
            return L"PasswordFactory";
        case Stage::PasswordQuery:
            return L"PasswordQuery";
        case Stage::KeyboardHook:
            return L"KeyboardHook";
        case Stage::MouseHook:
            return L"MouseHook";
        case Stage::FocusHook:
            return L"FocusHook";
        case Stage::RemotePolicy:
            return L"RemotePolicy";
        case Stage::Timer:
            return L"Timer";
        case Stage::TrayAdd:
            return L"TrayAdd";
    }
    return L"Unknown";
}

std::wstring DescribeFailure(const Failure& failure) {
    wchar_t hex[9]{};
    swprintf_s(hex, L"%08lX", failure.code);
    return std::wstring(L"Bước: ") + FailureStageLabel(failure.stage) +
           L"\nMã lỗi Windows: " + std::to_wstring(failure.code) + L" (0x" +
           hex + L")";
}

std::wstring StartupLogPath() {
    const DWORD required = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (required == 0) {
        return {};
    }
    std::wstring base(required, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", base.data(),
                                                 required);
    if (length == 0 || length >= required) {
        return {};
    }
    base.resize(length);
    const std::wstring directory = base + L"\\UniVNI";
    CreateDirectoryW(directory.c_str(), nullptr);
    return directory + L"\\startup-errors.log";
}

void LogFailure(const wchar_t* component, const Failure& failure) {
    const std::wstring path = StartupLogPath();
    if (path.empty()) {
        return;
    }

    HANDLE existing =
        CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (existing != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{};
        const bool tooLarge =
            GetFileSizeEx(existing, &size) && size.QuadPart > kMaximumLogBytes;
        CloseHandle(existing);
        if (tooLarge) {
            MoveFileExW(path.c_str(), (path + L".old").c_str(),
                        MOVEFILE_REPLACE_EXISTING);
        }
    }

    wchar_t line[256]{};
    swprintf_s(
        line,
        L"%ls pid=%lu component=%ls stage=%ls code=%lu hex=0x%08lX\r\n",
        Timestamp().c_str(), GetCurrentProcessId(),
        component ? component : L"unknown", FailureStageLabel(failure.stage),
        failure.code, failure.code);
    AppendUtf8(path, line);
    OutputDebugStringW(line);
}

SingleInstanceAction ClassifySingleInstance(bool lockCreated, DWORD createError,
                                            bool startupLaunch) {
    if (!lockCreated) {
        return SingleInstanceAction::Failure;
    }
    if (createError != ERROR_ALREADY_EXISTS) {
        return SingleInstanceAction::Primary;
    }
    return startupLaunch ? SingleInstanceAction::SilentDuplicate
                         : SingleInstanceAction::NotifyDuplicate;
}

void ResetTrayRegistration(TrayRegistration& registration) {
    registration = {};
}

TrayRegistrationOutcome RecordTrayAttempt(
    TrayRegistration& registration, bool succeeded, DWORD error) {
    if (succeeded) {
        registration.registered = true;
        registration.pending = false;
        registration.exhausted = false;
        registration.lastError = ERROR_SUCCESS;
        return TrayRegistrationOutcome::Registered;
    }

    registration.registered = false;
    registration.pending = true;
    registration.lastError = error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : error;
    ++registration.attempts;
    if (registration.attempts >= kTrayRetryLimit) {
        registration.pending = false;
        registration.exhausted = true;
        return TrayRegistrationOutcome::Exhausted;
    }
    return TrayRegistrationOutcome::Retry;
}

}  // namespace univni::startup

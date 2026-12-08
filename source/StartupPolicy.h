#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace univni::startup {

inline constexpr wchar_t kRunSubkey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t kApprovalSubkey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
inline constexpr wchar_t kValueName[] = L"UniVNI";
inline constexpr wchar_t kStartupArgument[] = L"--startup";
inline constexpr unsigned kTrayRetryLimit = 40;
inline constexpr UINT kTimerIntervalMs = 500;

enum class Stage {
    None,
    InstanceLock,
    ResolveExecutable,
    ReadRun,
    ReadApproval,
    ClearApproval,
    WriteRun,
    DeleteRun,
    VerifyState,
    RegisterWindowClass,
    CreateWindow,
    TrayEvent,
    PasswordEvent,
    PasswordThread,
    PasswordFactory,
    PasswordQuery,
    KeyboardHook,
    MouseHook,
    FocusHook,
    RemotePolicy,
    Timer,
    TrayAdd,
};

struct Failure {
    Stage stage = Stage::None;
    DWORD code = ERROR_SUCCESS;

    bool ok() const noexcept {
        return stage == Stage::None;
    }
};

struct State {
    bool enabled = false;
    Failure failure;
};

class RegistryAccess {
public:
    virtual ~RegistryAccess() = default;
    virtual LONG ReadString(HKEY root, const wchar_t* subkey,
                            const wchar_t* value, std::wstring& result) = 0;
    virtual LONG ReadBinary(HKEY root, const wchar_t* subkey,
                            const wchar_t* value, std::vector<BYTE>& result) = 0;
    virtual LONG WriteString(HKEY root, const wchar_t* subkey,
                             const wchar_t* value,
                             const std::wstring& data) = 0;
    virtual LONG DeleteValue(HKEY root, const wchar_t* subkey,
                             const wchar_t* value) = 0;
};

RegistryAccess& WindowsRegistry();

std::wstring CurrentExecutablePath(Failure& failure);
std::wstring BuildStartupCommand(const std::wstring& executablePath);
bool HasStartupArgument(const std::wstring& commandLine);
bool IsExpectedStartupCommand(const std::wstring& command,
                              const std::wstring& executablePath);
State QueryStartupState(const std::wstring& executablePath,
                        RegistryAccess& registry);
Failure SetStartupEnabled(bool enabled, const std::wstring& executablePath,
                          RegistryAccess& registry);

const wchar_t* FailureStageLabel(Stage stage);
std::wstring DescribeFailure(const Failure& failure);
std::wstring StartupLogPath();
void LogFailure(const wchar_t* component, const Failure& failure);

enum class SingleInstanceAction {
    Primary,
    NotifyDuplicate,
    SilentDuplicate,
    Failure,
};

SingleInstanceAction ClassifySingleInstance(bool lockCreated, DWORD createError,
                                            bool startupLaunch);

enum class TrayRegistrationOutcome {
    Registered,
    Retry,
    Exhausted,
};

struct TrayRegistration {
    unsigned attempts = 0;
    DWORD lastError = ERROR_SUCCESS;
    bool pending = false;
    bool registered = false;
    bool exhausted = false;
};

void ResetTrayRegistration(TrayRegistration& registration);
TrayRegistrationOutcome RecordTrayAttempt(TrayRegistration& registration,
                                          bool succeeded, DWORD error);

}  // namespace univni::startup

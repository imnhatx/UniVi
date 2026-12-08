#include "StartupPolicy.h"

#include <windows.h>

#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {

using univni::startup::Failure;
using univni::startup::RegistryAccess;
using univni::startup::Stage;

int failures = 0;

void Expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

std::wstring ValueKey(HKEY root, const wchar_t* subkey,
                      const wchar_t* value) {
    return std::to_wstring(reinterpret_cast<uintptr_t>(root)) + L"\\" + subkey +
           L"\\" + value;
}

class FakeRegistry final : public RegistryAccess {
public:
    LONG ReadString(HKEY root, const wchar_t* subkey, const wchar_t* value,
                    std::wstring& result) override {
        if (readStringError != ERROR_SUCCESS) {
            return readStringError;
        }
        const auto found = strings.find(ValueKey(root, subkey, value));
        if (found == strings.end()) {
            return ERROR_FILE_NOT_FOUND;
        }
        result = found->second;
        return ERROR_SUCCESS;
    }

    LONG ReadBinary(HKEY root, const wchar_t* subkey, const wchar_t* value,
                    std::vector<BYTE>& result) override {
        if (readBinaryError != ERROR_SUCCESS) {
            return readBinaryError;
        }
        const auto found = binaries.find(ValueKey(root, subkey, value));
        if (found == binaries.end()) {
            return ERROR_FILE_NOT_FOUND;
        }
        result = found->second;
        return ERROR_SUCCESS;
    }

    LONG WriteString(HKEY root, const wchar_t* subkey, const wchar_t* value,
                     const std::wstring& data) override {
        if (writeError != ERROR_SUCCESS) {
            return writeError;
        }
        strings[ValueKey(root, subkey, value)] = data;
        return ERROR_SUCCESS;
    }

    LONG DeleteValue(HKEY root, const wchar_t* subkey,
                     const wchar_t* value) override {
        if (deleteError != ERROR_SUCCESS) {
            return deleteError;
        }
        strings.erase(ValueKey(root, subkey, value));
        binaries.erase(ValueKey(root, subkey, value));
        return ERROR_SUCCESS;
    }

    std::map<std::wstring, std::wstring> strings;
    std::map<std::wstring, std::vector<BYTE>> binaries;
    LONG readStringError = ERROR_SUCCESS;
    LONG readBinaryError = ERROR_SUCCESS;
    LONG writeError = ERROR_SUCCESS;
    LONG deleteError = ERROR_SUCCESS;
};

void TestCommandConstruction() {
    const std::wstring executable =
        L"C:\\Program Files\\Uni VNI\\UniVNI.exe";
    const std::wstring expected =
        L"\"C:\\Program Files\\Uni VNI\\UniVNI.exe\" --startup";
    Expect(univni::startup::BuildStartupCommand(executable) == expected,
           "Run command quotes the executable and includes --startup");
    Expect(univni::startup::IsExpectedStartupCommand(
               L"  " + expected + L"\r\n", executable),
           "Run command comparison tolerates registry whitespace");
    Expect(!univni::startup::IsExpectedStartupCommand(
               L"\"C:\\Other\\UniVNI.exe\" --startup", executable),
           "stale executable path is not treated as enabled");
    Expect(!univni::startup::IsExpectedStartupCommand(
               L"\"" + executable + L"\"", executable),
           "missing --startup is not treated as enabled");
}

void TestStartupArgument() {
    const std::wstring path = L"C:\\Program Files\\Uni VNI\\UniVNI.exe";
    Expect(univni::startup::HasStartupArgument(
               L"\"" + path + L"\" --startup"),
           "quoted executable startup argument is recognized");
    Expect(univni::startup::HasStartupArgument(
               L"\"" + path + L"\" --STARTUP"),
           "startup argument is case-insensitive");
    Expect(!univni::startup::HasStartupArgument(L"\"" + path + L"\""),
           "normal launch is not classified as startup");
    Expect(!univni::startup::HasStartupArgument(
               L"\"" + path + L"\" --startup-extra"),
           "argument matching is exact");
}

void TestAccurateCheckboxState() {
    FakeRegistry registry;
    const std::wstring executable = L"C:\\Apps\\UniVNI.exe";
    const std::wstring command =
        univni::startup::BuildStartupCommand(executable);
    const std::wstring key =
        ValueKey(HKEY_CURRENT_USER, univni::startup::kRunSubkey,
                 univni::startup::kValueName);
    const std::wstring approvalKey =
        ValueKey(HKEY_CURRENT_USER, univni::startup::kApprovalSubkey,
                 univni::startup::kValueName);

    registry.strings[key] = command;
    auto state = univni::startup::QueryStartupState(executable, registry);
    Expect(state.failure.ok() && state.enabled,
           "matching Run command without approval override is enabled");

    registry.binaries[approvalKey] = {0x02, 0, 0, 0};
    state = univni::startup::QueryStartupState(executable, registry);
    Expect(state.failure.ok() && state.enabled,
           "enabled approval marker keeps checkbox checked");

    registry.binaries[approvalKey] = {0x03, 0, 0, 0};
    state = univni::startup::QueryStartupState(executable, registry);
    Expect(state.failure.ok() && !state.enabled,
           "disabled approval marker unchecks checkbox");

    registry.binaries.erase(approvalKey);
    registry.strings[key] =
        L"\"C:\\Apps\\UniVNI.exe\"";
    state = univni::startup::QueryStartupState(executable, registry);
    Expect(state.failure.ok() && !state.enabled,
           "old command without --startup is unchecked");
}

void TestEnableAndDisable() {
    FakeRegistry registry;
    const std::wstring executable = L"C:\\Apps With Space\\UniVNI.exe";
    const std::wstring runKey =
        ValueKey(HKEY_CURRENT_USER, univni::startup::kRunSubkey,
                 univni::startup::kValueName);
    const std::wstring approvalKey =
        ValueKey(HKEY_CURRENT_USER, univni::startup::kApprovalSubkey,
                 univni::startup::kValueName);
    registry.binaries[approvalKey] = {0x03, 0, 0, 0};

    Failure result = univni::startup::SetStartupEnabled(
        true, executable, registry);
    Expect(result.ok(), "enabling startup succeeds in fake registry");
    Expect(registry.strings[runKey] ==
               L"\"C:\\Apps With Space\\UniVNI.exe\" --startup",
           "enable writes quoted current path and --startup");
    Expect(registry.binaries.find(approvalKey) == registry.binaries.end(),
           "enable clears a disabled StartupApproved override");

    result =
        univni::startup::SetStartupEnabled(false, executable, registry);
    Expect(result.ok(), "disabling startup succeeds in fake registry");
    Expect(registry.strings.find(runKey) == registry.strings.end(),
           "disable removes the HKCU Run value");
}

void TestPreciseRegistrationFailure() {
    FakeRegistry registry;
    registry.writeError = ERROR_ACCESS_DENIED;
    const Failure result = univni::startup::SetStartupEnabled(
        true, L"C:\\Apps\\UniVNI.exe", registry);
    Expect(!result.ok(), "registration failure is returned");
    Expect(result.stage == Stage::WriteRun,
           "registration failure keeps the real stage");
    Expect(result.code == ERROR_ACCESS_DENIED,
           "registration failure keeps the Win32 code");
    const std::wstring description =
        univni::startup::DescribeFailure(result);
    Expect(description.find(L"WriteRun") != std::wstring::npos,
           "failure description contains the stage");
    Expect(description.find(L"5") != std::wstring::npos &&
               description.find(L"0x00000005") != std::wstring::npos,
           "failure description contains decimal and hexadecimal code");

    const Failure timeout{
        Stage::WriteRun, 1460};
    const std::wstring timeoutDescription =
        univni::startup::DescribeFailure(timeout);
    Expect(timeoutDescription ==
               L"Bước: WriteRun\nMã lỗi Windows: 1460 (0x000005B4)",
           "four-digit Win32 code retains decimal, full hex and stage");

    const Failure maximum{
        Stage::VerifyState, 0xFFFFFFFFu};
    const std::wstring maximumDescription =
        univni::startup::DescribeFailure(maximum);
    Expect(maximumDescription ==
               L"Bước: VerifyState\nMã lỗi Windows: 4294967295 (0xFFFFFFFF)",
           "maximum DWORD retains decimal, full hex and stage");
}

void TestSingleInstancePolicy() {
    using univni::startup::ClassifySingleInstance;
    using univni::startup::SingleInstanceAction;
    Expect(ClassifySingleInstance(true, ERROR_SUCCESS, true) ==
               SingleInstanceAction::Primary,
           "first process continues initialization");
    Expect(ClassifySingleInstance(true, ERROR_ALREADY_EXISTS, true) ==
               SingleInstanceAction::SilentDuplicate,
           "--startup duplicate exits without requesting the guide");
    Expect(ClassifySingleInstance(true, ERROR_ALREADY_EXISTS, false) ==
               SingleInstanceAction::NotifyDuplicate,
           "normal duplicate may notify the existing instance");
    Expect(ClassifySingleInstance(false, ERROR_ACCESS_DENIED, false) ==
               SingleInstanceAction::Failure,
           "mutex failure is not treated as a duplicate");

    wchar_t name[96]{};
    swprintf_s(name, L"Local\\UniVNIStartupTest-%lu-%llu",
               GetCurrentProcessId(),
               static_cast<unsigned long long>(GetTickCount64()));
    HANDLE first = CreateMutexW(nullptr, TRUE, name);
    HANDLE second = CreateMutexW(nullptr, TRUE, name);
    const DWORD secondError = GetLastError();
    Expect(first != nullptr && second != nullptr &&
               ClassifySingleInstance(true, secondError, true) ==
                   SingleInstanceAction::SilentDuplicate,
           "isolated real mutex fixture confirms --startup duplicate policy");
    if (second) {
        CloseHandle(second);
    }
    if (first) {
        ReleaseMutex(first);
        CloseHandle(first);
    }
}

void TestTrayRecovery() {
    univni::startup::TrayRegistration registration;
    univni::startup::ResetTrayRegistration(registration);
    Expect(univni::startup::RecordTrayAttempt(
               registration, false, ERROR_FILE_NOT_FOUND) ==
               univni::startup::TrayRegistrationOutcome::Retry,
           "initial notification failure schedules a bounded retry");
    Expect(registration.pending && registration.attempts == 1,
           "retry state records the failed attempt");
    Expect(univni::startup::RecordTrayAttempt(registration, true,
                                              ERROR_SUCCESS) ==
               univni::startup::TrayRegistrationOutcome::Registered,
           "later timer retry recovers the tray icon");
    Expect(registration.registered && !registration.pending,
           "recovered icon clears pending retry state");

    univni::startup::ResetTrayRegistration(registration);
    for (unsigned attempt = 1;
         attempt < univni::startup::kTrayRetryLimit; ++attempt) {
        Expect(univni::startup::RecordTrayAttempt(
                   registration, false, ERROR_TIMEOUT) ==
                   univni::startup::TrayRegistrationOutcome::Retry,
               "retry remains bounded before the limit");
    }
    Expect(univni::startup::RecordTrayAttempt(registration, false,
                                              ERROR_TIMEOUT) ==
               univni::startup::TrayRegistrationOutcome::Exhausted,
           "retry has a precise terminal failure");
    Expect(registration.exhausted && !registration.pending,
           "exhaustion stops further broad retries");
}

void TestInstallerDefault(const char* installerPath) {
    if (!installerPath) {
        std::cerr << "FAIL: installer source path is required\n";
        ++failures;
        return;
    }
    std::ifstream file(installerPath, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    Expect(text.find(
               "ValueData: \"\"\"{app}\\UniVNI.exe\"\" --startup\"") !=
               std::string::npos,
           "installer writes the quoted default Run command with --startup");
    Expect(text.find("Flags: uninsdeletevalue") != std::string::npos,
           "installer keeps uninstall cleanup for the Run value");
    Expect(text.find(
               "Explorer\\StartupApproved\\Run\"; ValueName: \"UniVNI\"; "
               "Flags: deletevalue uninsdeletevalue") != std::string::npos,
           "installer clears and removes a stale disabled approval override");
}

}  // namespace

int main(int argc, char** argv) {
    TestCommandConstruction();
    TestStartupArgument();
    TestAccurateCheckboxState();
    TestEnableAndDisable();
    TestPreciseRegistrationFailure();
    TestSingleInstancePolicy();
    TestTrayRecovery();
    TestInstallerDefault(argc > 1 ? argv[1] : nullptr);

    if (failures != 0) {
        std::cerr << failures << " focused startup test(s) failed\n";
        return 1;
    }
    std::cout << "All focused startup tests passed\n";
    return 0;
}

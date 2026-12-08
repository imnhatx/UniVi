#include "UiaSupport.h"

#include <iomanip>
#include <iostream>

namespace {

int failures = 0;

void Expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void PrintHresult(const char* label, HRESULT result) {
    std::cout << label << "=0x" << std::hex
              << static_cast<unsigned long>(result) << std::dec << '\n';
}

}  // namespace

int main() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    PrintHresult("CoInitializeEx", com);
    if (FAILED(com)) {
        return 1;
    }

    univni::uia::Client client;
    const HRESULT initialized = client.Initialize();
    PrintHresult("CUIAutomation8", initialized);
    Expect(SUCCEEDED(initialized),
           "CUIAutomation8 provides IUIAutomation2 on this host");
    Expect(client.Ready(), "shared UIA client and cache are ready");

    DWORD connection_timeout = 0;
    DWORD transaction_timeout = 0;
    const HRESULT timeouts =
        client.GetTimeouts(connection_timeout, transaction_timeout);
    PrintHresult("GetTimeouts", timeouts);
    Expect(SUCCEEDED(timeouts), "effective UIA timeouts are readable");
    std::cout << "connection_timeout_ms=" << connection_timeout << '\n';
    std::cout << "transaction_timeout_ms=" << transaction_timeout << '\n';
    Expect(connection_timeout == univni::uia::kConnectionTimeoutMs,
           "connection timeout matches the production value");
    Expect(transaction_timeout == univni::uia::kTransactionTimeoutMs,
           "transaction timeout matches the production value");

    TreeScope scope = TreeScope_Subtree;
    const HRESULT scope_result = client.GetTreeScope(scope);
    PrintHresult("GetTreeScope", scope_result);
    Expect(SUCCEEDED(scope_result), "cache tree scope is readable");
    std::cout << "tree_scope=" << static_cast<int>(scope) << '\n';
    Expect(scope == TreeScope_Element,
           "cache includes the focused element itself");

    bool password = false;
    const HRESULT probe = client.ProbeFocusedPassword(password);
    PrintHresult("ProbeFocusedPassword", probe);
    Expect(SUCCEEDED(probe),
           "focused build-cache returns the password property");
    std::cout << "focused_is_password=" << (password ? 1 : 0) << '\n';

    client.Reset();
    CoUninitialize();
    if (failures == 0) {
        std::cout << "All real UIA initialization tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}

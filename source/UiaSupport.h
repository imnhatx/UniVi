#pragma once

#include <windows.h>
#include <ole2.h>
#include <uiautomationclient.h>

namespace univni::uia {

inline constexpr DWORD kConnectionTimeoutMs = 150;
inline constexpr DWORD kTransactionTimeoutMs = 150;

class Client {
public:
    Client() = default;
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    HRESULT Initialize();
    HRESULT ProbeFocusedPassword(bool& password);
    HRESULT GetTimeouts(DWORD& connection_ms, DWORD& transaction_ms) const;
    HRESULT GetTreeScope(TreeScope& scope) const;
    bool Ready() const noexcept;
    void Reset() noexcept;

private:
    IUIAutomation2* automation_ = nullptr;
    IUIAutomationCacheRequest* cache_request_ = nullptr;
};

}  // namespace univni::uia

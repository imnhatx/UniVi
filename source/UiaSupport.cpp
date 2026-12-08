#include "UiaSupport.h"

namespace univni::uia {

Client::~Client() {
    Reset();
}

void Client::Reset() noexcept {
    if (cache_request_) {
        cache_request_->Release();
        cache_request_ = nullptr;
    }
    if (automation_) {
        automation_->Release();
        automation_ = nullptr;
    }
}

HRESULT Client::Initialize() {
    Reset();
    IUIAutomation2* automation = nullptr;
    HRESULT result = CoCreateInstance(
        CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&automation));
    if (FAILED(result)) {
        return result;
    }
    result = automation->put_ConnectionTimeout(kConnectionTimeoutMs);
    if (SUCCEEDED(result)) {
        result = automation->put_TransactionTimeout(kTransactionTimeoutMs);
    }
    IUIAutomationCacheRequest* request = nullptr;
    if (SUCCEEDED(result)) {
        result = automation->CreateCacheRequest(&request);
    }
    if (SUCCEEDED(result)) {
        result = request->put_TreeScope(TreeScope_Element);
    }
    if (SUCCEEDED(result)) {
        result = request->put_AutomationElementMode(AutomationElementMode_None);
    }
    if (SUCCEEDED(result)) {
        result = request->AddProperty(UIA_IsPasswordPropertyId);
    }
    if (FAILED(result)) {
        if (request) {
            request->Release();
        }
        automation->Release();
        return result;
    }
    automation_ = automation;
    cache_request_ = request;
    return S_OK;
}

HRESULT Client::ProbeFocusedPassword(bool& password) {
    if (!automation_ || !cache_request_) {
        return E_UNEXPECTED;
    }
    IUIAutomationElement* element = nullptr;
    HRESULT result =
        automation_->GetFocusedElementBuildCache(cache_request_, &element);
    if (FAILED(result)) {
        return result;
    }
    if (!element) {
        return E_POINTER;
    }
    VARIANT value;
    VariantInit(&value);
    result = element->GetCachedPropertyValue(UIA_IsPasswordPropertyId, &value);
    element->Release();
    if (FAILED(result)) {
        return result;
    }
    if (value.vt != VT_BOOL) {
        VariantClear(&value);
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }
    password = value.boolVal != VARIANT_FALSE;
    VariantClear(&value);
    return S_OK;
}

HRESULT Client::GetTimeouts(DWORD& connection_ms,
                            DWORD& transaction_ms) const {
    if (!automation_) {
        return E_UNEXPECTED;
    }
    HRESULT result = automation_->get_ConnectionTimeout(&connection_ms);
    if (SUCCEEDED(result)) {
        result = automation_->get_TransactionTimeout(&transaction_ms);
    }
    return result;
}

HRESULT Client::GetTreeScope(TreeScope& scope) const {
    if (!cache_request_) {
        return E_UNEXPECTED;
    }
    return cache_request_->get_TreeScope(&scope);
}

bool Client::Ready() const noexcept {
    return automation_ != nullptr && cache_request_ != nullptr;
}

}  // namespace univni::uia

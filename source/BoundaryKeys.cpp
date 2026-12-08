#include "BoundaryKeys.h"

namespace univni::boundary {

BoundaryKey MapBoundaryKey(UINT virtual_key, bool shift) noexcept {
    switch (virtual_key) {
    case VK_TAB:
        return {'\t', false};
    case VK_RETURN:
        return {'\r', false};
    case VK_OEM_1:
        return {shift ? ':' : ';', shift};
    case VK_OEM_PLUS:
        return {shift ? '+' : '=', shift};
    case VK_OEM_COMMA:
        return {shift ? '<' : ',', shift};
    case VK_OEM_MINUS:
        return {shift ? '_' : '-', shift};
    case VK_OEM_PERIOD:
        return {shift ? '>' : '.', shift};
    case VK_OEM_2:
        return {shift ? '?' : '/', shift};
    case VK_OEM_3:
        return {shift ? '~' : '`', shift};
    case VK_OEM_4:
        return {shift ? '{' : '[', shift};
    case VK_OEM_5:
        return {shift ? '|' : '\\', shift};
    case VK_OEM_6:
        return {shift ? '}' : ']', shift};
    case VK_OEM_7:
        return {shift ? '"' : '\'', shift};
    default:
        break;
    }

    if (shift && virtual_key >= '0' && virtual_key <= '9') {
        static constexpr char shifted_digits[] = ")!@#$%^&*(";
        return {shifted_digits[virtual_key - '0'], true};
    }
    return {};
}

}  // namespace univni::boundary

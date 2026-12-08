#pragma once

#include <windows.h>

namespace univni::boundary {

struct BoundaryKey {
    char character = 0;
    bool upper = false;
};

// Maps the virtual-key boundary set used by main.cpp. Returning character == 0
// means the key is not a punctuation or whitespace boundary.
BoundaryKey MapBoundaryKey(UINT virtual_key, bool shift) noexcept;

}  // namespace univni::boundary

#include "Vni.h"

#include <cstdio>

int main() {
    VikeyDriver driver;
    vniInit(driver);
    const VKEdit edit = driver.press(vniKey('\r'), false);
    std::printf("delete=%d size=%zu first=0x%04X\n", edit.deleteCount,
                edit.text.size(),
                edit.text.empty() ? 0 : unsigned(edit.text.front()));
    return edit.deleteCount == 0 && edit.text.size() == 1 &&
                   edit.text.front() == u'\n'
               ? 0
               : 1;
}

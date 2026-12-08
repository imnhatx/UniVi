#include "BoundaryKeys.h"
#include "Vni.h"

#include <codecvt>
#include <cstdio>
#include <string>

namespace {

struct ApplyResult {
    std::u16string text;
    int delete_count = 0;
    int language = 1;
};

std::string Utf8(const std::u16string& value) {
    return std::wstring_convert<
               std::codecvt_utf8_utf16<char16_t>, char16_t>{}
        .to_bytes(value);
}

void ApplyEdit(std::u16string& text, int& delete_count, const VKEdit& edit) {
    delete_count = edit.deleteCount;
    for (int index = 0; index < edit.deleteCount && !text.empty(); ++index) {
        text.pop_back();
    }
    text += edit.text;
}

void PressAscii(VikeyDriver& driver, std::u16string& text, int& delete_count,
                unsigned char character) {
    const bool shift = character >= 'A' && character <= 'Z';
    ApplyEdit(text, delete_count, driver.press(vniKey(char(character)), shift));
}

ApplyResult TypeBoundary(const std::string& prefix, UINT virtual_key,
                         bool shift, int repeat = 1,
                         const std::string& suffix = {}) {
    VikeyDriver driver;
    vniInit(driver);
    std::u16string text;
    int delete_count = 0;

    for (unsigned char character : prefix) {
        PressAscii(driver, text, delete_count, character);
    }
    const univni::boundary::BoundaryKey mapped =
        univni::boundary::MapBoundaryKey(virtual_key, shift);
    if (mapped.character == 0) {
        std::fprintf(stderr, "boundary key was not mapped: VK=%u shift=%d\n",
                     virtual_key, int(shift));
        return {text, delete_count, driver.language()};
    }
    for (int index = 0; index < repeat; ++index) {
        VKEdit edit = driver.press(vniKey(mapped.character), mapped.upper);
        if (virtual_key == VK_TAB || virtual_key == VK_RETURN) {
            if (!edit.text.empty() &&
                (edit.text.back() == u'\n' || edit.text.back() == u'\t')) {
                edit.text.pop_back();
            }
            // main.cpp injects any replacement prefix, then lets Windows supply
            // the physical Tab/Enter and all subsequent native behavior.
            ApplyEdit(text, delete_count, edit);
            text.push_back(virtual_key == VK_TAB ? u'\t' : u'\r');
        } else {
            ApplyEdit(text, delete_count, edit);
        }
    }
    for (unsigned char character : suffix) {
        PressAscii(driver, text, delete_count, character);
    }
    return {text, delete_count, driver.language()};
}

int failures = 0;

void Expect(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

void TestMappedKeys() {
    struct KeyCase {
        UINT virtual_key;
        bool shift;
        char expected;
    };
    const KeyCase cases[] = {
        {VK_TAB, false, '\t'},
        {VK_RETURN, false, '\r'},
        {VK_OEM_1, false, ';'},
        {VK_OEM_1, true, ':'},
        {VK_OEM_PLUS, false, '='},
        {VK_OEM_PLUS, true, '+'},
        {VK_OEM_COMMA, false, ','},
        {VK_OEM_COMMA, true, '<'},
        {VK_OEM_MINUS, false, '-'},
        {VK_OEM_MINUS, true, '_'},
        {VK_OEM_PERIOD, false, '.'},
        {VK_OEM_PERIOD, true, '>'},
        {VK_OEM_2, false, '/'},
        {VK_OEM_2, true, '?'},
        {VK_OEM_3, false, '`'},
        {VK_OEM_3, true, '~'},
        {VK_OEM_4, false, '['},
        {VK_OEM_4, true, '{'},
        {VK_OEM_5, false, '\\'},
        {VK_OEM_5, true, '|'},
        {VK_OEM_6, false, ']'},
        {VK_OEM_6, true, '}'},
        {VK_OEM_7, false, '\''},
        {VK_OEM_7, true, '"'},
        {'1', true, '!'},
        {'2', true, '@'},
        {'3', true, '#'},
        {'4', true, '$'},
        {'5', true, '%'},
        {'6', true, '^'},
        {'7', true, '&'},
        {'8', true, '*'},
        {'9', true, '('},
        {'0', true, ')'},
    };
    for (const KeyCase& item : cases) {
        const auto mapped =
            univni::boundary::MapBoundaryKey(item.virtual_key, item.shift);
        Expect(mapped.character == item.expected,
               "production boundary mapping returned the wrong character");
        Expect(mapped.upper == item.shift,
               "production boundary mapping returned the wrong shift state");
    }
}

void TestCompositionAtProductionBoundaries() {
    struct BoundaryCase {
        UINT virtual_key;
        bool shift;
        const char* expected;
        int repeat;
    };
    const BoundaryCase cases[] = {
        {'1', true, "ỏchestrator!", 1},
        {'2', true, "ỏchestrator@", 1},
        {'3', true, "ỏchestrator#", 1},
        {'4', true, "ỏchestrator$", 1},
        {'5', true, "ỏchestrator%", 1},
        {'6', true, "ỏchestrator^", 1},
        {'7', true, "ỏchestrator&", 1},
        {'8', true, "ỏchestrator*", 1},
        {'9', true, "ỏchestrator(", 1},
        {'0', true, "ỏchestrator)", 1},
        {VK_OEM_2, true, "ỏchestrator?", 1},
        {VK_OEM_PERIOD, false, "ỏchestrator.", 1},
        {VK_OEM_COMMA, false, "ỏchestrator,", 1},
        {VK_OEM_1, false, "ỏchestrator;", 1},
        {VK_OEM_1, true, "ỏchestrator:", 1},
        {VK_OEM_4, false, "ỏchestrator[", 1},
        {VK_OEM_6, false, "ỏchestrator]", 1},
        {VK_OEM_4, true, "ỏchestrator{", 1},
        {VK_OEM_6, true, "ỏchestrator}", 1},
        {VK_TAB, false, "ỏchestrator\t", 1},
        {VK_RETURN, false, "ỏchestrator\r", 1},
        {'1', true, "ỏchestrator!!", 2},
        {VK_OEM_PERIOD, false, "ỏchestrator..", 2},
    };
    for (const BoundaryCase& item : cases) {
        const ApplyResult result =
            TypeBoundary("orchestrator", item.virtual_key, item.shift,
                         item.repeat);
        const std::string actual = Utf8(result.text);
        Expect(actual == item.expected,
               "boundary changed the composed Telex result or appended text");
        if (actual != item.expected) {
            std::fprintf(stderr,
                         "  VK=%u shift=%d repeat=%d actual=%s expected=%s\n",
                         item.virtual_key, int(item.shift), item.repeat,
                         actual.c_str(), item.expected);
        }
    }
}

void TestVietnameseBoundaryComposition() {
    struct VietnameseCase {
        const char* prefix;
        UINT virtual_key;
        bool shift;
        int repeat;
        const char* suffix;
        const char* expected;
    };
    const VietnameseCase cases[] = {
        {"tieengs vieetj", VK_OEM_PERIOD, false, 1, "", "tiếng việt."},
        {"dduwowngf", VK_OEM_COMMA, false, 2, "", "đường,,"},
        {"mifnh", VK_OEM_1, false, 1, "", "mình;"},
        {"suwar", VK_OEM_1, true, 1, "", "sửa:"},
        {"bajn", '1', true, 1, "", "bạn!"},
        {"cacs", VK_OEM_2, true, 1, "", "các?"},
        {"ORCHESTRATOR", '1', true, 1, "", "ỎCHESTRATOR!"},
        {"orchestrator", '1', true, 1, "s", "ỏchestrator!s"},
    };
    for (const VietnameseCase& item : cases) {
        const ApplyResult result =
            TypeBoundary(item.prefix, item.virtual_key, item.shift,
                         item.repeat, item.suffix);
        const std::string actual = Utf8(result.text);
        Expect(actual == item.expected,
               "Telex composition changed at a mapped boundary");
        if (actual != item.expected) {
            std::fprintf(stderr,
                         "  prefix=%s VK=%u shift=%d actual=%s expected=%s\n",
                         item.prefix, item.virtual_key, int(item.shift),
                         actual.c_str(), item.expected);
        }
    }
}

void TestBoundariesNeverRestoreOrDelete() {
    const ApplyResult result = TypeBoundary("orchestrator", VK_TAB, false);
    Expect(result.delete_count == 0,
           "boundary must not delete or replace composed text");
    Expect(result.text == u"ỏchestrator\t",
           "Tab boundary must append exactly once after composed text");
    Expect(result.language == 1,
           "boundary must stay in Vietnamese Telex mode");

    VikeyDriver driver;
    vniInit(driver);
    std::u16string text;
    int delete_count = 0;
    for (unsigned char character : std::string("orchestrator")) {
        PressAscii(driver, text, delete_count, character);
    }
    Expect(Utf8(text) == "ỏchestrator",
           "pre-boundary text must keep the composed Telex result");
    driver.resetContext();
    Expect(driver.language() == 1,
           "focus reset must stay in Vietnamese Telex mode");
}

void TestStandaloneModifiersAtBoundaries() {
    struct StandaloneCase {
        const char* prefix;
        UINT virtual_key;
        bool shift;
        const char* expected;
    };
    const StandaloneCase cases[] = {
        {"s", VK_TAB, false, "s\t"},
        {"S", VK_RETURN, false, "S\r"},
        {"w", VK_OEM_PERIOD, false, "w."},
        {"W", '1', true, "W!"},
        {"s", '1', true, "s!"},
        {"f", VK_OEM_1, false, "f;"},
        {"r", VK_OEM_2, true, "r?"},
        {"x", VK_OEM_COMMA, false, "x,"},
        {"j", VK_OEM_1, true, "j:"},
        {"z", VK_OEM_4, false, "z["},
    };
    for (const StandaloneCase& item : cases) {
        const ApplyResult result =
            TypeBoundary(item.prefix, item.virtual_key, item.shift);
        const std::string actual = Utf8(result.text);
        Expect(actual == item.expected,
               "standalone modifier was not preserved at a boundary");
        Expect(result.delete_count == 0,
               "standalone modifier boundary must not delete text");
        Expect(result.language == 1,
               "standalone modifier boundary must stay Vietnamese");
        if (actual != item.expected) {
            std::fprintf(stderr,
                         "  prefix=%s VK=%u actual=%s expected=%s\n",
                         item.prefix, item.virtual_key, actual.c_str(),
                         item.expected);
        }
    }
}

}  // namespace

int main() {
    TestMappedKeys();
    TestCompositionAtProductionBoundaries();
    TestVietnameseBoundaryComposition();
    TestBoundariesNeverRestoreOrDelete();
    TestStandaloneModifiersAtBoundaries();

    if (failures == 0) {
        std::puts("All boundary mapping and integration tests passed");
    }
    return failures == 0 ? 0 : 1;
}

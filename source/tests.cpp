#include "Vni.h"
#include <cstdio>
#include <codecvt>
#include <string>

static std::string utf8(const std::u16string& s) {
    return std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t>{}.to_bytes(s);
}

static bool shiftedPunctuation(unsigned char c) {
    return c == '~' || c == '!' || c == '@' || c == '#' || c == '$' || c == '%' ||
           c == '^' || c == '&' || c == '*' || c == '(' || c == ')' || c == '_' ||
           c == '+' || c == '{' || c == '}' || c == '|' || c == ':' || c == '"' ||
           c == '<' || c == '>' || c == '?';
}

struct Run {
    std::u16string text;
    int language;
    int autoSwitches;
    int undos;
};

static Run type(const std::string& keys) {
    VikeyDriver d;
    vniInit(d);
    std::u16string text;
    for (unsigned char c : keys) {
        if (c == '\x01') {
            d.resetContext();
            continue;
        }
        if (c == '\x02') {
            d.autoSwitch = false;
            continue;
        }
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == ' ' || c == '\b' || c == '\t' || c == '\n' || c == '\r' ||
            shiftedPunctuation(c) || (c >= 0x21 && c <= 0x7e)) {
            const bool shift = (c >= 'A' && c <= 'Z') || shiftedPunctuation(c);
            VKEdit edit = d.press(vniKey(char(c)), shift);
            for (int n = 0; n < edit.deleteCount && !text.empty(); n++) text.pop_back();
            text += edit.text;
        } else {
            d.resetContext();
            text.push_back(char16_t(c));
        }
    }
    return {text, d.language(), d.autoSwitches, d.undos};
}

int main() {
    struct Case { const char* keys; const char* want; };
    const Case cases[] = {
        // Standalone modifiers stay literal.
        {"s", "s"}, {"f", "f"}, {"r", "r"}, {"x", "x"}, {"j", "j"}, {"w", "w"}, {"z", "z"},
        {"S", "S"}, {"F", "F"}, {"R", "R"}, {"X", "X"}, {"J", "J"}, {"W", "W"},
        {"s f r x j w", "s f r x j w"}, {"ss ff rr xx jj ww", "ss ff rr xx jj ww"},
        {"s ", "s "}, {"S ", "S "}, {"w ", "w "}, {"W ", "W "},
        {"s\t", "s\t"}, {"S\n", "S\n"},
        {"s\b", ""}, {"s\bs", "s"}, {"w\bw", "w"},
        {"s\x01w", "sw"}, {"s \x01" "aw", "s ă"},
        {"s.", "s."}, {"w!", "w!"},
        {"f ", "f "}, {"r ", "r "}, {"x ", "x "}, {"j ", "j "}, {"z ", "z "},
        {"F!R?X;J:Z.", "F!R?X;J:Z."},

        // Valid Telex context composes the requested sequences and still survives
        // native whitespace/punctuation boundaries.
        {"aw ", "ă "}, {"uw ", "ư "}, {"ow ", "ơ "}, {"tieengs\t", "tiếng\t"}, {"dd!", "đ!"},

        // All five tones on each Vietnamese vowel.
        {"as", "á"}, {"af", "à"}, {"ar", "ả"}, {"ax", "ã"}, {"aj", "ạ"},
        {"es", "é"}, {"ef", "è"}, {"er", "ẻ"}, {"ex", "ẽ"}, {"ej", "ẹ"},
        {"is", "í"}, {"if", "ì"}, {"ir", "ỉ"}, {"ix", "ĩ"}, {"ij", "ị"},
        {"os", "ó"}, {"of", "ò"}, {"or", "ỏ"}, {"ox", "õ"}, {"oj", "ọ"},
        {"us", "ú"}, {"uf", "ù"}, {"ur", "ủ"}, {"ux", "ũ"}, {"uj", "ụ"},
        {"ys", "ý"}, {"yf", "ỳ"}, {"yr", "ỷ"}, {"yx", "ỹ"}, {"yj", "ỵ"},

        // Vowel modifiers, including tone after a modifier.
        {"aa", "â"}, {"ee", "ê"}, {"oo", "ô"}, {"aw", "ă"}, {"ow", "ơ"}, {"uw", "ư"}, {"uow", "ươ"},
        {"aas", "ấ"}, {"eef", "ề"}, {"oor", "ổ"}, {"awx", "ẵ"}, {"owj", "ợ"}, {"uwf", "ừ"}, {"uowf", "ườ"},

        // Z removes the tone and preserves the vowel shape. A second z is literal.
        {"asz", "a"}, {"aaz", "âz"}, {"awz", "ăz"}, {"eez", "êz"}, {"ooz", "ôz"},
        {"owz", "ơz"}, {"uwz", "ưz"}, {"uowz", "ươz"}, {"AASZ", "Â"},
        {"awxz", "ă"}, {"oorz", "ô"}, {"owjz", "ơ"}, {"uwfz", "ư"},
        {"ddz", "đz"}, {"DDZ", "ĐZ"}, {"DDUWOWNGfZ", "ĐƯƠNG"},
        {"keosooooz", "keoooo"}, {"keosz", "keo"}, {"tieengsz", "tiêng"},
        {"dduwowngfz", "đương"}, {"TIEENGSZ", "TIÊNG"}, {"TieengsZ", "Tiêng"},
        {"tieengszz", "tiêngz"}, {"keosoooozz", "keooooz"},
        {"tieengsz.", "tiêng."}, {"tieengsz,", "tiêng,"}, {"tieengsz ", "tiêng "},
        {"tieengsz\t", "tiêng\t"}, {"tieengsz\n", "tiêng\n"},
        {"tieengszs", "tiếng"}, {"tieengsz\bs", "tiến"}, {"aftzs", "át"},
        {"lazy", "lazy"}, {"zui", "zui"}, {"xyz", "xyz"}, {"qwertyz", "qwertyz"},
        {"123z", "123z"}, {"a1z", "a1z"},
        {"z", "z"}, {"zz", "zz"}, {"orchestrator z", "ỏchestrator z"},
        {"orchestrator.z", "ỏchestrator.z"}, {"orchestrator zz", "ỏchestrator zz"},
        {"asz,", "a,"}, {"asz z", "a z"}, {"tieengs,z", "tiếng,z"},
        {"tieengs z", "tiếng z"}, {"tieengsz tieengs", "tiêng tiếng"},

        // D and the requested complete examples.
        {"dd", "đ"}, {"DD", "Đ"}, {"Dd", "Đ"}, {"dD", "đ"}, {"dda", "đa"},
        {"tieengs", "tiếng"}, {"vieetj", "việt"}, {"tieengs vieetj", "tiếng việt"},
        {"dduwowngf", "đường"}, {"nguowif", "người"}, {"nghieengs", "nghiếng"},

        // Case handling at the start of words.
        {"Tieengs", "Tiếng"}, {"Vieetj", "Việt"}, {"TIEENGS", "TIẾNG"}, {"VIEETJ", "VIỆT"},
        {"DDuowngf", "Đường"}, {"DDUWOWNGf", "ĐƯỜNG"}, {"Nguowif", "Người"}, {"NGUOWIF", "NGƯỜI"},
        {"AS", "Á"}, {"Aas", "Ấ"},

        // Invalid bases and isolated modifiers remain literal.
        {"bw", "bw"}, {"qw", "qw"}, {"thw", "thw"}, {"ngw", "ngw"}, {"abcw", "abcw"},
        {"abcws", "abcws"}, {"abcwz", "abcwz"}, {"abcs", "abcs"}, {"abs", "abs"}, {"aqs", "aqs"},
        {"xyz", "xyz"}, {"qwerty", "qwerty"}, {"hello world", "hello world"},

        // Repeated modifiers undo cleanly and leave the second modifier literal.
        {"ass", "as"}, {"aff", "af"}, {"arr", "ar"}, {"axx", "ax"}, {"ajj", "aj"},
        {"aww", "aw"}, {"aaww", "aw"}, {"aass", "âs"}, {"ddd", "dd"}, {"a\bs", "s"},

        // Undoing a Telex modifier keeps the rest of this word literal.
        {"dee", "dê"}, {"deee", "dee"}, {"deeers", "deers"}, {"deeepseek", "deepseek"},
        {"DeeepsEek", "DeepsEek"}, {"DEEEPSEEK", "DEEPSEEK"},
        {"aassz", "âsz"}, {"aasszs", "âszs"}, {"theseezs", "thees"}, {"deeepz", "deepz"},
        {"deee\bs", "dé"}, {"deee \bs", "dees"},
        {"deee \b\bs", "dé"}, {"deee,\b\bs", "dé"},
        {"chaoff\bf", "chào"}, {"aww\bw", "ă"}, {"ddd\bd", "đ"},
        {"deee\b\b\baw", "ă"}, {"deeepseek tieengs", "deepseek tiếng"},
        {"deeepseek,tieengs", "deepseek,tiếng"}, {"deeepseek>tieengs", "deepseek>tiếng"},
        {"deeepseek.tieengs", "deepseek.tiếng"}, {"...tieengs", "...tiếng"},
        {"thooongf", "thoòng"},

        // Vowel changes must replace the entire affected part of the word.
        {"uofw", "ườ"}, {"dduofwng", "đường"}, {"thuowfng", "thường"},
        {"thesee", "thée"}, {"thurfww", "thùw"}, {"uowo", "uô"},
        {"quowi", "quơi"}, {"gieeuw", "giêuw"},

        // Backspace after fully composed letters, partial words and the whole word.
        {"tieengs\bg", "tiếng"},
        {"tieengs\b\bng", "tiếng"},
        {"tieengs\b\b\bng", "ting"},
        {"tieengs\b\b\b\bng", "tng"},
        {"tieengs\b\b\b\b\btieengs", "tiếng"},
        {"vieetj\b\b\b\btieengs", "tiếng"},

        // Word boundaries, punctuation and context resets.
        {"tieengs. vieetj", "tiếng. việt"},
        {"as,aw", "á,ă"}, {"as!aw", "á!ă"}, {"as/as", "á/á"}, {"[as]", "[á]"},
        {"a!as", "a!á"}, {"as. s", "á. s"}, {"aw- s", "ă- s"}, {"!s", "!s"},
        {"1s", "1s"}, {"s1", "s1"},

        // Every number key is literal in Telex.
        {"1234567890", "1234567890"}, {"2026", "2026"}, {"a1", "a1"}, {"a123", "a123"},
        {"as1", "á1"}, {"a1s", "a1s"}, {"123s", "123s"}, {"1s2", "1s2"}, {"s 1", "s 1"},
        {"A1", "A1"},

        // English-looking input uses the same Telex rules; no boundary restoration or
        // language switch is performed.
        {"orchestrator", "ỏchestrator"},
        {"orchestrator ", "ỏchestrator "},
        {"deepseek", "dépeek"},
        {"deepseek ", "dépeek "},
        {"Linux", "Linux"},
        {"Linux.", "Linux."},
        {"technical ", "technical "},
        {"Orchestrator!", "Ỏchestrator!"},
        {"DEEPSEEK?", "DÉPEEK?"},
        {"software ", "sòtware "}, {"research ", "rểach "}, {"testing ", "téting "},
        {"password ", "pasword "}, {"or ", "ỏ "}, {"this ", "thí "},
        {"orchestrator tieengs vieetj ", "ỏchestrator tiếng việt "},
        {"tieengs vieetj dduwowngf ", "tiếng việt đường "},
        {"https://example.com", "https://example.com"}, {"foo.bar", "foo.bar"},
        {"my_var", "my_var"}, {"C:\\path", "C:\\path"},

        // Boundaries append exactly once and keep the composed Telex result.
        {"orchestrator.", "ỏchestrator."},
        {"orchestrator,", "ỏchestrator,"},
        {"orchestrator;", "ỏchestrator;"},
        {"orchestrator:", "ỏchestrator:"},
        {"orchestrator!", "ỏchestrator!"},
        {"orchestrator?", "ỏchestrator?"},
        {"orchestrator[", "ỏchestrator["},
        {"orchestrator]", "ỏchestrator]"},
        {"orchestrator{", "ỏchestrator{"},
        {"orchestrator}", "ỏchestrator}"},
        {"orchestrator\t", "ỏchestrator\t"},
        {"orchestrator\n", "ỏchestrator\n"},
        {"orchestrator..", "ỏchestrator.."},
        {"orchestrator .", "ỏchestrator ."},

        // Telex does not spell-correct arbitrary input, flatten doubled keys or lose case.
        {"raaorchestrator ", "rẩochestrator "},
        {"RAORCHESTRATOR ", "RẢOCHESTRATOR "},
        {"deepseeek;", "dépeeek;"},
        {"orchestrator \b", "ỏchestrator"},
        {"orchestrator\b", "ỏchestrato"},
        {"orchestrator.\x01" "deepseek ", "ỏchestrator.dépeek "},

        // Valid Vietnamese keeps its composed accents at the same boundaries.
        {"tieengs vieetj.", "tiếng việt."},
        {"dduwowngf,", "đường,"},
        {"mifnh;", "mình;"},
        {"suwar:", "sửa:"},
        {"bajn!", "bạn!"},
        {"cacs?", "các?"},
        {"hoir\t", "hỏi\t"},

        // A valid composed prefix survives when a boundary follows a run of
        // the same character; a non-repeated suffix still restores raw keys.
        {"keosooooo ", "kéooooo "},
        {"keosoooooo ", "kéoooooo "},
        {"tieengsooooo ", "tiếngooooo "},
        {"vieetjoooo ", "việtoooo "},
        {"keosooooo.", "kéooooo."},
        {"keosbbbbb,", "kéobbbbb,"},
        {"KEOSOOOOO ", "KÉOOOOO "},
        {"keosbcs ", "kéobcs "},
        {"keosbcs tieengs ", "kéobcs tiếng "},
        {"keosooooo tieengs ", "kéooooo tiếng "},

        // Targeted regressions: codeContext release on Backspace and Vietnamese punctuation
        {"a.\b\baw", "ă"},
        {"foo.bar\b\b\b\b\b\b\baw", "ă"},
        {"my_var\b\b\b\b\b\baw", "ă"},
        {"a.\b\buw", "ư"},
        {"a.\b\btieengs ", "tiếng "},
        {"tieengs.vieetj ", "tiếng.việt "},
        {"tieengs.vieetj", "tiếng.việt"},
        {"ddang.vieetj ", "đang.việt "},
        {"foo.bar\b\bbaz ", "foo.bbaz "},
        {"my_var\b\b123 ", "my_v123 "},
        {"a. aw ", "a. ă "}
    };

    int failed = 0;
    int total = 0;
    for (const Case& c : cases) {
        const Run run = type(c.keys);
        const std::string actual = utf8(run.text);
        const bool ok = actual == c.want;
        std::printf("%s %-30s => %-22s (want %s)\n", ok ? "PASS" : "FAIL", c.keys, actual.c_str(), c.want);
        failed += !ok;
        ++total;
    }

    struct StateCase { const char* keys; const char* want; int language; int minAuto; int undos; };
    const StateCase stateCases[] = {
        // The production driver stays in Vietnamese across words, Backspace and
        // context resets; no automatic switch count is recorded.
        {"orchestrator ", "ỏchestrator ", 1, 0, 0},
        {"orchestrator \b", "ỏchestrator", 1, 0, 0},
        {"orchestrator tieengs ", "ỏchestrator tiếng ", 1, 0, 0},
        {"tieengs vieetj ", "tiếng việt ", 1, 0, 0},
        {"orchestrator \x01", "ỏchestrator ", 1, 0, 0},
        {"orchestrator \x02\x01", "ỏchestrator ", 1, 0, 0},
        {"orchestrator \x01tieengs ", "ỏchestrator tiếng ", 1, 0, 0},
        {"orchestrator \b tieengs ", "ỏchestrator tiếng ", 1, 0, 0}
    };
    for (const StateCase& c : stateCases) {
        const Run run = type(c.keys);
        const std::string actual = utf8(run.text);
        const bool ok = actual == c.want && run.language == c.language &&
                        run.autoSwitches == c.minAuto && run.undos == c.undos;
        std::printf("%s %-30s => %-22s (want %s; language %d, auto >= %d, undos %d)\n",
                    ok ? "PASS" : "FAIL", c.keys, actual.c_str(), c.want,
                    run.language, c.minAuto, run.undos);
        failed += !ok;
        ++total;
    }
    {
        VikeyDriver d;
        vniInit(d);
        d.setLanguage(0);
        bool ok = d.language() == 1;
        d.manualSwitch();
        ok = ok && d.language() == 1;
        d.setLanguage(0);
        d.resetContext();
        ok = ok && d.language() == 1;
        d.autoSwitch = true;
        vAutoSwitchByTyping = 1;
        vRestoreIfWrongSpelling = 1;
        d.press(KEY_SPACE, false);
        ok = ok && vAutoSwitchByTyping == 0 && d.language() == 1;
        vAutoSwitchByTyping = 0;
        vRestoreIfWrongSpelling = 0;
        std::printf("%s production language lock => language %d, auto %d\n",
                    ok ? "PASS" : "FAIL", d.language(), vAutoSwitchByTyping);
        failed += !ok;
        ++total;
    }
    const size_t passed = size_t(total - failed);
    std::printf("%zu/%d passed\n", passed, total);
    return failed ? 1 : 0;
}

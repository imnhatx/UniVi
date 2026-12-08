//
//  Driver.cpp
//  Vikey
//

#include "Driver.h"
#include <cstring>

static Uint16 letterKeys[26] = {KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,
                                KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z};
static bool isLetterKey(Uint16 key) { for (Uint16 k : letterKeys) if (k == key) return true; return false; }
static bool isWhitespace(Uint16 key) { return key == KEY_SPACE || key == KEY_RETURN || key == KEY_ENTER || key == KEY_TAB; }
static bool isWordStart(Uint16 key, bool shift) { return isWhitespace(key) || (key == KEY_9 && shift) || key == KEY_LEFT_BRACKET || key == KEY_QUOTE; }
static char16_t charOf(Uint32 d) { return (d & CHAR_CODE_MASK) ? (char16_t)(d & 0xFFFF) : (char16_t)keyCodeToCharacter(d); }
static char16_t typedChar(Uint16 key, bool shift) {
    if (key == KEY_RETURN || key == KEY_ENTER) return u'\n';
    if (key == KEY_TAB) return u'\t';
    return keyCodeToCharacter(key | (shift ? CAPS_MASK : 0));
}
static bool containsCodeMarker(const std::u16string& s) {
    return (s.find(u':') != std::u16string::npos && s.find(u'/') != std::u16string::npos) ||
           s.find(u'_') != std::u16string::npos ||
           s.find(u'\\') != std::u16string::npos || s.find(u'@') != std::u16string::npos;
}

static bool containsVietnameseAccent(const std::u16string& s) {
    for (char16_t c : s) {
        if (c > 127) return true;
    }
    return false;
}

VikeyDriver::VikeyDriver() { H = (vKeyHookState*)vKeyInit(); }

void VikeyDriver::engineOutput(VKEdit& e, Uint16 key, bool shift) {
    e.deleteCount = H->backspaceCount;
    for (int i = H->newCharCount - 1; i >= 0; i--) e.text.push_back(charOf(H->charData[i]));
    if (H->code == vRestore || H->code == vRestoreAndStartNewSession) { char16_t ch = typedChar(key, shift); if (ch) e.text.push_back(ch); }
    if (H->code == vRestoreAndStartNewSession) startNewSession();
}

void VikeyDriver::rememberFix(int corrected, Uint16 key, bool shift, bool preferRestoredKeys) {
    undoActive = false;
    char16_t brk = typedChar(key, shift);
    if (!brk || brk == u'\n' || vAutoSwitchUndoCount <= 0 || corrected <= 0) return;
    //only a fix of the last word is undone; one that also fixed earlier words stays (D20)
    for (int x = 0; x < vAutoSwitchUndoCount; x++)
        if ((vAutoSwitchUndoData[x] & 0xFFFF) == KEY_SPACE && !(vAutoSwitchUndoData[x] & CHAR_CODE_MASK)) return;
    const Uint32* undoData = vAutoSwitchUndoData;
    int undoCount = vAutoSwitchUndoCount;
    if (preferRestoredKeys && vAutoSwitchRestoredCount > 0) {
        undoData = vAutoSwitchRestoredKeys;
        undoCount = vAutoSwitchRestoredCount;
    }
    undoText.clear();
    for (int x = 0; x < undoCount; x++) undoText.push_back(charOf(undoData[x]));
    //like the Mac: Backspace takes the break key too, the cursor ends up at the end of the original word
    undoKeyCount = 0;
    for (int x = 0; x < undoCount && x < MAX_BUFF; x++) {
        if (undoData[x] & CHAR_CODE_MASK) { undoKeyCount = 0; break; }
        undoKeys[undoKeyCount++] = undoData[x];
    }
    undoRemove = corrected + 1;
    undoLanguage = vLanguage;
    undoActive = true;
}

void VikeyDriver::switchTo(int lang) { codeContext = false; currentToken.clear(); vLanguage = lang; startNewSession(); vAutoSwitchForget(); autoSwitches++; }

void VikeyDriver::updatePause(double) {
    // Univi is Vietnamese-only: no timer or setting may re-enable auto switching.
    paused = false;
    vAutoSwitchByTyping = 0;
}

void VikeyDriver::manualSwitch(double) {
    // Kept for API compatibility: a manual switch can only clear the current word,
    // never leave Vietnamese mode.
    vLanguage = 1;
    vAutoSwitchByTyping = 0;
    clearContext();
}

void VikeyDriver::setLanguage(int language) {
    (void)language;
    if (vLanguage == 1) return;
    vLanguage = 1;
    clearContext();
}

void VikeyDriver::resetContext() {
    clearContext();
    // A new field or cursor position always starts in Vietnamese Telex.
    vLanguage = 1;
}

void VikeyDriver::clearContext() {
    undoActive = false; undoneCount = 0; codeContext = false;
    currentToken.clear();
    enCount = 0; enValid = true; enEraseRemaining = 0; prevN = 0; enAfterDouble = false;
    startNewSession();
    vAutoSwitchForget();
    vAutoSwitchRequest = -1;
}

VKEdit VikeyDriver::press(Uint16 key, bool shift, double now) {
    VKEdit e;
    updatePause(now);
    vLanguage = 1;          // production typing path is always Vietnamese
    vAutoSwitchRequest = -1;
#ifdef AS_DEBUG_DRIVER
    std::fprintf(stderr, "press key=%u shift=%d undoActive=%d undos=%d lang=%d undoRemove=%d undoCount=%d autoReq=%d\n", (unsigned)key, shift, undoActive, undos, vLanguage, undoRemove, vAutoSwitchUndoCount, vAutoSwitchRequest);
#endif
    // Editing an automatically converted Vietnamese word must operate on the visible word.
    // vAutoSwitchForget retained its composition and trailing separator for normal Backspace.
    if (key == KEY_DELETE && undoActive && vLanguage == 1 && undoLanguage == 0)
        undoActive = false;
    //Backspace right after an auto-fix puts the typed keys and the language back
    if (key == KEY_DELETE && undoActive) {
        undoActive = false;
        e.deleteCount = undoRemove;
        e.text = undoText;
        vLanguage = 1;
        startNewSession();
        vAutoSwitchForget();
        enCount = 0; enValid = false; enEraseRemaining = 0; prevN = 0; enAfterDouble = false; undoneCount = 0;
        //back in English with the typed keys on screen: they are the current word again ("vaay" + "j" -> "vậy")
        if (vLanguage == 0 && undoKeyCount > 0) {
            memcpy(enKeys, undoKeys, undoKeyCount * sizeof(Uint32)); enCount = undoKeyCount; enValid = true;
            memcpy(undoneKeys, undoKeys, undoKeyCount * sizeof(Uint32)); undoneCount = undoKeyCount;
        }
        undos++;
        for (int n = 0; n < e.deleteCount && !currentToken.empty(); ++n) currentToken.pop_back();
        currentToken += e.text;
#ifdef AS_DEBUG_DRIVER
        std::fprintf(stderr, "undo branch -> undos=%d lang=%d textChars=%d remove=%d\n", undos, vLanguage, (int)e.text.size(), e.deleteCount);
#endif
        return e;
    }
    undoActive = false;
    if (codeContext) {
        if (isWhitespace(key)) {
            char16_t ch = typedChar(key, shift); if (ch) e.text.push_back(ch);
            codeContext = false;
            currentToken.clear();
            enCount = 0; enValid = isWordStart(key, shift); enEraseRemaining = 0;
        } else if (key == KEY_DELETE) {
            e.deleteCount = 1;
            if (!currentToken.empty()) currentToken.pop_back();
            if (!containsCodeMarker(currentToken)) {
                codeContext = false;
                startNewSession();
                vAutoSwitchForget();
            }
        } else {
            char16_t ch = typedChar(key, shift);
            if (ch) {
                e.text.push_back(ch);
                currentToken.push_back(ch);
            }
        }
        return e;
    }
    if (vLanguage == 1) {
        bool codeDot = false;
        if (key == KEY_DOT && !shift && !currentToken.empty() && !vKeyIsLiteralWord()) {
            const char16_t preceding = currentToken.back();
            const bool alphanumeric = (preceding >= u'a' && preceding <= u'z') ||
                                      (preceding >= u'A' && preceding <= u'Z') ||
                                      (preceding >= u'0' && preceding <= u'9');
            codeDot = alphanumeric && !containsVietnameseAccent(currentToken);
        }
        vKeyHandleEvent(vKeyEvent::Keyboard, vKeyEventState::KeyDown, key, shift ? 1 : 0, false);
        if (H->code == vDoNothing) {
            if (key == KEY_DELETE) e.deleteCount = 1;
            else { char16_t ch = typedChar(key, shift); if (ch) e.text.push_back(ch); }
        } else {
            // The engine may still ask to switch languages internally; ignore it.
            // Telex output is applied as-is and no English mode is entered.
            engineOutput(e, key, shift);
            vAutoSwitchRequest = -1;
        }
        for (int n = 0; n < e.deleteCount && !currentToken.empty(); ++n) currentToken.pop_back();
        if (isWhitespace(key)) {
            currentToken.clear();
        } else {
            currentToken += e.text;
        }
        if (codeDot || (key == KEY_MINUS && shift) || containsCodeMarker(currentToken)) {
            codeContext = true;
            startNewSession();
        }
        return e;
    }
    // English mode
    if (isLetterKey(key)) {
        if (enCount < MAX_BUFF - 2) enKeys[enCount++] = key | (shift ? CAPS_MASK : 0); else { enValid = false; enEraseRemaining = -1; }
        char16_t ch = typedChar(key, shift);
        if (ch) {
            e.text.push_back(ch);
            currentToken.push_back(ch);
        }
        return e;
    }
    if (key == KEY_DELETE) {
        enAfterDouble = false; // its original spelling no longer matches the edited word
        if (enCount > 0) {
            enCount--;
            if (enCount == 0 && enEraseRemaining == 0 && enValid && vAutoSwitchByTyping) {
                switchTo(1);
                e.languageChanged = true;
            }
        }
        else if (enEraseRemaining > 0) {
            if (--enEraseRemaining == 0 && vAutoSwitchByTyping) {
                enValid = true;
                switchTo(1); // the word that caused the automatic switch is gone
                e.languageChanged = true;
            }
        } else if (enEraseRemaining == 0 && enValid && prevN > 0) {
            // Only the separator is being deleted: the preceding tracked word is still on screen.
            enCount = prevCounts[0];
            memcpy(enKeys, prevKeys[0], enCount * sizeof(Uint32));
            prevN = 0;
        } else {
            enValid = false;
            // No reliable word buffer remains (e.g. after a click or extra spaces). Start fresh
            // for the replacement text, but only while automatic language switching is enabled.
            if (enEraseRemaining == 0 && vAutoSwitchByTyping) {
                switchTo(1);
                e.languageChanged = true;
            }
        }
        if (enCount == 0 && enEraseRemaining == 0) { prevN = 0; undoneCount = 0; }
        e.deleteCount = 1;
        if (!currentToken.empty()) currentToken.pop_back();
        return e;
    }
    bool digit = false;
    for (Uint16 d : {KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9}) if (key == d) digit = true;
    if (digit && !shift) {   // digits after a space start a word of their own ("5trawm" -> "5trăm", D33); glued to letters, a code
        enValid = enCount == 0 && enValid; enCount = 0; enEraseRemaining = 0; prevN = 0; enAfterDouble = false;
        char16_t ch = typedChar(key, shift);
        if (ch) {
            e.text.push_back(ch);
            currentToken.push_back(ch);
        }
        return e;
    }
    bool wordEnd = key == KEY_SPACE || key == KEY_COMMA || key == KEY_DOT || key == KEY_SEMICOLON || key == KEY_RETURN || key == KEY_ENTER ||
                   (shift && (key == KEY_SLASH || key == KEY_1 || key == KEY_QUOTE || key == KEY_0));
    int count = enCount; bool valid = enValid;
    bool afterDouble = enAfterDouble; enAfterDouble = false;
    if (afterDouble && wordEnd && vAutoSwitchFixDoubledKey(enKeys, count)) {
        enCount = 0; enValid = isWhitespace(key); enEraseRemaining = 0; prevN = 0;
        int corrected = H->newCharCount;
        engineOutput(e, key, shift);
        rememberFix(corrected, key, shift);
        for (int n = 0; n < e.deleteCount && !currentToken.empty(); ++n) currentToken.pop_back();
        currentToken += e.text;
        return e;
    }
    enCount = 0; enValid = isWordStart(key, shift); enEraseRemaining = 0;
    const Uint32* prev[2] = {prevKeys[0], prevKeys[1]};
    vAutoSwitchPrevRestored = prevRestored && prevN >= 1;
    bool same = undoneCount > 0 && count == undoneCount && !memcmp(enKeys, undoneKeys, count * sizeof(Uint32));
    if (wordEnd) undoneCount = 0;
    bool converted = wordEnd && valid && count >= 2 && !same && vAutoSwitchCheckEnglishWord(enKeys, count, prev, prevCounts, prevN);
    if (!converted && key == KEY_SPACE && valid && count >= 1) {
        prevRestored = false;
        memcpy(prevKeys[1], prevKeys[0], sizeof(prevKeys[0])); prevCounts[1] = prevCounts[0];
        memcpy(prevKeys[0], enKeys, count * sizeof(Uint32)); prevCounts[0] = count; if (prevN < 2) prevN++;
    } else prevN = 0;
    if (converted) {
        int corrected = H->newCharCount;
        engineOutput(e, key, shift);
        rememberFix(corrected, key, shift);
        switchTo(1);
        e.languageChanged = true;
        for (int n = 0; n < e.deleteCount && !currentToken.empty(); ++n) currentToken.pop_back();
        currentToken += e.text;
        return e;
    }
    char16_t ch = typedChar(key, shift);
    if (ch) {
        e.text.push_back(ch);
        if (isWhitespace(key)) currentToken.clear();
        else currentToken.push_back(ch);
    }
    return e;
}

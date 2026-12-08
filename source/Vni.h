#pragma once
#include "Engine/Driver.h"
// Windows key codes -> the engine's platform-neutral key codes.
inline Uint16 vniKey(char c){
 static const Uint16 letters[]={KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z};
 static const Uint16 digits[]={KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9};
 if(c>='A'&&c<='Z')c+=32;
 if(c>='a'&&c<='z')return letters[c-'a'];
 if(c>='0'&&c<='9')return digits[c-'0'];
 switch(c){
 case ' ':return KEY_SPACE;case '\b':return KEY_DELETE;case '\t':return KEY_TAB;
 case '\n':case '\r':return KEY_RETURN;
 case '.':case '>':return KEY_DOT;case ',':case '<':return KEY_COMMA;
 case ';':case ':':return KEY_SEMICOLON;case '/':case '?':return KEY_SLASH;
 case '\'':case '"':return KEY_QUOTE;case '\\':case '|':return KEY_BACK_SLASH;
 case '-':case '_':return KEY_MINUS;case '=':case '+':return KEY_EQUALS;
 case '`':case '~':return KEY_BACKQUOTE;
 case '[':case '{':return KEY_LEFT_BRACKET;case ']':case '}':return KEY_RIGHT_BRACKET;
 case '!':return KEY_1;case '@':return KEY_2;case '#':return KEY_3;case '$':return KEY_4;case '%':return KEY_5;
 case '^':return KEY_6;case '&':return KEY_7;case '*':return KEY_8;case '(':return KEY_9;case ')':return KEY_0;
 default:return KEY_ESC;
 }
}
inline void vniInit(VikeyDriver& d){
 d.autoSwitch=false;d.pauseAfterManual=0;
 vLanguage=1;vCheckSpelling=1;vRestoreIfWrongSpelling=0;vAutoSwitchByTyping=0;vTeencode=0;
 vTelexStyle=1; // Simple Telex 1: a lone w stays w; aw/ow/uw still compose.
 d.resetContext();
}

/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#include "codepages.h"


#pragma GCC optimize ("O2")



namespace fabgl {



///////////////////////////////////////////////////////////////////////////////////
// Codepage 437

const VirtualKeyToASCII VK2ASCII437[] = {

  { VK_GRAVE_a,      0x85 },    // à
  { VK_GRAVE_e,      0x8a },    // è
  { VK_ACUTE_e,      0x82 },    // é
  { VK_GRAVE_i,      0x8d },    // ì
  { VK_GRAVE_o,      0x95 },    // ò
  { VK_GRAVE_u,      0x97 },    // ù
  { VK_CEDILLA_c,    0x87 },    // ç
  { VK_ESZETT,       0xe1 },    // ß
  { VK_UMLAUT_u,     0x81 },    // ü
  { VK_UMLAUT_o,     0x94 },    // ö
  { VK_UMLAUT_a,     0x84 },    // ä
  { VK_ACUTEACCENT,  0x27 },    // ´ -> '  (not in cp437)
  { VK_POUND,        0x9c },    // £
  { VK_EURO,         0xee },    // € -> ε  (not in cp437)
  { VK_DEGREE,       0xf8 },    // °
  { VK_NEGATION,     0xaa },    // ¬
  { VK_SQUARE,       0xfd },    // ²
  { VK_MU,           0xe6 },    // µ
  { VK_CEDILLA_C,    0x80 },    // Ç
  { VK_TILDE_n,      0xa4 },    // ñ
  { VK_TILDE_N,      0xa5 },    // Ñ
  { VK_UPPER_a,      0xa6 },    // ª
  { VK_ACUTE_a,      0xa0 },    // á
  { VK_ACUTE_o,      0xa2 },    // ó
  { VK_ACUTE_u,      0xa3 },    // ú
  { VK_UMLAUT_i,     0x8b },    // ï
  { VK_EXCLAIM_INV,  0xad },    // ¡
  { VK_QUESTION_INV, 0xa8 },    // ¿
  { VK_ACUTE_A,      0x41 },    // Á -> A  (not in cp437)
  { VK_ACUTE_E,      0x90 },    // É
  { VK_ACUTE_I,      0x49 },    // Í -> I  (not in cp437)
  { VK_ACUTE_O,      0xe0 },    // Ó -> O  (not in cp437)
  { VK_ACUTE_U,      0x55 },    // Ú -> U  (not in cp437)
  { VK_GRAVE_A,      0x41 },    // À -> A  (not in cp437)
  { VK_GRAVE_E,      0x45 },    // È -> E  (not in cp437)
  { VK_GRAVE_I,      0x49 },    // Ì -> I  (not in cp437)
  { VK_GRAVE_O,      0x4f },    // Ò -> O  (not in cp437)
  { VK_GRAVE_U,      0x55 },    // Ù -> U  (not in cp437)
  { VK_INTERPUNCT,   0xfa },    // ·
  { VK_UMLAUT_e,     0x89 },    // ë
  { VK_UMLAUT_A,     0x8e },    // Ä
  { VK_UMLAUT_E,     0x45 },    // Ë -> E  (not in cp437)
  { VK_UMLAUT_I,     0x49 },    // Ï -> I  (not in cp437)
  { VK_UMLAUT_O,     0x99 },    // Ö
  { VK_UMLAUT_U,     0x9a },    // Ü
  { VK_CARET_a,      0x83 },    // â
  { VK_CARET_e,      0x88 },    // ê
  { VK_CARET_i,      0x8c },    // î
  { VK_CARET_o,      0x93 },    // ô
  { VK_CARET_u,      0x96 },    // û
  { VK_CARET_A,      0x41 },    // Â -> A  (not in cp437)
  { VK_CARET_E,      0x45 },    // Ê -> E  (not in cp437)
  { VK_CARET_I,      0x49 },    // Î -> I  (not in cp437)
  { VK_CARET_O,      0x4f },    // Ô -> O  (not in cp437)
  { VK_CARET_U,      0x55 },    // Û -> U  (not in cp437)
  { VK_TILDE_a,      0x61 },    // ã -> a  (not in cp437)
  { VK_TILDE_A,      0x41 },    // Ã -> A  (not in cp437)
  { VK_TILDE_o,      0x6f },    // õ -> o  (not in cp437)
  { VK_TILDE_O,      0x4f },    // Õ -> O  (not in cp437)
  { VK_GRAVE_y,      0x79 },    // ỳ -> y  (not in cp437)
  { VK_GRAVE_Y,      0x59 },    // Ỳ -> Y  (not in cp437)
  { VK_ACUTE_y,      0x79 },    // ý -> y  (not in cp437)
  { VK_ACUTE_Y,      0x59 },    // Ý -> Y  (not in cp437)
  { VK_CARET_y,      0x79 },    // ŷ -> y  (not in cp437)
  { VK_CARET_Y,      0x59 },    // Ŷ -> Y  (not in cp437)
  { VK_UMLAUT_y,     0x98 },    // ÿ
  { VK_UMLAUT_Y,     0x59 },    // Ÿ -> Y  (not in cp437)

  { VK_NONE,         0x00 },    // end of table
};

const CodePage CodePage437 = {
  437,
  VK2ASCII437,
};



///////////////////////////////////////////////////////////////////////////////////
// Codepage 1252

const VirtualKeyToASCII VK2ASCII1252[] = {
  { VK_GRAVE_a,      0xe0 },    // à
  { VK_GRAVE_e,      0xe8 },    // è
  { VK_ACUTE_e,      0xe9 },    // é
  { VK_GRAVE_i,      0xec },    // ì
  { VK_GRAVE_o,      0xf2 },    // ò
  { VK_GRAVE_u,      0xf9 },    // ù
  { VK_CEDILLA_c,    0xe7 },    // ç
  { VK_ESZETT,       0xdf },    // ß
  { VK_UMLAUT_u,     0xfc },    // ü
  { VK_UMLAUT_o,     0xf6 },    // ö
  { VK_UMLAUT_a,     0xe4 },    // ä
  { VK_ACUTEACCENT,  0xb4 },    // ´
  { VK_POUND,        0xa3 },    // £
  { VK_EURO,         0x80 },    // €
  { VK_DEGREE,       0xb0 },    // °
  { VK_SECTION,      0xa7 },    // §
  { VK_NEGATION,     0xac },    // ¬
  { VK_SQUARE,       0xb2 },    // ²
  { VK_MU,           0xb5 },    // µ
  { VK_CEDILLA_C,    0xc7 },    // Ç
  { VK_TILDE_n,      0xf1 },    // ñ
  { VK_TILDE_N,      0xd1 },    // Ñ
  { VK_UPPER_a,      0xaa },    // ª
  { VK_ACUTE_a,      0xe1 },    // á
  { VK_ACUTE_o,      0xf3 },    // ó
  { VK_ACUTE_u,      0xfa },    // ú
  { VK_UMLAUT_i,     0xef },    // ï
  { VK_EXCLAIM_INV,  0xa1 },    // ¡
  { VK_QUESTION_INV, 0xbf },    // ¿
  { VK_ACUTE_A,      0xc1 },    // Á
  { VK_ACUTE_E,      0xc9 },    // É
  { VK_ACUTE_I,      0xcd },    // Í
  { VK_ACUTE_O,      0xd3 },    // Ó
  { VK_ACUTE_U,      0xda },    // Ú
  { VK_GRAVE_A,      0xc0 },    // À
  { VK_GRAVE_E,      0xc8 },    // È
  { VK_GRAVE_I,      0xcc },    // Ì
  { VK_GRAVE_O,      0xd2 },    // Ò
  { VK_GRAVE_U,      0xd9 },    // Ù
  { VK_INTERPUNCT,   0xb7 },    // ·
  { VK_DIAERESIS,    0xa8 },    // ¨
  { VK_UMLAUT_e,     0xeb },    // ë
  { VK_UMLAUT_A,     0xc4 },    // Ä
  { VK_UMLAUT_E,     0xcb },    // Ë
  { VK_UMLAUT_I,     0xcf },    // Ï
  { VK_UMLAUT_O,     0xd6 },    // Ö
  { VK_UMLAUT_U,     0xdc },    // Ü
  { VK_CARET_a,      0xe2 },    // â
  { VK_CARET_e,      0xea },    // ê
  { VK_CARET_i,      0xee },    // î
  { VK_CARET_o,      0xf4 },    // ô
  { VK_CARET_u,      0xfb },    // û
  { VK_CARET_A,      0xc2 },    // Â
  { VK_CARET_E,      0xca },    // Ê
  { VK_CARET_I,      0xce },    // Î
  { VK_CARET_O,      0xd4 },    // Ô
  { VK_CARET_U,      0xdb },    // Û
  { VK_TILDE_a,      0xe3 },    // ã
  { VK_TILDE_A,      0xc3 },    // Ã
  { VK_TILDE_o,      0xf5 },    // õ
  { VK_TILDE_O,      0xd5 },    // Õ
  { VK_GRAVE_y,      0x79 },    // ỳ -> y  (not in cp1252)
  { VK_GRAVE_Y,      0x59 },    // Ỳ -> Y  (not in cp1252)
  { VK_ACUTE_y,      0xfd },    // ý
  { VK_ACUTE_Y,      0xdd },    // Ý
  { VK_CARET_y,      0x79 },    // ŷ -> y  (not in cp1252)
  { VK_CARET_Y,      0x59 },    // Ŷ -> Y  (not in cp1252)
  { VK_UMLAUT_y,     0xff },    // ÿ
  { VK_UMLAUT_Y,     0x9f },    // Ÿ

  { VK_NONE,         0x00 },    // end of table
};

const CodePage CodePage1252 = {
  1252,
  VK2ASCII1252,
};




///////////////////////////////////////////////////////////////////////////////////
// virtualKeyToASCII


// -1 = virtual key cannot be translated to ASCII
// of VirtualKeyItem uses:
//    - .vk
//    - .CTRL
//    - .SHIFT
//    - .SCROLLLOCK
int virtualKeyToASCII(VirtualKeyItem const & item, CodePage const * codepage)
{
  int r = -1;

  if (item.CTRL) {

      // CTRL + ....

      switch (item.vk) {

        case VK_SPACE:
          r = ASCII_NUL;                    // CTRL SPACE = NUL
          break;

        case VK_BACKSPACE:
          r = ASCII_DEL;                    // CTRL BACKSPACE = DEL
          break;

        case VK_DELETE:
        case VK_KP_DELETE:
          r = ASCII_DEL;                    // DELETE = dEL
          break;

        case VK_RETURN:
        case VK_KP_ENTER:
          r = ASCII_LF;                     // CTRL ENTER = LF
          break;

        case VK_ESCAPE:
          r = ASCII_ESC;                    // CTRL ESCAPE = ESC
          break;

        case VK_2:
          r = ASCII_NUL;                    // CTRL 2 = NUL
          break;

        case VK_6:
          r = ASCII_RS;                     // CTRL 6 = RS
          break;

        case VK_a ... VK_z:
          r = item.vk - VK_a + ASCII_SOH ;  // CTRL alpha = SOH (a) ...SUB (z)
          break;

        case VK_A ... VK_Z:
          r = item.vk - VK_A + ASCII_SOH;   // CTRL alpha = SOH (A) ...SUB (Z)
          break;

        case VK_MINUS:
          r = ASCII_US;                     // CTRL - = US
          break;

        case VK_BACKSLASH:
          r = ASCII_FS;                     // CTRL \ = FS
          break;

        case VK_QUESTION:
          r = ASCII_US;                     // CTRL ? = US
          break;

        case VK_LEFTBRACKET:
          r = ASCII_ESC;                    // CTRL [ = ESC
          break;

        case VK_RIGHTBRACKET:
          r = ASCII_GS;                     // CTRL ] = GS
          break;

        case VK_TILDE:
          r = ASCII_RS;                     // CTRL ~ = RS
          break;

        default:
          break;

      }

  } else {

      switch (item.vk) {

        case VK_BACKSPACE:
          r = ASCII_BS;                     // BACKSPACE = BS
          break;

        case VK_RETURN:
        case VK_KP_ENTER:
          r = ASCII_CR;                     // ENTER = CR
          break;

        case VK_TAB:
          if (!item.SHIFT)
            r = ASCII_HT;                   // TAB = HT
          break;

        case VK_ESCAPE:
          r = ASCII_ESC;                    // ESCAPE = ESC
          break;

        case VK_SCROLLLOCK:
          r = item.SCROLLLOCK ? ASCII_XOFF : ASCII_XON; // SCROLLLOCK = switch XOFF / XON
          break;

        case VK_0 ... VK_9:
          r = item.vk - VK_0 + '0';         // digits
          break;

        case VK_KP_0 ... VK_KP_9:
          r = item.vk - VK_KP_0 + '0';      // keypad digits
          break;

        case VK_a ... VK_z:
          r = item.vk - VK_a + 'a';         // lowercase alpha
          break;

        case VK_A ... VK_Z:
          r = item.vk - VK_A + 'A';         // uppercase alpha
          break;

        case VK_SPACE:
          r = ASCII_SPC;                    // SPACE
          break;

        case VK_QUOTE:
          r = '\'';                         // '
          break;

        case VK_QUOTEDBL:
          r = '"';                          // "
          break;

        case VK_EQUALS:
          r = '=';                          // =
          break;

        case VK_MINUS:
        case VK_KP_MINUS:
          r = '-';                          // -
          break;

        case VK_PLUS:
        case VK_KP_PLUS:
          r = '+';                          // +
          break;

        case VK_KP_MULTIPLY:
        case VK_ASTERISK:
          r = '*';                          // *
          break;

        case VK_KP_DIVIDE:
        case VK_SLASH:
          r = '/';                          // /
          break;

        case VK_KP_PERIOD:
        case VK_PERIOD:
          r = '.';                          // .
          break;

        case VK_COLON:
          r = ':';                          // :
          break;

        case VK_COMMA:
          r = ',';                          // ,
          break;

        case VK_SEMICOLON:
          r = ';';                          // ;
          break;

        case VK_AMPERSAND:
          r = '&';                          // &
          break;

        case VK_VERTICALBAR:
          r = '|';                          // |
          break;

        case VK_HASH:
          r = '#';                          // #
          break;

        case VK_AT:
          r = '@';                          // @
          break;

        case VK_CARET:
          r = '^';                          // ^
          break;

        case VK_DOLLAR:
          r = '$';                          // $
          break;

        case VK_GRAVEACCENT:
          r = 0x60;                         // `
          break;

        case VK_PERCENT:
          r = '%';                          // %
          break;

        case VK_EXCLAIM:
          r = '!';                          // !
          break;

        case VK_LEFTBRACE:
          r = '{';                          // {
          break;

        case VK_RIGHTBRACE:
          r = '}';                          // }
          break;

        case VK_LEFTPAREN:
          r = '(';                          // (
          break;

        case VK_RIGHTPAREN:
          r = ')';                          // )
          break;

        case VK_LESS:
          r = '<';                          // <
          break;

        case VK_GREATER:
          r = '>';                          // >
          break;

        case VK_UNDERSCORE:
          r = '_';                          // _
          break;

        case VK_BACKSLASH:
          r = '\\';                         // backslash
          break;

        case VK_QUESTION:
          r = '?';                          // ?
          break;

        case VK_LEFTBRACKET:
          r = '[';                          // [
          break;

        case VK_RIGHTBRACKET:
          r = ']';                          // ]
          break;

        case VK_TILDE:
          r = '~';                          // ~
          break;

        default:
          // look into codepage table
          if (codepage) {
            for (auto cpitem = codepage->convTable; cpitem->vk != VK_NONE; ++cpitem) {
              if (item.vk == cpitem->vk) {
                r = cpitem->ASCII;
                break;
              }
            }
          }
          break;

      }

  }

  return r;
}




////////////////////////////////////////////////////////////////////////////////////////////////////
// UTF-8 <-> code pages 437 and 1252


// Unicode of the characters 0x80..0xFF of code page 437
static const uint16_t CP437Unicode[128] = {
  0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
  0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
  0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
  0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
  0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
  0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
  0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
  0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
  0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
  0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
  0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
  0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
  0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
  0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
  0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
  0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,
};


// Unicode of the characters 0x80..0x9F of code page 1252 (0xA0..0xFF are the same)
static const uint16_t CP1252Unicode[32] = {
  0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
  0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
  0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
  0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
};


// Unicode characters missing in a code page and what replaces them (never longer than the UTF-8 encoding), sorted.
// \a = bullet
static const struct { uint16_t code; char text[4]; } SimilarChars[] = {
  { 0x00A4, "$" },
  { 0x00A6, "|" },
  { 0x00A8, "\"" },
  { 0x00A9, "c" },
  { 0x00AE, "R" },
  { 0x00B3, "3" },
  { 0x00B4, "'" },
  { 0x00B7, "." },
  { 0x00B8, "," },
  { 0x00B9, "1" },
  { 0x00C0, "A" },
  { 0x00C1, "A" },
  { 0x00C2, "A" },
  { 0x00C3, "A" },
  { 0x00C8, "E'" },
  { 0x00CA, "E" },
  { 0x00CB, "E" },
  { 0x00CC, "I" },
  { 0x00CD, "I" },
  { 0x00CE, "I" },
  { 0x00CF, "I" },
  { 0x00D0, "D" },
  { 0x00D2, "O" },
  { 0x00D3, "O" },
  { 0x00D4, "O" },
  { 0x00D5, "O" },
  { 0x00D7, "x" },
  { 0x00D8, "O" },
  { 0x00D9, "U" },
  { 0x00DA, "U" },
  { 0x00DB, "U" },
  { 0x00DD, "Y" },
  { 0x00E3, "a" },
  { 0x00F0, "d" },
  { 0x00F5, "o" },
  { 0x00F8, "o" },
  { 0x00FD, "y" },
  { 0x00FE, "t" },
  { 0x0100, "A" },
  { 0x0101, "a" },
  { 0x0102, "A" },
  { 0x0103, "a" },
  { 0x0105, "a" },
  { 0x0106, "C" },
  { 0x0107, "c" },
  { 0x0109, "c" },
  { 0x010C, "C" },
  { 0x010D, "c" },
  { 0x010E, "D" },
  { 0x010F, "d" },
  { 0x0110, "D" },
  { 0x0111, "d" },
  { 0x0113, "e" },
  { 0x0117, "e" },
  { 0x0119, "e" },
  { 0x011B, "e" },
  { 0x011E, "G" },
  { 0x011F, "g" },
  { 0x012B, "i" },
  { 0x012F, "i" },
  { 0x0131, "i" },
  { 0x013A, "l" },
  { 0x013E, "l" },
  { 0x0141, "L" },
  { 0x0142, "l" },
  { 0x0144, "n" },
  { 0x0148, "n" },
  { 0x014D, "o" },
  { 0x0151, "o" },
  { 0x0152, "OE" },
  { 0x0153, "oe" },
  { 0x0155, "r" },
  { 0x0159, "r" },
  { 0x015A, "S" },
  { 0x015B, "s" },
  { 0x0160, "S" },
  { 0x0161, "s" },
  { 0x0165, "t" },
  { 0x016B, "u" },
  { 0x016F, "u" },
  { 0x0171, "u" },
  { 0x0173, "u" },
  { 0x0178, "Y" },
  { 0x0179, "Z" },
  { 0x017A, "z" },
  { 0x017B, "Z" },
  { 0x017C, "z" },
  { 0x017D, "Z" },
  { 0x017E, "z" },
  { 0x0192, "f" },
  { 0x0218, "S" },
  { 0x0219, "s" },
  { 0x021B, "t" },
  { 0x0394, "D" },
  { 0x03A3, "S" },
  { 0x03A9, "O" },
  { 0x03B1, "a" },
  { 0x03B2, "b" },
  { 0x03B3, "g" },
  { 0x03B4, "d" },
  { 0x03B5, "e" },
  { 0x03B8, "th" },
  { 0x03BB, "l" },
  { 0x03BC, "u" },
  { 0x03C0, "pi" },
  { 0x03C3, "s" },
  { 0x03C4, "t" },
  { 0x03C6, "f" },
  { 0x03C9, "w" },
  { 0x2002, " " },
  { 0x2003, " " },
  { 0x2007, " " },
  { 0x2008, " " },
  { 0x2009, " " },
  { 0x200A, " " },
  { 0x2010, "-" },
  { 0x2011, "-" },
  { 0x2012, "-" },
  { 0x2013, "-" },
  { 0x2014, "-" },
  { 0x2015, "-" },
  { 0x2018, "'" },
  { 0x2019, "'" },
  { 0x201A, "'" },
  { 0x201B, "'" },
  { 0x201C, "\"" },
  { 0x201D, "\"" },
  { 0x201E, "\"" },
  { 0x201F, "\"" },
  { 0x2022, "\a" },
  { 0x2026, "..." },
  { 0x202F, " " },
  { 0x2032, "'" },
  { 0x2033, "\"" },
  { 0x2039, "'" },
  { 0x203A, "'" },
  { 0x2044, "/" },
  { 0x20AC, "EUR" },
  { 0x2122, "TM" },
  { 0x2190, "<-" },
  { 0x2192, "->" },
  { 0x21D0, "<-" },
  { 0x21D2, "->" },
  { 0x2212, "-" },
  { 0x2217, "*" },
  { 0x2219, "\a" },
  { 0x221A, "v" },
  { 0x221E, "inf" },
  { 0x2248, "~" },
  { 0x2260, "<>" },
  { 0x2261, "=" },
  { 0x2264, "<=" },
  { 0x2265, ">=" },
  { 0x2588, "#" },
  { 0x25A0, "#" },
  { 0x25AA, "\a" },
  { 0x25CF, "\a" },
  { 0x25E6, "\a" },
  { 0x2713, "v" },
  { 0x2714, "v" },
  { 0x2715, "x" },
  { 0x2717, "x" },
  { 0x2718, "x" },
  { 0x27F6, "->" },
  { 0x3000, " " },
};


// character of the code page for a Unicode value >= 0x80, 0 if missing
static int unicodeToCodePage(uint32_t code, int codepage)
{
  // 0xA0 (no-break space) and, with 1252, 0x80..0x9F are missing in many fonts
  if (code == 0x00A0)
    return ' ';
  if (codepage == 1252)
    return code > 0x00A0 && code <= 0x00FF ? code : 0;
  for (int i = 0; i < 127; ++i)
    if (CP437Unicode[i] == code)
      return 0x80 + i;
  return 0;
}


int utf8ToCodePage(char const * text, int length, char * dest, int codepage)
{
  char * d = dest;
  for (int i = 0; i < length; ) {
    uint8_t c = text[i++];
    if (c < 0x80) {
      *d++ = c;
      continue;
    }
    int more = c >= 0xF0 ? 3 : (c >= 0xE0 ? 2 : (c >= 0xC0 ? 1 : 0));
    if (more == 0 || i + more > length)
      continue;     // not UTF-8, or truncated
    uint32_t code = c & (0x3F >> more);
    for (int j = 0; j < more; ++j)
      code = (code << 6) | (text[i++] & 0x3F);
    // emoji, variation selectors, zero width characters
    if (code >= 0x10000 || (code >= 0xFE00 && code <= 0xFE0F) || code == 0xFEFF || code == 0x00AD || (code >= 0x200B && code <= 0x200F))
      continue;
    int ch = unicodeToCodePage(code, codepage);
    if (ch) {
      *d++ = ch;
      continue;
    }
    int lo = 0, hi = sizeof(SimilarChars) / sizeof(SimilarChars[0]) - 1;
    while (lo < hi) {
      int mid = (lo + hi) / 2;
      if (SimilarChars[mid].code < code)
        lo = mid + 1;
      else
        hi = mid;
    }
    if (SimilarChars[lo].code == code) {
      for (char const * s = SimilarChars[lo].text; *s; ++s)
        *d++ = *s == '\a' ? (codepage == 1252 ? 0xB7 : 0xF9) : *s;
    } else if (code >= 0x2500 && code <= 0x257F)
      *d++ = code <= 0x2501 || code == 0x2550 ? '-' : (code <= 0x2503 || code == 0x2551 ? '|' : '+');
    else if (code < 0x2600 || code > 0x27BF)
      *d++ = '?';   // the others are symbols like the emoji
  }
  return (int) (d - dest);
}


int codePageToUTF8(char const * text, int length, char * dest, int codepage)
{
  char * d = dest;
  for (int i = 0; i < length; ++i) {
    uint8_t c = text[i];
    if (c < 0x80) {
      *d++ = c;
      continue;
    }
    uint32_t code = codepage != 1252 ? CP437Unicode[c - 0x80] : (c >= 0xA0 ? c : CP1252Unicode[c - 0x80]);
    if (code == 0)
      continue;
    if (code < 0x800)
      *d++ = 0xC0 | (code >> 6);
    else {
      *d++ = 0xE0 | (code >> 12);
      *d++ = 0x80 | ((code >> 6) & 0x3F);
    }
    *d++ = 0x80 | (code & 0x3F);
  }
  return (int) (d - dest);
}


} // fabgl namespace

/********************************* ls_font: LinnStrument LED Font Drawing *************************
Copyright 2023 Roger Linn Design (https://www.rogerlinndesign.com)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
***************************************************************************************************
These routines allow text to be drawn and scrolled using the LinnStrument LEDS.

Several sized of fonts are defined to take up a different amount of space on the LinnStrument
surface.
**************************************************************************************************/

constexpr byte fontEncodeRow(const char* data, unsigned width, unsigned row, unsigned col) {
  return col == width ? 0 : (byte)((data[row * width + col] != ' ' ? (1u << col) : 0u) |
                                   fontEncodeRow(data, width, row, col + 1));
}

constexpr byte fontSafeRow(const char* data, unsigned width, unsigned height, unsigned row) {
  return row < height ? fontEncodeRow(data, width, row, 0) : byte(0);
}

template<unsigned W, unsigned H, unsigned N> struct FontGlyphBuilder {
  static_assert(W > 0 && W <= 8 && H > 0 && H <= 8 && N == W * H + 1, "font glyph dimensions");
  static constexpr Character make(const char (&data)[N]) {
    return Character{byte(W), {fontSafeRow(data, W, H, 0), fontSafeRow(data, W, H, 1),
      fontSafeRow(data, W, H, 2), fontSafeRow(data, W, H, 3), fontSafeRow(data, W, H, 4),
      fontSafeRow(data, W, H, 5), fontSafeRow(data, W, H, 6), fontSafeRow(data, W, H, 7)}};
  }
};

template<unsigned W, unsigned H, unsigned N> constexpr Character fontMakeGlyph(const char (&data)[N]) {
  return FontGlyphBuilder<W, H, N>::make(data);
}


/******************************************* Tiny Font *******************************************/

static constexpr Character tiny_blank = fontMakeGlyph<2, 4>(
  "  "
  "  "
  "  "
  "  "  );

static constexpr Character tiny_0 = fontMakeGlyph<3, 4>(
  "000"
  "0 0"
  "0 0"
  "000" );

static constexpr Character tiny_1 = fontMakeGlyph<2, 4>(
  " 0"
  "00"
  " 0"
  " 0" );

static constexpr Character tiny_2 = fontMakeGlyph<3, 4>(
  "000"
  "  0"
  "00 "
  "000" );

static constexpr Character tiny_3 = fontMakeGlyph<3, 4>(
  "000"
  " 0 "
  "  0"
  "00 " );

static constexpr Character tiny_4 = fontMakeGlyph<3, 4>(
  "0 0"
  "0 0"
  "000"
  "  0" );

static constexpr Character tiny_5 = fontMakeGlyph<3, 4>(
  "000"
  "00 "
  "  0"
  "00 " );

static constexpr Character tiny_6 = fontMakeGlyph<3, 4>(
  "0  "
  "000"
  "0 0"
  "000" );

static constexpr Character tiny_7 = fontMakeGlyph<3, 4>(
  "000"
  "  0"
  " 0 "
  "0  " );

static constexpr Character tiny_8 = fontMakeGlyph<3, 4>(
  "000"
  "000"
  "0 0"
  "000" );

static constexpr Character tiny_9 = fontMakeGlyph<3, 4>(
  "000"
  "0 0"
  "000"
  "  0" );

/******************************************* Small Font ******************************************/

static constexpr Character small_blank = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "  "
  "  "
  "  "
  "  "
  "  "
  "  "  );

static constexpr Character small_excl = fontMakeGlyph<3, 8>(
  "   "
  "   "
  " 0 "
  " 0 "
  " 0 "
  "   "
  " 0 "
  "   " );

static constexpr Character small_quot = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "00"
  "00"
  "  "
  "  "
  "  "
  "  " );

static constexpr Character small_hash = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 0 0 "
  "00000"
  " 0 0 "
  "00000"
  " 0 0 "
  "     " );

static constexpr Character small_dollar = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 000 "
  "0 0  "
  " 000 "
  "  0 0"
  " 000 "
  "     " );

static constexpr Character small_perc = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 0   "
  "   0 "
  "  0  "
  " 0   "
  "   0 "
  "     " );

static constexpr Character small_amp = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 00  "
  "0  0 "
  " 00  "
  "0  00"
  " 00 0"
  "     " );

static constexpr Character small_squot = fontMakeGlyph<3, 8>(
  "   "
  "   "
  " 0 "
  " 0 "
  "   "
  "   "
  "   "
  "   " );

static constexpr Character small_lparen = fontMakeGlyph<2, 8>(
  "  "
  "  "
  " 0"
  "0 "
  "0 "
  "0 "
  " 0"
  "  " );

static constexpr Character small_rparen = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "0 "
  " 0"
  " 0"
  " 0"
  "0 "
  "  " );

static constexpr Character small_mult = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0 0 0"
  " 000 "
  "00000"
  " 000 "
  "0 0 0"
  "     " );

static constexpr Character small_plus = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  " 0 "
  "000"
  " 0 "
  "   "
  "   " );

static constexpr Character small_comma = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "  "
  "  "
  "  "
  " 0"
  " 0"
  "0 " );

static constexpr Character small_minus = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "   "
  "000"
  "   "
  "   "
  "   " );

static constexpr Character small_dot = fontMakeGlyph<1, 8>(
  " "
  " "
  " "
  " "
  " "
  " "
  "0"
  " " );

static constexpr Character small_div = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "  0"
  " 0 "
  "0  "
  "   "
  "   " );

static constexpr Character small_0 = fontMakeGlyph<4, 8>(
  "    "
  " 00 "
  "0  0"
  "0  0"
  "0  0"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_1 = fontMakeGlyph<2, 8>(
  "  "
  " 0"
  "00"
  " 0"
  " 0"
  " 0"
  " 0"
  "  " );

static constexpr Character small_2 = fontMakeGlyph<4, 8>(
  "    "
  " 00 "
  "0  0"
  "  0 "
  " 0  "
  "0   "
  "0000"
  "    " );

static constexpr Character small_3 = fontMakeGlyph<4, 8>(
  "    "
  "000 "
  "   0"
  " 00 "
  "   0"
  "   0"
  "000 "
  "    " );

static constexpr Character small_4 = fontMakeGlyph<4, 8>(
  "    "
  "  00"
  " 0 0"
  "0  0"
  "0000"
  "   0"
  "   0"
  "    " );

static constexpr Character small_5 = fontMakeGlyph<4, 8>(
  "    "
  "0000"
  "0   "
  "000 "
  "   0"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_6 = fontMakeGlyph<4, 8>(
  "    "
  " 000"
  "0   "
  "000 "
  "0  0"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_7 = fontMakeGlyph<4, 8>(
  "    "
  "0000"
  "   0"
  "   0"
  "  0 "
  " 0  "
  "0   "
  "    " );

static constexpr Character small_8 = fontMakeGlyph<4, 8>(
  "    "
  " 00 "
  "0  0"
  " 00 "
  "0  0"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_9 = fontMakeGlyph<4, 8>(
  "    "
  " 00 "
  "0  0"
  " 000"
  "   0"
  "  0 "
  " 0  "
  "    " );

static constexpr Character small_colon = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "  "
  "0 "
  "  "
  "0 "
  "  "
  "  " );

static constexpr Character small_semi = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "  "
  "  "
  " 0"
  "  "
  " 0"
  "0 " );

static constexpr Character small_lt = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "  0"
  " 0 "
  "0  "
  " 0 "
  "  0"
  "   " );

static constexpr Character small_eq = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "000"
  "   "
  "000"
  "   "
  "   " );

static constexpr Character small_gt = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "0  "
  " 0 "
  "  0"
  " 0 "
  "0  "
  "   " );

static constexpr Character small_quest = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "00 "
  "  0"
  " 0 "
  "   "
  " 0 "
  "   " );

static constexpr Character small_at = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 000 "
  "0 0 0"
  "0  0 "
  "0    "
  " 000 "
  "     " );

static constexpr Character small_A = fontMakeGlyph<4, 8>(
  "    "
  "    "
  " 00 "
  "0  0"
  "0000"
  "0  0"
  "0  0"
  "    " );

static constexpr Character small_B = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "000 "
  "0  0"
  "000 "
  "0  0"
  "000 "
  "    " );

static constexpr Character small_C = fontMakeGlyph<4, 8>(
  "    "
  "    "
  " 000"
  "0   "
  "0   "
  "0   "
  " 000"
  "    " );

static constexpr Character small_D = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "000 "
  "0  0"
  "0  0"
  "0  0"
  "000 "
  "    " );

static constexpr Character small_E = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "000"
  "0  "
  "00 "
  "0  "
  "000"
  "   " );

static constexpr Character small_F = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "000"
  "0  "
  "00 "
  "0  "
  "0  "
  "   " );

static constexpr Character small_G = fontMakeGlyph<4, 8>(
  "    "
  "    "
  " 00 "
  "0   "
  "0 00"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_H = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "0  0"
  "0  0"
  "0000"
  "0  0"
  "0  0"
  "    " );

static constexpr Character small_I = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "000"
  " 0 "
  " 0 "
  " 0 "
  "000"
  "   " );

static constexpr Character small_J = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "000"
  "  0"
  "  0"
  "  0"
  "00 "
  "   " );

static constexpr Character small_K = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "0  0"
  "0 0 "
  "00  "
  "0 0 "
  "0  0"
  "    " );

static constexpr Character small_L = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "0  "
  "0  "
  "0  "
  "0  "
  "000"
  "   " );

static constexpr Character small_M = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0   0"
  "00 00"
  "0 0 0"
  "0   0"
  "0   0"
  "     " );

static constexpr Character small_N = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "0  0"
  "00 0"
  "0 00"
  "0  0"
  "0  0"
  "    " );

static constexpr Character small_O = fontMakeGlyph<4, 8>(
  "    "
  "    "
  " 00 "
  "0  0"
  "0  0"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_P = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "000 "
  "0  0"
  "000 "
  "0   "
  "0   "
  "    " );

static constexpr Character small_Q = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 00  "
  "0  0 "
  "0 00 "
  "0  0 "
  " 00 0"
  "     " );

static constexpr Character small_R = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "000 "
  "0  0"
  "000 "
  "0 0 "
  "0  0"
  "    " );

static constexpr Character small_S = fontMakeGlyph<4, 8>(
  "    "
  "    "
  " 000"
  "0   "
  " 00 "
  "   0"
  "000 "
  "    " );

static constexpr Character small_T = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "000"
  " 0 "
  " 0 "
  " 0 "
  " 0 "
  "   " );

static constexpr Character small_t = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "0  "
  "000"
  "0  "
  "0  "
  " 00"
  "   " );

static constexpr Character small_U = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "0  0"
  "0  0"
  "0  0"
  "0  0"
  " 00 "
  "    " );

static constexpr Character small_V = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0   0"
  "0   0"
  "0   0"
  " 0 0 "
  "  0  "
  "     " );

static constexpr Character small_W = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0   0"
  "0   0"
  "0 0 0"
  "00 00"
  "0   0"
  "     " );

static constexpr Character small_X = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0   0"
  " 0 0 "
  "  0  "
  " 0 0 "
  "0   0"
  "     " );

static constexpr Character small_Y = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0   0"
  " 0 0 "
  "  0  "
  "  0  "
  "  0  "
  "     " );

static constexpr Character small_Z = fontMakeGlyph<4, 8>(
  "    "
  "    "
  "0000"
  "   0"
  "  0 "
  " 0  "
  "0000"
  "    " );

static constexpr Character small_lsqbrack = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "00"
  "0 "
  "0 "
  "0 "
  "00"
  "  " );

static constexpr Character small_backslash = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "0  "
  " 0 "
  "  0"
  "   "
  "   " );

static constexpr Character small_rsqbrack = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "00 "
  " 0 "
  " 0 "
  " 0 "
  "00 "
  "   " );

static constexpr Character small_pow = fontMakeGlyph<3, 8>(
  "   "
  "   "
  " 0 "
  "0 0"
  "   "
  "   "
  "   "
  "   " );

static constexpr Character small_under = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "   "
  "   "
  "   "
  "000"
  "   " );

static constexpr Character small_backtick = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "0  "
  " 0 "
  "   "
  "   "
  "   "
  "   " );

static constexpr Character small_lbrace = fontMakeGlyph<3, 8>(
  "   "
  "   "
  " 00"
  " 0 "
  "0  "
  " 0 "
  " 00"
  "   " );

static constexpr Character small_pipe = fontMakeGlyph<1, 8>(
  " "
  " "
  "0"
  "0"
  "0"
  "0"
  "0"
  " " );

static constexpr Character small_rbrace = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "00 "
  " 0 "
  "  0"
  " 0 "
  "00 "
  "   " );

static constexpr Character small_tilde = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 0   "
  "0 0 0"
  "   0 "
  "     "
  "     " );

/******************************************** Big Font *******************************************/

static constexpr Character big_blank = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "     "
  "     "
  "     "
  "     "
  "     " );

static constexpr Character big_excl = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "     "
  "  0  "
  "     " );

static constexpr Character big_quot = fontMakeGlyph<5, 8>(
  "     "
  " 00  "
  " 00  "
  "  00 "
  "     "
  "     "
  "     "
  "     " );

static constexpr Character big_hash = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 0 0 "
  "00000"
  " 0 0 "
  "00000"
  " 0 0 "
  "     " );

static constexpr Character big_dollar = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  " 0000"
  "0 0  "
  " 000 "
  "  0 0"
  "0000 "
  "  0  " );

static constexpr Character big_perc = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 0  0"
  "   0 "
  "  0  "
  " 0   "
  "0  0 "
  "     " );

static constexpr Character big_amp = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 00  "
  "0  0 "
  " 00  "
  "0  00"
  " 00 0"
  "     " );

static constexpr Character big_squot = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  "  0  "
  "   0 "
  "     "
  "     "
  "     "
  "     " );

static constexpr Character big_lparen = fontMakeGlyph<5, 8>(
  "     "
  "  00 "
  " 0   "
  " 0   "
  " 0   "
  " 0   "
  "  00 "
  "     " );

static constexpr Character big_rparen = fontMakeGlyph<5, 8>(
  "     "
  " 00  "
  "   0 "
  "   0 "
  "   0 "
  "   0 "
  " 00  "
  "     " );

static constexpr Character big_mult = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0 0 0"
  " 000 "
  "00000"
  " 000 "
  "0 0 0"
  "     " );

static constexpr Character big_plus = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "  0  "
  "  0  "
  "00000"
  "  0  "
  "  0  "
  "     " );

static constexpr Character big_comma = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "     "
  "     "
  "  0  "
  "  0  "
  " 0   " );

static constexpr Character big_minus = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "     "
  "00000"
  "     "
  "     "
  "     " );

static constexpr Character big_dot = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "     "
  "     "
  "     "
  "  0  "
  "     " );

static constexpr Character big_div = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "    0"
  "   0 "
  "  0  "
  " 0   "
  "0    "
  "     " );

static constexpr Character big_0 = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0  00"
  "0 0 0"
  "00  0"
  " 000 "
  "     " );

static constexpr Character big_1 = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  " 00  "
  "0 0  "
  "  0  "
  "  0  "
  "00000"
  "     " );

static constexpr Character big_2 = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "   0 "
  "  0  "
  " 0   "
  "00000"
  "     " );

static constexpr Character big_3 = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "  00 "
  "    0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_4 = fontMakeGlyph<5, 8>(
  "     "
  "   00"
  "  0 0"
  " 0  0"
  "00000"
  "    0"
  "    0"
  "     " );

static constexpr Character big_5 = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "0    "
  "0000 "
  "    0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_6 = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0    "
  "0000 "
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_7 = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "    0"
  "   0 "
  "  0  "
  " 0   "
  "0    "
  "     " );

static constexpr Character big_8 = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  " 000 "
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_9 = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0   0"
  " 0000"
  "    0"
  " 000 "
  "     " );

static constexpr Character big_colon = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "  0  "
  "     "
  "  0  "
  "     "
  "     " );

static constexpr Character big_semi = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "  0  "
  "     "
  "  0  "
  "  0  "
  " 0   " );

static constexpr Character big_lt = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "   0 "
  "  0  "
  " 0   "
  "  0  "
  "   0 "
  "     " );

static constexpr Character big_eq = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "00000"
  "     "
  "00000"
  "     "
  "     " );

static constexpr Character big_gt = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 0   "
  "  0  "
  "   0 "
  "  0  "
  " 0   "
  "     " );

static constexpr Character big_quest = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "   0 "
  "  0  "
  "     "
  "  0  "
  "     " );

static constexpr Character big_at = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 000 "
  "0 0 0"
  "0  0 "
  "0    "
  " 000 "
  "     " );

static constexpr Character big_A = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0   0"
  "00000"
  "0   0"
  "0   0"
  "     " );

static constexpr Character big_B = fontMakeGlyph<5, 8>(
  "     "
  "0000 "
  "0   0"
  "0000 "
  "0   0"
  "0   0"
  "0000 "
  "     " );

static constexpr Character big_C = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0    "
  "0    "
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_D = fontMakeGlyph<5, 8>(
  "     "
  "0000 "
  "0   0"
  "0   0"
  "0   0"
  "0   0"
  "0000 "
  "     " );

static constexpr Character big_E = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "0    "
  "0000 "
  "0    "
  "0    "
  "00000"
  "     " );

static constexpr Character big_F = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "0    "
  "0000 "
  "0    "
  "0    "
  "0    "
  "     " );

static constexpr Character big_G = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0    "
  "0 000"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_H = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "0   0"
  "00000"
  "0   0"
  "0   0"
  "0   0"
  "     " );

static constexpr Character big_I = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "00000"
  "     " );

static constexpr Character big_J = fontMakeGlyph<5, 8>(
  "     "
  "    0"
  "    0"
  "    0"
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_K = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "0  0 "
  "000  "
  "0 0  "
  "0  0 "
  "0   0"
  "     " );

static constexpr Character big_L = fontMakeGlyph<5, 8>(
  "     "
  "0    "
  "0    "
  "0    "
  "0    "
  "0    "
  "00000"
  "     " );

static constexpr Character big_M = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "00 00"
  "0 0 0"
  "0   0"
  "0   0"
  "0   0"
  "     " );

static constexpr Character big_N = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "00  0"
  "0 0 0"
  "0  00"
  "0   0"
  "0   0"
  "     " );

static constexpr Character big_O = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0   0"
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_P = fontMakeGlyph<5, 8>(
  "     "
  "0000 "
  "0   0"
  "0   0"
  "0000 "
  "0    "
  "0    "
  "     " );

static constexpr Character big_Q = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "0   0"
  "0   0"
  "0 0 0"
  "0  0 "
  " 00 0"
  "     " );

static constexpr Character big_R = fontMakeGlyph<5, 8>(
  "     "
  "0000 "
  "0   0"
  "0   0"
  "0000 "
  "0  0 "
  "0   0"
  "     " );

static constexpr Character big_S = fontMakeGlyph<5, 8>(
  "     "
  " 0000"
  "0    "
  " 000 "
  "    0"
  "    0"
  "0000 "
  "     " );

static constexpr Character big_T = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "     " );

static constexpr Character big_U = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "0   0"
  "0   0"
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_V = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "0   0"
  "0   0"
  "0   0"
  " 0 0 "
  "  0  "
  "     " );

static constexpr Character big_W = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "0   0"
  "0   0"
  "0 0 0"
  "0 0 0"
  " 0 0 "
  "     " );

static constexpr Character big_X = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  " 0 0 "
  "  0  "
  "  0  "
  " 0 0 "
  "0   0"
  "     " );

static constexpr Character big_Y = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  " 0 0 "
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "     " );

static constexpr Character big_Z = fontMakeGlyph<5, 8>(
  "     "
  "00000"
  "   0 "
  "  0  "
  " 0   "
  "0    "
  "00000"
  "     " );

static constexpr Character big_lsqbrack = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  " 0   "
  " 0   "
  " 0   "
  " 0   "
  " 000 "
  "     " );

static constexpr Character big_backslash = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "0    "
  " 0   "
  "  0  "
  "   0 "
  "    0"
  "     " );

static constexpr Character big_rsqbrack = fontMakeGlyph<5, 8>(
  "     "
  " 000 "
  "   0 "
  "   0 "
  "   0 "
  "   0 "
  " 000 "
  "     " );

static constexpr Character big_pow = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  " 0 0 "
  "0   0"
  "     "
  "     "
  "     "
  "     " );

static constexpr Character big_under = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "     "
  "     "
  "     "
  "     "
  "00000" );

static constexpr Character big_backtick = fontMakeGlyph<5, 8>(
  "     "
  " 0   "
  "  0  "
  "     "
  "     "
  "     "
  "     "
  "     " );

static constexpr Character big_a = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 000 "
  "0  0 "
  "0  0 "
  " 0000"
  "     " );

static constexpr Character big_b = fontMakeGlyph<5, 8>(
  "     "
  "0    "
  "0    "
  "0000 "
  "0   0"
  "0   0"
  "0000 "
  "     " );

static constexpr Character big_c = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 0000"
  "0    "
  "0    "
  " 0000"
  "     " );

static constexpr Character big_d = fontMakeGlyph<5, 8>(
  "     "
  "    0"
  "    0"
  " 0000"
  "0   0"
  "0   0"
  " 0000"
  "     " );

static constexpr Character big_e = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 000 "
  "00000"
  "0    "
  " 000 "
  "     " );

static constexpr Character big_f = fontMakeGlyph<5, 8>(
  "     "
  "  00 "
  " 0  0"
  " 0   "
  "0000 "
  " 0   "
  " 0   "
  "     " );

static constexpr Character big_g = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 0000"
  "0   0"
  "0   0"
  " 0000"
  "    0"
  " 000 " );

static constexpr Character big_h = fontMakeGlyph<5, 8>(
  "     "
  "0    "
  "0    "
  "0000 "
  "0   0"
  "0   0"
  "0   0"
  "     " );

static constexpr Character big_i = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  "     "
  " 00  "
  "  0  "
  "  0  "
  " 000 "
  "     " );

static constexpr Character big_j = fontMakeGlyph<5, 8>(
  "     "
  "   0 "
  "     "
  "  00 "
  "   0 "
  "   0 "
  "0  0 "
  " 00  " );

static constexpr Character big_k = fontMakeGlyph<5, 8>(
  "     "
  "0    "
  "0    "
  "0 0  "
  "00   "
  "0 0  "
  "0  0 "
  "     " );

static constexpr Character big_l = fontMakeGlyph<5, 8>(
  "     "
  "00   "
  " 0   "
  " 0   "
  " 0   "
  " 0   "
  "  000"
  "     " );

static constexpr Character big_m = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0000 "
  "0 0 0"
  "0 0 0"
  "0 0 0"
  "     " );

static constexpr Character big_n = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0000 "
  "0   0"
  "0   0"
  "0   0"
  "     " );

static constexpr Character big_o = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 000 "
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_p = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0000 "
  "0   0"
  "0   0"
  "0000 "
  "0    " );

static constexpr Character big_q = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 0000"
  "0   0"
  "0   0"
  " 0000"
  "    0" );

static constexpr Character big_r = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0000 "
  "0   0"
  "0    "
  "0    "
  "     " );

static constexpr Character big_s = fontMakeGlyph<5, 8>(
  "     "
  "     "
  " 000 "
  "0    "
  " 000 "
  "    0"
  "0000 "
  "     " );

static constexpr Character big_t = fontMakeGlyph<5, 8>(
  "     "
  " 0   "
  " 0   "
  "0000 "
  " 0   "
  " 0  0"
  "  00 "
  "     " );

static constexpr Character big_u = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0   0"
  "0   0"
  "0   0"
  " 000 "
  "     " );

static constexpr Character big_v = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0   0"
  "0   0"
  " 0 0 "
  "  0  "
  "     " );

static constexpr Character big_w = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0   0"
  "0 0 0"
  "0 0 0"
  " 0 0 "
  "     " );

static constexpr Character big_x = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0  0 "
  " 00  "
  " 00  "
  "0  0 "
  "     " );

static constexpr Character big_y = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0   0"
  " 0 0 "
  "  0  "
  " 0   "
  "     " );

static constexpr Character big_z = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  "0000 "
  "  0  "
  " 0   "
  "0000 "
  "     " );

static constexpr Character big_lbrace = fontMakeGlyph<5, 8>(
  "   00"
  "  0  "
  "  0  "
  " 0   "
  "  0  "
  "  0  "
  "   00"
  "     " );

static constexpr Character big_pipe = fontMakeGlyph<5, 8>(
  "     "
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "  0  "
  "     " );

static constexpr Character big_rbrace = fontMakeGlyph<5, 8>(
  "00   "
  "  0  "
  "  0  "
  "   0 "
  "  0  "
  "  0  "
  "00   "
  "     " );

static constexpr Character big_tilde = fontMakeGlyph<5, 8>(
  "     "
  "     "
  "     "
  " 0   "
  "0 0 0"
  "   0 "
  "     "
  "     " );

/***************************************** Condensed Font ****************************************/

static constexpr Character cond_blank = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "   "
  "   "
  "   "
  "   "
  "   " );

static constexpr Character cond_plus = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  " 0 "
  "000"
  " 0 "
  "   "
  "   " );

static constexpr Character cond_minus = fontMakeGlyph<2, 8>(
  "  "
  "  "
  "  "
  "  "
  "00"
  "  "
  "  "
  "  " );

static constexpr Character cond_dot = fontMakeGlyph<1, 8>(
  " "
  " "
  " "
  " "
  " "
  " "
  "0"
  " " );

static constexpr Character cond_div = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "   "
  "  0"
  " 0 "
  "0  "
  "   "
  "   " );

static constexpr Character cond_0 = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_1 = fontMakeGlyph<2, 8>(
  "  "
  " 0"
  "00"
  " 0"
  " 0"
  " 0"
  " 0"
  "  " );

static constexpr Character cond_2 = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0 0"
  "  0"
  " 0 "
  "0  "
  "000"
  "   " );

static constexpr Character cond_3 = fontMakeGlyph<3, 8>(
  "   "
  "00 "
  "  0"
  " 0 "
  "  0"
  "  0"
  "00 "
  "   " );

static constexpr Character cond_4 = fontMakeGlyph<3, 8>(
  "   "
  "0 0"
  "0 0"
  "000"
  "  0"
  "  0"
  "  0"
  "   " );

static constexpr Character cond_5 = fontMakeGlyph<3, 8>(
  "   "
  "000"
  "0  "
  "00 "
  "  0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_6 = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0  "
  "00 "
  "0 0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_7 = fontMakeGlyph<3, 8>(
  "   "
  "000"
  "  0"
  "  0"
  " 0 "
  "0  "
  "0  "
  "   " );

static constexpr Character cond_8 = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0 0"
  " 0 "
  "0 0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_9 = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0 0"
  "0 0"
  " 00"
  "  0"
  " 0 "
  "   " );

static constexpr Character cond_A = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0 0"
  "000"
  "0 0"
  "0 0"
  "0 0"
  "   " );

static constexpr Character cond_B = fontMakeGlyph<3, 8>(
  "   "
  "00 "
  "0 0"
  "00 "
  "0 0"
  "0 0"
  "00 "
  "   " );

static constexpr Character cond_C = fontMakeGlyph<3, 8>(
  "   "
  " 00"
  "0  "
  "0  "
  "0  "
  "0  "
  " 00"
  "   " );

static constexpr Character cond_D = fontMakeGlyph<3, 8>(
  "   "
  "00 "
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  "00 "
  "   " );

static constexpr Character cond_E = fontMakeGlyph<3, 8>(
  "   "
  "000"
  "0  "
  "00 "
  "0  "
  "0  "
  "000"
  "   " );

static constexpr Character cond_F = fontMakeGlyph<3, 8>(
  "   "
  "000"
  "0  "
  "00 "
  "0  "
  "0  "
  "0  "
  "   " );

static constexpr Character cond_G = fontMakeGlyph<4, 8>(
  "    "
  " 00 "
  "0  0"
  "0   "
  "0 00"
  "0  0"
  " 00 "
  "    " );

static constexpr Character cond_H = fontMakeGlyph<3, 8>(
  "   "
  "0 0"
  "0 0"
  "000"
  "0 0"
  "0 0"
  "0 0"
  "   " );

static constexpr Character cond_I = fontMakeGlyph<3, 8>(
  "   "
  "000"
  " 0 "
  " 0 "
  " 0 "
  " 0 "
  "000"
  "   " );

static constexpr Character cond_J = fontMakeGlyph<3, 8>(
  "   "
  "  0"
  "  0"
  "  0"
  "0 0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_K = fontMakeGlyph<4, 8>(
  "    "
  "0  0"
  "0 0 "
  "00  "
  "00  "
  "0 0 "
  "0  0"
  "    " );


static constexpr Character cond_L = fontMakeGlyph<3, 8>(
  "   "
  "0  "
  "0  "
  "0  "
  "0  "
  "0  "
  "000"
  "   " );

static constexpr Character cond_M = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "00 00"
  "0 0 0"
  "0   0"
  "0   0"
  "0   0"
  "     " );

static constexpr Character cond_N = fontMakeGlyph<4, 8>(
  "    "
  "0  0"
  "00 0"
  "0 00"
  "0  0"
  "0  0"
  "0  0"
  "    " );

static constexpr Character cond_O = fontMakeGlyph<3, 8>(
  "   "
  " 0 "
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_P = fontMakeGlyph<3, 8>(
  "   "
  "00 "
  "0 0"
  "0 0"
  "00 "
  "0  "
  "0  "
  "   " );

static constexpr Character cond_Q = fontMakeGlyph<4, 8>(
  "    "
  " 00 "
  "0  0"
  "0  0"
  "0  0"
  "0 0 "
  " 0 0"
  "    " );

static constexpr Character cond_R = fontMakeGlyph<3, 8>(
  "   "
  "00 "
  "0 0"
  "0 0"
  "00 "
  "00 "
  "0 0"
  "   " );

static constexpr Character cond_S = fontMakeGlyph<3, 8>(
  "   "
  " 00"
  "0  "
  " 0 "
  "  0"
  "  0"
  "00 "
  "   " );

static constexpr Character cond_T = fontMakeGlyph<3, 8>(
  "   "
  "000"
  " 0 "
  " 0 "
  " 0 "
  " 0 "
  " 0 "
  "   " );

static constexpr Character cond_U = fontMakeGlyph<3, 8>(
  "   "
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  "000"
  "   " );

static constexpr Character cond_V = fontMakeGlyph<3, 8>(
  "   "
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  "0 0"
  " 0 "
  "   " );

static constexpr Character cond_W = fontMakeGlyph<5, 8>(
  "     "
  "0   0"
  "0   0"
  "0   0"
  "0 0 0"
  "0 0 0"
  " 0 0 "
  "     " );

static constexpr Character cond_X = fontMakeGlyph<3, 8>(
  "   "
  "0 0"
  "0 0"
  " 0 "
  " 0 "
  "0 0"
  "0 0"
  "   " );

static constexpr Character cond_Y = fontMakeGlyph<3, 8>(
  "   "
  "0 0"
  "0 0"
  " 0 "
  " 0 "
  " 0 "
  " 0 "
  "   " );

static constexpr Character cond_Z = fontMakeGlyph<3, 8>(
  "   "
  "000"
  "  0"
  " 0 "
  "0  "
  "0  "
  "000"
  "   " );

static constexpr Character cond_b = fontMakeGlyph<3, 8>(
  "   "
  "   "
  "0  "
  "0  "
  "00 "
  "0 0"
  "00 "
  "   " );

struct Font {
  byte height;
  const char* chars;
  const Character* data;
};

const Character tinyChars[] = {
  tiny_blank, tiny_0, tiny_1, tiny_2, tiny_3, tiny_4, tiny_5, tiny_6, tiny_7, tiny_8, tiny_9
};
struct Font tinyFont = { 4, " 0123456789", tinyChars };

const Character smallChars[] = {
  small_blank, small_excl, small_quot, small_hash, small_dollar, small_perc, small_amp, small_squot, small_lparen, small_rparen, small_mult, small_plus, small_comma, small_minus, small_dot, small_div,
  small_0, small_1, small_2, small_3, small_4, small_5, small_6, small_7, small_8, small_9,
  small_colon, small_semi, small_lt, small_eq, small_gt, small_quest, small_at,
  small_A, small_B, small_C, small_D, small_E, small_F, small_G, small_H, small_I, small_J, small_K, small_L, small_M, small_N, small_O, small_P, small_Q, small_R, small_S, small_T, small_U, small_V, small_W, small_X, small_Y, small_Z,
  small_t,
  small_lsqbrack, small_backslash, small_rsqbrack, small_pow, small_under, small_backtick,
  small_lbrace, small_pipe, small_rbrace, small_tilde
};
struct Font smallFont = { 8, " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZt[\\]^_`{|}~", smallChars };

const Character bigChars[] = {
  big_blank, big_excl, big_quot, big_hash, big_dollar, big_perc, big_amp, big_squot, big_lparen, big_rparen, big_mult, big_plus, big_comma, big_minus, big_dot, big_div,
  big_0, big_1, big_2, big_3, big_4, big_5, big_6, big_7, big_8, big_9,
  big_colon, big_semi, big_lt, big_eq, big_gt, big_quest, big_at,
  big_A, big_B, big_C, big_D, big_E, big_F, big_G, big_H, big_I, big_J, big_K, big_L, big_M, big_N, big_O, big_P, big_Q, big_R, big_S, big_T, big_U, big_V, big_W, big_X, big_Y, big_Z,
  big_lsqbrack, big_backslash, big_rsqbrack, big_pow, big_under, big_backtick,
  big_a, big_b, big_c, big_d, big_e, big_f, big_g, big_h, big_i, big_j, big_k, big_l, big_m, big_n, big_o, big_p, big_q, big_r, big_s, big_t, big_u, big_v, big_w, big_x, big_y, big_z,
  big_lbrace, big_pipe, big_rbrace, big_tilde
};
struct Font bigFont = { 8, " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~", bigChars };

const Character condChars[] = {
  cond_blank, cond_plus, cond_minus, cond_dot, cond_div, cond_0, cond_1, cond_2, cond_3, cond_4, cond_5, cond_6, cond_7, cond_8, cond_9,
  cond_A, cond_B, cond_C, cond_D, cond_E, cond_F, cond_G, cond_H, cond_I, cond_J, cond_K, cond_L, cond_M, cond_N, cond_O, cond_P, cond_Q, cond_R, cond_S, cond_T, cond_U, cond_V, cond_W, cond_X, cond_Y, cond_Z,
  cond_b
};
struct Font condFont = { 8, " +-./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZb", condChars };


unsigned font_width_string(const char* str, struct Font* font) {
  unsigned width = 0;
  char c;
  while ((c=*str++) != 0) {
    const char* p = strchr(font->chars,c);
    if (p) {
      width += (font->data[p - font->chars].width + 1);
    }
  }

  return width;
}

// Draw a string of characters starting at a specific column/row
void font_draw_string(int col, int row, const char* str, byte color, struct Font* font, boolean erase, boolean reversed, byte seperationColor) {
  int i;
  if (reversed) { i = strlen(str) - 1; }
  else          { i = 0; }

  while ((reversed && i >= 0) || (!reversed && i < (int)strlen(str))) {
    char c = str[i];
    const char* p = strchr(font->chars, c);
    if (p) {
      int i = p - font->chars;                        // offset into font_chars gives character index
      font_draw_char(col, row, font->data[i].rows, color, font->data[i].width, font->height, erase, reversed);
      col += (font->data[i].width + 1);
      if (erase) {
        font_draw_blank_column(col, row, font->height, seperationColor);     // 1 blank pixel between characters
      }
    }

    if (reversed) { --i; }
    else          { ++i; }
    
    performContinuousTasks();
  }
}

void tinyfont_draw_string(int col, int row, const char* str, byte color) {
  tinyfont_draw_string(col, row, str, color, true);
}

void tinyfont_draw_string(int col, int row, const char* str, byte color, boolean erase) {
  tinyfont_draw_string(col, row, str, color, erase, false);
}

void tinyfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed) {
  tinyfont_draw_string(col, row, str, color, erase, reversed, COLOR_OFF);
}

void tinyfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed, byte seperationColor) {
  font_draw_string(col, row, str, color, &tinyFont, erase, reversed, seperationColor);
}

void smallfont_draw_string(int col, int row, const char* str, byte color) {
  smallfont_draw_string(col, row, str, color, true);
}

void smallfont_draw_string(int col, int row, const char* str, byte color, boolean erase) {
  smallfont_draw_string(col, row, str, color, erase, false);
}

void smallfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed) {
  smallfont_draw_string(col, row, str, color, erase, reversed, COLOR_OFF);
}

void smallfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed, byte seperationColor) {
  font_draw_string(col, row, str, color, &smallFont, erase, reversed, seperationColor);
}

void bigfont_draw_string(int col, int row, const char* str, byte color) {
  bigfont_draw_string(col, row, str, color, true);
}

void bigfont_draw_string(int col, int row, const char* str, byte color, boolean erase) {
  bigfont_draw_string(col, row, str, color, erase, false);
}

void bigfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed) {
  bigfont_draw_string(col, row, str, color, erase, reversed, COLOR_OFF);
}

void bigfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed, byte seperationColor) {
  font_draw_string(col, row, str, color, &bigFont, erase, reversed, seperationColor);
}

void condfont_draw_string(int col, int row, const char* str, byte color) {
  condfont_draw_string(col, row, str, color, true);
}

void condfont_draw_string(int col, int row, const char* str, byte color, boolean erase) {
  condfont_draw_string(col, row, str, color, erase, false);
}

void condfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed) {
  condfont_draw_string(col, row, str, color, erase, reversed, COLOR_OFF);
}

void condfont_draw_string(int col, int row, const char* str, byte color, boolean erase, boolean reversed, byte seperationColor) {
  font_draw_string(col, row, str, color, &condFont, erase, reversed, seperationColor);
}

void adaptfont_draw_string(int col, int row, const char* str, byte color) {
  if (LINNMODEL == 200) bigfont_draw_string(col, row, str, color);
  else                  condfont_draw_string(col, row, str, color);
}

void adaptfont_draw_string(int col, int row, const char* str, byte color, boolean erase) {
  if (LINNMODEL == 200) bigfont_draw_string(col, row, str, color, erase);
  else                  condfont_draw_string(col, row, str, color, erase);
}

// Draw a single character at col,row
void font_draw_char(int col, int row, const byte* fontdata, byte color, byte width, byte height, boolean erase, boolean reversed) {
  font_draw_char(col, row, fontdata, color, width, height, erase, reversed, LED_LAYER_MAIN);
}

void font_draw_char(int col, int row, const byte* fontdata, byte color, byte width, byte height, boolean erase, boolean reversed, byte layer) {
  for (byte r = 0; r < height; ++r) {
    for (byte c = 0; c < width; ++c) {
      boolean lit = (fontdata[r] & (1u << c)) != 0;

      int destcol;
      int destrow;

      if (reversed) {
        destcol = col + width - c;
        destrow = row + r;
      }
      else {
        destcol = col + c + 1;
        destrow = row + height - 1 - r;
      }

      if (destcol < 1 || destcol >= NUMCOLS || destrow < 0 || destrow > 7) {
        continue;
      }
      if (erase || lit) {
        setLed(destcol, destrow, (lit ? color : 0), cellOn, layer);
      }
    }
  }
}

// Draw a single-pixel-wide blank column
void font_draw_blank_column(int col, int row, byte height, byte seperationColor) {
  if (col >= 1 && col < NUMCOLS) {
    for (byte r = row; r < height; ++r) {
      if (r == row || r == height - 1) {
        setLed(col, r, seperationColor, cellOn);
      }
      else {
        setLed(col, r, COLOR_OFF, cellOff);
      }
    }
  }
}

void small_scroll_text_flipped(const char* str, byte color) {
  font_scroll_text_flipped(&smallFont, str, color);
}

void big_scroll_text_flipped(const char* str, byte color) {
  font_scroll_text_flipped(&bigFont, str, color);
}

void font_scroll_text_flipped(struct Font* font, const char* str, byte color) {
  unsigned long origInterval = ledRefreshInterval;
  ledRefreshInterval = 200;

  animationActive = true;
  stopAnimation = false;

  int totalwidth = font_width_string(str, font);
  int i;
  for (i = totalwidth; i >= -NUMCOLS && !stopAnimation; --i) {
    font_draw_string( -i, 0, str, color, font, true, true, COLOR_OFF);

    if (i < 0) {
      for (byte col = 0; col <= -i; ++col) {
        for (byte row = 0; row < font->height; ++row) {
          clearLed(col, row);
        }
      }
    }

    delayUsecWithScanning(40000);
  }

  clearDisplay();

  animationActive = false;

  ledRefreshInterval = origInterval;
}

void small_scroll_text(const char* str, byte color) {
  font_scroll_text(&smallFont, str, color);
}

void big_scroll_text(const char* str, byte color) {
  font_scroll_text(&bigFont, str, color);
}

void font_scroll_text(struct Font* font, const char* str, byte color) {
  unsigned long origInterval = ledRefreshInterval;
  ledRefreshInterval = 200;

  animationActive = true;
  stopAnimation = false;

  int totalwidth = font_width_string(str, font);
  for (int i = 0; i < totalwidth && !stopAnimation; ++i) {
    font_draw_string( -i, 0, str, color, font, true, false, COLOR_OFF);
    delayUsecWithScanning(40000);
  }

  clearDisplay();

  animationActive = false;

  ledRefreshInterval = origInterval;
}

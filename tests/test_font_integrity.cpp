/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */

TEST(font_glyphs_have_exact_bitmap_dimensions) {
  linn::reset();
  Font* fonts[] = {&tinyFont, &smallFont, &bigFont, &condFont};
  const size_t capacities[] = {sizeof(tinyChars) / sizeof(tinyChars[0]), sizeof(smallChars) / sizeof(smallChars[0]),
    sizeof(bigChars) / sizeof(bigChars[0]), sizeof(condChars) / sizeof(condChars[0])};
  for (size_t fontIndex = 0; fontIndex < sizeof(fonts) / sizeof(fonts[0]); ++fontIndex) {
    Font* font = fonts[fontIndex];
    size_t count = strlen(font->chars);
    CHECK_EQ(count, capacities[fontIndex]);
    if (count > capacities[fontIndex]) count = capacities[fontIndex];
    for (size_t index = 0; index < count; ++index) {
      const Character* glyph = &font->data[index];
      CHECK(glyph->width >= 1 && glyph->width <= 8 && font->height >= 1 && font->height <= 8);
      if (glyph->width < 1 || glyph->width > 8 || font->height < 1 || font->height > 8) return;
      for (byte row = 0; row < 8; ++row) {
        CHECK_EQ(glyph->rows[row] >> glyph->width, 0);
        if (row >= font->height) CHECK_EQ(glyph->rows[row], 0);
      }
    }
  }
}

TEST(font_corrected_glyphs_render_expected_pixels) {
  for (byte model : {byte(128), byte(200)}) {
    linn::reset(model);
    CHECK_EQ(font_width_string("]", &smallFont), 4u);
    CHECK_EQ(font_width_string("Q", &smallFont), 6u);
    const char* bracket[] = {"   ", "   ", "00 ", " 0 ", " 0 ", " 0 ", "00 ", "   "};
    const Character* glyph = &smallFont.data[strchr(smallFont.chars, ']') - smallFont.chars];
    CHECK_EQ(glyph->width, 3);
    if (glyph->width != 3) return;
    clearFullDisplay();
    font_draw_string(0, 0, "]", COLOR_RED, &smallFont, true, false, COLOR_OFF);
    for (byte row = 0; row < 8; ++row)
      for (byte col = 0; col < 3; ++col)
        CHECK_EQ(getLedColor(col + 1, 7 - row, LED_LAYER_MAIN), bracket[row][col] == ' ' ? COLOR_OFF : COLOR_RED);
    const char* y[] = {"     ", "     ", "     ", "0   0", " 0 0 ", "  0  ", " 0   ", "     "};
    glyph = &bigFont.data[strchr(bigFont.chars, 'y') - bigFont.chars];
    CHECK_EQ(glyph->width, 5);
    if (glyph->width != 5) return;
    clearFullDisplay();
    font_draw_string(0, 0, "y", COLOR_RED, &bigFont, true, false, COLOR_OFF);
    for (byte row = 0; row < 8; ++row)
      for (byte col = 0; col < 5; ++col)
        CHECK_EQ(getLedColor(col + 1, 7 - row, LED_LAYER_MAIN), y[row][col] == ' ' ? COLOR_OFF : COLOR_RED);
  }
}

TEST(font_glyph_maps_match_reference_bitmaps) {
  linn::reset();
  Font* fonts[] = {&tinyFont, &smallFont, &bigFont, &condFont};
  const uint32_t expected[] = {0x0426d451u, 0x96314249u, 0x1710f8d9u, 0xe8164314u};
  for (byte i = 0; i < 4; ++i) {
    uint32_t hash = 2166136261u;
    Font& font = *fonts[i];
    for (size_t index = 0; index < strlen(font.chars); ++index) {
      const Character* glyph = &font.data[index];
      hash = (hash ^ (byte)font.chars[index]) * 16777619u;
      hash = (hash ^ glyph->width) * 16777619u;
      CHECK(glyph->width >= 1 && glyph->width <= 8 && font.height >= 1 && font.height <= 8);
      if (glyph->width < 1 || glyph->width > 8 || font.height < 1 || font.height > 8) return;
      for (byte row = 0; row < font.height; ++row)
        for (byte col = 0; col < glyph->width; ++col)
          hash = (hash ^ (byte)((glyph->rows[row] & (1u << col)) != 0 ? '0' : ' ')) * 16777619u;
    }
    CHECK_EQ(hash, expected[i]);
  }
}

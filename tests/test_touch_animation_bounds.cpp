/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */

TEST(touch_animation_speed_tracks_seven_bit_inputs_on_both_models) {
  for (byte model : {byte(128), byte(200)}) {
    linn::reset(model);
    initializeTouchAnimation();
    for (byte mode = playedCell; mode <= playedOrbits; ++mode)
      for (unsigned value = 0; value <= 127; ++value)
        CHECK(calcTouchAnimationSpeed(mode, value) <= 196);
    Split[LEFT].playedTouchMode = playedCrosses;
    Split[RIGHT].playedTouchMode = playedCell;
    TouchInfo& touch = cell(1, 1);
    touch.touched = touchedCell;
    touch.pendingReleaseCount = 0;
    touch.lastTouch = 0;
    touch.pressureZ = 1016;
    startTouchAnimation(1, 1, calcTouchAnimationSpeed(playedCrosses, 0));
    CHECK_EQ(touchAnimationSpeed[1][1], 196);
    performAdvanceTouchAnimations(1000);
    CHECK_EQ(touchAnimationSpeed[1][1], 154);
    performAdvanceTouchAnimations(2000);
    CHECK_EQ(touchAnimationSpeed[1][1], 126);
  }
}

TEST(touch_animation_circles_preserve_every_frame_at_edges) {
  const uint16_t frames[][9] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 16, 40, 16, 0, 0, 0},
    {0, 0, 56, 68, 68, 68, 56, 0, 0},
    {0, 56, 68, 130, 130, 130, 68, 56, 0},
    {56, 198, 130, 257, 257, 257, 130, 198, 56}
  };
  for (byte model : {byte(128), byte(200)}) {
    linn::reset(model);
    Split[LEFT].playedTouchMode = Split[RIGHT].playedTouchMode = playedCircles;
    Split[LEFT].colorPlayed = Split[RIGHT].colorPlayed = COLOR_GREEN;
    const byte centers[][2] = {{1, 1}, {8, 4}, {(byte)(NUMCOLS - 1), (byte)(NUMROWS - 1)}};
    for (const auto& center : centers) {
      for (byte frame = 0; frame < 5; ++frame) {
        drawTouchedAnimation(center[0], center[1], cellOn, frame);
        for (byte row = 0; row < NUMROWS; ++row) {
          for (byte col = 0; col < NUMCOLS; ++col) {
            const int x = col - center[0] + 4, y = row - center[1] + 4;
            const bool lit = col && x >= 0 && x < 9 && y >= 0 && y < 9 && (frames[frame][y] & (1u << x));
            CHECK_EQ(getLedColor(col, row, LED_LAYER_PLAYED), lit ? COLOR_GREEN : COLOR_OFF);
          }
        }
        drawTouchedAnimation(center[0], center[1], cellOff, frame);
        for (byte row = 0; row < NUMROWS; ++row)
          for (byte col = 0; col < NUMCOLS; ++col) CHECK_EQ(getLedColor(col, row, LED_LAYER_PLAYED), COLOR_OFF);
      }
    }
  }
}

TEST(touch_animation_shared_shapes_preserve_frames_on_both_models) {
  const byte modes[] = {playedSquares, playedSparkles, playedStars, playedCrosses,
    playedTargets, playedUp, playedDown, playedLeft, playedRight};
  for (byte model : {byte(128), byte(200)}) {
    linn::reset(model);
    Split[LEFT].colorPlayed = Split[RIGHT].colorPlayed = COLOR_GREEN;
    const byte centers[][2] = {{1, 0}, {8, 4}, {(byte)(NUMCOLS - 1), (byte)(NUMROWS - 1)}};
    for (const auto& center : centers) {
      for (byte mode : modes) {
        const bool ray = mode == playedTargets || mode == playedUp || mode == playedDown ||
          mode == playedLeft || mode == playedRight;
        for (int frame = 0; frame < (ray ? 4 : 5); ++frame) {
          const int x = center[0], y = center[1];
          int sparkleX[2], sparkleY[2];
          if (mode == playedSparkles) {
            const int left = max(x - frame, 0), right = min(x + frame, NUMCOLS);
            const int bottom = max(y - frame, 0), top = min(y + frame, NUMROWS);
            randomSeed(574);
            for (int& point : sparkleX) point = left + rand() % (right - left + 1);
            for (int& point : sparkleY) point = bottom + rand() % (top - bottom + 1);
            randomSeed(574);
          }
          Split[LEFT].playedTouchMode = Split[RIGHT].playedTouchMode = mode;
          drawTouchedAnimation(x, y, cellOn, frame);
          for (int row = 0; row < NUMROWS; ++row) {
            for (int col = 0; col < NUMCOLS; ++col) {
              const int dx = col - x, dy = row - y;
              const int ax = abs(dx), ay = abs(dy);
              bool lit = false;
              switch (mode) {
                case playedSquares: lit = max(ax, ay) == frame; break;
                case playedSparkles:
                  lit = (dy == frame && col == sparkleX[0]) || (dy == -frame && col == sparkleX[1]) ||
                        (dx == frame && row == sparkleY[0]) || (dx == -frame && row == sparkleY[1]);
                  break;
                case playedStars:
                  if (!(frame % 2)) {
                    lit = ax == frame / 2 && ay == frame / 2;
                    break;
                  }
                  // Odd frames draw on the axes.
                case playedCrosses: lit = (ax == frame && !dy) || (ay == frame && !dx); break;
                case playedTargets: lit = (!dx && ay >= frame) || (!dy && ax >= frame); break;
                case playedUp: lit = !dx && dy >= frame; break;
                case playedDown: lit = !dx && dy <= -frame; break;
                case playedLeft: lit = !dy && dx <= -frame; break;
                case playedRight: lit = !dy && dx >= frame; break;
              }
              CHECK_EQ(getLedColor(col, row, LED_LAYER_PLAYED), col && lit ? COLOR_GREEN : COLOR_OFF);
            }
          }
          if (mode == playedSparkles) {
            Split[LEFT].playedTouchMode = Split[RIGHT].playedTouchMode = playedSquares;
            drawTouchedAnimation(x, y, cellOn, frame);
            Split[LEFT].playedTouchMode = Split[RIGHT].playedTouchMode = mode;
          }
          drawTouchedAnimation(x, y, cellOff, frame);
          for (byte row = 0; row < NUMROWS; ++row)
            for (byte col = 0; col < NUMCOLS; ++col) CHECK_EQ(getLedColor(col, row, LED_LAYER_PLAYED), COLOR_OFF);
        }
      }
    }
  }
}

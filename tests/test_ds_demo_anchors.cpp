/* Upstream-derived acceptance-song anchors, GPL-3.0. See licenses/README.md. */
#include <cstdio>

struct DsDemoBar {
  unsigned number, pattern, degree;
  int chord[3], bass, arpeggio[8], melody[4];
};

static std::vector<DsDemoBar> dsDemoAnchors() {
  std::vector<DsDemoBar> bars;
  FILE* file = std::fopen("tests/fixtures/dreamsequence/demo_anchors.csv", "r");
  CHECK(file != NULL);
  if (!file) return bars;
  char line[256];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  while (std::fgets(line, sizeof(line), file)) {
    DsDemoBar bar;
    int fields = std::sscanf(line,
      "%u,%u,%u,%d;%d;%d,%d,%d;%d;%d;%d;%d;%d;%d;%d,%d;%d;%d;%d",
      &bar.number, &bar.pattern, &bar.degree, &bar.chord[0], &bar.chord[1], &bar.chord[2], &bar.bass,
      &bar.arpeggio[0], &bar.arpeggio[1], &bar.arpeggio[2], &bar.arpeggio[3],
      &bar.arpeggio[4], &bar.arpeggio[5], &bar.arpeggio[6], &bar.arpeggio[7],
      &bar.melody[0], &bar.melody[1], &bar.melody[2], &bar.melody[3]);
    CHECK_EQ(fields, 19);
    if (fields != 19) break;
    CHECK_EQ(bar.number, bars.size() + 1);
    CHECK(bar.pattern >= 1 && bar.pattern <= 4);
    bars.push_back(bar);
  }
  std::fclose(file);
  CHECK_EQ(bars.size(), 20u);
  return bars;
}

TEST(ds_demo_pitch_anchors_match_pinned_dreamsequence) {
  linn::reset();
  DsSeqTrack bass, arpeggio, melody;
  dsSeqInitTrack(bass); dsSeqInitTrack(arpeggio); dsSeqInitTrack(melody);
  for (byte i = 0; i < 4; ++i) {
    bass.lengths[i] = 1; arpeggio.lengths[i] = melody.lengths[i] = 4;
  }
  bass.cursor.playing = arpeggio.cursor.playing = melody.cursor.playing = true;
  bass.octave = -1; bass.rows[0][0] = 1;
  arpeggio.octave = 1;
  const byte arpColumns[] = {1, 2, 3, 2};
  for (byte i = 0; i < 4; ++i) {
    arpeggio.rows[0][i] = 1u << (arpColumns[i] - 1);
    melody.rows[0][i] = 1u << i;
  }
  melody.noteMap = 5; melody.octave = 2;
  for (const DsDemoBar& bar : dsDemoAnchors()) {
    DsNoteMapContext harmony = {};
    harmony.tonic = 9;
    CHECK(dsSetChord(harmony, 2, bar.degree, false, 0));
    int16_t tones[64]; byte n = 0;
    CHECK(dsTransformChord(harmony, 0, 25, 0, tones, 64, n));
    CHECK_EQ(n, 3);
    for (byte i = 0; i < n && i < 3; ++i) CHECK_EQ(tones[i] + harmony.tonic + 36, bar.chord[i]);
    DsSeqStep step;
    CHECK(dsSeqRenderStep(bass, harmony, false, 1, NULL, 0, step));
    CHECK_EQ(step.count, 1);
    if (step.count) CHECK_EQ(step.notes[0], bar.bass);
    for (int note : bar.arpeggio) {
      CHECK(dsSeqRenderStep(arpeggio, harmony, false, 1, NULL, 0, step));
      CHECK_EQ(step.count, 1);
      if (step.count) CHECK_EQ(step.notes[0], note);
    }
    for (int note : bar.melody) {
      CHECK(dsSeqRenderStep(melody, harmony, false, 1, NULL, 0, step));
      CHECK_EQ(step.count, 1);
      if (step.count) CHECK_EQ(step.notes[0], note);
    }
  }
}

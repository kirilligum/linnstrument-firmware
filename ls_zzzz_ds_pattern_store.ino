/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsPatternHistoryValid(const DsSeqTransforms& history, byte pattern) {
  return history.patternRotation[pattern] >= 0 && history.patternRotation[pattern] <= 15 &&
    history.loopRotation[pattern] >= -9999 && history.loopRotation[pattern] <= 9999 &&
    history.shift[pattern] >= 0 && history.shift[pattern] <= 11;
}

boolean dsPatternBankValid(const DsPatternBank& bank) {
  for (byte pattern = 0; pattern < 4; ++pattern) {
    if (bank.chordLengths[pattern] < 1 || bank.chordLengths[pattern] > 16) return false;
    for (byte step = 0; step < 16; ++step) if (bank.chord[pattern][step] > 14) return false;
  }
  for (byte track = 0; track < 3; ++track) for (byte pattern = 0; pattern < 4; ++pattern) {
    if (bank.sequenceLengths[track][pattern] < 1 || bank.sequenceLengths[track][pattern] > 16 ||
        !dsPatternHistoryValid(bank.transforms[track], pattern)) return false;
    for (byte step = 0; step < 16; ++step) if (bank.sequence[track][pattern][step] & 0xf000u) return false;
  }
  for (byte i = 0; i < 64; ++i) if (bank.arranger[i] > 4) return false;
  return true;
}

// The owner excludes concurrent edits while capturing; playback positions and
// pending notes are intentionally absent from this representation.
boolean dsPatternBankCapture(const DsEngine& engine, DsPatternBank& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output))) return false;
  for (byte pattern = 0; pattern < 4; ++pattern) {
    if (engine.chord.lengths[pattern] < 1 || engine.chord.lengths[pattern] > 16) return false;
    for (byte step = 0; step < 16; ++step) if (engine.chord.steps[pattern][step] > 14) return false;
  }
  for (byte track = 0; track < 3; ++track) for (byte pattern = 0; pattern < 4; ++pattern) {
    if (!dsSeqTransformValid(engine.tracks[track].sequence, pattern) ||
        !dsPatternHistoryValid(engine.tracks[track].transforms, pattern)) return false;
  }
  for (byte i = 0; i < 64; ++i) if (engine.arranger.raw[i] > 4) return false;
  memcpy(output.chord, engine.chord.steps, sizeof(output.chord));
  memcpy(output.chordLengths, engine.chord.lengths, sizeof(output.chordLengths));
  for (byte track = 0; track < 3; ++track) {
    memcpy(output.sequence[track], engine.tracks[track].sequence.rows, sizeof(output.sequence[track]));
    memcpy(output.sequenceLengths[track], engine.tracks[track].sequence.lengths, sizeof(output.sequenceLengths[track]));
    output.transforms[track] = engine.tracks[track].transforms;
  }
  memcpy(output.arranger, engine.arranger.raw, sizeof(output.arranger));
  output.arrangerLoop = engine.arranger.loop;
  return true;
}

static void dsPatternPut16(byte* output, int16_t value) {
  uint16_t bits = (uint16_t)value;
  output[0] = bits;
  output[1] = bits >> 8;
}

static int16_t dsPatternGet16(const byte* input) {
  uint16_t value = input[0] | ((uint16_t)input[1] << 8);
  return value <= 32767 ? value : (int32_t)value - 65536;
}

// DSP1 is a provisional payload; the enclosing snapshot supplies the CRC.
boolean dsPatternBankEncode(const DsPatternBank& bank, byte* output, size_t length) {
  if (!output || length != DS_PATTERN_BANK_BYTES || dsStoreOverlaps(&bank, sizeof(bank), output, length) ||
      !dsPatternBankValid(bank)) return false;
  memcpy(output, "DSP1", 4);
  memcpy(output + 4, bank.chord, 64);
  memcpy(output + 68, bank.chordLengths, 4);
  for (byte track = 0; track < 3; ++track) {
    byte* record = output + 72 + track * 156;
    for (byte pattern = 0; pattern < 4; ++pattern) for (byte step = 0; step < 16; ++step)
      dsPatternPut16(record + (pattern * 16 + step) * 2, bank.sequence[track][pattern][step]);
    memcpy(record + 128, bank.sequenceLengths[track], 4);
    for (byte pattern = 0; pattern < 4; ++pattern) {
      byte* history = record + 132 + pattern * 6;
      dsPatternPut16(history, bank.transforms[track].patternRotation[pattern]);
      dsPatternPut16(history + 2, bank.transforms[track].loopRotation[pattern]);
      dsPatternPut16(history + 4, bank.transforms[track].shift[pattern]);
    }
  }
  memcpy(output + 540, bank.arranger, 64);
  output[604] = bank.arrangerLoop;
  return true;
}

static boolean dsPatternBankRead(const byte* input, DsPatternBank* output) {
  if (memcmp(input, "DSP1", 4) || input[604] > 1) return false;
  for (byte pattern = 0; pattern < 4; ++pattern) {
    byte length = input[68 + pattern];
    if (length < 1 || length > 16) return false;
    for (byte step = 0; step < 16; ++step) if (input[4 + pattern * 16 + step] > 14) return false;
  }
  for (byte track = 0; track < 3; ++track) {
    const byte* record = input + 72 + track * 156;
    for (byte pattern = 0; pattern < 4; ++pattern) {
      if (record[128 + pattern] < 1 || record[128 + pattern] > 16) return false;
      for (byte step = 0; step < 16; ++step)
        if (dsPatternGet16(record + (pattern * 16 + step) * 2) & 0xf000u) return false;
      const byte* history = record + 132 + pattern * 6;
      int16_t rotation = dsPatternGet16(history), loop = dsPatternGet16(history + 2), shift = dsPatternGet16(history + 4);
      if (rotation < 0 || rotation > 15 || loop < -9999 || loop > 9999 || shift < 0 || shift > 11) return false;
    }
  }
  for (byte i = 0; i < 64; ++i) if (input[540 + i] > 4) return false;
  if (!output) return true;
  memcpy(output->chord, input + 4, 64);
  memcpy(output->chordLengths, input + 68, 4);
  for (byte track = 0; track < 3; ++track) {
    const byte* record = input + 72 + track * 156;
    for (byte pattern = 0; pattern < 4; ++pattern) {
      for (byte step = 0; step < 16; ++step)
        output->sequence[track][pattern][step] = dsPatternGet16(record + (pattern * 16 + step) * 2);
      output->sequenceLengths[track][pattern] = record[128 + pattern];
      const byte* history = record + 132 + pattern * 6;
      output->transforms[track].patternRotation[pattern] = dsPatternGet16(history);
      output->transforms[track].loopRotation[pattern] = dsPatternGet16(history + 2);
      output->transforms[track].shift[pattern] = dsPatternGet16(history + 4);
    }
  }
  memcpy(output->arranger, input + 540, 64);
  output->arrangerLoop = input[604];
  return true;
}

// Input remains immutable and output has a single owner during both passes.
boolean dsPatternBankDecode(DsPatternBank& output, const byte* input, size_t length) {
  if (!input || length != DS_PATTERN_BANK_BYTES || dsStoreOverlaps(&output, sizeof(output), input, length) ||
      !dsPatternBankRead(input, NULL)) return false;
  return dsPatternBankRead(input, &output);
}

/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/generator.lua, and
Norns er.lua. Licensed under GNU General Public License version 3.
See licenses/dreamsequence-GPL-3.0.txt.
*/

boolean dsGeneratorRandomInit(DsGeneratorRandom& random, uint32_t seed) {
  if (!seed) return false;
  random.state = seed;
  return true;
}

// The bounded service uses rejection so all possible results are equiprobable.
uint8_t dsGeneratorRandomDraw(void* context, uint8_t maximum) {
  if (!context || !maximum) return 0;
  DsGeneratorRandom& random = *(DsGeneratorRandom*)context;
  if (!random.state) return 0;
  uint32_t limit = UINT32_MAX - (UINT32_MAX % maximum);
  for (byte attempt = 0; attempt < 32; ++attempt) {
    uint32_t x = random.state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    random.state = x;
    uint32_t sample = x - 1;
    if (sample < limit) return sample % maximum + 1;
  }
  return 0;
}

boolean dsGeneratorEuclidean(byte pulses, byte steps, int32_t shift, uint16_t& result) {
  if (steps < 1 || steps > 16 || pulses > steps) return false;
  uint16_t rhythm = 0;
  byte bucket = steps;
  int32_t rotation = shift % steps;
  if (rotation < 0) rotation += steps;
  if (pulses) {
    for (byte i = 0; i < steps; ++i) {
      if (bucket >= steps) {
        bucket -= steps;
        rhythm |= 1u << ((i + rotation) % steps);
      }
      bucket += pulses;
    }
  }
  result = rhythm;
  return true;
}

boolean dsGeneratorDrawRange(DsRandomDraw draw, void* context, byte low, byte high, byte& value) {
  if (!draw || low > high) return false;
  byte width = high - low + 1;
  byte sample = draw(context, width);
  if (!sample || sample > width) return false;
  value = low + sample - 1;
  return true;
}

boolean dsGeneratorPrepareSequence(DsSequencePreparation& output, DsRandomDraw draw, void* context,
                                    double tempo, byte selectedTrack, byte firstTrackDivision,
                                    byte selectedAlgorithm, int8_t octave) {
  if (!(tempo >= 1 && tempo <= 300) || selectedTrack > 2 || firstTrackDivision < 1 ||
      firstTrackDivision > 57 || selectedAlgorithm < 1 || selectedAlgorithm > 10 ||
      octave < -4 || octave > 4) return false;
  DsSequencePreparation prepared = {};
  byte divisionLow = (tempo + 80) / 40;
  byte divisionHigh = (3 * tempo + 580) / 80;
  byte sample, division;
  if (!dsGeneratorDrawRange(draw, context, divisionLow, divisionHigh, division) ||
      !dsGeneratorDrawRange(draw, context, 1, 100, sample)) return false;
  byte length = (4 - division % 2) * (sample <= 70 ? 2 : 1);
  prepared.song.length = length;
  prepared.song.division = division;
  if (!dsGeneratorDrawRange(draw, context, 1, 2, prepared.song.noteMap) ||
      !dsGeneratorDrawRange(draw, context, 1, 6, prepared.minimum) ||
      !dsGeneratorDrawRange(draw, context, 7, 12, prepared.maximum) ||
      !dsGeneratorDrawRange(draw, context, prepared.minimum, prepared.maximum, prepared.root) ||
      !dsGeneratorDrawRange(draw, context, 1, prepared.maximum - prepared.minimum, sample)) return false;
  prepared.offset = prepared.minimum +
    (prepared.root + sample - prepared.minimum) % (prepared.maximum - prepared.minimum + 1);
  byte pulses;
  if (!dsGeneratorDrawRange(draw, context, 1, length - 1, pulses) ||
      !dsGeneratorEuclidean(pulses, length, 0, prepared.rhythm)) return false;
  byte durationBase = selectedTrack == 0 ? division : firstTrackDivision;
  if (!dsGeneratorDrawRange(draw, context, durationBase, durationBase + 4, sample)) return false;
  prepared.song.duration = sample < 5 ? 5 : (sample > 57 ? 57 : sample);
  prepared.song.startMode = 1;
  prepared.song.resetMode = 4;
  prepared.song.poolMode = 1;
  prepared.song.octave = octave;
  if (selectedAlgorithm == 1) {
    if (!dsGeneratorDrawRange(draw, context, 2, 10, selectedAlgorithm)) return false;
  }
  prepared.song.algorithm = selectedAlgorithm;
  output = prepared;
  return true;
}

boolean dsGenerateSequence(DsSequenceGeneration& output, DsRandomDraw draw, void* context,
                            double tempo, byte selectedTrack, byte firstTrackDivision,
                            byte selectedAlgorithm, int8_t octave) {
  DsSequencePreparation prepared;
  if (!dsGeneratorPrepareSequence(prepared, draw, context, tempo, selectedTrack,
                                  firstTrackDivision, selectedAlgorithm, octave)) return false;
  DsSequenceGeneration& song = prepared.song;
  byte algorithm = song.algorithm;
  byte values[16] = {};
  byte length = song.length, x, y, sample;
  if (algorithm >= 2 && algorithm <= 5) {
    if (!dsGeneratorDrawRange(draw, context, 3, 4, length)) return false;
    if (algorithm <= 3) {
      if (!dsGeneratorDrawRange(draw, context, 1, 100, sample)) return false;
      if (sample <= 30) length *= 2;
      if (algorithm == 2) {
        if (!dsGeneratorDrawRange(draw, context, 1, 11 - length, x)) return false;
        for (byte i = 0; i < length; ++i) values[i] = x + i + 1;
      }
      else {
        if (!dsGeneratorDrawRange(draw, context, length, 12, x)) return false;
        for (byte i = 0; i < length; ++i) values[i] = x - i;
      }
    }
    else {
      length *= 2;
      if (!dsGeneratorDrawRange(draw, context, 2, length - 1, y)) return false;
      if (algorithm == 4) {
        byte minimum = y <= length / 2 ? length - y + 1 : y;
        if (!dsGeneratorDrawRange(draw, context, minimum, 12, x)) return false;
        for (byte i = 1; i <= length; ++i) values[i - 1] = x - (i < y ? y - i : i - y);
      }
      else {
        byte maximum = y <= length / 2 ? 12 - length + y : 13 - y;
        if (!dsGeneratorDrawRange(draw, context, 1, maximum, x)) return false;
        for (byte i = 1; i <= length; ++i) values[i - 1] = x + (i < y ? y - i : i - y);
      }
    }
    song.length = length;
    if (!dsGeneratorDrawRange(draw, context, 3, 4, sample)) return false;
    song.division = sample * 2 - (length % 4 == 0 ? 0 : 1) - (tempo < 85 ? 2 : 0);
    if (!dsGeneratorDrawRange(draw, context, song.division, song.division + 4, sample)) return false;
    song.duration = sample < 5 ? 5 : sample;
  }
  else if (algorithm == 6 || algorithm == 7) {
    if (!dsGeneratorDrawRange(draw, context, 1, 100, sample)) return false;
    byte rotation;
    if (!dsGeneratorDrawRange(draw, context, 0, sample <= 50 ? 7 : 0, rotation)) return false;
    for (byte i = 0; i < length; ++i) {
      byte note = prepared.rhythm & (1u << i) ? prepared.root : (algorithm == 7 ? prepared.offset : 0);
      values[(i + rotation) % length] = note;
    }
  }
  else if (algorithm == 8 || algorithm == 9) {
    if (!dsGeneratorDrawRange(draw, context, 3, 4, length) ||
        !dsGeneratorDrawRange(draw, context, 0, 1, sample)) return false;
    length *= 2;
    song.octave = sample;
    song.startMode = song.resetMode = 2;
    song.duration = 15;
    song.length = length;
    if (!dsGeneratorDrawRange(draw, context, 1, 5, song.division)) return false;
    for (byte i = 1; i <= length; ++i) {
      int note = algorithm == 8 ? prepared.minimum - 1 + i : prepared.maximum - 1 - i;
      values[i - 1] = note >= 1 && note <= 12 ? note : 0;
    }
  }
  else if (algorithm == 10) {
    if (!dsGeneratorDrawRange(draw, context, 3, 4, length)) return false;
    length *= 2;
    song.length = length;
    if (!dsGeneratorDrawRange(draw, context, 3, 5, sample)) return false;
    song.division = sample * 2 - (length % 4 == 0 ? 0 : 1);
    song.duration = 15;
    byte minimum, maximum, slope1, slope2;
    if (!dsGeneratorDrawRange(draw, context, 1, 6, minimum) ||
        !dsGeneratorDrawRange(draw, context, 8, 12, maximum) ||
        !dsGeneratorDrawRange(draw, context, 1, 2, slope1) ||
        !dsGeneratorDrawRange(draw, context, 1, 2, slope2)) return false;
    for (byte attempt = 0; attempt < 2; ++attempt) {
      boolean collision = false;
      for (byte i = 1; i <= length / 2; ++i) {
        byte pos = i * 2 - 2;
        int first = minimum - 1 + i * slope1;
        int second = maximum + 1 - i * slope2;
        if (first == second || (pos >= 2 && first == values[pos - 1])) {
          collision = true;
          break;
        }
        values[pos] = first;
        values[pos + 1] = second;
      }
      if (!collision) break;
      --maximum;
    }
  }
  else return false;
  for (byte i = 0; i < 16; ++i) song.rows[i] = values[i] >= 1 && values[i] <= 12 ? 1u << (values[i] - 1) : 0;
  output = song;
  return true;
}

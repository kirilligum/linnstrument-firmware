/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsSessionReferenceRandom { DsGeneratorRandom random; uint16_t count; byte widths[1024]; };
static byte dsSessionReferenceDraw(void* context, byte maximum) {
  DsSessionReferenceRandom& state = *(DsSessionReferenceRandom*)context;
  if (state.count >= sizeof(state.widths)) return 0;
  state.widths[state.count++] = maximum;
  return dsGeneratorRandomDraw(&state.random, maximum);
}

static DsGeneratorSong dsSessionTestSong(byte track, byte chordAlgo, byte seqAlgo, bool internal) {
  DsGeneratorSong song = {};
  song.tempo = 120; song.scale = 5; song.tonic = 3; song.chordOctave = -2;
  song.chordLength = 8; song.chordDivision = 12; song.chordDuration = 11;
  song.chordAlgorithm = chordAlgo; song.sequenceAlgorithm = seqAlgo;
  song.selectedTrack = track - 1; song.firstTrackDivision = 15; song.internalClock = internal;
  song.sequence.length = 8; song.sequence.division = track == 1 ? 15 : 12;
  song.sequence.duration = 10; song.sequence.noteMap = 2; song.sequence.poolMode = 2;
  song.sequence.startMode = 3; song.sequence.resetMode = 2; song.sequence.octave = -1;
  for (byte i = 0; i < 16; ++i) { song.chordRows[i] = i % 15; song.sequence.rows[i] = 1u << (i % 12); }
  return song;
}

struct DsSessionFixture {
  int fields[53];
  char widths[2048];
};

static bool dsSessionReadFixture(FILE* file, DsSessionFixture& fixture) {
  char line[4096];
  while (std::fgets(line, sizeof(line), file)) {
    fixture = {};
    int field = 0;
    for (char* token = std::strtok(line, ",\n"); token; token = std::strtok(NULL, ",\n")) {
      if (field == 21) std::snprintf(fixture.widths, sizeof(fixture.widths), "%s", token);
      else if (field < 54) fixture.fields[field < 21 ? field : field - 1] = std::atoi(token);
      ++field;
    }
    CHECK_EQ(field, 54);
    if (field == 54) return true;
  }
  return false;
}

static void dsSessionCheckFixture(const DsGeneratorSong& song, DsSessionFixture& fixture,
                                  const DsSessionReferenceRandom& random) {
  const int* fields = fixture.fields;
  CHECK_EQ(song.tempo, fields[5]); CHECK_EQ(song.scale, fields[6]); CHECK_EQ(song.tonic, fields[7]);
  CHECK_EQ(song.chordOctave, fields[8]); CHECK_EQ(song.chordLength, fields[9]);
  CHECK_EQ(song.chordDivision, fields[10]); CHECK_EQ(song.chordDuration, fields[11]); CHECK_EQ(song.previousThird, fields[12]);
  CHECK_EQ(song.sequence.length, fields[13]); CHECK_EQ(song.sequence.division, fields[14]);
  CHECK_EQ(song.sequence.duration, fields[15]); CHECK_EQ(song.sequence.noteMap, fields[16]);
  CHECK_EQ(song.sequence.poolMode, fields[17]); CHECK_EQ(song.sequence.startMode, fields[18]);
  CHECK_EQ(song.sequence.resetMode, fields[19]); CHECK_EQ(song.sequence.octave, fields[20]);
  CHECK_EQ(song.firstTrackDivision, fields[2] == 1 ? song.sequence.division : 15);
  for (byte i = 0; i < 16; ++i) {
    CHECK_EQ(song.chordRows[i], fields[21 + i]);
    CHECK_EQ(song.sequence.rows[i], fields[37 + i]);
  }
  uint16_t count = 0;
  for (char* token = std::strtok(fixture.widths, ";"); token; token = std::strtok(NULL, ";")) {
    if (count < random.count) CHECK_EQ(random.widths[count], std::atoi(token));
    ++count;
  }
  CHECK_EQ(random.count, count);
}

TEST(ds_generator_session_wrappers_match_upstream) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/generator_sessions.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char heading[4096];
  CHECK(std::fgets(heading, sizeof(heading), file) != NULL);
  int cases = 0;
  DsSessionFixture fixture;
  while (dsSessionReadFixture(file, fixture)) {
    const int* fields = fixture.fields;
    int scope = fields[0], clock = fields[1], track = fields[2], algo = fields[3], seed = fields[4];
    DsGeneratorSong song = dsSessionTestSong(track, algo, (seed * 3 + algo) % 10 + 1, clock == 1);
    DsSessionReferenceRandom random = {};
    CHECK(dsGeneratorRandomInit(random.random, seed));
    DsGeneratorSession session;
    CHECK(dsGeneratorSessionBegin(session, song, (DsGeneratorScope)scope, 4096));
    DsGeneratorStatus status = DS_GEN_BUSY;
    while (status == DS_GEN_BUSY) status = dsGeneratorSessionService(session, dsSessionReferenceDraw, &random, 3);
    CHECK_EQ(status, DS_GEN_DONE);
    CHECK(dsGeneratorSessionCommit(session, song));
    dsSessionCheckFixture(song, fixture, random);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 256);
}

TEST(ds_generator_session_cancel_and_watchdog_preserve_song) {
  linn::reset();
  DsGeneratorSong song = dsSessionTestSong(1, 3, 3, true);
  DsGeneratorSession session;
  DsGeneratorRandom random;
  CHECK(dsGeneratorRandomInit(random, 1));
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 2));
  CHECK_EQ(dsGeneratorSessionService(session, dsGeneratorRandomDraw, &random, 1), DS_GEN_BUSY);
  CHECK(!dsGeneratorSessionCommit(session, song));
  CHECK_EQ(song.tempo, 120);
  CHECK(dsGeneratorSessionCancel(session));
  CHECK(!dsGeneratorSessionCommit(session, song));
  CHECK_EQ(song.chordRows[2], 2);
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_CHORD, 1));
  CHECK_EQ(dsGeneratorSessionService(session, dsGeneratorRandomDraw, &random, 20), DS_GEN_WATCHDOG);
  CHECK(!dsGeneratorSessionCommit(session, song));
  CHECK_EQ(song.chordRows[2], 2);
}

TEST(ds_generator_session_track_one_division_carries_to_track_two) {
  linn::reset();
  DsGeneratorSong song = dsSessionTestSong(1, 2, 2, true);
  DsGeneratorRandom random;
  DsGeneratorSession session;
  CHECK(dsGeneratorRandomInit(random, 11));
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_SEQUENCE, 100));
  DsGeneratorStatus status = DS_GEN_BUSY;
  while (status == DS_GEN_BUSY) status = dsGeneratorSessionService(session, dsGeneratorRandomDraw, &random, 1);
  CHECK_EQ(status, DS_GEN_DONE);
  CHECK(dsGeneratorSessionCommit(session, song));
  byte division = song.sequence.division;
  CHECK_EQ(song.firstTrackDivision, division);
  song.selectedTrack = 1;
  song.sequenceAlgorithm = 6;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_SEQUENCE, 100));
  status = DS_GEN_BUSY;
  while (status == DS_GEN_BUSY) status = dsGeneratorSessionService(session, dsGeneratorRandomDraw, &random, 1);
  CHECK_EQ(status, DS_GEN_DONE);
  CHECK(dsGeneratorSessionCommit(session, song));
  CHECK(song.sequence.duration >= division);
  CHECK(song.sequence.duration <= division + 4);
}

/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
TEST(ds_event_coverage_default_actions_complete) {
  linn::reset();
  unsigned attempted = 0, unavailable = 0, failedDefault = 0, failedBegin = 0, failedPoll = 0;
  for (uint16_t n = 0; n < 198; ++n) {
    uint16_t target = n < 150 ? n + 1 : DS_TARGET_MIDI_EVENT_BASE + n - 150;
    DsEngine engine; DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    engine.runtime.lattice.enabled = false;
    DsVirtualCvBank bank; CHECK(dsVirtualCvBankInit(bank, 0));
    CHECK(dsEngineAttachVirtualCv(engine, bank));
    DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsDraftTestRead, NULL));
    DsGeneratorEvent generator; dsGeneratorEventInitState(generator);
    DsGeneratorSession session = {}; DsGeneratorSong song = {};
    song.chordAlgorithm = song.sequenceAlgorithm = 1;
    CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
    DsEventDraftSpec spec = dsEventDraftTarget(engine, target, true);
    DsEventRecord record = {};
    if (spec.kind == DS_EVENT_DRAFT_UNAVAILABLE) {
      std::printf("UNAVAILABLE target=%u\n", target); ++unavailable; continue;
    }
    if (!dsEventDraftDefault(engine, target, true, record)) {
      std::printf("DEFAULT_FAILED target=%u kind=%u\n", target, spec.kind); ++failedDefault; continue;
    }
    linn::drainMidi();
    DsEventOperationResult started = dsEngineEventBegin(&adapter, engine, record);
    if (started != DS_EVENT_OP_ACCEPTED) {
      std::printf("BEGIN_FAILED target=%u kind=%u status=%u\n", target, spec.kind, started); ++failedBegin; continue;
    }
    DsEventOperationProgress result = DS_EVENT_OP_PENDING;
    unsigned attempts = 0;
    for (; attempts < 10000 && result == DS_EVENT_OP_PENDING; ++attempts) {
      result = dsEngineEventPoll(&adapter, engine);
      if (!(attempts % 32)) linn::drainMidi();
    }
    if (result != DS_EVENT_OP_DONE) {
      std::printf("POLL_FAILED target=%u kind=%u status=%u attempts=%u\n", target, spec.kind, result, attempts); ++failedPoll;
    }
    ++attempted;
  }
  std::printf("TOTAL=198 EXECUTED=%u UNAVAILABLE=%u DEFAULT_FAILED=%u BEGIN_FAILED=%u POLL_FAILED=%u\n",
              attempted, unavailable, failedDefault, failedBegin, failedPoll);
  CHECK_EQ(unavailable, 0u);
  CHECK_EQ(failedDefault, 0u);
  CHECK_EQ(failedBegin, 0u);
  CHECK_EQ(failedPoll, 0u);
  CHECK_EQ(attempted, 198u);
}

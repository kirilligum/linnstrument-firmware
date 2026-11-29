/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static byte dsModTestRandom(void*, byte) { return 1; }
static bool dsModTestInit(DsEngine& engine) {
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  return dsEngineInit(engine, 0, 120, divisions, swings, dsModTestRandom, NULL);
}

TEST(ds_mod_four_routes_sum_once_without_changing_base) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  for (byte i = 0; i < 4; ++i) {
    engine.routes[i].enabled = true;
    engine.routes[i].target = DS_MOD_SEQ1_DYNAMICS;
    engine.routes[i].depth = 100;
    engine.routes[i].amount = i < 2 ? 100 : -100;
  }
  engine.tracks[0].dynamics = 90;
  byte effective = 0;
  CHECK(dsEngineResolveDynamics(engine, DS_MOD_SEQ1_DYNAMICS, engine.tracks[0].dynamics, effective));
  CHECK_EQ(effective, 90);
  CHECK_EQ(engine.tracks[0].dynamics, 90);
  engine.tracks[0].dynamics = 42;
  for (byte i = 0; i < 4; ++i) engine.routes[i].enabled = false;
  CHECK(dsEngineResolveDynamics(engine, DS_MOD_SEQ1_DYNAMICS, engine.tracks[0].dynamics, effective));
  CHECK_EQ(effective, 42);
  CHECK(!dsEngineResolveDynamics(engine, 99, 42, effective));
}

TEST(ds_mod_rejects_unsupported_route_without_changing_it) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  DsModRoute route = {0, 20, 100, DS_MOD_SEQ1_DYNAMICS, true};
  CHECK(dsEngineSetRoute(engine, 0, route));
  route.target = 99;
  CHECK(!dsEngineSetRoute(engine, 0, route));
  CHECK_EQ(engine.routes[0].target, DS_MOD_SEQ1_DYNAMICS);
  CHECK_EQ(engine.routes[0].amount, 20);
  route.target = DS_MOD_OFF;
  CHECK(!dsEngineSetRoute(engine, 0, route));
  CHECK(!dsEngineSetRoute(engine, 4, route));
}

TEST(ds_mod_route_affects_sequence_midi_velocity) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.tracks[0].sequence.cursor.playing = true;
  engine.tracks[0].sequence.rows[0][0] = 1;
  engine.routes[0].enabled = true;
  engine.routes[0].target = DS_MOD_SEQ1_DYNAMICS;
  engine.routes[0].depth = 100;
  engine.routes[0].amount = 20;
  engine.lfos[0].wave = DS_LFO_SQUARE;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(engine.tracks[0].dynamics, 70);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) {
    CHECK_EQ(out[0], 0x90);
    CHECK_EQ(out[1], 36);
    CHECK_EQ(out[2], 63);
  }
}

TEST(ds_mod_midi_harmonizer_captures_effective_dynamics_at_input) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.midiHarmonizer.enabled = true;
  engine.midiHarmonizer.dynamics = 70;
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsModRoute route = {0, 20, 100, DS_MOD_MIDI_HARM_DYNAMICS, true};
  CHECK(dsEngineSetRoute(engine, 0, route));
  CHECK(dsEngineMidiInput(engine, 36, 100));
  CHECK_EQ(engine.midiPendingCount, 1);
  CHECK_EQ(engine.midiPending[engine.midiPendingHead].velocity, 63);
  CHECK_EQ(engine.midiHarmonizer.dynamics, 70);
  engine.routes[0].enabled = false;
  CHECK_EQ(dsEngineFlushMidiInput(engine), DS_HARM_PLAYED);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3u);
  if (out.size() == 3) CHECK_EQ(out[2], 63);
  CHECK(dsEngineMidiInput(engine, 37, 100));
  CHECK_EQ(engine.midiPending[engine.midiPendingHead].velocity, 88);
}

TEST(ds_mod_cv_harmonizer_uses_effective_dynamics_without_changing_base) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.cvHarmonizer.config.enabled = true;
  engine.cvHarmonizer.config.dynamics = 70;
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsModRoute route = {0, 20, 100, DS_MOD_CV_HARM_DYNAMICS, true};
  CHECK(dsEngineSetRoute(engine, 0, route));
  CHECK(dsEngineCvTrigger(engine, 0));
  CHECK_EQ(engine.cvHarmonizer.config.dynamics, 70);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3u);
  if (out.size() == 3) CHECK_EQ(out[2], 63);
}

TEST(ds_mod_cv_harmonizer_keeps_dynamics_while_output_is_busy) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.cvHarmonizer.config.enabled = true;
  engine.cvHarmonizer.config.dynamics = 70;
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsModRoute route = {0, 20, 100, DS_MOD_CV_HARM_DYNAMICS, true};
  CHECK(dsEngineSetRoute(engine, 0, route));
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsEngineCvTrigger(engine, 0));
  CHECK(engine.cvPending.active);
  CHECK_EQ(engine.cvPending.velocity, 63);
  engine.routes[0].enabled = false;
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsEngineFlushCv(engine), DS_HARM_PLAYED);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3u);
  if (out.size() == 3) CHECK_EQ(out[2], 63);
}

TEST(ds_mod_harmonizer_destinations_round_trip_and_remain_selectable) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  uint16_t target = DS_PANEL_LFO_TARGET_BASE + 5;
  CHECK_EQ(dsPanelLfoDelta(engine, target, DS_MOD_MIDI_HARM_DYNAMICS, 0), DS_PANEL_APPLIED);
  CHECK_EQ(engine.routes[0].target, DS_MOD_MIDI_HARM_DYNAMICS);
  CHECK_EQ(dsPanelLfoDelta(engine, target, 1, 0), DS_PANEL_APPLIED);
  CHECK_EQ(engine.routes[0].target, DS_MOD_CV_HARM_DYNAMICS);
  DsLfoConfigBank captured, decoded;
  byte bytes[DS_LFO_CONFIG_BYTES];
  CHECK(dsLfoConfigCapture(engine, captured));
  CHECK(dsLfoConfigEncode(captured, bytes, sizeof(bytes)));
  CHECK(dsLfoConfigDecode(decoded, bytes, sizeof(bytes)));
  CHECK_EQ(decoded.records[0].route.target, DS_MOD_CV_HARM_DYNAMICS);
  CHECK(decoded.records[0].route.enabled);
  CHECK_EQ(dsPanelLfoDelta(engine, target, -2, 0), DS_PANEL_APPLIED);
  CHECK(engine.ccRoutes[0].enabled);
  CHECK(!engine.routes[0].enabled);
}

TEST(ds_mod_new_routes_virtual_envelope) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  engine.cvVoice = 3;
  engine.cvHarmonizer.config.enabled = true;
  engine.cvHarmonizer.config.dynamics = 70;
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsModRoute route = {0, 20, 100, DS_MOD_CV_HARM_DYNAMICS, true};
  CHECK(dsEngineSetRoute(engine, 0, route));
  CHECK(dsEngineCvTrigger(engine, 0));
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(bank.envelopes[1].peak, (63u * 655360u + 63u) / 127u);
  CHECK_EQ(engine.cvHarmonizer.config.dynamics, 70);
}

TEST(ds_mod_new_routes_deferred_readout_and_commit) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  DsPanelState panel;
  dsPanelInit(panel);
  panel.page = DS_PAGE_MOD;
  panel.selection[panel.page] = 9 + 5;
  DsPanelDeferredSession session;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, values));
  CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, DS_MOD_CV_HARM_DYNAMICS), DS_PANEL_APPLIED);
  CHECK(!engine.routes[0].enabled);
  DsPanelReadout readout;
  CHECK(dsPanelDescribeDeferred(panel, engine, session, readout));
  CHECK(std::strcmp(readout.value, "CV HARM DYNAMICS") == 0);
  CHECK(dsPanelDeferredSessionRelease(session));
  for (int i = 0; i < 50 && session.state == DS_DEFER_SESSION_COMMITTING; ++i)
    dsPanelDeferredSessionService(session, 0, 8);
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK(engine.routes[0].enabled);
  CHECK_EQ(engine.routes[0].target, DS_MOD_CV_HARM_DYNAMICS);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "CV HARM DYNAMICS") == 0);
}

TEST(ds_mod_engine_sync_pauses_while_free_lfo_continues) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  CHECK(dsLfoSetSync(engine.lfos[0], 0, 48));
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineService(engine, 250000, 24, 32));
  CHECK_EQ(engine.lfos[0].phase, 0u);
  CHECK_EQ(engine.lfos[1].phase, 0x40000000u);
  engine.runtime.lattice.enabled = true;
  CHECK(dsEngineService(engine, 260417, 1, 32));
  CHECK(engine.lfos[0].phase > 0);
  CHECK_EQ(engine.lfos[0].phase, (uint32_t)(4294967296ull / 48));
}

TEST(ds_mod_cc_rate_limit_and_latest_value) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsCcRoute route = {0, 63, 100, 1, 74, 64, true};
  CHECK(dsEngineSetCcRoute(engine, 0, route));
  CHECK(dsEngineServiceCc(engine, 0));
  linn::drainMidi();
  CHECK(dsLfoSetOffset(engine.lfos[0], 180));
  CHECK(dsEngineServiceCc(engine, 39999));
  CHECK(dsEngineServiceCc(engine, 40000));
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 1, 0xb0, 74, 127};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_mod_cc_reconfiguration_preserves_rate_limit) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsCcRoute route = {0, 63, 100, 1, 74, 64, true};
  CHECK(dsEngineSetCcRoute(engine, 0, route));
  CHECK(dsEngineServiceCc(engine, 0));
  linn::drainMidi();
  CHECK(dsLfoSetOffset(engine.lfos[0], 180));
  route.amount = 62;
  CHECK(dsEngineSetCcRoute(engine, 0, route));
  CHECK(dsEngineServiceCc(engine, 39999));
  CHECK(midiQueueIsEmpty());
  CHECK(dsEngineServiceCc(engine, 40000));
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 1, 0xb0, 74, 126};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_mod_cc_shared_destination_keeps_rate_limit_when_leader_changes) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.lfos[0].wave = engine.lfos[1].wave = DS_LFO_SQUARE;
  DsCcRoute first = {0, 63, 100, 1, 74, 64, true};
  CHECK(dsEngineSetCcRoute(engine, 0, first));
  CHECK(dsEngineServiceCc(engine, 0));
  linn::drainMidi();
  DsCcRoute second = {0, -20, 100, 1, 74, 64, true};
  CHECK(dsEngineSetCcRoute(engine, 1, second));
  first.enabled = false;
  CHECK(dsEngineSetCcRoute(engine, 0, first));
  CHECK(dsEngineServiceCc(engine, 39999));
  CHECK(midiQueueIsEmpty());
  CHECK(dsEngineServiceCc(engine, 40000));
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 1, 0xb0, 74, 84};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_mod_cc_waits_for_notes_and_coalesces) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsCcRoute route = {0, 63, 100, 2, 71, 64, true};
  CHECK(dsEngineSetCcRoute(engine, 0, route));
  CHECK(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 1, 0) == DS_MIDI_ACCEPTED);
  CHECK(!dsEngineServiceCc(engine, 0));
  CHECK(dsLfoSetOffset(engine.lfos[0], 180));
  linn::drainMidi();
  CHECK(dsEngineServiceCc(engine, 1000));
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 60, 100, 0xb1, 71, 127};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_mod_cc_combines_and_validates_routes) {
  linn::reset();
  DsEngine engine;
  CHECK(dsModTestInit(engine));
  DsCcRoute route = {0, 40, 100, 1, 1, 80, true};
  CHECK(dsEngineSetCcRoute(engine, 0, route));
  route.amount = -20;
  CHECK(dsEngineSetCcRoute(engine, 1, route));
  route.base = 81;
  CHECK(!dsEngineSetCcRoute(engine, 2, route));
  DsModRoute musical = {0, 10, 100, DS_MOD_SEQ1_DYNAMICS, true};
  CHECK(!dsEngineSetRoute(engine, 0, musical));
  CHECK(dsEngineServiceCc(engine, 0));
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) CHECK_EQ(out[2], 60);
}

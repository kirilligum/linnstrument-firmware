/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static DsEventRead dsPatchTestRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

TEST(ds_midi_patch_events_send_each_time_and_retry_original_value) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsPatchTestRead, NULL));
  uint16_t bank = DS_TARGET_MIDI_EVENT_BASE;
  CHECK_EQ(dsEngineParamSet(&engine, bank, false, 127), DS_PARAM_READY);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  DsEventRecord event = {};
  event.target = bank;
  event.operation = DS_PARAM_SET;
  event.value = 127;
  for (byte n = 0; n < 2; ++n) {
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
  }
  linn::drainMidi();
  CHECK(host::serialOutput() == std::vector<uint8_t>({0xb0, 0, 127, 0xb0, 0, 127}));
  host::clearSerialOutput();
  event.target = DS_TARGET_MIDI_EVENT_END - 1;
  event.value = 1;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  linn::drainMidi();
  CHECK(host::serialOutput() == std::vector<uint8_t>({0xcf, 0}));
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  event.target = DS_TARGET_MIDI_EVENT_BASE + 4; // Channel 2 bank LSB.
  event.value = 127;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && !adapter.midiActionPending; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_PENDING);
  CHECK(adapter.midiActionPending);
  CHECK_EQ(dsEngineParamSet(&engine, event.target, false, 1), DS_PARAM_READY);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsEngineEventPoll(&adapter, engine), DS_EVENT_OP_DONE);
  linn::drainMidi();
  CHECK(host::serialOutput() == std::vector<uint8_t>({0xb1, 32, 127}));
}

TEST(ds_midi_patch_event_groups_cover_sixteen_channels) {
  linn::reset();
  uint16_t target = 0;
  CHECK(dsEventGroupNavigate(150, DS_EVENT_FIELD_CATEGORY, 1, target));
  CHECK_EQ(target, DS_TARGET_MIDI_EVENT_BASE);
  CHECK(dsEventGroupNavigate(target, DS_EVENT_FIELD_SUBCATEGORY, 15, target));
  CHECK_EQ(target, DS_TARGET_MIDI_EVENT_BASE + 45);
  CHECK(dsEventGroupNavigate(target, DS_EVENT_FIELD_TARGET, 2, target));
  CHECK_EQ(target, DS_TARGET_MIDI_EVENT_END - 1);
  char label[40];
  CHECK(dsPanelTargetLabel(target, label, sizeof(label)));
  CHECK(std::strcmp(label, "CH 16 PROGRAM") == 0);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEventRecord event = {};
  CHECK(dsEventDraftDefault(engine, target, false, event));
  CHECK_EQ(event.value, 1);
  CHECK(dsEventDraftValidate(engine, event, false));
}

TEST(ds_midi_patch_events_emit_expected_bytes_on_every_channel) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsPatchTestRead, NULL));
  for (byte channel = 0; channel < 16; ++channel) {
    for (byte kind = 0; kind < 3; ++kind) {
      for (byte limit = 0; limit < 2; ++limit) {
        byte value = limit ? (kind == 2 ? 128 : 127) : 1;
        DsEventRecord event = {};
        event.target = DS_TARGET_MIDI_EVENT_BASE + channel * 3 + kind;
        event.operation = DS_PARAM_SET;
        event.value = value;
        host::clearSerialOutput();
        CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
        DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
        for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i)
          progress = dsEngineEventPoll(&adapter, engine);
        CHECK_EQ(progress, DS_EVENT_OP_DONE);
        linn::drainMidi();
        std::vector<uint8_t> expected;
        if (kind == 2) expected = {uint8_t(0xc0 | channel), uint8_t(value - 1)};
        else expected = {uint8_t(0xb0 | channel), uint8_t(kind ? 32 : 0), value};
        CHECK(host::serialOutput() == expected);
      }
    }
  }
}

TEST(ds_midi_bank_select_rejects_invalid_data_byte) {
  linn::reset();
  for (byte channel = 0; channel < 16; ++channel) {
    for (byte kind = 0; kind < 2; ++kind) {
      uint16_t target = DS_TARGET_MIDI_EVENT_BASE + channel * 3 + kind;
      CHECK_EQ(dsMidiQueuePatchEvent(target, 128), DS_MIDI_INVALID);
    }
  }
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  Device.serialMode = true;
  CHECK_EQ(dsMidiQueuePatchEvent(DS_TARGET_MIDI_EVENT_BASE, 128), DS_MIDI_INVALID);
  Device.serialMode = false;
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsPatchTestRead, NULL));
  DsEventRecord event = {};
  event.target = DS_TARGET_MIDI_EVENT_BASE;
  event.operation = DS_PARAM_SET;
  event.value = 128;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i)
    progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_ERROR);
  CHECK(engine.randomOwner == NULL);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
}

TEST(ds_midi_patch_event_cancel_discards_unsent_action) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsPatchTestRead, NULL));
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  DsEventRecord event = {};
  event.target = DS_TARGET_MIDI_EVENT_BASE + 2;
  event.operation = DS_PARAM_SET;
  event.value = 42;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  for (byte i = 0; i < 16 && !adapter.midiActionPending; ++i) dsEngineEventPoll(&adapter, engine);
  CHECK(adapter.midiActionPending);
  dsEngineEventCancel(&adapter);
  CHECK(!adapter.midiActionPending);
  CHECK(engine.randomOwner == NULL);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsEngineEventPoll(&adapter, engine), DS_EVENT_OP_ERROR);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
}

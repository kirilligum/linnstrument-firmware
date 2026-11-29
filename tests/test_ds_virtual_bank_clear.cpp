/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_virtual_bank_clear_retries_and_fences_writers) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = {}; route.enabled = true; route.channel = 2; route.control = 74;
  route.minimum = 0; route.maximum = 655360;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  route.control = 75; CHECK(dsVirtualCvBankSetCcRoute(bank, 1, route));
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, 0));
  CHECK(dsVirtualCvBankSet(bank, 1, 327680, 0));
  DsVirtualBankClearTask task = {};
  CHECK(!dsVirtualBankClearBegin(task, bank, NULL, 10, false));
  bank.envelopes[0].activeNotes = 1; CHECK(!dsVirtualBankClearBegin(task, bank, NULL, 10, true));
  bank.envelopes[0].activeNotes = 0;
  CHECK(dsVirtualBankClearBegin(task, bank, NULL, 10, true));
  CHECK(!dsVirtualCvBankInit(bank, 11)); CHECK(!dsVirtualCvBankService(bank, 11));
  CHECK(!dsVirtualCvBankSet(bank, 0, 0, 11)); CHECK(!dsVirtualCvBankSetCcRoute(bank, 0, route));
  dsVirtualCvBusSet(bank.buses[0], 0); CHECK_EQ(bank.buses[0].voltage, 655360);
  CHECK(!dsVirtualCvBusTimedTrigger(bank.buses[0], 11, 100));
  CHECK(!dsVirtualEnvelopeService(bank.envelopes[0], 11));
  CHECK(!dsVirtualEnvelopeOn(bank.envelopes[0], 100, 11));
  DsMidiNotes notes = {}; CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 0, 60, 100, 10, 0, 11), DS_MIDI_BUSY);
  CHECK(!dsVirtualCvNotesService(notes, bank, 1, 11));
  DsVirtualCvBank other = {}; CHECK(dsVirtualCvBankInit(other, 0)); CHECK(dsVirtualCvBankSet(other, 0, 100, 0));
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(dsVirtualBankClearPoll(task), DS_TIMELINE_PENDING); CHECK_EQ(task.next, 0);
  CHECK_EQ(bank.buses[0].voltage, 655360); linn::drainMidi(); host::clearSerialOutput();
  for (int i = 0; i < 8 && task.active; ++i) { dsVirtualBankClearPoll(task); linn::drainMidi(); }
  CHECK(!task.active); CHECK(!task.fault); CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[1].voltage, 0);
  const uint8_t expected[] = {0xb1, 74, 0, 0xb1, 75, 0};
  const std::vector<uint8_t>& output = host::serialOutput(); CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  CHECK(dsVirtualCvBankSet(bank, 0, 100, 11));
}

TEST(ds_virtual_bank_clear_requires_quiet_after_route_change) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = {}; route.enabled = true; route.channel = 2; route.control = 74;
  route.minimum = 0; route.maximum = 655360; CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, 0));
  DsVirtualBankClearTask task = {}; CHECK(dsVirtualBankClearBegin(task, bank, NULL, 10, true));
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualBankClearPoll(task), DS_TIMELINE_PENDING);
  bank.ccRoutes[0].control = 75;
  CHECK_EQ(dsVirtualBankClearPoll(task), DS_TIMELINE_DISPATCH_ERROR); CHECK(task.fault);
  CHECK(!dsVirtualBankClearAbandon(task, true, false)); CHECK(!dsVirtualBankClearAbandon(task, false, true));
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_PENDING);
  CHECK(task.active); linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_PENDING); CHECK(task.active);
  linn::drainMidi(); CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_ACCEPTED);
  CHECK(!task.active); CHECK_EQ(bank.buses[0].voltage, 0);
  const uint8_t expected[] = {0xb1, 74, 0}; const std::vector<uint8_t>& output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  CHECK(dsVirtualCvBankSet(bank, 0, 0, 11));
}

TEST(ds_virtual_bank_clear_abort_does_not_reset_reassigned_bank) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, 0));
  DsVirtualBankClearTask task = {}; CHECK(dsVirtualBankClearBegin(task, bank, NULL, 10, true));
  DsEngine foreign = {}; bank.owner = &foreign;
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(task.active); CHECK_EQ(bank.buses[0].voltage, 655360);
  bank.owner = NULL;
  CHECK_EQ(dsVirtualBankClearAbortPoll(task, true), DS_TIMELINE_ACCEPTED);
  CHECK(!task.active); CHECK_EQ(bank.buses[0].voltage, 0);
}

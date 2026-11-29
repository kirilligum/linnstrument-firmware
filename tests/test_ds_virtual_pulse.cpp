/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

TEST(ds_virtual_pulse_clear_orders_lows_and_allows_reuse) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  for (byte i = 0; i < 2; ++i) {
    DsVirtualCvCcRoute route = bank.ccRoutes[i]; route.enabled = true; route.channel = i + 2; route.control = i + 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, i, route));
  }
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 0, false), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  CHECK_EQ(dsVirtualPulseTrigger(source, 1, 1, false), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  host::clearSerialOutput();
  DsVirtualPulseClearTask task = {};
  CHECK(!dsVirtualPulseClearBegin(task, source, 10000)); CHECK(!task.active);
  CHECK(dsVirtualPulseClearBegin(task, source, 5000));
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_SOURCE_BUSY);
  CHECK(!dsVirtualPulseAdvance(source, 5000)); CHECK(!dsVirtualPulseClose(source));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 5000, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_PENDING);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_PENDING); linn::drainMidi();
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_ACCEPTED); CHECK(!task.active);
  CHECK(!bank.buses[0].pulseActive && !bank.buses[1].pulseActive);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[1].voltage, 0);
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0, 0xb2, 75, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsVirtualPulseAdvance(source, 5000));
  CHECK(!dsVirtualPulseClearBegin(task, source, 5000)); CHECK(!task.active);
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 5001, false), DS_TIMELINE_ACCEPTED);
  linn::drainMidi();
  DsTimelineDispatch quiet = DS_TIMELINE_PENDING;
  for (byte i = 0; i < 8 && quiet == DS_TIMELINE_PENDING; ++i) {
    quiet = dsVirtualPulseQuietCc(source, 5002, true); linn::drainMidi();
  }
  CHECK_EQ(quiet, DS_TIMELINE_ACCEPTED); CHECK(dsVirtualPulseAbort(source, true, true));
  linn::reset();
  const uint32_t origin = 0xfffffff0u;
  DsVirtualCvBank wrappedBank = {}; CHECK(dsVirtualCvBankInit(wrappedBank, origin));
  CHECK(dsVirtualCvBusTimedTrigger(wrappedBank.buses[0], origin, 32));
  DsVirtualPulseSource wrapped = {}; CHECK(dsVirtualPulseInit(wrapped, wrappedBank, 0, origin));
  DsVirtualPulseClearTask wrappedTask = {};
  CHECK(!dsVirtualPulseClearBegin(wrappedTask, wrapped, 16));
  CHECK(dsVirtualPulseClearBegin(wrappedTask, wrapped, 5));
  CHECK_EQ(dsVirtualPulseClearPoll(wrappedTask), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseAdvance(wrapped, 5)); CHECK(dsVirtualPulseClose(wrapped));
}

TEST(ds_virtual_pulse_clear_cancel_requires_quiet_cleanup) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 0, false), DS_TIMELINE_ACCEPTED);
  DsVirtualPulseClearTask task = {}; CHECK(dsVirtualPulseClearBegin(task, source, 1));
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 2, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(!dsVirtualPulseAbort(source, true, true)); CHECK(!dsVirtualPulseClearCancel(task, false));
  CHECK(dsVirtualPulseClearCancel(task, true)); CHECK(source.fault); CHECK(task.fault);
  CHECK(!dsVirtualPulseAbort(source, true, false));
  linn::drainMidi();
  CHECK_EQ(dsVirtualPulseQuietCc(source, 2, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 2, true), DS_TIMELINE_ACCEPTED);
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsVirtualPulseAbort(source, true, true));
}

TEST(ds_virtual_pulse_clear_corruption_requires_independent_quiet) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsVirtualPulseClearTask task = {}; CHECK(dsVirtualPulseClearBegin(task, source, 1));
  bank.ccRoutes[0].control = 75;
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_DISPATCH_ERROR); CHECK(source.fault); CHECK(task.fault);
  CHECK(!dsVirtualPulseClearCancel(task, true)); CHECK(!dsVirtualPulseClearAbandon(task, false, true));
  CHECK(!dsVirtualPulseClearAbandon(task, true, false)); CHECK(!dsVirtualPulseAbort(source, true, true));
  CHECK(dsVirtualPulseClearAbandon(task, true, true)); CHECK(dsVirtualPulseAbort(source, true, true));
}

TEST(ds_virtual_pulse_clear_rejects_changed_timestamp) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsVirtualPulseClearTask task = {}; CHECK(dsVirtualPulseClearBegin(task, source, 1));
  task.timestamp = 2;
  CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_DISPATCH_ERROR); CHECK(source.fault); CHECK(task.fault);
  CHECK(dsVirtualPulseClearCancel(task, true));
  CHECK_EQ(dsVirtualPulseQuietCc(source, 2, true), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseAbort(source, true, true));
}

TEST(ds_virtual_pulse_clear_rejects_skipped_or_invalid_route_index) {
  for (byte invalid = 0; invalid < 2; ++invalid) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    DsVirtualPulseClearTask task = {}; CHECK(dsVirtualPulseClearBegin(task, source, 1));
    task.next = invalid ? 5 : 1;
    CHECK_EQ(dsVirtualPulseClearPoll(task), DS_TIMELINE_DISPATCH_ERROR); CHECK(source.fault); CHECK(task.fault);
    CHECK(dsVirtualPulseClearCancel(task, true));
    CHECK_EQ(dsVirtualPulseQuietCc(source, 2, true), DS_TIMELINE_PENDING);
    CHECK_EQ(dsVirtualPulseQuietCc(source, 2, true), DS_TIMELINE_ACCEPTED);
    linn::drainMidi(); CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_quiet_admits_all_lows_after_blocked_high) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  for (byte i = 0; i < 2; ++i) {
    DsVirtualCvCcRoute route = bank.ccRoutes[i];
    route.enabled = true; route.channel = i + 2; route.control = i + 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, i, route));
  }
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 0, false), DS_TIMELINE_PENDING);
  CHECK(source.highPending);
  source.fault = true; // Cleanup must remain available after a mode fault.
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, true), DS_TIMELINE_PENDING);
  CHECK(!dsVirtualPulseAdvance(source, 100)); CHECK(!dsVirtualPulseClose(source));
  CHECK(!dsVirtualPulseAllowsBankService(bank, 100));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 0, true), DS_TIMELINE_DISPATCH_ERROR);
  uint32_t time = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, time, token), DS_TIMELINE_SOURCE_ERROR);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsVirtualPulseQuietCc(source, 101, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, true), DS_TIMELINE_PENDING);
  linn::drainMidi();
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, true), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 100, true), DS_TIMELINE_ACCEPTED);
  CHECK(!dsVirtualPulseAbort(source, true, false));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0, 0xb2, 75, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsVirtualPulseAbort(source, true, true));
}

TEST(ds_virtual_pulse_quiet_rejects_changed_or_invalid_route) {
  for (byte invalid = 0; invalid < 2; ++invalid) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    if (invalid) {
      bank.ccRoutes[0].channel = 0;
      CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_DISPATCH_ERROR);
      CHECK_EQ(source.quietMode, 0); CHECK(midiQueueIsEmpty());
    } else {
      CHECK(dsMidiQueueCc(1, 70, 1));
      CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_PENDING);
      source.quietNext = 1;
      CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_DISPATCH_ERROR);
      source.quietNext = 0;
      bank.ccRoutes[0].control = 75;
      linn::drainMidi(); host::clearSerialOutput();
      CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_DISPATCH_ERROR);
      CHECK(midiQueueIsEmpty()); CHECK(host::serialOutput().empty());
    }
    CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_quiet_fences_without_inflight_edge) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_ACCEPTED);
  CHECK(!dsVirtualPulseAllowsBankService(bank, 10));
  CHECK(!dsVirtualPulseAdvance(source, 10)); CHECK(!dsVirtualPulseClose(source));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 10, false), DS_TIMELINE_DISPATCH_ERROR);
  uint32_t time = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, time, token), DS_TIMELINE_SOURCE_ERROR);
  source.quietNext = 3;
  CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_DISPATCH_ERROR);
  source.quietNext = 5;
  CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(dsVirtualPulseAbort(source, true, true));
}

TEST(ds_virtual_pulse_keeps_route_until_cleanup_finishes) {
  linn::reset();
  DsVirtualCvBank bank = {}, other = {};
  CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsVirtualCvBankInit(other, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 0, false), DS_TIMELINE_ACCEPTED);
  DsVirtualCvCcRoute disabled = route; disabled.enabled = false;
  CHECK(!dsVirtualCvBankSetCcRoute(bank, 0, disabled));
  DsVirtualCvCcRoute moved = route; moved.control = 75;
  CHECK(!dsVirtualCvBankSetCcRoute(bank, 0, moved));
  CHECK(bank.ccRoutes[0].enabled); CHECK_EQ(bank.ccRoutes[0].control, 74);
  CHECK(!dsVirtualCvBankShutdown(bank, 10, 1, true));
  CHECK(bank.buses[0].pulseActive); CHECK(bank.ccRoutes[0].enabled);
  CHECK(dsVirtualCvBankSetCcRoute(other, 0, route));
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_PENDING);
  CHECK_EQ(dsVirtualPulseQuietCc(source, 10, true), DS_TIMELINE_ACCEPTED);
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsVirtualPulseAbort(source, true, true));
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, disabled));
}

TEST(ds_virtual_pulse_low_waits_for_midi_and_bypasses_cc_throttle) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 100));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 100, 10000));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[1], 100, 10005));
  CHECK(dsMidiQueueCc(2, 74, 127));
  bank.ccRoutes[0].sent = true; bank.ccRoutes[0].lastValue = 127; bank.ccRoutes[0].lastSentMicros = 100;
  linn::drainMidi(); host::clearSerialOutput();
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 100));
  DsTimelineSource descriptor = {&source, dsVirtualPulsePeek, dsVirtualPulseCommit, 0, dsVirtualPulseRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &descriptor, 1, dsVirtualPulseDispatch, &source, 100));
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(dsTimelineService(timeline, 10100), DS_TIMELINE_WAIT);
  CHECK(source.pending); CHECK_EQ(bank.buses[0].voltage, 655360); CHECK_EQ(bank.ccRoutes[0].lastValue, 127);
  CHECK(!dsVirtualPulseClose(source)); CHECK(!dsVirtualPulseAdvance(source, 10100));
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsTimelineService(timeline, 10100), DS_TIMELINE_MORE);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK(!bank.buses[0].pulseActive);
  CHECK_EQ(bank.ccRoutes[0].lastValue, 0); CHECK_EQ(bank.ccRoutes[0].lastSentMicros, 10100u);
  CHECK_EQ(dsTimelineService(timeline, 10100), DS_TIMELINE_READY);
  CHECK_EQ(dsTimelineService(timeline, 10105), DS_TIMELINE_MORE);
  CHECK_EQ(bank.buses[1].voltage, 0); CHECK(!bank.buses[1].pulseActive);
  CHECK_EQ(dsTimelineService(timeline, 10105), DS_TIMELINE_READY);
  CHECK(dsVirtualPulseAdvance(source, 10105)); CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualPulseClose(source));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_pulse_retrigger_replaces_low_deadline_across_wrap) {
  linn::reset();
  const uint32_t origin = 0xfffffff0u;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, origin));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], origin, 20));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, origin));
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 4u);
  CHECK(dsVirtualPulseRelease(&source, token));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], origin + 5u, 20));
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 9u);
  CHECK(dsVirtualPulseRelease(&source, token));
  CHECK(dsVirtualPulseAdvance(source, 4u)); CHECK(!dsVirtualPulseAdvance(source, 9u));
  DsTimelineSource descriptor = {&source, dsVirtualPulsePeek, dsVirtualPulseCommit, 0, dsVirtualPulseRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &descriptor, 1, dsVirtualPulseDispatch, &source, 4u));
  CHECK_EQ(dsTimelineService(timeline, 9u), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 9u), DS_TIMELINE_READY);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK(!bank.buses[0].pulseActive);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualPulseClose(source));
}

TEST(ds_virtual_pulse_faults_on_changed_reserved_bank) {
  for (byte replaced = 0; replaced < 5; ++replaced) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10000));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  uint32_t timestamp = 0; uint64_t token = 0;
  DsVirtualCvBank other = bank;
  if (replaced == 4) {
    source.bank = &other;
    CHECK(!dsVirtualPulseAdvance(source, 1));
  }
  else {
    CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
    if (replaced == 1) { source.bank = &other; CHECK(!dsVirtualPulseRelease(&source, token)); }
    else if (replaced == 2) bank.envelopeActive[0] = true;
    else if (replaced == 3) bank.slews[0].active = true;
    else bank.ccRoutes[1].control = 2;
  }
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK(source.fault); CHECK(!dsVirtualPulseAbort(source, false, true));
  CHECK(!dsVirtualPulseAbort(source, true, false));
  CHECK(dsVirtualPulseAbort(source, true, true)); CHECK(!source.active);
  }
}

TEST(ds_virtual_pulse_rejects_low_without_accepted_high) {
  for (byte stale = 0; stale < 2; ++stale) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  bank.ccRoutes[0].lastValue = 127; // A value alone does not prove a sent high.
  if (stale) { bank.ccRoutes[0].sent = true; bank.ccRoutes[0].lastSentMicros = 0xffffffffu; }
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10000));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(source.fault); CHECK(bank.buses[0].pulseActive); CHECK(midiQueueIsEmpty());
  CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_commit_rejects_changed_state) {
  for (byte changed = 0; changed < 5; ++changed) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10000));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    uint32_t timestamp = 0; uint64_t token = 0;
    CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
    CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
    DsVirtualCvBank other = bank;
    if (changed == 0) source.bank = &other;
    else if (changed == 1) bank.ccRoutes[0].control = 2;
    else if (changed == 2) bank.buses[0].pulseStart = 1;
    else if (changed == 3) bank.envelopeActive[0] = true;
    else bank.slews[0].active = true;
    CHECK(!dsVirtualPulseCommit(&source, token));
    CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_cannot_close_or_advance_with_inflight_state) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualPulseSource source = {}; source.pending = true;
  CHECK(!dsVirtualPulseInit(source, bank, 0, 0)); source.pending = false;
  source.highPending = true; CHECK(!dsVirtualPulseInit(source, bank, 0, 0)); source.highPending = false;
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 1, 100));
  CHECK(!dsVirtualPulseInit(source, bank, 0, 0)); dsVirtualCvBusSet(bank.buses[0], 0);
  CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  source.pending = true;
  CHECK(!dsVirtualPulseAdvance(source, 1)); CHECK(!dsVirtualPulseClose(source));
  source.pending = false; source.delivered = true;
  CHECK(!dsVirtualPulseAdvance(source, 1)); CHECK(!dsVirtualPulseClose(source));
  source.delivered = false; source.highPending = true;
  CHECK(!dsVirtualPulseAdvance(source, 1)); CHECK(!dsVirtualPulseClose(source));
  source.highPending = false;
  CHECK(dsVirtualPulseAdvance(source, 1)); CHECK(dsVirtualPulseClose(source));
}

TEST(ds_virtual_pulse_same_time_lows_keep_bus_order_with_backpressure) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  for (byte i = 0; i < 2; ++i) {
    DsVirtualCvCcRoute route = bank.ccRoutes[i];
    route.enabled = true; route.channel = i + 2; route.control = i + 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, i, route));
    CHECK(dsVirtualCvBusTimedTrigger(bank.buses[i], 0, 10000));
    CHECK(dsMidiQueueCc(route.channel, route.control, 127)); linn::drainMidi();
    bank.ccRoutes[i].sent = true; bank.ccRoutes[i].lastValue = 127; bank.ccRoutes[i].lastSentMicros = 0;
  }
  host::clearSerialOutput();
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsTimelineSource descriptor = {&source, dsVirtualPulsePeek, dsVirtualPulseCommit, 0, dsVirtualPulseRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &descriptor, 1, dsVirtualPulseDispatch, &source, 0));
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_MORE);
  CHECK_EQ(source.selected, 0); CHECK_EQ(bank.buses[0].voltage, 0); CHECK(bank.buses[1].pulseActive);
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_WAIT);
  CHECK_EQ(source.selected, 1); CHECK(source.pending); CHECK(bank.buses[1].pulseActive);
  linn::drainMidi();
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_READY);
  CHECK(!bank.buses[1].pulseActive); CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualPulseClose(source));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0, 0xb2, 75, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_pulse_low_uses_configured_voltage_mapping) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true; route.channel = 2; route.control = 74; route.minimum = -327680;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10000));
  CHECK(dsMidiQueueCc(2, 74, 127)); linn::drainMidi(); host::clearSerialOutput();
  bank.ccRoutes[0].sent = true; bank.ccRoutes[0].lastValue = 127; bank.ccRoutes[0].lastSentMicros = 0;
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsTimelineSource descriptor = {&source, dsVirtualPulsePeek, dsVirtualPulseCommit, 0, dsVirtualPulseRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &descriptor, 1, dsVirtualPulseDispatch, &source, 0));
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_READY);
  CHECK_EQ(bank.ccRoutes[0].lastValue, 42); CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualPulseClose(source));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 42};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_pulse_fences_generic_bank_service_at_deadline) {
  linn::reset();
  DsVirtualCvBank bank = {}, other = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsVirtualCvBankInit(other, 0));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10000));
  CHECK(dsVirtualCvBusTimedTrigger(other.buses[0], 0, 10000));
  DsVirtualPulseSource source = {}, second = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK(!dsVirtualPulseInit(second, other, 1, 0));
  CHECK(dsVirtualCvBankService(bank, 9999)); CHECK(bank.buses[0].pulseActive);
  CHECK(!dsVirtualCvBankTrigger(bank, 0, 9999)); CHECK_EQ(bank.buses[0].pulseStart, 0u);
  CHECK(!dsVirtualCvBankService(bank, 10000)); CHECK(bank.buses[0].pulseActive);
  CHECK(dsVirtualCvBankService(other, 10000)); CHECK(!other.buses[0].pulseActive);
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
  CHECK(!dsVirtualCvBankService(bank, 9999)); CHECK(dsVirtualPulseRelease(&source, token));
  CHECK(dsVirtualCvBankService(bank, 9999));
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, token)); CHECK(dsVirtualCvBankService(bank, 10000));
  CHECK(dsVirtualPulseClose(source)); CHECK(dsVirtualCvBankTrigger(bank, 1, 10000));
  CHECK(dsVirtualPulseInit(second, other, 1, 10000)); CHECK(dsVirtualPulseClose(second));
}

TEST(ds_virtual_pulse_bank_fence_handles_timer_wrap) {
  linn::reset();
  const uint32_t origin = 0xfffffff0u;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, origin));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], origin, 32));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, origin));
  CHECK(dsVirtualCvBankService(bank, origin));
  CHECK(dsVirtualCvBankService(bank, origin + 31u));
  CHECK(!dsVirtualCvBankService(bank, origin + 32u)); CHECK(bank.buses[0].pulseActive);
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, token)); CHECK(dsVirtualCvBankService(bank, origin + 32u));
  CHECK(dsVirtualPulseClose(source));
}

TEST(ds_virtual_pulse_high_waits_for_midi_then_delivers_low) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, false), DS_TIMELINE_PENDING);
  CHECK(source.highPending); CHECK(bank.buses[0].pulseActive); CHECK(!bank.ccRoutes[0].sent);
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_SOURCE_BUSY);
  CHECK(!dsVirtualCvBankService(bank, 100)); CHECK(!dsVirtualPulseAdvance(source, 100)); CHECK(!dsVirtualPulseClose(source));
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, true), DS_TIMELINE_ACCEPTED);
  CHECK(!source.highPending); CHECK(bank.ccRoutes[0].sent); CHECK_EQ(bank.ccRoutes[0].lastSentMicros, 100u);
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 10100u);
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_PENDING);
  linn::drainMidi();
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, true), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, token)); CHECK(dsVirtualPulseClose(source)); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_pulse_high_retriggers_and_replaces_deadline) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  host::clearSerialOutput();
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, false), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, false), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  CHECK_EQ(dsVirtualPulseTrigger(source, 0, 105, false), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 10105u);
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, token)); CHECK(dsVirtualPulseClose(source)); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 127, 0xb1, 74, 127, 0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_pulse_high_faults_if_pending_state_changes) {
  for (byte changed = 0; changed < 4; ++changed) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    CHECK(dsMidiQueueCc(1, 70, 1));
    CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, false), DS_TIMELINE_PENDING);
    DsVirtualCvBank other = bank;
    if (changed == 0) bank.ccRoutes[0].control = 75;
    else if (changed == 1) bank.buses[0].pulseStart = 101;
    else if (changed == 2) bank.envelopeActive[0] = true;
    else source.bank = &other;
    linn::drainMidi();
    CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, true), DS_TIMELINE_DISPATCH_ERROR);
    CHECK(source.fault); CHECK(!bank.ccRoutes[0].sent);
    CHECK(!dsVirtualPulseAbort(source, false, true)); CHECK(!dsVirtualPulseAbort(source, true, false));
    CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_high_requires_due_low_first) {
  for (byte skipLow = 0; skipLow < 2; ++skipLow) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    CHECK_EQ(dsVirtualPulseTrigger(source, 0, 0, false), DS_TIMELINE_ACCEPTED);
    CHECK(dsVirtualPulseAdvance(source, 1));
    uint32_t timestamp = 0; uint64_t token = 0;
    if (skipLow) {
      CHECK_EQ(dsVirtualPulseTrigger(source, 0, 10000, false), DS_TIMELINE_DISPATCH_ERROR);
      CHECK(source.fault); CHECK(bank.buses[0].pulseActive); CHECK(dsVirtualPulseAbort(source, true, true));
    }
    else {
      CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 10000u);
      CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
      CHECK(dsVirtualPulseCommit(&source, token));
      CHECK_EQ(dsVirtualPulseTrigger(source, 0, 10000, false), DS_TIMELINE_ACCEPTED);
      CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 20000u);
      CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
      CHECK(dsVirtualPulseCommit(&source, token)); CHECK(dsVirtualPulseClose(source));
    }
  }
}

TEST(ds_virtual_pulse_high_rejects_wrong_resume_identity) {
  for (byte changed = 0; changed < 3; ++changed) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    CHECK(dsMidiQueueCc(1, 70, 1));
    CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, false), DS_TIMELINE_PENDING);
    CHECK_EQ(dsVirtualPulseTrigger(source, changed == 0 ? 1 : 0, changed == 1 ? 101 : 100, changed != 2),
             DS_TIMELINE_DISPATCH_ERROR);
    CHECK(source.fault); CHECK(!bank.ccRoutes[0].sent);
    linn::drainMidi(); CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_high_rejects_stale_time_and_invalid_route) {
  for (byte invalidRoute = 0; invalidRoute < 2; ++invalidRoute) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 100));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 100));
    if (invalidRoute) { bank.ccRoutes[0].enabled = true; bank.ccRoutes[0].control = 200; }
    CHECK_EQ(dsVirtualPulseTrigger(source, 0, invalidRoute ? 100 : 99, false), DS_TIMELINE_DISPATCH_ERROR);
    CHECK(source.fault); CHECK(!bank.buses[0].pulseActive); CHECK_EQ(bank.buses[0].voltage, 0);
    CHECK(midiQueueIsEmpty()); CHECK(dsVirtualPulseAbort(source, true, true));
  }
}

TEST(ds_virtual_pulse_high_rejects_sealed_time) {
  for (byte late = 0; late < 2; ++late) {
    linn::reset();
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
    DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
    CHECK(dsVirtualPulseAdvance(source, 100)); CHECK(source.sealed);
    if (late) {
      CHECK_EQ(dsVirtualPulseTrigger(source, 0, 100, false), DS_TIMELINE_DISPATCH_ERROR);
      CHECK(source.fault); CHECK(!bank.buses[0].pulseActive); CHECK(dsVirtualPulseAbort(source, true, true));
    }
    else {
      CHECK_EQ(dsVirtualPulseTrigger(source, 0, 101, false), DS_TIMELINE_ACCEPTED);
      uint32_t timestamp = 0; uint64_t token = 0;
      CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, token), DS_TIMELINE_ITEM); CHECK_EQ(timestamp, 10101u);
      CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, token, false), DS_TIMELINE_ACCEPTED);
      CHECK(dsVirtualPulseCommit(&source, token)); CHECK(!source.sealed); CHECK(dsVirtualPulseClose(source));
    }
  }
}

TEST(ds_virtual_pulse_reopen_rejects_previous_token) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  uint32_t timestamp = 0; uint64_t previous = 0, current = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, previous), DS_TIMELINE_ITEM);
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, previous, false), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, previous)); CHECK(dsVirtualPulseClose(source));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 100, 10)); CHECK(dsVirtualPulseInit(source, bank, 0, 100));
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, current), DS_TIMELINE_ITEM); CHECK(previous != current);
  if (previous != current) CHECK(!dsVirtualPulseRelease(&source, previous));
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, current, false), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, current)); CHECK(dsVirtualPulseClose(source));
  source.serial = UINT64_MAX - 1;
  bool accepted = dsVirtualPulseInit(source, bank, 0, 200); CHECK(!accepted);
  if (accepted) CHECK(dsVirtualPulseClose(source));
}

TEST(ds_virtual_pulse_reopen_after_abort_rejects_previous_token) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 10));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  uint32_t timestamp = 0; uint64_t previous = 0, current = 0;
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, previous), DS_TIMELINE_ITEM);
  dsVirtualCvBusSet(bank.buses[0], 0); CHECK(dsVirtualPulseAbort(source, true, true));
  uint64_t savedSerial = source.serial; memset(&source, 0, sizeof(source)); source.serial = savedSerial;
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 100, 10)); CHECK(dsVirtualPulseInit(source, bank, 0, 100));
  CHECK_EQ(dsVirtualPulsePeek(&source, timestamp, current), DS_TIMELINE_ITEM); CHECK(previous != current);
  if (previous != current) CHECK(!dsVirtualPulseRelease(&source, previous));
  CHECK_EQ(dsVirtualPulseDispatch(&source, 0, timestamp, current, false), DS_TIMELINE_ACCEPTED);
  CHECK(dsVirtualPulseCommit(&source, current)); CHECK(dsVirtualPulseClose(source));
}

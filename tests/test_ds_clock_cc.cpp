/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_clock_cc_preserves_fast_edges_and_retries_without_duplication) {
  linn::reset();
  DsClockCcSink sink = {};
  CHECK(!dsClockCcInit(sink, 0, 74, 0, 127));
  CHECK(!dsClockCcInit(sink, 2, 74, 127, 127));
  CHECK(dsClockCcInit(sink, 2, 74, 0, 127));
  sink.channel = 0;
  CHECK_EQ(dsClockCcEmit(sink, 0xfffffff0u, true, false), DS_TIMELINE_DISPATCH_ERROR);
  sink.channel = 2;
  CHECK_EQ(dsClockCcEmit(sink, 0xfffffff0u, true, false), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(dsClockCcEmit(sink, 0x00000010u, false, false), DS_TIMELINE_PENDING);
  CHECK(!dsClockCcClose(sink));
  CHECK_EQ(dsClockCcEmit(sink, 0x00000011u, false, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsClockCcEmit(sink, 0x00000010u, true, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsClockCcEmit(sink, 0x00000010u, false, false), DS_TIMELINE_DISPATCH_ERROR);
  linn::drainMidi();
  CHECK_EQ(dsClockCcEmit(sink, 0x00000010u, false, true), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(dsClockCcEmit(sink, 0x0000000fu, true, false), DS_TIMELINE_DISPATCH_ERROR);
  linn::drainMidi();
  CHECK_EQ(dsClockCcEmit(sink, 0x00000020u, true, false), DS_TIMELINE_ACCEPTED);
  linn::drainMidi();
  CHECK(!dsClockCcClose(sink));
  Device.serialMode = true;
  CHECK_EQ(dsClockCcEmit(sink, 0x00000030u, false, false), DS_TIMELINE_PENDING);
  CHECK(dsClockCcCancelPending(sink));
  CHECK(!dsClockCcClose(sink));
  Device.serialMode = false;
  CHECK_EQ(dsClockCcEmit(sink, 0x00000030u, false, false), DS_TIMELINE_ACCEPTED);
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0, 0xb1, 74, 127, 0xb1, 74, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(!dsClockCcCancelPending(sink));
  CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsClockCcEmit(sink, 0x00000040u, true, false), DS_TIMELINE_PENDING);
  CHECK(dsClockCcCancelPending(sink));
  CHECK(!sink.pending); CHECK(!sink.high);
  CHECK(dsClockCcClose(sink));
  linn::drainMidi();
}

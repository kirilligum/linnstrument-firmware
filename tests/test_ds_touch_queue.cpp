/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

TEST(ds_touch_queue_preserves_sensor_snapshot_and_tokens) {
  linn::reset();
  DsTouchEvent slots[2] = {}; DsTouchQueue queue = {};
  CHECK(dsTouchQueueInit(queue, slots, 2, 0xfffffff0u));
  DsTouchEvent input = {0xfffffff8u, 123, 2048, 25, 7, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(queue, input));
  input = {5, 124, 3072, 25, 7, DS_TOUCH_MOVE}; CHECK(dsTouchQueuePush(queue, input));
  input.x = 1;
  DsTouchEvent event = {}; uint64_t token = 0;
  CHECK(dsTouchQueuePeek(queue, event, token));
  CHECK_EQ(event.micros, 0xfffffff8u); CHECK_EQ(event.millis, 123u); CHECK_EQ(event.x, 2048);
  CHECK_EQ(event.column, 25); CHECK_EQ(event.row, 7); CHECK_EQ(event.kind, DS_TOUCH_DOWN);
  CHECK(!dsTouchQueueCommit(queue, token + 1)); CHECK(dsTouchQueueCommit(queue, token));
  uint32_t timestamp = 0; uint64_t next = 0;
  CHECK_EQ(dsTouchTimelinePeek(&queue, timestamp, next), DS_TIMELINE_ITEM);
  CHECK_EQ(timestamp, 5u); CHECK(next != token);
  CHECK(dsTouchQueuePeek(queue, event, next)); CHECK_EQ(event.x, 3072); CHECK_EQ(event.kind, DS_TOUCH_MOVE);
  CHECK(dsTouchTimelineCommit(&queue, next)); CHECK(dsTouchQueueClose(queue));
  CHECK(dsTouchQueueInit(queue, slots, 2, 10));
  input = {10, 125, 10, 1, 0, DS_TOUCH_UP}; CHECK(dsTouchQueuePush(queue, input));
  CHECK(!dsTouchQueueCommit(queue, next)); CHECK(dsTouchQueuePeek(queue, event, next));
  CHECK(dsTouchQueueCommit(queue, next)); CHECK(dsTouchQueueClose(queue));
}

TEST(ds_touch_queue_faults_on_overflow_and_stale_capture) {
  linn::reset();
  DsTouchEvent slots[1] = {}; DsTouchQueue queue = {};
  CHECK(dsTouchQueueInit(queue, slots, 1, 100));
  DsTouchEvent input = {101, 1, 0, 1, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(queue, input));
  input.micros = 102; CHECK(!dsTouchQueuePush(queue, input)); CHECK(queue.fault);
  CHECK_EQ(queue.count, 1); CHECK(!dsTouchQueueClose(queue)); CHECK(dsTouchQueueAbort(queue));
  CHECK(dsTouchQueueInit(queue, slots, 1, 100));
  input.micros = 99; CHECK(!dsTouchQueuePush(queue, input)); CHECK(queue.fault);
  CHECK_EQ(queue.count, 0); CHECK(dsTouchQueueAbort(queue));
  CHECK(dsTouchQueueInit(queue, slots, 1, 100));
  input.micros = 101; CHECK(dsTouchQueuePush(queue, input));
  slots[queue.head].row = 8;
  uint32_t timestamp = 9; uint64_t token = 9;
  CHECK_EQ(dsTouchTimelinePeek(&queue, timestamp, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK_EQ(timestamp, 9u); CHECK_EQ(token, 9u); CHECK(dsTouchQueueAbort(queue));
}

TEST(ds_touch_queue_rejects_ambiguous_live_timer_span) {
  linn::reset();
  DsTouchEvent slots[3] = {}; DsTouchQueue queue = {};
  CHECK(dsTouchQueueInit(queue, slots, 3, 0));
  DsTouchEvent input = {1, 1, 0, 1, 0, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, input));
  input.micros = 0x70000001u; CHECK(dsTouchQueuePush(queue, input));
  input.micros = 0x80000001u; CHECK(!dsTouchQueuePush(queue, input));
  CHECK(queue.fault); CHECK_EQ(queue.count, 2); CHECK(dsTouchQueueAbort(queue));
}

TEST(ds_touch_queue_advances_idle_watermark_across_wrap) {
  linn::reset();
  DsTouchEvent slots[1] = {}; DsTouchQueue queue = {};
  CHECK(dsTouchQueueInit(queue, slots, 1, 0));
  CHECK(dsTouchQueueAdvanceWatermark(queue, 0x70000000u));
  CHECK(dsTouchQueueAdvanceWatermark(queue, 0xe0000000u));
  CHECK(dsTouchQueueAdvanceWatermark(queue, 0x50000000u));
  CHECK(!dsTouchQueueAdvanceWatermark(queue, 0x4fffffffu));
  DsTouchEvent input = {0x50000010u, 1, 0, 1, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(queue, input));
  CHECK(!dsTouchQueueAdvanceWatermark(queue, 0x50000020u));
  DsTouchEvent event = {}; uint64_t token = 0;
  CHECK(dsTouchQueuePeek(queue, event, token)); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueueAdvanceWatermark(queue, 0x50000020u)); CHECK(dsTouchQueueClose(queue));
}

struct DsTouchTimelineTest { DsTouchQueue* queue; byte calls, completed; bool resumed; };
static DsTimelineDispatch dsTouchTimelineTestAction(void* raw, byte, uint32_t timestamp,
                                                    uint64_t token, boolean resume) {
  DsTouchTimelineTest& test = *(DsTouchTimelineTest*)raw;
  DsTouchEvent event = {}; uint64_t actual = 0;
  if (!dsTouchQueuePeek(*test.queue, event, actual) || actual != token || event.micros != timestamp)
    return DS_TIMELINE_DISPATCH_ERROR;
  ++test.calls;
  if (!resume && !test.completed) return DS_TIMELINE_PENDING;
  test.resumed = test.resumed || resume;
  ++test.completed;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_touch_queue_broker_retains_snapshot_during_pending_action) {
  linn::reset();
  DsTouchEvent slots[2] = {}; DsTouchQueue queue = {};
  CHECK(dsTouchQueueInit(queue, slots, 2, 0));
  DsTouchEvent event = {10, 1, 1000, 17, 1, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, event));
  event = {15, 2, 3000, 17, 1, DS_TOUCH_MOVE}; CHECK(dsTouchQueuePush(queue, event));
  DsTouchTimelineTest action = {&queue, 0, 0, false};
  DsTimelineSource source = {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTouchTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_WAIT); CHECK_EQ(queue.count, 2);
  event.x = 1;
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE); CHECK(action.resumed); CHECK_EQ(queue.count, 1);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE); CHECK_EQ(queue.count, 0);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_READY);
  CHECK_EQ(action.completed, 2); CHECK_EQ(action.calls, 3);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchQueueClose(queue));
}

/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

struct DsVirtualDeadlineTestOutput {
  uint32_t times[4]; byte count, calls; bool delay, resumed, failStorage;
  DsVirtualClockStoreTest* store;
};
static DsTimelineDispatch dsVirtualDeadlineTestOutput(void* raw, uint32_t timestamp, boolean resume) {
  DsVirtualDeadlineTestOutput& output = *(DsVirtualDeadlineTestOutput*)raw;
  ++output.calls;
  if (output.delay && !resume) { output.delay = false; return DS_TIMELINE_PENDING; }
  if (output.count >= 4) return DS_TIMELINE_DISPATCH_ERROR;
  output.resumed = output.resumed || resume;
  output.times[output.count++] = timestamp;
  if (output.failStorage) output.store->failRead = true;
  return DS_TIMELINE_ACCEPTED;
}
struct DsVirtualDeadlineTestAction {
  DsVirtualDeadlineSource* source;
  DsVirtualClockQueue* queue;
  byte edits;
};
static DsTimelineDispatch dsVirtualDeadlineTestAction(void* raw, byte index, uint32_t timestamp,
                                                      uint64_t token, boolean resume) {
  DsVirtualDeadlineTestAction& action = *(DsVirtualDeadlineTestAction*)raw;
  if (index == 2) return dsVirtualDeadlineDispatch(action.source, index, timestamp, token, resume);
  if (index != 1 || resume || action.source->reserved) return DS_TIMELINE_DISPATCH_ERROR;
  boolean expired = false; uint32_t ignored = 0;
  if (dsVirtualClockQueueService(*action.queue, timestamp, true, expired, ignored) != DS_VCLOCK_QUEUE_READY ||
      expired || dsVirtualClockQueueSchedule(*action.queue, timestamp, 1000) != DS_VCLOCK_QUEUE_READY)
    return DS_TIMELINE_DISPATCH_ERROR;
  ++action.edits;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_virtual_deadline_releases_lookahead_and_repairs_after_output) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 32);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 5000), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 15000), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineTestOutput output = {}; output.delay = true; output.store = &store;
  DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 2, dsVirtualDeadlineTestOutput, &output));
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource ui = {}; ui.events[0] = 1000; ui.count = 1;
  DsTimelineSource sources[3] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1},
    {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 2, dsVirtualDeadlineRelease}
  };
  DsVirtualDeadlineTestAction action = {&deadline, &queue, 0}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsVirtualDeadlineTestAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 6000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.edits, 1);
  CHECK_EQ(output.count, 2); CHECK_EQ(output.calls, 3); CHECK(output.resumed);
  CHECK_EQ(output.times[0], 2000u); CHECK_EQ(output.times[1], 5000u);
  CHECK_EQ(queue.count, 1u); CHECK_EQ(queue.now, 5000u); CHECK(!queue.draining);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualDeadlineAbort(deadline));
  CHECK(dsVirtualClockQueueClose(queue)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_virtual_deadline_storage_fault_does_not_repeat_low_output) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineTestOutput output = {}; output.store = &store; output.failStorage = true;
  DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualDeadlineTestOutput, &output));
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  CHECK_EQ(dsTimelineService(timeline, 100), DS_TIMELINE_FAULT);
  CHECK_EQ(output.count, 1); CHECK_EQ(output.calls, 1); CHECK(queue.fault); CHECK(deadline.fault);
  CHECK_EQ(dsTimelineService(timeline, 100), DS_TIMELINE_FAULT); CHECK_EQ(output.calls, 1);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_deadline_drains_equal_timestamps_one_at_a_time) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineTestOutput output = {}; output.store = &store;
  DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualDeadlineTestOutput, &output));
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 50 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineService(timeline, 100);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(output.count, 2); CHECK_EQ(output.calls, 2);
  CHECK_EQ(output.times[0], 100u); CHECK_EQ(output.times[1], 100u);
  CHECK_EQ(queue.count, 0u); CHECK(!queue.draining);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_deadline_does_not_resume_output_after_heap_changes) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineTestOutput output = {}; output.delay = true; output.store = &store;
  DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualDeadlineTestOutput, &output));
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  CHECK_EQ(dsTimelineService(timeline, 100), DS_TIMELINE_WAIT); CHECK_EQ(output.calls, 1);
  queue.now = 1;
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualDeadlinePeek(&deadline, timestamp, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK_EQ(dsTimelineService(timeline, 100), DS_TIMELINE_FAULT); CHECK_EQ(output.calls, 1);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_deadline_waits_for_exclusive_heap_drain) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 200), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineTestOutput output = {}; output.store = &store; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualDeadlineTestOutput, &output));
  bool expired = false; uint32_t removed = 0;
  CHECK_EQ(dsVirtualClockQueueService(queue, 150, false, expired, removed), DS_VCLOCK_QUEUE_MORE);
  CHECK(expired); CHECK_EQ(removed, 100u);
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualDeadlinePeek(&deadline, timestamp, token), DS_TIMELINE_SOURCE_BUSY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 150, false, expired, removed), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualDeadlinePeek(&deadline, timestamp, token), DS_TIMELINE_ITEM);
  CHECK_EQ(timestamp, 200u); CHECK(dsVirtualDeadlineRelease(&deadline, token));
  CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

struct DsVirtualDeadlineTieAction { DsVirtualDeadlineSource* source; DsVirtualClockQueue* queue;
  DsVirtualDeadlineTestOutput* output; bool scheduledAfterLows; };
static DsTimelineDispatch dsVirtualDeadlineTieAction(void* raw, byte index, uint32_t timestamp,
                                                     uint64_t token, boolean resume) {
  DsVirtualDeadlineTieAction& action = *(DsVirtualDeadlineTieAction*)raw;
  if (index == 2) return dsVirtualDeadlineDispatch(action.source, index, timestamp, token, resume);
  if (index != 1 || resume || action.source->reserved) return DS_TIMELINE_DISPATCH_ERROR;
  boolean expired = false; uint32_t ignored = 0;
  action.scheduledAfterLows = action.output->count == 2;
  return dsVirtualClockQueueService(*action.queue, timestamp, true, expired, ignored) == DS_VCLOCK_QUEUE_READY &&
    !expired && dsVirtualClockQueueSchedule(*action.queue, timestamp, 1000) == DS_VCLOCK_QUEUE_READY ?
    DS_TIMELINE_ACCEPTED : DS_TIMELINE_DISPATCH_ERROR;
}

TEST(ds_virtual_deadline_low_priority_order_drains_before_same_time_high) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 24);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineTestOutput output = {}; output.store = &store; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 2, dsVirtualDeadlineTestOutput, &output));
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource high = {}; high.events[0] = 100; high.count = 1;
  DsTimelineSource sources[3] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 2},
    {&high, dsTimelineTestPeek, dsTimelineTestCommit, 1},
    {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease}
  };
  DsVirtualDeadlineTieAction action = {&deadline, &queue, &output, false}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsVirtualDeadlineTieAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 100));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(action.scheduledAfterLows); CHECK_EQ(output.count, 2);
  CHECK_EQ(queue.count, 1u); CHECK_EQ(queue.now, 100u);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualDeadlineAbort(deadline));
  CHECK(dsVirtualClockQueueClose(queue)); CHECK(dsTimedClockClose(owner));
}

struct DsVirtualDeadlineCount { uint32_t last; uint16_t count; bool ordered; };
static DsTimelineDispatch dsVirtualDeadlineCountOutput(void* raw, uint32_t timestamp, boolean resume) {
  DsVirtualDeadlineCount& output = *(DsVirtualDeadlineCount*)raw;
  if (resume) return DS_TIMELINE_DISPATCH_ERROR;
  if (output.count && timestamp < output.last) output.ordered = false;
  output.last = timestamp; ++output.count; return DS_TIMELINE_ACCEPTED;
}

TEST(ds_virtual_deadline_drains_one_hundred_overlapping_timers_in_order) {
  linn::reset();
  byte memory[800] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  for (uint32_t i = 0; i < 100; ++i)
    CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 1 + (i * 37) % 100), DS_VCLOCK_QUEUE_READY);
  DsVirtualDeadlineCount output = {0, 0, true}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualDeadlineCountOutput, &output));
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 3000 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineService(timeline, 100);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(output.ordered); CHECK_EQ(output.count, 100);
  CHECK_EQ(output.last, 100u); CHECK_EQ(queue.count, 0u); CHECK(!queue.draining);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

struct DsDeadlineMutatingStore { byte bytes[8]; DsVirtualDeadlineSource* source; bool mutate; byte outputs; };
static bool dsDeadlineMutatingRead(void* raw, uint32_t offset, byte* out, uint16_t size) {
  DsDeadlineMutatingStore& store = *(DsDeadlineMutatingStore*)raw;
  if (offset || size != sizeof(store.bytes)) return false;
  memcpy(out, store.bytes, size);
  if (store.mutate) ++store.source->deadline;
  return true;
}
static bool dsDeadlineMutatingWrite(void* raw, uint32_t offset, const byte* data, uint16_t size) {
  DsDeadlineMutatingStore& store = *(DsDeadlineMutatingStore*)raw;
  if (offset || size != sizeof(store.bytes)) return false;
  memcpy(store.bytes, data, size); return true;
}
static DsTimelineDispatch dsDeadlineMutatingOutput(void* raw, uint32_t, boolean resume) {
  if (resume) return DS_TIMELINE_DISPATCH_ERROR;
  DsDeadlineMutatingStore& store = *(DsDeadlineMutatingStore*)raw;
  ++store.outputs; store.mutate = true; return DS_TIMELINE_ACCEPTED;
}

TEST(ds_virtual_deadline_faults_if_storage_mutates_its_owner) {
  linn::reset();
  DsVirtualDeadlineSource deadline = {}; DsDeadlineMutatingStore store = {}; store.source = &deadline;
  DsStoreDevice device = {&store, dsDeadlineMutatingRead, dsDeadlineMutatingWrite, 0, 8};
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsDeadlineMutatingOutput, &store));
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  CHECK_EQ(dsTimelineService(timeline, 100), DS_TIMELINE_FAULT);
  CHECK(deadline.fault); CHECK_EQ(store.outputs, 1);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

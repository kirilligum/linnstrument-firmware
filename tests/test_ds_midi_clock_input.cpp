/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

TEST(ds_midi_clock_input_interpolates_without_double_firing) {
  DsMidiClockInput clock = {};
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsMidiClockInputEdge(clock, 100));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  CHECK(dsMidiClockInputService(clock, 10100));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 0);
  CHECK(dsMidiClockInputEdge(clock, 20933));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 2);
  CHECK(dsMidiClockInputService(clock, 31348));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 0);
  CHECK(dsMidiClockInputService(clock, 31349));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  CHECK(dsMidiClockInputEdge(clock, 41766));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  // An early but plausible edge catches up its midpoint before its own pulse.
  CHECK(dsMidiClockInputEdge(clock, 50000));
  CHECK_EQ(dsMidiClockInputTake(clock, 1), 1);
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  CHECK(dsMidiClockInputEdge(clock, 51000));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 0);
  CHECK_EQ(clock.lastMicros, 50000u);
  CHECK(!dsMidiClockInputService(clock, 550001));
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_LOST);
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 0);
  CHECK(!dsMidiClockInputEdge(clock, 570833));
  CHECK(dsMidiClockInputStart(clock, 570833, 8));
  CHECK(dsMidiClockInputEdge(clock, 570833));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  dsMidiClockInputStop(clock);
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK(!dsMidiClockInputEdge(clock, 591666));
}

TEST(ds_midi_clock_input_slow_source_rollover_and_bounded_backlog) {
  DsMidiClockInput clock = {};
  CHECK(!dsMidiClockInputStart(clock, 0, 1));
  uint32_t first = 0xfffff000u;
  CHECK(dsMidiClockInputStart(clock, first, 8));
  CHECK(dsMidiClockInputEdge(clock, first));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  uint32_t second = first + 2500000u;
  CHECK(dsMidiClockInputService(clock, first + 2000000u));
  CHECK(dsMidiClockInputEdge(clock, second));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 2);
  CHECK_EQ(clock.intervalMicros, 2500000u);
  CHECK(dsMidiClockInputService(clock, second + 1250000u));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  CHECK(dsMidiClockInputService(clock, second + 20000000u));
  CHECK(!dsMidiClockInputService(clock, second + 20000001u));
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_LOST);

  CHECK(dsMidiClockInputStart(clock, 0, 2));
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK(!dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_FAULT);
  CHECK_EQ(clock.pending, 0);
  CHECK_EQ(dsMidiClockInputTake(clock, 2), 0);
}

TEST(ds_midi_clock_input_edge_at_midpoint_is_counted_once) {
  DsMidiClockInput clock = {};
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 1);
  CHECK(dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 2);
  CHECK(dsMidiClockInputEdge(clock, 30000));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 2);
  CHECK(dsMidiClockInputService(clock, 30000));
  CHECK_EQ(dsMidiClockInputTake(clock, 8), 0);
}

TEST(ds_midi_transport_queue_preserves_order_and_rejects_stale_commits) {
  DsMidiTransportQueue queue = {};
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 10));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 11));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_SPP, 1234, 12));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 13));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_STOP, 0, 14));
  const byte kinds[] = {DS_MIDI_INPUT_START, DS_MIDI_INPUT_CLOCK, DS_MIDI_INPUT_SPP,
                        DS_MIDI_INPUT_CLOCK, DS_MIDI_INPUT_STOP};
  uint64_t prior = 0;
  for (byte i = 0; i < sizeof(kinds); ++i) {
    DsMidiTransportEvent event = {};
    uint64_t token = 0;
    CHECK(dsMidiTransportQueuePeek(queue, event, token));
    CHECK_EQ(event.kind, kinds[i]);
    CHECK_EQ(event.timestamp, 10u + i);
    CHECK_EQ(event.data, i == 2 ? 1234 : 0);
    CHECK(!dsMidiTransportQueueCommit(queue, token + 1));
    if (prior) CHECK(!dsMidiTransportQueueCommit(queue, prior));
    CHECK(dsMidiTransportQueueCommit(queue, token));
    prior = token;
  }
  DsMidiTransportEvent empty = {};
  uint64_t unused = 0;
  CHECK(!dsMidiTransportQueuePeek(queue, empty, unused));
  uint32_t ticks = 99;
  CHECK(dsMidiTransportSppTicks(16383, ticks));
  CHECK_EQ(ticks, 196596u);
  CHECK(!dsMidiTransportSppTicks(16384, ticks));
  CHECK_EQ(ticks, 196596u);
}

TEST(ds_midi_transport_horizon_stops_at_queued_event_and_checks_rollover) {
  DsMidiTransportQueue queue = {};
  dsMidiTransportQueueInit(queue);
  uint32_t horizon = 777;
  CHECK(dsMidiTransportServiceHorizon(queue, 100, 150, horizon));
  CHECK_EQ(horizon, 150u);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 120));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_STOP, 0, 140));
  CHECK(dsMidiTransportServiceHorizon(queue, 100, 150, horizon));
  CHECK_EQ(horizon, 120u);
  DsMidiTransportEvent event = {};
  uint64_t token = 0;
  CHECK(dsMidiTransportQueuePeek(queue, event, token));
  CHECK(dsMidiTransportQueueCommit(queue, token));
  CHECK(dsMidiTransportServiceHorizon(queue, 120, 150, horizon));
  CHECK_EQ(horizon, 140u);
  horizon = 777;
  CHECK(!dsMidiTransportServiceHorizon(queue, 141, 150, horizon));
  CHECK_EQ(horizon, 777u);
  CHECK(!dsMidiTransportServiceHorizon(queue, 120, 139, horizon));
  CHECK_EQ(horizon, 777u);
  CHECK(!dsMidiTransportServiceHorizon(queue, 120, 120u + 0x80000000u, horizon));
  CHECK_EQ(horizon, 777u);
  CHECK(dsMidiTransportQueuePeek(queue, event, token));
  CHECK(dsMidiTransportQueueCommit(queue, token));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 5));
  CHECK(dsMidiTransportServiceHorizon(queue, 0xfffffff0u, 0x20u, horizon));
  CHECK_EQ(horizon, 5u);
  queue.servicing = true;
  CHECK(!dsMidiTransportServiceHorizon(queue, 0xfffffff0u, 0x20u, horizon));
  queue.servicing = false;
  queue.fault = true;
  CHECK(!dsMidiTransportServiceHorizon(queue, 0xfffffff0u, 0x20u, horizon));
  CHECK_EQ(horizon, 5u);
}

TEST(ds_midi_transport_queue_wraps_and_faults_on_overflow) {
  DsMidiTransportQueue queue = {};
  dsMidiTransportQueueInit(queue);
  CHECK(!dsMidiTransportQueuePush(queue, 0, 0, 0));
  CHECK(!dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 1, 0));
  CHECK(!dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_SPP, 16384, 0));
  for (unsigned i = 0; i < 20; ++i) {
    CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, i));
    DsMidiTransportEvent event = {};
    uint64_t token = 0;
    CHECK(dsMidiTransportQueuePeek(queue, event, token));
    CHECK(dsMidiTransportQueueCommit(queue, token));
  }
  for (unsigned i = 0; i < DS_MIDI_INPUT_QUEUE_CAPACITY; ++i)
    CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 100 + i));
  DsMidiTransportEvent event = {};
  uint64_t token = 0;
  CHECK(dsMidiTransportQueuePeek(queue, event, token));
  CHECK_EQ(event.timestamp, 100u);
  CHECK(!dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 1000));
  CHECK(queue.fault);
  CHECK(!queue.active);
  CHECK_EQ(queue.count, 0);
  CHECK(!dsMidiTransportQueueCommit(queue, token));
  CHECK(!dsMidiTransportQueuePeek(queue, event, token));
  dsMidiTransportQueueInit(queue);
  queue.readSerial = UINT64_MAX;
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CONTINUE, 0, 1));
  CHECK(dsMidiTransportQueuePeek(queue, event, token));
  CHECK(!dsMidiTransportQueueCommit(queue, token));
  CHECK(queue.fault);
}

struct DsMidiTransportTestContext {
  DsMidiTransportQueue* queue;
  byte kinds[8], accepted;
  bool busyOnce, append, overflow, steal, reset, nestedRejected;
  DsMidiTransportDispatch result;
};

static DsMidiTransportDispatch dsMidiTransportTestCallback(void* raw, const DsMidiTransportEvent& event) {
  DsMidiTransportTestContext& context = *(DsMidiTransportTestContext*)raw;
  if (context.busyOnce) { context.busyOnce = false; return DS_MIDI_TRANSPORT_BUSY; }
  if (context.append) {
    context.append = false;
    CHECK(dsMidiTransportQueuePush(*context.queue, DS_MIDI_INPUT_STOP, 0, 30));
    context.nestedRejected = dsMidiTransportQueueService(*context.queue, 1, dsMidiTransportTestCallback, raw) ==
      DS_MIDI_TRANSPORT_INVALID;
  }
  if (context.overflow) {
    context.overflow = false;
    CHECK(!dsMidiTransportQueuePush(*context.queue, DS_MIDI_INPUT_CLOCK, 0, 40));
  }
  if (context.steal) {
    context.steal = false;
    DsMidiTransportEvent current = {};
    uint64_t token = 0;
    CHECK(dsMidiTransportQueuePeek(*context.queue, current, token));
    CHECK(dsMidiTransportQueueCommit(*context.queue, token));
  }
  if (context.reset) {
    context.reset = false;
    dsMidiTransportQueueInit(*context.queue);
    CHECK(dsMidiTransportQueuePush(*context.queue, DS_MIDI_INPUT_CLOCK, 0, 50));
  }
  if (context.accepted < sizeof(context.kinds)) context.kinds[context.accepted++] = event.kind;
  return context.result;
}

TEST(ds_midi_transport_service_retries_busy_without_reordering) {
  DsMidiTransportQueue queue = {};
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 10));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 20));
  DsMidiTransportTestContext context = {};
  context.queue = &queue;
  context.busyOnce = true;
  context.append = true;
  context.result = DS_MIDI_TRANSPORT_ACCEPTED;
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_WAIT);
  CHECK_EQ(queue.count, 2);
  CHECK_EQ(context.accepted, 0);
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_READY);
  CHECK(context.nestedRejected);
  CHECK_EQ(queue.count, 2);
  CHECK_EQ(dsMidiTransportQueueService(queue, 2, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_READY);
  CHECK_EQ(queue.count, 0);
  CHECK_EQ(context.accepted, 3);
  CHECK_EQ(context.kinds[0], DS_MIDI_INPUT_START);
  CHECK_EQ(context.kinds[1], DS_MIDI_INPUT_CLOCK);
  CHECK_EQ(context.kinds[2], DS_MIDI_INPUT_STOP);
  CHECK(!queue.servicing);
}

TEST(ds_midi_transport_service_faults_on_uncertain_outcome) {
  DsMidiTransportQueue queue = {};
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 1));
  DsMidiTransportTestContext context = {};
  context.queue = &queue;
  context.result = DS_MIDI_TRANSPORT_ERROR;
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_FAULT);
  CHECK(queue.fault && !queue.active && !queue.servicing);
  CHECK_EQ(queue.count, 0);
  dsMidiTransportQueueInit(queue);
  for (byte i = 0; i < DS_MIDI_INPUT_QUEUE_CAPACITY; ++i)
    CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, i));
  context = {};
  context.queue = &queue;
  context.overflow = true;
  context.result = DS_MIDI_TRANSPORT_ACCEPTED;
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_FAULT);
  CHECK(queue.fault && !queue.active && !queue.servicing);
  CHECK_EQ(queue.count, 0);
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 1));
  context = {};
  context.queue = &queue;
  context.steal = true;
  context.result = DS_MIDI_TRANSPORT_BUSY;
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_FAULT);
  CHECK(queue.fault && !queue.active && !queue.servicing);
  CHECK_EQ(queue.count, 0);
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 1));
  context = {};
  context.queue = &queue;
  context.reset = true;
  context.result = DS_MIDI_TRANSPORT_ACCEPTED;
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportTestCallback, &context), DS_MIDI_TRANSPORT_FAULT);
  CHECK(queue.fault && !queue.active && !queue.servicing);
  CHECK_EQ(queue.count, 0);
}

struct DsMidiTransportDriverTest {
  byte commands[8], accepted;
  uint32_t seekTicks;
  DsMidiClockInput* clock;
  DsMidiTransportDriver* driver;
  bool startBusy, failStop, changeClockWhileBusy, changeDriverWhileBusy;
};

static DsMidiTransportDispatch dsMidiTransportDriverTestCommand(void* raw, byte command, uint32_t ticks) {
  DsMidiTransportDriverTest& test = *(DsMidiTransportDriverTest*)raw;
  if (command == DS_MIDI_COMMAND_START && test.startBusy) {
    test.startBusy = false;
    if (test.changeClockWhileBusy) ++test.clock->pending;
    if (test.changeDriverWhileBusy) test.driver->clock = NULL;
    return DS_MIDI_TRANSPORT_BUSY;
  }
  if (command == DS_MIDI_COMMAND_STOP && test.failStop) return DS_MIDI_TRANSPORT_ERROR;
  if (test.accepted < sizeof(test.commands)) test.commands[test.accepted++] = command;
  if (command == DS_MIDI_COMMAND_SEEK) test.seekTicks = ticks;
  return DS_MIDI_TRANSPORT_ACCEPTED;
}

TEST(ds_midi_transport_driver_preserves_order_and_retries_start) {
  DsMidiClockInput clock = {};
  DsMidiTransportDriver driver = {};
  DsMidiTransportQueue queue = {};
  DsMidiTransportDriverTest commands = {};
  commands.startBusy = true;
  CHECK(dsMidiTransportDriverInit(driver, clock, 8, dsMidiTransportDriverTestCommand, &commands));
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 5)); // ignored while stopped
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_SPP, 1234, 10));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 20));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 30));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 20030));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_STOP, 0, 20031));
  CHECK_EQ(dsMidiTransportQueueService(queue, 8, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_WAIT);
  CHECK_EQ(queue.count, 4);
  CHECK_EQ(commands.accepted, 1);
  CHECK_EQ(commands.commands[0], DS_MIDI_COMMAND_SEEK);
  CHECK_EQ(commands.seekTicks, 14808u);
  CHECK(!driver.running);
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK_EQ(dsMidiTransportQueueService(queue, 8, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_READY);
  CHECK_EQ(queue.count, 0);
  CHECK_EQ(commands.accepted, 3);
  CHECK_EQ(commands.commands[1], DS_MIDI_COMMAND_START);
  CHECK_EQ(commands.commands[2], DS_MIDI_COMMAND_STOP);
  CHECK(!driver.running);
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK_EQ(clock.pending, 0);
  CHECK(!driver.failed);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CONTINUE, 0, 22000));
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_READY);
  CHECK(driver.running);
  CHECK_EQ(commands.commands[3], DS_MIDI_COMMAND_CONTINUE);
}

TEST(ds_midi_transport_driver_faults_without_replaying_commands) {
  DsMidiClockInput clock = {};
  DsMidiTransportDriver driver = {};
  DsMidiTransportQueue queue = {};
  DsMidiTransportDriverTest commands = {};
  commands.failStop = true;
  CHECK(dsMidiTransportDriverInit(driver, clock, 2, dsMidiTransportDriverTestCommand, &commands));
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 0));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_STOP, 0, 1));
  CHECK_EQ(dsMidiTransportQueueService(queue, 2, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_FAULT);
  CHECK(queue.fault);
  CHECK(driver.failed);
  CHECK_EQ(commands.accepted, 1);
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_FAULT);
  CHECK_EQ(clock.pending, 0);
  CHECK_EQ(dsMidiTransportQueueService(queue, 2, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_INVALID);
  CHECK_EQ(commands.accepted, 1);

  clock = {};
  driver = {};
  commands = {};
  CHECK(dsMidiTransportDriverInit(driver, clock, 2, dsMidiTransportDriverTestCommand, &commands));
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 0));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 0));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 20000));
  CHECK_EQ(dsMidiTransportQueueService(queue, 3, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_FAULT);
  CHECK(driver.failed && queue.fault);
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_FAULT);
  CHECK_EQ(clock.pending, 0);
  CHECK_EQ(commands.accepted, 1);

  clock = {};
  driver = {};
  commands = {};
  CHECK(dsMidiTransportDriverInit(driver, clock, 8, dsMidiTransportDriverTestCommand, &commands));
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 0));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CLOCK, 0, 0));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 1));
  CHECK_EQ(dsMidiTransportQueueService(queue, 3, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_FAULT);
  CHECK(driver.failed && queue.fault);
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_FAULT);
  CHECK_EQ(clock.pending, 0);

  clock = {};
  driver = {};
  commands = {};
  commands.clock = &clock;
  commands.startBusy = true;
  commands.changeClockWhileBusy = true;
  CHECK(dsMidiTransportDriverInit(driver, clock, 8, dsMidiTransportDriverTestCommand, &commands));
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 0));
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_FAULT);
  CHECK(driver.failed && queue.fault);
  CHECK_EQ(clock.pending, 0);

  clock = {};
  driver = {};
  commands = {};
  commands.driver = &driver;
  commands.startBusy = true;
  commands.changeDriverWhileBusy = true;
  CHECK(dsMidiTransportDriverInit(driver, clock, 8, dsMidiTransportDriverTestCommand, &commands));
  dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 0));
  CHECK_EQ(dsMidiTransportQueueService(queue, 1, dsMidiTransportDriverDispatch, &driver), DS_MIDI_TRANSPORT_FAULT);
  CHECK(driver.failed && queue.fault);
  CHECK(driver.clock == &clock);
}

/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static DsLatticeAsyncResult dsAsyncLatticeFixture(void* raw, DsLattice& lattice, DsLatticePart part,
                                                  bool pre, uint64_t transport, bool resume) {
  CHECK(!resume);
  return dsLatticeFixtureCallback(raw, lattice, part, pre, transport)
    ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
}

TEST(ds_async_lattice_matches_upstream_dispatch_trace) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/lattice_full.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  DsLatticeContinuation task;
  dsLatticeContinuationInit(task);
  DsLatticeFixtureContext context = {file, 0, 0};
  for (unsigned tick = 0; tick <= 75; ++tick) {
    context.tick = tick;
    if (tick == 25) CHECK(dsSprocketQueueDivision(lattice.parts[DS_LATTICE_CHORD], 24));
    if (tick == 30) lattice.enabled = false;
    if (tick == 33) lattice.enabled = true;
    CHECK(dsLatticeAsyncBegin(task, lattice, dsAsyncLatticeFixture, &context));
    for (byte i = 0; i < 80 && task.active; ++i)
      CHECK(dsLatticeAsyncService(task, 1) != DS_LATTICE_ASYNC_ERROR);
    CHECK(!task.active);
  }
  CHECK(std::fgets(line, sizeof(line), file) == NULL);
  CHECK_EQ(lattice.transport, 73);
  CHECK(context.callbacks > 100);
  std::fclose(file);
}

struct DsAsyncLatticeTest {
  DsLatticeContinuation* task;
  byte notes;
  byte preStart;
  byte preResume;
  byte chordStart;
  byte chordResume;
  bool initialDownbeat;
  bool resumedDownbeat;
  DsLatticeAsyncResult nested;
};

static DsLatticeAsyncResult dsAsyncLatticePause(void* raw, DsLattice& lattice,
    DsLatticePart part, bool pre, uint64_t transport, bool resume) {
  DsAsyncLatticeTest& test = *(DsAsyncLatticeTest*)raw;
  CHECK_EQ(transport, 0);
  if (part == DS_LATTICE_NOTES) {
    ++test.notes;
    test.nested = dsLatticeAsyncService(*test.task, 1);
  }
  if (part != DS_LATTICE_CHORD) return DS_LATTICE_ASYNC_READY;
  if (pre) {
    if (!resume) { ++test.preStart; return DS_LATTICE_ASYNC_PENDING; }
    ++test.preResume;
    CHECK(dsSprocketQueueDivision(lattice.parts[DS_LATTICE_CHORD], 24));
    return DS_LATTICE_ASYNC_READY;
  }
  if (!resume) {
    ++test.chordStart;
    test.initialDownbeat = lattice.parts[part].downbeat;
    return DS_LATTICE_ASYNC_PENDING;
  }
  ++test.chordResume;
  test.resumedDownbeat = lattice.parts[part].downbeat;
  return DS_LATTICE_ASYNC_READY;
}

TEST(ds_async_lattice_resumes_without_replaying_callbacks) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  DsLatticeContinuation task;
  dsLatticeContinuationInit(task);
  DsAsyncLatticeTest context = {};
  context.task = &task;
  CHECK(dsLatticeAsyncBegin(task, lattice, dsAsyncLatticePause, &context));
  CHECK_EQ(dsLatticeAsyncService(task, 100), DS_LATTICE_ASYNC_PENDING);
  CHECK_EQ(lattice.transport, 0);
  CHECK_EQ(context.notes, 1);
  CHECK_EQ(context.nested, DS_LATTICE_ASYNC_INVALID);
  CHECK_EQ(context.preStart, 1);
  CHECK_EQ(context.preResume, 0);
  CHECK(lattice.parts[DS_LATTICE_CHORD].pulsePending);
  CHECK(!dsLatticeAsyncBegin(task, lattice, dsAsyncLatticePause, &context));
  CHECK_EQ(dsLatticeAsyncService(task, 100), DS_LATTICE_ASYNC_PENDING);
  CHECK_EQ(lattice.transport, 0);
  CHECK_EQ(context.preStart, 1);
  CHECK_EQ(context.preResume, 1);
  CHECK_EQ(context.chordStart, 1);
  CHECK_EQ(lattice.parts[DS_LATTICE_CHORD].division, 24);
  CHECK_EQ(dsLatticeAsyncService(task, 100), DS_LATTICE_ASYNC_READY);
  CHECK_EQ(lattice.transport, 1);
  CHECK_EQ(context.chordStart, 1);
  CHECK_EQ(context.chordResume, 1);
  CHECK_EQ(context.initialDownbeat, context.resumedDownbeat);
  CHECK(!lattice.pulsing);
  CHECK(!lattice.fault);
}

static DsLatticeAsyncResult dsAsyncLatticeFailure(void*, DsLattice&, DsLatticePart,
                                                   bool, uint64_t, bool) {
  return DS_LATTICE_ASYNC_ERROR;
}

TEST(ds_async_lattice_failure_and_abort_stop_reuse) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  DsLatticeContinuation task;
  dsLatticeContinuationInit(task);
  CHECK(dsLatticeAsyncBegin(task, lattice, dsAsyncLatticeFailure, NULL));
  CHECK_EQ(dsLatticeAsyncService(task, 100), DS_LATTICE_ASYNC_ERROR);
  CHECK(lattice.fault);
  CHECK(!lattice.pulsing);
  CHECK(!dsLatticeAsyncBegin(task, lattice, dsAsyncLatticeFailure, NULL));
  CHECK(dsLatticeInit(lattice, divisions, swings));
  CHECK(dsLatticeAsyncBegin(task, lattice, dsAsyncLatticeFailure, NULL));
  dsLatticeAsyncAbort(task);
  CHECK(lattice.fault);
  CHECK(!task.active);
}

static DsLatticeAsyncResult dsAsyncLatticeReentrantAbort(void* raw, DsLattice&, DsLatticePart,
                                                          bool, uint64_t, bool) {
  dsLatticeAsyncAbort(*(DsLatticeContinuation*)raw);
  return DS_LATTICE_ASYNC_READY;
}

TEST(ds_async_lattice_reentrant_abort_stops_the_current_pulse) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  DsLatticeContinuation task;
  dsLatticeContinuationInit(task);
  CHECK(dsLatticeAsyncBegin(task, lattice, dsAsyncLatticeReentrantAbort, &task));
  CHECK_EQ(dsLatticeAsyncService(task, 100), DS_LATTICE_ASYNC_ERROR);
  CHECK(lattice.fault);
  CHECK(!lattice.pulsing);
  CHECK(!task.active);
  CHECK_EQ(lattice.transport, 0);
}

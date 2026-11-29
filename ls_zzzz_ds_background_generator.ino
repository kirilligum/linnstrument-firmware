/* LinnStrument Dreamsequence integration, GPL-3.0. See licenses/README.md. */

boolean dsBackgroundGeneratorBegin(DsBackgroundGenerator& task, DsEngine& engine,
    const DsGeneratorSong& defaults, DsGeneratorScope scope, uint16_t watchdog) {
  if (task.active || task.servicing || engine.randomOwner || !engine.randomDraw ||
      engine.runtime.fault || engine.runtime.notes.panic || engine.runtime.lattice.fault ||
      engine.runtime.lattice.pulsing || scope > DS_GEN_SEQUENCE) return false;
  DsGeneratorSong snapshot = defaults;
  snapshot.selectedTrack = engine.selectedTrack;
  DsGeneratorSession session = {};
  DsGeneratorEngineGuard guard = {};
  if (!dsGeneratorEngineCapture(engine, snapshot) ||
      !dsGeneratorSessionBegin(session, snapshot, scope, watchdog) ||
      !dsGeneratorEngineGuardInit(engine, session, guard)) return false;
  task.engine = &engine;
  task.song = snapshot;
  task.session = session;
  task.guard = guard;
  task.status = DS_BG_PENDING;
  task.servicing = false;
  task.active = true;
  return true;
}

static byte dsBackgroundGeneratorDraw(void* raw, byte maximum) {
  DsBackgroundGenerator& task = *(DsBackgroundGenerator*)raw;
  if (!task.active || !task.servicing || !task.engine || task.engine->randomOwner != &task ||
      !task.engine->randomDraw || !maximum) return 0;
  return task.engine->randomDraw(task.engine->randomContext, maximum);
}

DsBackgroundGenerationResult dsBackgroundGeneratorService(DsBackgroundGenerator& task) {
  if (!task.active || task.servicing || !task.engine || task.status != DS_BG_PENDING)
    return DS_BG_FAILED;
  DsEngine* engine = task.engine;
  if (engine->runtime.fault || engine->runtime.notes.panic || engine->runtime.lattice.fault) {
    task.status = DS_BG_FAILED; return task.status;
  }
  if (engine->randomOwner) return DS_BG_PENDING;
  DsRandomDraw draw = engine->randomDraw;
  void* context = engine->randomContext;
  if (!draw) { task.status = DS_BG_FAILED; return task.status; }
  task.servicing = true;
  engine->randomOwner = &task;
  DsGeneratorStatus result = dsGeneratorSessionService(task.session, dsBackgroundGeneratorDraw, &task, 1);
  boolean intact = task.active && task.servicing && task.engine == engine && engine->randomOwner == &task &&
    engine->randomDraw == draw && engine->randomContext == context && task.status == DS_BG_PENDING;
  if (engine->randomOwner == &task) engine->randomOwner = NULL;
  task.servicing = false;
  if (!intact || engine->runtime.fault || engine->runtime.notes.panic || engine->runtime.lattice.fault)
    task.status = DS_BG_FAILED;
  else if (result == DS_GEN_DONE) task.status = DS_BG_READY;
  else if (result != DS_GEN_BUSY) task.status = DS_BG_FAILED;
  return task.status;
}

struct DsBackgroundCommitGuard {
  DsBackgroundGenerator* task;
  DsEngine* engine;
  boolean (*outer)(void*);
  void* context;
};
static boolean dsBackgroundCommitIntact(void* raw) {
  DsBackgroundCommitGuard& check = *(DsBackgroundCommitGuard*)raw;
  return check.task->active && check.task->servicing && check.task->engine == check.engine &&
    check.task->status == DS_BG_READY && !Device.serialMode && !userFirmwareActive && !controlModeActive &&
    (!check.outer || check.outer(check.context));
}
static DsBackgroundGenerationResult dsBackgroundGeneratorCommitTransactionImpl(DsBackgroundGenerator& task,
    uint32_t timestamp, uint16_t maxBacklog, boolean (*guard)(void*), void* guardContext,
    DsParamCall (*prepare)(void*), void* prepareContext, DsGenerationHarmonyScratch* scratch) {
  if (!task.active || task.servicing || !task.engine || task.status != DS_BG_READY) return DS_BG_FAILED;
  DsEngine* engine = task.engine;
  if (engine->randomOwner) return DS_BG_READY;
  task.servicing = true;
  DsBackgroundCommitGuard check = {&task, engine, guard, guardContext};
  DsGeneratorApplyResult result = scratch ? dsGeneratorEngineApplyTransactionBorrowed(*engine, task.song, task.session,
    task.guard, timestamp, maxBacklog, dsBackgroundCommitIntact, &check, prepare, prepareContext, *scratch) :
    dsGeneratorEngineApplyTransaction(*engine, task.song, task.session,
      task.guard, timestamp, maxBacklog, dsBackgroundCommitIntact, &check, prepare, prepareContext);
  boolean intact = task.active && task.servicing && task.engine == engine && task.status == DS_BG_READY;
  task.servicing = false;
  if (!intact) task.status = DS_BG_FAILED;
  else if (result == DS_GEN_APPLIED) { task.status = DS_BG_APPLIED; task.active = false; }
  else if (result == DS_GEN_CONFLICT) { task.status = DS_BG_CONFLICT; task.active = false; }
  else if (result != DS_GEN_APPLY_BUSY) { task.status = DS_BG_FAILED; task.active = false; }
  return task.status;
}

DsBackgroundGenerationResult dsBackgroundGeneratorCommitTransaction(DsBackgroundGenerator& task,
    uint32_t timestamp, uint16_t maxBacklog, boolean (*guard)(void*), void* guardContext,
    DsParamCall (*prepare)(void*), void* prepareContext) {
  return dsBackgroundGeneratorCommitTransactionImpl(task, timestamp, maxBacklog, guard, guardContext, prepare, prepareContext, NULL);
}

DsBackgroundGenerationResult dsBackgroundGeneratorCommitTransactionBorrowed(DsBackgroundGenerator& task,
    uint32_t timestamp, uint16_t maxBacklog, boolean (*guard)(void*), void* guardContext,
    DsParamCall (*prepare)(void*), void* prepareContext, DsGenerationHarmonyScratch& scratch) {
  return dsBackgroundGeneratorCommitTransactionImpl(task, timestamp, maxBacklog, guard, guardContext, prepare, prepareContext, &scratch);
}

DsBackgroundGenerationResult dsBackgroundGeneratorCommit(DsBackgroundGenerator& task,
    uint32_t timestamp, uint16_t maxBacklog, boolean (*guard)(void*), void* guardContext) {
  return dsBackgroundGeneratorCommitTransaction(task, timestamp, maxBacklog, guard, guardContext, NULL, NULL);
}

boolean dsBackgroundGeneratorCancel(DsBackgroundGenerator& task) {
  if (!task.active || task.servicing || !task.engine || task.engine->randomOwner == &task) return false;
  if (task.session.status == DS_GEN_BUSY) dsGeneratorSessionCancel(task.session);
  task.status = DS_BG_CANCELLED;
  task.active = false;
  return true;
}

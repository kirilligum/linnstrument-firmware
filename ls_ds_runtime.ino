/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

boolean dsRuntimeInit(DsRuntime& runtime, uint32_t now, uint16_t tempo,
                      const uint16_t* divisions, const byte* swings) {
  if (tempo < 1 || tempo > 300 || !divisions || !swings) return false;
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) {
    if (divisions[i] < 1 || divisions[i] > 19008 || swings[i] > 100) return false;
  }
  dsMidiNotesInit(runtime.notes);
  dsInternalClockStart(runtime.clock, now, tempo);
  dsLatticeInit(runtime.lattice, divisions, swings);
  runtime.fault = false;
  runtime.outputBlocked = false;
  runtime.asyncOwned = false;
  return true;
}

boolean dsRuntimeDispatch(void* raw, DsLattice& lattice, DsLatticePart part,
                          boolean pre, uint64_t transport) {
  DsRuntimeDispatch& dispatch = *(DsRuntimeDispatch*)raw;
  if (part == DS_LATTICE_NOTES && !pre) {
    dsMidiAgeNotes(dispatch.runtime->notes);
    if (!dsMidiServiceNotes(dispatch.runtime->notes, 2048)) dispatch.runtime->outputBlocked = true;
  }
  return dispatch.callback(dispatch.context, lattice, part, pre, transport);
}

void dsRuntimeBeginPanic(DsRuntime& runtime) {
  runtime.lattice.enabled = false;
  dsMidiBeginPanic(runtime.notes);
}

boolean dsRuntimeService(DsRuntime& runtime, uint32_t now, uint16_t pulseBudget,
                         uint16_t maxBacklog, DsLatticeCallback callback, void* context) {
  if (runtime.asyncOwned) return false;
  if (!callback || !pulseBudget || pulseBudget > maxBacklog) return false;
  runtime.outputBlocked = false;
  if (!dsMidiServiceNotes(runtime.notes, 2048)) runtime.outputBlocked = true;
  if (runtime.fault) return false;
  uint16_t pulses = 0;
  if (!dsInternalClockPoll(runtime.clock, now, pulseBudget, maxBacklog, pulses)) {
    runtime.fault = true;
    dsRuntimeBeginPanic(runtime);
    return false;
  }
  DsRuntimeDispatch dispatch = {&runtime, callback, context};
  for (uint16_t i = 0; i < pulses; ++i) {
    if (!dsLatticePulse(runtime.lattice, dsRuntimeDispatch, &dispatch)) {
      runtime.fault = true;
      dsRuntimeBeginPanic(runtime);
      return false;
    }
  }
  return true;
}

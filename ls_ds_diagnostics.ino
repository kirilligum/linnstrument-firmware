/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static struct {
  uint32_t histogram[3][64];
  uint32_t lastScan, maximum[3], serviceMaximum, backlog, syncLosses;
  uint16_t queued;
  byte scanMode;
  bool enabled;
#if !defined(LINN_DESKTOP)
  uintptr_t paintedTo;
#endif
} dsDiagnostics;

#if !defined(LINN_DESKTOP)
extern "C" int _end, _estack;
static constexpr uint32_t DS_STACK_PATTERN = 0x9d8ac573u;
#endif

void dsDiagnosticsInitialize() {
  if (LINNMODEL != 200 || operatingMode != modePerformance) return;
  dsDiagnostics.enabled = true;
#if !defined(LINN_DESKTOP)
  dsDiagnostics.paintedTo = __get_MSP();
  volatile uint32_t* const end = (volatile uint32_t*)dsDiagnostics.paintedTo;
  const uint32_t irq = __get_PRIMASK();
  __disable_irq();
  for (volatile uint32_t* word = (volatile uint32_t*)&_end; word < end; ++word) *word = DS_STACK_PATTERN;
  __set_PRIMASK(irq);
#endif
}

static uint32_t dsDiagnosticsStack() {
#if defined(LINN_DESKTOP)
  return 0;
#else
  volatile uint32_t* word = (volatile uint32_t*)&_end;
  while ((uintptr_t)word < dsDiagnostics.paintedTo && *word == DS_STACK_PATTERN) ++word;
  return (uintptr_t)&_estack - (uintptr_t)word;
#endif
}

static unsigned dsDiagnosticsBucketWidth(byte series) {
  return series == 2 ? 50 : 128;
}

static void dsDiagnosticsRecord(byte series, uint32_t duration) {
  const uint32_t bucket = duration ? (duration - 1) / dsDiagnosticsBucketWidth(series) : 0;
  ++dsDiagnostics.histogram[series][bucket < 63 ? bucket : 63];
  if (duration > dsDiagnostics.maximum[series]) dsDiagnostics.maximum[series] = duration;
}

void dsDiagnosticsScan() {
  if (!dsDiagnostics.enabled) return;
  byte mode = 0;
  if (displayMode == displayNormal && !Device.serialMode && !userFirmwareActive && !controlModeActive) {
    if (dsSurfaceActive()) {
      if (dsSurfacePlayback == DS_SURFACE_PLAYING) mode = 2;
    } else if (dsOrdinaryMappingsAvailable()) mode = 1;
  }
  const uint32_t now = micros();
  if (mode && mode == dsDiagnostics.scanMode) dsDiagnosticsRecord(mode - 1, now - dsDiagnostics.lastScan);
  dsDiagnostics.scanMode = mode;
  dsDiagnostics.lastScan = now;
}

void dsDiagnosticsPulse(const DsRuntime& runtime) {
  if (!dsDiagnostics.enabled || !runtime.lattice.enabled || dsSurfacePlayback != DS_SURFACE_PLAYING) return;
  const DsInternalClock& clock = runtime.clock;
  const uint32_t overdue = (clock.phase - DS_CLOCK_QUANTUM) * clock.beatMicros / (48ull * DS_CLOCK_QUANTUM);
  const uint32_t elapsed = (uint32_t)micros() - clock.lastMicros + overdue;
  dsDiagnosticsRecord(2, elapsed);
}

void dsDiagnosticsService(uint32_t now) {
  if (!dsDiagnostics.enabled) return;
  const uint32_t elapsed = (uint32_t)micros() - now;
  if (elapsed > dsDiagnostics.serviceMaximum) dsDiagnostics.serviceMaximum = elapsed;
}

void dsDiagnosticsBacklog(uint32_t due) {
  if (dsDiagnostics.enabled && dsSurfacePlayback == DS_SURFACE_PLAYING && due > dsDiagnostics.backlog)
    dsDiagnostics.backlog = due;
}

void dsDiagnosticsSyncLost() {
  if (dsDiagnostics.enabled) ++dsDiagnostics.syncLosses;
}

void dsDiagnosticsQueue(uint16_t bytes) {
  if (dsDiagnostics.enabled && dsSurfaceActive() && bytes > dsDiagnostics.queued) dsDiagnostics.queued = bytes;
}

static uint32_t dsDiagnosticsP95(byte series) {
  uint32_t sum = 0;
  for (const uint32_t count : dsDiagnostics.histogram[series]) sum += count;
  if (!sum) return 0;
  uint32_t rank = sum - sum / 20;
  for (byte i = 0; i < 63; ++i) {
    const uint32_t count = dsDiagnostics.histogram[series][i];
    if (count >= rank) return (i + 1) * dsDiagnosticsBucketWidth(series);
    rank -= count;
  }
  return UINT16_MAX;
}

extern unsigned int midiMessagesDropped;

boolean dsDiagnosticsDescribe(DsPanelReadout& readout, bool maxima) {
  if (dsSurfacePlayback == DS_SURFACE_PLAYING) {
    strcpy(readout.label, "DIAGNOSTICS");
    strcpy(readout.value, "STOP TO READ");
  } else if (maxima) {
    lsFormat(readout.label, sizeof(readout.label), "SCAN MAX %u/%u",
      (unsigned)min(dsDiagnostics.maximum[0], 65535u), (unsigned)min(dsDiagnostics.maximum[1], 65535u));
    lsFormat(readout.value, sizeof(readout.value), "SVC%u B%u L%u", (unsigned)min(dsDiagnostics.serviceMaximum, 65535u),
      (unsigned)dsDiagnostics.backlog, (unsigned)dsDiagnostics.syncLosses);
  } else {
    lsFormat(readout.label, sizeof(readout.label), "SCAN %u %u S%u",
      (unsigned)dsDiagnosticsP95(0), (unsigned)dsDiagnosticsP95(1), (unsigned)dsDiagnosticsStack());
    lsFormat(readout.value, sizeof(readout.value), "P%u/%u Q%u D%u",
      (unsigned)dsDiagnosticsP95(2), (unsigned)min(dsDiagnostics.maximum[2], 65535u), dsDiagnostics.queued, midiMessagesDropped);
  }
  readout.supported = true;
  return true;
}

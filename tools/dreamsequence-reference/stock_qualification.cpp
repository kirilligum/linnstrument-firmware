/* Stock Dreamsequence qualification fixture, GPL-3.0. See licenses/README.md. */

LinnTest* linnTests = NULL;
int linnChecks = 0;
int linnFailures = 0;

struct StockQualificationMidi {
  uint64_t on, off;
  byte message[3], count;
  bool sounding, invalid;
};

static StockQualificationMidi qualificationMidi = {};

static void stockQualificationMidi(const uint8_t* bytes, size_t length) {
  StockQualificationMidi& midi = qualificationMidi;
  for (size_t i = 0; i < length; ++i) {
    midi.message[midi.count++] = bytes[i];
    if (midi.count != 3) continue;
    const bool on = midi.message[0] == 0x90 && midi.message[2] == 88;
    const bool off = midi.message[0] == 0x80 && midi.message[2] == 0;
    if (midi.message[1] != 36 || (midi.sounding ? !off : !on)) midi.invalid = true;
    midi.sounding = on;
    midi.on += on;
    midi.off += off;
    midi.count = 0;
  }
}

static void stockQualificationScan(uint32_t interval = 1000) {
  linn::select(1, 0);
  loop();
  handlePendingMidi(micros());
  host::advanceMicros(interval);
}

static void stockQualificationPressSelector() {
  setDisplayMode(displayPerSplit);
  linn::press(14, 3, 2000, 2000, 600);
  linn::release(14, 3);
}

static bool stockQualificationSelect(bool enter) {
  stockQualificationPressSelector();
  for (unsigned i = 0; i < 1500; ++i) {
    if (enter ? dsSurfaceActive() : dsOrdinaryMappingsAvailable()) return true;
    stockQualificationScan();
  }
  return false;
}

static bool stockQualificationFileDone(DsStockProduct& product) {
  for (unsigned i = 0; i < 3000 && product.library.busy; ++i) stockQualificationScan();
  return dsFileActionsProgress(product.mode) == DS_FILE_DONE;
}

static std::vector<byte> stockQualificationOrdinaryFlash() {
  return std::vector<byte>(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FLASH_WRITE_LIMIT);
}

static bool stockQualificationStop() {
  if (!dsSurfaceRequestStop()) return false;
  for (unsigned i = 0; i < 300; ++i) {
    stockQualificationScan();
    if (dsSurfacePlayback == DS_SURFACE_STOPPED && dsMidiOutputDrained())
      return !qualificationMidi.invalid && !qualificationMidi.sounding && !qualificationMidi.count &&
        qualificationMidi.on == qualificationMidi.off;
  }
  return false;
}

static int stockQualificationFailure(const char* stage) {
  std::fprintf(stderr, "%s failed. Note Ons %llu, Note Offs %llu, surface state %u\n", stage,
    (unsigned long long)qualificationMidi.on, (unsigned long long)qualificationMidi.off,
    (unsigned)dsSurfacePlayback);
  return 1;
}

static int stockQualificationSoak() {
  linn::reset(200);
  host::setMicros(0xffff0000u);
  if (!writeInitialProjectSettings() || !writeSettingsToFlashCore() || !dsStockProductBoot() ||
      !stockQualificationSelect(true)) return stockQualificationFailure("initialize and enter stock mode");

  const std::vector<byte> protectedState = stockQualificationOrdinaryFlash();
  DsStockProduct& product = dsStockProduct;
  DsEngine& engine = *product.mode.engine;
  if (dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1, false, 10) != DS_PARAM_READY ||
      dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1, false, 1) != DS_PARAM_READY ||
      dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1, false, 8) != DS_PARAM_READY ||
      dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1, false, 7) != DS_PARAM_READY)
    return stockQualificationFailure("configure the repeating MIDI phrase");
  engine.tracks[0].sequence.rows[0][0] = 1;
  if (dsFileActionsStart(product.mode, DS_FILE_SAVE, 0) != DS_PANEL_APPLIED ||
      !stockQualificationFileDone(product)) return stockQualificationFailure("save the repeating phrase");

  DsMemorySource source = {};
  if (!dsStockLibrarySong(product.library, 0, source) || !source.bytes) return stockQualificationFailure("read saved phrase");
  const std::vector<byte> savedSong(source.bytes, source.bytes + source.length);
  DsStockLibraryPreferences preferences = dsStockLibraryDefaults();
  preferences.startup = DS_STOCK_STARTUP_LAST;
  preferences.lastSlot = 0;
  if (!dsStockLibraryGlobalsBegin(product.library, product.files.file, preferences, {}, engine) ||
      !stockQualificationFileDone(product)) return stockQualificationFailure("select the startup song");

  host::setSerialSink(stockQualificationMidi);
  uint32_t last = micros();
  if (!dsSurfaceRequestStart(last)) return stockQualificationFailure("start the repeating phrase");
  const uint64_t duration = 24ull * 60 * 60 * 1000000;
  uint64_t elapsed = 0;
  unsigned wraps = 0;
  uint64_t noteOnBefore = qualificationMidi.on;
  while (elapsed < duration) {
    stockQualificationScan(5000);
    const uint32_t now = micros();
    elapsed += (uint32_t)(now - last);
    wraps += now < last;
    last = now;
    if (dsSurfacePlayback != DS_SURFACE_PLAYING || engine.runtime.fault || qualificationMidi.invalid ||
        !midiQueueHasRoom(4000)) return stockQualificationFailure("24-hour playback");
  }
  const uint64_t pulses = engine.runtime.lattice.transport;
  if (!stockQualificationStop() || qualificationMidi.on - noteOnBefore != (pulses + 47) / 48 ||
      wraps < 20 || pulses < 8294399 || pulses > 8294402)
    return stockQualificationFailure("24-hour count and final note release");
  std::printf("Playback %llu microseconds, %u timer rollovers, %llu pulses, %llu matched notes\n",
    (unsigned long long)elapsed, wraps, (unsigned long long)pulses, (unsigned long long)qualificationMidi.on);

  for (unsigned cycle = 0; cycle < 500; ++cycle) {
    if (!stockQualificationSelect(false) || !stockQualificationSelect(true) ||
        dsSurfaceMode->engine->tracks[0].sequence.rows[0][0] != 1 ||
        !dsSurfaceRequestStart(micros())) return stockQualificationFailure("exit, re-enter and recall saved song");
    noteOnBefore = qualificationMidi.on;
    for (unsigned i = 0; i < 30; ++i) stockQualificationScan();
    if (!stockQualificationStop() || qualificationMidi.on != noteOnBefore + 1)
      return stockQualificationFailure("stop a note after mode re-entry");
  }

  if (!stockQualificationSelect(false) ||
      memcmp(dueFlashStorage.storage, protectedState.data(), protectedState.size()) ||
      !dsStockLibrarySong(product.library, 0, source) || source.length != savedSong.size() ||
      memcmp(source.bytes, savedSong.data(), source.length) || linnFailures)
    return stockQualificationFailure("final flash and test invariants");

  std::printf("Completed 1,000 mode transitions with exact saved song, ordinary settings and project bytes\n");
  return 0;
}

static uint32_t stockQualificationBits(uint32_t index, byte slot) {
  uint32_t value = 574u + (index + 1) * 0x9e3779b9u + slot * 0x85ebca6bu;
  value ^= value >> 16;
  value *= 0x7feb352du;
  return value ^ (value >> 15);
}

static DsEventRecord stockQualificationEvent(uint16_t index, byte slot) {
  DsEventRecord event = {};
  const uint32_t bits = stockQualificationBits(index, slot);
  event.target = DS_TARGET_TEMPO;
  event.operation = DS_PARAM_SET;
  event.order = 1 + (bits & 1);
  event.probability = (bits >> 1) % 101;
  event.value = 1.0 + bits * (299.0 / UINT32_MAX);
  return event;
}

struct StockQualificationAddress {
  byte group, step, item;
};

static StockQualificationAddress stockQualificationEventAddress(uint16_t index) {
  const unsigned key = index * 29;
  return {(byte)(key / 240 + 1), (byte)(key % 240 / 15 + 1), (byte)(key % 15 + 1)};
}

static StockQualificationAddress stockQualificationChordAddress(uint16_t index) {
  return {(byte)(9 - index / 224), (byte)(15 - index % 16), (byte)(14 - index / 16 % 14)};
}

static bool stockQualificationFillCapacity(DsStockProduct& product, byte slot) {
  DsEngine& engine = *product.mode.engine;
  DsStockSongRecords& records = product.records;
  for (uint16_t index = 0; index < records.capacity.events - 1; ++index) {
    const StockQualificationAddress cell = stockQualificationEventAddress(index);
    const DsEventRecord event = stockQualificationEvent(index, slot);
    if (dsStockSongEditEvent(records, engine, cell.group, cell.step, cell.item, &event) != DS_STOCK_EDIT_CHANGED)
      return false;
  }
  for (uint16_t index = 0; index < records.capacity.chords - 1; ++index) {
    const StockQualificationAddress cell = stockQualificationChordAddress(index);
    const uint32_t intervals = stockQualificationBits(index, slot) & 0xffffffu;
    if (dsStockSongEditChord(records, cell.group, 3, cell.item, cell.step, 2, intervals) !=
        DS_STOCK_EDIT_CHANGED)
      return false;
  }
  DsEventRecord last = {};
  last.target = DS_TARGET_TONIC;
  last.operation = DS_PARAM_SET;
  last.order = 1;
  last.probability = 100;
  last.value = slot;
  if (dsStockSongEditEvent(records, engine, 64, 16, 15, &last) != DS_STOCK_EDIT_CHANGED ||
      dsStockSongEditChord(records, 1, 3, 1, 15, 2, 1u << slot) != DS_STOCK_EDIT_CHANGED)
    return false;
  if (slot) return true;
  if (dsStockSongEditEvent(records, engine, 64, 16, 14, &last) != DS_STOCK_EDIT_FULL ||
      dsStockSongEditChord(records, 1, 3, 1, 14, 2, 1) != DS_STOCK_EDIT_FULL) return false;
  return dsStockSongEditEvent(records, engine, 64, 16, 15, NULL) == DS_STOCK_EDIT_CHANGED &&
    dsStockSongEditEvent(records, engine, 64, 16, 15, &last) == DS_STOCK_EDIT_CHANGED &&
    dsStockSongEditChord(records, 1, 3, 1, 15, 0, 0) == DS_STOCK_EDIT_CHANGED &&
    dsStockSongEditChord(records, 1, 3, 1, 15, 2, 1) == DS_STOCK_EDIT_CHANGED;
}

static bool stockQualificationCheckCapacity(DsStockProduct& product, byte slot) {
  DsStockSongRecords& records = product.records;
  if (records.counts.events != records.capacity.events || records.counts.chords != records.capacity.chords)
    return false;
  for (uint16_t index = 0; index < records.capacity.events - 1; ++index) {
    const StockQualificationAddress cell = stockQualificationEventAddress(index);
    const DsEventRecord expected = stockQualificationEvent(index, slot);
    DsEventRecord event;
    if (dsStockSongReadEvent(&records, cell.group, cell.step, cell.item, event) != DS_EVENT_READY ||
        event.value != expected.value || event.target != expected.target || event.operation != expected.operation ||
        event.order != expected.order || event.probability != expected.probability || event.flags != expected.flags ||
        event.minimum != expected.minimum || event.maximum != expected.maximum) return false;
  }
  for (uint16_t index = 0; index < records.capacity.chords - 1; ++index) {
    const StockQualificationAddress cell = stockQualificationChordAddress(index);
    byte tag;
    uint32_t intervals;
    if (dsStockSongReadChord(records, cell.group, 3, cell.item, cell.step, tag, intervals) != DS_CUSTOM_PRESENT ||
        tag != 2 || intervals != (stockQualificationBits(index, slot) & 0xffffffu)) return false;
  }
  return true;
}

static bool stockQualificationPlayFinalSegment(DsStockProduct& product, byte slot) {
  DsEngine& engine = *product.mode.engine;
  const byte note = 36 + 2 * slot;
  const std::vector<byte> expected = {0x90, note, 88, 0x80, note, 0};
  host::clearSerialOutput();
  if (!dsArrangerCue(engine.arranger, 64) || !dsSurfaceRequestStart(micros())) return false;
  for (unsigned scan = 0; scan < 9000; ++scan) {
    stockQualificationScan();
    if (engine.runtime.fault || dsSurfacePlayback == DS_SURFACE_FAULT) return false;
    if (engine.arranger.position == 64 && engine.chord.position == 16) {
      if (!dsSurfaceRequestStop()) return false;
      for (unsigned release = 0; release < 300; ++release) {
        stockQualificationScan();
        if (dsSurfacePlayback == DS_SURFACE_STOPPED && dsMidiOutputDrained())
          return engine.harmony.tonic == slot && host::serialOutput() == expected;
      }
      return false;
    }
  }
  return false;
}

// TEST-012 fills and reloads the exact production library at its stock capacity.
static int stockQualificationLibraryCapacity() {
  linn::reset(200);
  if (!writeInitialProjectSettings() || !writeSettingsToFlashCore() || !dsStockProductBoot() ||
      !stockQualificationSelect(true)) return stockQualificationFailure("initialize stock capacity fixture");
  const std::vector<byte> protectedState = stockQualificationOrdinaryFlash();
  DsStockProduct& product = dsStockProduct;
  DsEngine& engine = *product.mode.engine;
  if (dsEngineParamSet(&engine, DS_TARGET_CHORD_OCTAVE, false, -1) != DS_PARAM_READY ||
      dsEngineParamSet(&engine, DS_TARGET_SCALE, false, 1) != DS_PARAM_READY ||
      dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 10) != DS_PARAM_READY)
    return stockQualificationFailure("configure the final chord step");
  engine.chord.lengths[3] = 16;
  engine.chord.steps[3][15] = 1;
  engine.arranger.raw[63] = 4;
  if (!dsArrangerRebuild(engine.arranger, 1) || !dsAsyncEngineSetArranger(*product.mode.asyncEngine, true))
    return stockQualificationFailure("configure all 64 arrangement positions");
  const DsStockSongCounts capacity = product.records.capacity;
  const uint32_t fullLength = dsStockSongLength(capacity);
  if (capacity.events != 512 || capacity.chords != 256 || fullLength != 20435 || product.library.extentBytes != 20480)
    return stockQualificationFailure("stock capacity or flash extent changed");
  std::vector<byte> saved[DS_STOCK_LIBRARY_SLOTS];
  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
    DsMemorySource image = {};
    if (!stockQualificationFillCapacity(product, slot) ||
        dsFileActionsStart(product.mode, DS_FILE_SAVE, slot) != DS_PANEL_APPLIED ||
        !stockQualificationFileDone(product) || !dsStockLibrarySong(product.library, slot, image) ||
        image.length != fullLength) return stockQualificationFailure("author and save maximum-size song");
    saved[slot].assign(image.bytes, image.bytes + image.length);
  }
  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, flash.data(), flash.size());
  if (!dsStockProductBoot() || !stockQualificationSelect(true))
    return stockQualificationFailure("reopen the full library after reboot");
  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
    DsMemorySource image = {};
    if (!dsStockLibrarySong(product.library, slot, image) || image.length != fullLength ||
        memcmp(image.bytes, saved[slot].data(), fullLength) ||
        dsFileActionsStart(product.mode, DS_FILE_LOAD, slot) != DS_PANEL_APPLIED ||
        !stockQualificationFileDone(product) || !stockQualificationCheckCapacity(product, slot))
      return stockQualificationFailure("load and compare each maximum-size object");
    if (!stockQualificationPlayFinalSegment(product, slot))
      return stockQualificationFailure("play final segment and release its custom chord");
  }
  if (memcmp(dueFlashStorage.storage, protectedState.data(), protectedState.size()))
    return stockQualificationFailure("preserve ordinary settings and project bytes");
  std::printf("Reloaded %u songs and one template with %u events and %u chord overrides each (%u bytes per object)\n",
    (unsigned)DS_STOCK_SONG_SLOTS, (unsigned)capacity.events, (unsigned)capacity.chords, (unsigned)fullLength);
  return 0;
}

struct StockRouteCapture {
  bool sounding[4][128];
  unsigned on[4], off[4];
  unsigned peakUartBytes, worstChordSpread;
  uint32_t wireFree, firstChordOn;
  unsigned byteMicros;
  int routePin;
  bool invalid;
};

static StockRouteCapture stockRouteCapture = {};

static void stockRouteWrite(const uint8_t* message, size_t length) {
  StockRouteCapture& capture = stockRouteCapture;
  const uint32_t submitted = micros();
  const unsigned byteMicros = capture.byteMicros;
  if (capture.wireFree < submitted) capture.wireFree = submitted;
  capture.wireFree += length * byteMicros;
  const unsigned bytes = (capture.wireFree - submitted + byteMicros - 1) / byteMicros;
  if (bytes > capture.peakUartBytes) capture.peakUartBytes = bytes;
  host::setSerialTransmitterBusy(true);

  if (length != 3 || host::pinState(36) != capture.routePin) {
    capture.invalid = true;
    return;
  }
  const byte channel = message[0] & 15;
  const byte status = message[0] & 0xf0;
  if (channel >= 4 || (status != 0x80 && status != 0x90)) {
    capture.invalid = true;
    return;
  }
  const byte note = message[1];
  const bool on = status == 0x90;
  const byte pitches = channel ? 12 : 64;
  if (note < 36 || note >= 36 + pitches || message[2] != (on ? 88 : 0) ||
      (on && note != 36 + capture.on[channel] % pitches) || on == capture.sounding[channel][note]) {
    capture.invalid = true;
    return;
  }
  capture.sounding[channel][note] = on;
  if (on) {
    if (!channel) {
      const unsigned ordinal = capture.on[0] % pitches;
      if (!ordinal) capture.firstChordOn = capture.wireFree;
      if (ordinal + 1 == pitches) {
        const unsigned spread = capture.wireFree - capture.firstChordOn;
        if (spread > capture.worstChordSpread) capture.worstChordSpread = spread;
      }
    }
    ++capture.on[channel];
  } else ++capture.off[channel];
}

static void stockRouteScan() {
  host::setSerialTransmitterBusy(micros() < stockRouteCapture.wireFree);
  loop();
  host::advanceMicros(20);
}

static unsigned stockRouteQueueBytes() {
  unsigned room = 0, limit = 4096;
  while (limit - room > 1) {
    const unsigned midpoint = room + (limit - room) / 2;
    if (midiQueueHasRoom(midpoint)) room = midpoint;
    else limit = midpoint;
  }
  return 4095 - room;
}

static bool stockRouteConfigure(DsStockProduct& product, byte division, bool strumming, unsigned tempo) {
  DsEngine& engine = *product.mode.engine;
  const struct { uint16_t target; double value; } chord[] = {
    {DS_TARGET_TEMPO, (double)tempo}, {DS_TARGET_CHORD_DIVISION, (double)division},
    {DS_TARGET_CHORD_DURATION, 8}, {DS_TARGET_CHORD_OCTAVE, -1},
    {DS_TARGET_CHORD_RANGE, 64}, {DS_TARGET_CHORD_LENGTH, 1},
    {DS_TARGET_CHORD_STRUM, strumming ? 2.0 : 1.0}, {DS_TARGET_CHORD_STRUM_LENGTH, 10},
    {DS_TARGET_DEDUPE, 0}
  };
  for (auto setting : chord) {
    if (dsEngineParamSet(&engine, setting.target, false, setting.value) != DS_PARAM_READY) return false;
  }
  engine.chord.steps[0][0] = 1;
  if (dsStockSongEditChord(product.records, 1, 0, 1, 0, 2, 0xfffu) != DS_STOCK_EDIT_CHANGED) return false;
  for (byte track = 0; track < 3; ++track) {
    const uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    const struct { uint16_t target; byte value; } sequence[] = {
      {DS_TARGET_SEQ_START_ON_1, 1}, {DS_TARGET_SEQ_RESET_ON_1, 5}, {DS_TARGET_SEQ_DIVISION_1, division},
      {DS_TARGET_SEQ_LENGTH_1, 1}, {DS_TARGET_SEQ_DURATION_1, 8}, {DS_TARGET_SEQ_NOTE_MAP_1, 7},
      {DS_TARGET_SEQ_GRID_1, 2}, {DS_TARGET_SEQ_POLYPHONY_1, 12},
      {DS_TARGET_SEQ_CHANNEL_1, (byte)(track + 2)}
    };
    for (auto setting : sequence) {
      if (dsEngineParamSet(&engine, setting.target + offset, false, setting.value) != DS_PARAM_READY) return false;
    }
    engine.tracks[track].sequence.rows[0][0] = 0xfffu;
  }
  return dsFileActionsStart(product.mode, DS_FILE_SAVE, 0) == DS_PANEL_APPLIED && stockQualificationFileDone(product);
}

static bool stockRouteRecover(DsStockProduct& product) {
  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  stockQualificationPressSelector();
  for (unsigned scan = 0; scan < 1500 && product.mode.panel && product.mode.panel->songExit != DS_SONG_EXIT_CHOOSE; ++scan)
    stockQualificationScan();
  if (!dsSurfaceActive() || product.mode.panel->songExit != DS_SONG_EXIT_CHOOSE) return false;
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  for (unsigned scan = 0; scan < 1500 && !dsOrdinaryMappingsAvailable(); ++scan) stockQualificationScan();
  if (!dsOrdinaryMappingsAvailable() || dsSurfaceActive() || memcmp(dueFlashStorage.storage, flash.data(), flash.size()))
    return false;
  host::setSerialSink(NULL);
  linn::press(5, 4, 2000, 2000, 600);
  const bool ordinary = cell(5, 4).hasNote();
  linn::release(5, 4);
  return ordinary && stockQualificationSelect(true) &&
    dsFileActionsStart(product.mode, DS_FILE_LOAD, 0) == DS_PANEL_APPLIED && stockQualificationFileDone(product) &&
    product.mode.engine->chord.steps[0][0] == 1;
}

// TEST-012 drives the production scanner, sender, note owner and backpressure handling.
static int stockQualificationMidiRoute(bool din, bool strumming, bool overload) {
  linn::reset(200);
  Global.midiIO = din ? 0 : 1;
  applyMidiIo();
  // 8N1 on the shared UART, including the UART leg to the USB-MIDI bridge.
  const unsigned baud = din ? 31250 : 115200;
  stockRouteCapture.byteMicros = (10000000 + baud - 1) / baud;
  stockRouteCapture.routePin = din ? LOW : HIGH;
  DsStockProduct& product = dsStockProduct;
  const unsigned tempo = overload ? 300 : 75;
  const byte division = overload ? 6 : 10;
  if (isMidiUsingDIN() != din || midiMinimumInterval != (din ? 256 : Device.minUSBMIDIInterval) ||
      !dsStockProductBoot() || !stockQualificationSelect(true) ||
      !stockRouteConfigure(product, division, strumming, tempo)) return stockQualificationFailure("prepare route test song");

  DsEngine& engine = *product.mode.engine;
  const unsigned bursts = 8;
  const unsigned expectedPulses = 48 * bursts;
  const uint32_t beatMicros = 60000000u / tempo;
  const unsigned drops = midiMessagesDropped;
  uint64_t previousPulse = 0;
  unsigned peakQueue = 0;
  std::vector<uint32_t> pulseDelays;
  uint32_t extent = 0;
  setupDone = true;
  const uint32_t start = micros();
  host::setSerialSink(stockRouteWrite);
  if (!dsSurfaceRequestStart(start)) return stockQualificationFailure("start route test song");
  while (dsSurfacePlayback == DS_SURFACE_PLAYING && (overload || previousPulse < expectedPulses) && extent < 9000000) {
    stockRouteScan();
    extent = micros() - start;
    const unsigned queued = stockRouteQueueBytes();
    if (queued > peakQueue) peakQueue = queued;
    const uint64_t pulse = engine.runtime.lattice.transport;
    if (previousPulse != pulse) {
      if (pulse != previousPulse + 1) return stockQualificationFailure("advance one musical pulse");
      const uint32_t due = (pulse * beatMicros + 47) / 48;
      pulseDelays.push_back(extent > due ? extent - due : 0);
      previousPulse = pulse;
    }
  }
  const bool fault = dsSurfacePlayback == DS_SURFACE_FAULT;
  const bool complete = overload ? fault : !fault && previousPulse == expectedPulses;
  if (!fault && !dsSurfaceRequestStop()) return stockQualificationFailure("stop route test song");
  while (micros() - start - extent < 6000000 && (!dsMidiOutputDrained() ||
         (fault ? engine.runtime.notes.activeCount != 0 : dsSurfacePlayback != DS_SURFACE_STOPPED))) stockRouteScan();

  unsigned on = 0, off = 0;
  for (byte channel = 0; channel < 4; ++channel) {
    on += stockRouteCapture.on[channel];
    off += stockRouteCapture.off[channel];
  }
  if (pulseDelays.empty()) return stockQualificationFailure("complete musical pulses");
  std::sort(pulseDelays.begin(), pulseDelays.end());
  const uint32_t p95 = pulseDelays[(pulseDelays.size() * 95 + 99) / 100 - 1];
  const uint32_t launchedPulses = (uint64_t)extent * 48 / beatMicros;
  const unsigned requested = overload ? ((launchedPulses + 11) / 12) * 100 : bursts * 100;
  std::printf("%s %s: %u planned onsets by elapsed time, %u transmitted on, %u transmitted off, %u peak queued bytes, "
    "%u peak UART bytes, %u/%u us p95/max pulse completion delay, %u us maximum chord spread on wire, %u drops, fault %u\n",
    din ? "DIN" : "USB bridge", overload ? "overload" : strumming ? "strums" : "chords",
    requested, on, off, peakQueue, stockRouteCapture.peakUartBytes,
    p95, pulseDelays.back(), stockRouteCapture.worstChordSpread, midiMessagesDropped - drops, fault);
  if (!complete || !dsMidiOutputDrained() || engine.runtime.notes.activeCount || midiMessagesDropped != drops ||
      on != off || stockRouteCapture.invalid || stockRouteCapture.peakUartBytes > 60 || !on)
    return stockQualificationFailure("stress lifecycle and framed delivery");
  if (overload) {
    if (on >= requested || peakQueue < 4080 || getLedColor(23, 0, LED_LAYER_MAIN) != COLOR_RED)
      return stockQualificationFailure("report saturated DIN and drain accepted notes");
    if (!stockRouteRecover(product)) return stockQualificationFailure("leave DIN overload and reload saved song");
    std::puts("Overload exit returned to ordinary playing and the saved song reloaded byte-intact");
  } else {
    for (byte channel = 0; channel < 4; ++channel) {
      if (stockRouteCapture.on[channel] != bursts * (channel ? 12 : 64))
        return stockQualificationFailure("deliver every planned onset");
    }
  }
  return 0;
}

int main(int argc, char* argv[]) {
  if (argc != 2) return 2;
  if (!strcmp(argv[1], "soak")) return stockQualificationSoak();
  if (!strcmp(argv[1], "capacity")) return stockQualificationLibraryCapacity();
  if (!strcmp(argv[1], "din-chords")) return stockQualificationMidiRoute(true, false, false);
  if (!strcmp(argv[1], "din-strums")) return stockQualificationMidiRoute(true, true, false);
  if (!strcmp(argv[1], "din-overload")) return stockQualificationMidiRoute(true, false, true);
  if (!strcmp(argv[1], "usb-chords")) return stockQualificationMidiRoute(false, false, false);
  if (!strcmp(argv[1], "usb-strums")) return stockQualificationMidiRoute(false, true, false);
  return 2;
}

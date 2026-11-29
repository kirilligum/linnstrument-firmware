/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongInspectInit(DsSongInspectTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsSongInspectActive(DsSongInspectStatus status) {
  return status >= DS_INSPECT_HEADER && status <= DS_INSPECT_VALIDATE;
}

static uint32_t dsSongInspectImageCrc(const DsSongSettingsImage& image) {
  uint32_t crc = 0xffffffffu;
  crc = dsStoreCrc(crc, image.pattern, sizeof(image.pattern));
  crc = dsStoreCrc(crc, image.masks, sizeof(image.masks));
  crc = dsStoreCrc(crc, image.core, sizeof(image.core));
  crc = dsStoreCrc(crc, image.midi, sizeof(image.midi));
  crc = dsStoreCrc(crc, image.cv, sizeof(image.cv));
  crc = dsStoreCrc(crc, image.generator, sizeof(image.generator));
  crc = dsStoreCrc(crc, image.lfo, sizeof(image.lfo));
  crc = dsStoreCrc(crc, image.virtualCv, sizeof(image.virtualCv));
  crc = dsStoreCrc(crc, image.native, sizeof(image.native));
  return ~crc;
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
boolean dsSongProofMatches(const DsSongInspectTask& inspection) {
  return inspection.status == DS_INSPECT_DONE && inspection.image && inspection.image->valid &&
    !inspection.image->inUse && inspection.scratch && inspection.lease && inspection.lease->active &&
    !inspection.lease->inUse && inspection.lease->snapshot && !inspection.lease->offset &&
    inspection.lease->length == DS_SONG_SOURCE_BYTES && inspection.lease->snapshotLength == DS_SONG_SOURCE_BYTES &&
    inspection.lease->snapshot == inspection.proofSnapshot && inspection.lease->generation == inspection.proofGeneration &&
    inspection.lease->crc == inspection.proofCrc && inspection.lease->bank == inspection.proofBank &&
    dsSongInspectImageCrc(*inspection.image) == inspection.proofImageCrc;
}

static DsSongInspectStatus dsSongInspectFinish(DsSongInspectTask& task, DsSongInspectStatus status) {
  if (status == DS_INSPECT_DONE) task.proofImageCrc = dsSongInspectImageCrc(*task.image);
  task.image->valid = status == DS_INSPECT_DONE;
  task.image->inUse = false;
  task.lease->inUse = false;
  task.status = status;
  return status;
}

// The caller retains the stopped engine, its descriptor dependencies, the
// immutable pinned snapshot, image and scratch until a terminal state. This
// validates only the provisional DST5 subset; it never changes the live song.
boolean dsSongInspectBegin(DsSongInspectTask& task, DsSnapshotSliceLease& lease, DsEngine& engine,
                           DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if (dsSongInspectActive(task.status) || !lease.active || lease.inUse || !lease.snapshot || image.inUse ||
      lease.offset || lease.length != DS_SONG_SOURCE_BYTES || lease.snapshotLength != DS_SONG_SOURCE_BYTES ||
      engine.runtime.lattice.enabled || engine.runtime.lattice.pulsing || engine.runtime.fault ||
      engine.runtime.notes.panic || (engine.asyncEngine && engine.asyncEngine->runtime.continuation.active)) return false;
  const void* objects[] = {&task, &lease, &engine, &image, &scratch, lease.snapshot,
    engine.generator, engine.generator ? engine.generator->song : NULL, engine.virtualCv, engine.asyncEngine, engine.virtualNotes};
  const size_t sizes[] = {sizeof(task), sizeof(lease), sizeof(engine), sizeof(image), sizeof(scratch), sizeof(*lease.snapshot),
    sizeof(DsGeneratorEvent), sizeof(DsGeneratorSong), sizeof(DsVirtualCvBank), sizeof(DsAsyncEngine), sizeof(DsMidiNotes)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    for (byte j = i + 1; j < sizeof(objects) / sizeof(objects[0]); ++j)
      if (objects[i] && objects[j] && dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  if (!dsSnapshotSliceLeaseRead(&lease, 0, NULL, 0)) return false;
  task.lease = &lease;
  task.engine = &engine;
  task.image = &image;
  task.scratch = &scratch;
  task.proofSnapshot = lease.snapshot;
  task.proofGeneration = lease.generation;
  task.proofCrc = lease.crc;
  task.proofBank = lease.bank;
  task.cursor = task.sectionCursor = task.section = 0;
  task.crc = task.eventCrc = task.chordCrc = 0xffffffffu;
  task.unsupported = false;
  task.generatorAvailable = engine.generator && engine.generator->bound && engine.generator->song;
  image.valid = false;
  image.inUse = true;
  lease.inUse = true;
  task.status = DS_INSPECT_HEADER;
  return true;
}

boolean dsSongInspectCancel(DsSongInspectTask& task) {
  if (!dsSongInspectActive(task.status)) return false;
  dsSongInspectFinish(task, DS_INSPECT_CANCELLED);
  return true;
}

static byte* dsSongSettingsSection(DsSongSettingsImage& image, byte section, uint16_t& size) {
  switch (section) {
    case 0: size = sizeof(image.pattern); return image.pattern;
    case 1: size = sizeof(image.masks); return image.masks;
    case 2: size = sizeof(image.core); return image.core;
    case 3: size = sizeof(image.midi); return image.midi;
    case 4: size = sizeof(image.cv); return image.cv;
    case 5: size = sizeof(image.generator); return image.generator;
    case 6: size = sizeof(image.lfo); return image.lfo;
    case 7: size = sizeof(image.virtualCv); return image.virtualCv;
    case 8: size = sizeof(image.native); return image.native;
    default: size = 0; return NULL;
  }
}

static boolean dsSongInspectRead(DsSongInspectTask& task, uint32_t offset, uint16_t length) {
  if (!dsSnapshotSliceLeaseRead(task.lease, offset, task.buffer, length)) {
    if (task.lease->status != DS_CANONICAL_WAIT) dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
    return false;
  }
  task.crc = dsStoreCrc(task.crc, task.buffer, length);
  if (task.status == DS_INSPECT_EVENTS) task.eventCrc = dsStoreCrc(task.eventCrc, task.buffer, length);
  else if (task.status == DS_INSPECT_CHORDS) task.chordCrc = dsStoreCrc(task.chordCrc, task.buffer, length);
  return true;
}

boolean dsSongSettingsValid(DsEngine& engine, const DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  DsCvSourceSettings cv;
  DsMidiHarmonizerSettings midi;
  DsGeneratorSettings generator;
  DsNativeSettings native;
  if (!dsPatternBankDecode(scratch.pattern, image.pattern, sizeof(image.pattern)) ||
      !dsMaskBankValidate(image.masks, sizeof(image.masks)) ||
      !dsCoreSettingsDecode(engine, scratch.core, image.core, sizeof(image.core)) ||
      !dsCvSourceSettingsDecode(cv, image.cv, sizeof(image.cv)) ||
      !dsCvSourceSettingsCompatible(cv, scratch.core) ||
      !dsMidiHarmonizerSettingsDecode(midi, image.midi, sizeof(image.midi)) ||
      !dsNativeSettingsDecode(native, image.native, sizeof(image.native)) || !dsNativeSettingsMatchMidi(native, midi) ||
      !dsGeneratorSettingsDecode(generator, image.generator, sizeof(image.generator)) ||
      native.selectedTrack != generator.selectedTrack) return false;
  return dsLfoConfigDecode(scratch.modulation.lfo, image.lfo, sizeof(image.lfo)) &&
    dsVirtualConfigDecode(scratch.modulation.virtualCv, image.virtualCv, sizeof(image.virtualCv)) &&
    dsModulationConfigsCompatible(scratch.modulation.lfo, scratch.modulation.virtualCv);
}

// Each service call reads at most 64 bytes or validates the bounded settings.
DsSongInspectStatus dsSongInspectService(DsSongInspectTask& task) {
  if (!dsSongInspectActive(task.status) || !task.lease || !task.engine || !task.image || !task.scratch) return task.status;
  if (task.status == DS_INSPECT_HEADER) {
    if (!dsSongInspectRead(task, 0, DS_SONG_SOURCE_HEADER_BYTES)) return task.status;
    // Earlier schemas cannot be replayed safely by this decoder.
    if (!memcmp(task.buffer, "DST3", 4) || !memcmp(task.buffer, "DST4", 4))
      return dsSongInspectFinish(task, DS_INSPECT_UNSUPPORTED);
    if (memcmp(task.buffer, "DST5", 4) || dsStoreGet32(task.buffer + 4) != DS_SONG_SOURCE_BYTES ||
        dsStoreGet32(task.buffer + 8) != DS_EVENT_STORE_BYTES || dsStoreGet32(task.buffer + 12) != DS_CHORD_STORE_BYTES ||
        dsStoreGet32(task.buffer + 16) != DS_SONG_SOURCE_BYTES - DS_SONG_SOURCE_HEADER_BYTES - DS_EVENT_STORE_BYTES - DS_CHORD_STORE_BYTES ||
        dsStoreGet32(task.buffer + 20)) return dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
    task.cursor = 0;
    task.status = DS_INSPECT_EVENTS;
  }
  else if (task.status == DS_INSPECT_EVENTS) {
    const uint16_t count = 2 * DS_EVENT_STORE_RECORD_SIZE;
    if (!dsSongInspectRead(task, DS_SONG_SOURCE_HEADER_BYTES + task.cursor, count)) return task.status;
    for (byte i = 0; i < 2; ++i) {
      DsEventRecord event = {};
      DsEventRead result = dsEventStoreDecode(task.buffer + i * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE, event);
      if (result == DS_EVENT_CORRUPT) return dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
      if (result == DS_EVENT_READY) {
        DsEventDraftSpec spec = dsEventDraftTarget(*task.engine, event.target, task.generatorAvailable);
        if (spec.kind == DS_EVENT_DRAFT_UNAVAILABLE) task.unsupported = true;
        else if (!dsEventDraftValidate(*task.engine, event, task.generatorAvailable)) return dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
      }
    }
    task.cursor += count;
    if (task.cursor == DS_EVENT_STORE_BYTES) { task.cursor = 0; task.status = DS_INSPECT_CHORDS; }
  }
  else if (task.status == DS_INSPECT_CHORDS) {
    if (!dsSongInspectRead(task, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + task.cursor, 64)) return task.status;
    for (byte i = 0; i < 64; i += DS_CHORD_STORE_RECORD_SIZE) {
      byte name;
      uint32_t intervals;
      if (dsChordStoreDecode(task.buffer + i, DS_CHORD_STORE_RECORD_SIZE, name, intervals) == DS_CUSTOM_CORRUPT)
        return dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
    }
    task.cursor += 64;
    if (task.cursor == DS_CHORD_STORE_BYTES) { task.cursor = 0; task.status = DS_INSPECT_SETTINGS; }
  }
  else if (task.status == DS_INSPECT_SETTINGS) {
    uint16_t size;
    byte* section = dsSongSettingsSection(*task.image, task.section, size);
    if (!section || task.sectionCursor >= size) return dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
    uint16_t count = size - task.sectionCursor;
    if (count > sizeof(task.buffer)) count = sizeof(task.buffer);
    if (!dsSongInspectRead(task, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + DS_CHORD_STORE_BYTES + task.cursor, count)) return task.status;
    memcpy(section + task.sectionCursor, task.buffer, count);
    task.cursor += count;
    task.sectionCursor += count;
    if (task.sectionCursor == size) {
      task.sectionCursor = 0;
      if (++task.section == 9) task.status = DS_INSPECT_VALIDATE;
    }
  }
  else if (task.status == DS_INSPECT_VALIDATE) {
    if (~task.crc != task.lease->crc || !dsSongSettingsValid(*task.engine, *task.image, *task.scratch))
      return dsSongInspectFinish(task, DS_INSPECT_CORRUPT);
    if (task.unsupported) return dsSongInspectFinish(task, DS_INSPECT_UNSUPPORTED);
    task.image->eventLease = NULL;
    return dsSongInspectFinish(task, DS_INSPECT_DONE);
  }
  return task.status;
}

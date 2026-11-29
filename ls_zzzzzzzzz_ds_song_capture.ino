/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongSettingsImageInit(DsSongSettingsImage& image) { memset(&image, 0, sizeof(image)); }

// The caller has excluded edits and checked that these objects do not overlap.
// The image remains invalid until it is bound to a verified event lease.
static boolean dsSongSettingsEncodeBlocks(DsEngine& engine, DsSongSettingsImage& image,
                                          DsSongSettingsScratch& scratch) {
  if (image.inUse) return false;
  image.valid = false;
  if (!engine.generator || !engine.generator->song || !engine.virtualCv ||
      engine.virtualCv->owner != &engine) return false;
  if (!dsPatternBankCapture(engine, scratch.pattern) ||
      !dsPatternBankEncode(scratch.pattern, image.pattern, sizeof(image.pattern)) ||
      !dsMaskBankEncode(engine, image.masks, sizeof(image.masks)) ||
      !dsCoreSettingsCapture(engine, scratch.core)) return false;
  DsCvSourceSettings cv;
  if (!dsCvSourceSettingsCapture(engine, cv) || !dsCvSourceSettingsCompatible(cv, scratch.core) ||
      !dsCvSourceSettingsEncode(cv, image.cv, sizeof(image.cv)) ||
      !dsCoreSettingsEncode(engine, scratch.core, image.core, sizeof(image.core))) return false;
  DsMidiHarmonizerSettings midi;
  DsGeneratorSettings generator;
  DsNativeSettings native;
  if (!dsMidiHarmonizerSettingsCapture(engine, midi) ||
      !dsMidiHarmonizerSettingsEncode(midi, image.midi, sizeof(image.midi)) ||
      !dsNativeSettingsCapture(engine, native) || !dsNativeSettingsMatchMidi(native, midi) ||
      !dsNativeSettingsEncode(native, image.native, sizeof(image.native)) ||
      !dsGeneratorSettingsCapture(engine, generator) ||
      !dsGeneratorSettingsEncode(generator, image.generator, sizeof(image.generator))) return false;
  if (!dsLfoConfigCapture(engine, scratch.modulation.lfo) ||
      !dsVirtualConfigCapture(*engine.virtualCv, scratch.modulation.virtualCv) ||
      !dsModulationConfigsCompatible(scratch.modulation.lfo, scratch.modulation.virtualCv) ||
      !dsLfoConfigEncode(scratch.modulation.lfo, image.lfo, sizeof(image.lfo)) ||
      !dsVirtualConfigEncode(scratch.modulation.virtualCv, image.virtualCv, sizeof(image.virtualCv))) return false;
  return true;
}

// Capture a provisional group of song blocks under caller-owned edit exclusion.
// The event lease remains pinned for the eventual whole-song save. Failure
// marks the image invalid; it never applies settings or modifies the engine.
// Pattern and event metadata must describe the same committed arranger.
boolean dsSongSettingsCapture(DsEngine& engine, DsSongEventLease& lease,
                              DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &image, sizeof(image)) ||
      dsStoreOverlaps(&engine, sizeof(engine), &scratch, sizeof(scratch)) ||
      dsStoreOverlaps(&image, sizeof(image), &scratch, sizeof(scratch)) ||
      dsStoreOverlaps(&lease, sizeof(lease), &image, sizeof(image)) ||
      dsStoreOverlaps(&lease, sizeof(lease), &scratch, sizeof(scratch)) ||
      (lease.metadata && (dsStoreOverlaps(lease.metadata, sizeof(*lease.metadata), &image, sizeof(image)) ||
                          dsStoreOverlaps(lease.metadata, sizeof(*lease.metadata), &scratch, sizeof(scratch)))) ||
      (lease.reader.backing.snapshot &&
        (dsStoreOverlaps(lease.reader.backing.snapshot, sizeof(*lease.reader.backing.snapshot), &image, sizeof(image)) ||
         dsStoreOverlaps(lease.reader.backing.snapshot, sizeof(*lease.reader.backing.snapshot), &scratch, sizeof(scratch)))) ||
      (engine.generator && (dsStoreOverlaps(engine.generator, sizeof(*engine.generator), &image, sizeof(image)) ||
                            dsStoreOverlaps(engine.generator, sizeof(*engine.generator), &scratch, sizeof(scratch)) ||
        (engine.generator->song && (dsStoreOverlaps(engine.generator->song, sizeof(*engine.generator->song), &image, sizeof(image)) ||
                                    dsStoreOverlaps(engine.generator->song, sizeof(*engine.generator->song), &scratch, sizeof(scratch)))))) ||
      (engine.virtualCv && (dsStoreOverlaps(engine.virtualCv, sizeof(*engine.virtualCv), &image, sizeof(image)) ||
                            dsStoreOverlaps(engine.virtualCv, sizeof(*engine.virtualCv), &scratch, sizeof(scratch)))) ||
      (engine.virtualNotes && (dsStoreOverlaps(engine.virtualNotes, sizeof(*engine.virtualNotes), &image, sizeof(image)) ||
                               dsStoreOverlaps(engine.virtualNotes, sizeof(*engine.virtualNotes), &scratch, sizeof(scratch)))) ||
      (engine.asyncEngine && (dsStoreOverlaps(engine.asyncEngine, sizeof(*engine.asyncEngine), &image, sizeof(image)) ||
                              dsStoreOverlaps(engine.asyncEngine, sizeof(*engine.asyncEngine), &scratch, sizeof(scratch))))) return false;
  if (image.inUse) return false;
  image.valid = false;
  if (!lease.active || !dsSongEventLeaseRead(&lease, 0, NULL, 0) ||
      dsEventSnapshotReaderStatus(lease.reader.backing) != DS_EVENT_READY ||
      memcmp(engine.arranger.raw, lease.arranger, sizeof(lease.arranger)) ||
      engine.runtime.lattice.pulsing || engine.runtime.fault || engine.runtime.notes.panic || engine.randomOwner ||
      (engine.asyncEngine && engine.asyncEngine->runtime.continuation.active) ||
      !engine.generator || !engine.generator->song || !engine.virtualCv || engine.virtualCv->owner != &engine) return false;
  if (!dsSongSettingsEncodeBlocks(engine, image, scratch)) return false;
  image.eventLease = &lease;
  image.eventGeneration = lease.generation;
  image.eventCrc = lease.crc;
  image.eventBank = lease.bank;
  image.backingGeneration = lease.reader.backing.generation;
  image.backingCrc = lease.reader.backing.snapshot->latestCrc;
  image.backingBank = lease.reader.backing.bank;
  image.valid = true;
  return true;
}

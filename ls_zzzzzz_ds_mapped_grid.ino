/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsMappedEventGridInit(DsMappedEventGrid& grid) { memset(&grid, 0, sizeof(grid)); }

boolean dsMappedEventGridAttach(DsMappedEventGrid& grid, DsMode& mode) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.mappedPhase || !mode.mappedEvent || mode.mappedEventGrid ||
      grid.mode || grid.status != DS_MAPPED_GRID_IDLE ||
      (!dsWorkspaceOutsideArena(&grid, sizeof(grid)) && !dsWorkspaceEventObject(mode, &grid, sizeof(grid)))) return false;
  grid.mode = &mode;
  mode.mappedEventGrid = &grid;
  return true;
}

static boolean dsMappedEventGridRelease(DsMappedEventGrid& grid) {
  boolean ok = true;
  if (grid.reader.backing.snapshot && !dsMappedEventReaderUnbind(grid.reader)) ok = false;
  if (grid.metadataPinned) {
    if (!grid.metadata || !grid.metadata->pins) ok = false;
    else --grid.metadata->pins;
    grid.metadataPinned = false;
  }
  return ok;
}

boolean dsMappedEventGridBegin(DsMappedEventGrid& grid, DsMode& mode, byte segment) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.mappedPhase || !mode.mappedEvent ||
      mode.liveShiftServicing || dsModeArrangerShiftBusy(mode) ||
      (!dsWorkspaceOutsideArena(&grid, sizeof(grid)) && !dsWorkspaceEventObject(mode, &grid, sizeof(grid))) || (grid.mode && grid.mode != &mode) ||
      (mode.mappedEventGrid && mode.mappedEventGrid != &grid) || grid.status == DS_MAPPED_GRID_SCANNING ||
      segment < 1 || segment > 64) return false;
  DsMappedEventPhase& phase = *mode.mappedPhase;
  if (!phase.metadata || !phase.backing || !phase.manifest || phase.publishBarrier ||
      phase.metadata->status != DS_SNAPSHOT_READY || phase.metadata->pins == 255 ||
      !dsMappedManifestMatches(*phase.manifest, *phase.backing)) return false;
  ++phase.metadata->pins;
  dsMappedEventReaderInit(grid.reader);
  if (!dsMappedEventReaderBind(grid.reader, *phase.backing, phase.manifest->eventOffset, phase.manifest->map)) {
    --phase.metadata->pins;
    return false;
  }
  grid.mode = &mode;
  grid.metadata = phase.metadata;
  grid.metadataPinned = true;
  grid.generation = phase.metadata->latestGeneration;
  grid.crc = phase.metadata->latestCrc;
  grid.bank = phase.metadata->latestBank;
  grid.segment = segment;
  grid.cursor = 0;
  memset(grid.candidate, 0, sizeof(grid.candidate));
  grid.status = DS_MAPPED_GRID_SCANNING;
  mode.mappedEventGrid = &grid;
  return true;
}

void dsMappedEventGridService(DsMappedEventGrid& grid) {
  if (grid.status != DS_MAPPED_GRID_SCANNING || !grid.mode || grid.mode->mappedEventGrid != &grid) return;
  byte step = grid.cursor / 15 + 1;
  byte lane = grid.cursor % 15 + 1;
  DsEventRecord record = {};
  DsEventRead result = dsMappedEventReaderRead(&grid.reader, grid.segment, step, lane, record);
  if (result == DS_EVENT_BUSY) return;
  if (result != DS_EVENT_READY && result != DS_EVENT_ABSENT) {
    dsMappedEventGridRelease(grid);
    grid.status = DS_MAPPED_GRID_FAILED;
    return;
  }
  if (result == DS_EVENT_READY) grid.candidate[step - 1] |= 1u << (lane - 1);
  if (++grid.cursor == 240) {
    if (!dsMappedEventGridRelease(grid)) { grid.status = DS_MAPPED_GRID_FAILED; return; }
    memcpy(grid.slots, grid.candidate, sizeof(grid.slots));
    grid.status = DS_MAPPED_GRID_READY;
  }
}

boolean dsMappedEventGridFresh(const DsMappedEventGrid& grid) {
  return grid.status == DS_MAPPED_GRID_READY && grid.mode && grid.mode->mappedEventGrid == &grid &&
    grid.metadata && dsSnapshotReadable(*grid.metadata) && grid.metadata->latestBank == grid.bank &&
    grid.metadata->latestGeneration == grid.generation && grid.metadata->latestCrc == grid.crc;
}

boolean dsMappedEventGridPause(DsMappedEventGrid& grid) {
  if (!grid.mode || grid.mode->mappedEventGrid != &grid) return false;
  if (!dsMappedEventGridRelease(grid)) return false;
  grid.status = DS_MAPPED_GRID_IDLE;
  return true;
}

boolean dsMappedEventGridClose(DsMappedEventGrid& grid) {
  if (!grid.mode || grid.mode->mappedEventGrid != &grid) return false;
  if (!dsMappedEventGridRelease(grid)) return false;
  grid.mode->mappedEventGrid = NULL;
  grid.mode = NULL;
  grid.metadata = NULL;
  grid.active = false;
  grid.closeAfterSave = false;
  grid.status = DS_MAPPED_GRID_IDLE;
  return true;
}

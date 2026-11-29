/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_MODE_H
#define LS_DS_MODE_H
#include <stddef.h>

enum DsModePhase { DS_MODE_INACTIVE, DS_MODE_ENTERING, DS_MODE_ACTIVE, DS_MODE_LEAVING, DS_MODE_FAULT,
  DS_MODE_CANCEL_ENTER, DS_MODE_RESTORE_READY };
enum DsOrdinaryCleanupPhase { DS_ORDINARY_CLEANUP_IDLE, DS_ORDINARY_CLEANUP_RUNNING,
  DS_ORDINARY_CLEANUP_DONE };
struct DsOrdinaryCleanup {
  DsOrdinaryCleanupPhase phase;
  uint16_t cursor;
};
void dsOrdinaryCleanupInit(DsOrdinaryCleanup& cleanup);
// No ordinary note producer or mapping consumer may run until cleanup ends.
bool dsOrdinaryCleanupBegin(DsOrdinaryCleanup& cleanup, bool ordinaryStopped);
bool dsOrdinaryCleanupService(DsOrdinaryCleanup& cleanup, uint16_t budget);

enum DsSequencerCleanupPhase { DS_SEQ_CLEANUP_IDLE, DS_SEQ_CLEANUP_RUNNING, DS_SEQ_CLEANUP_DONE };
struct DsSequencerCleanup {
  DsSequencerCleanupPhase phase;
  uint16_t cursor;
  uint8_t enabledMask;
  uint8_t runningMask;
};
void dsSequencerCleanupInit(DsSequencerCleanup& cleanup);
bool dsSequencerCleanupBegin(DsSequencerCleanup& cleanup);
bool dsSequencerCleanupService(DsSequencerCleanup& cleanup, uint16_t budget);
bool dsSequencerCleanupRestore(DsSequencerCleanup& cleanup);

struct DsLiveArrangerShift;
struct DsLiveChordRotation;
struct DsChordEditor;
struct DsSnapshot;
struct DsMappedShift;
struct DsMappedEventPhase;
struct DsMappedEventEdit;
struct DsMappedEventEditor;
struct DsMappedEventGrid;
struct DsMaskBankTransfer;
struct DsModeOwner;
struct DsStockProduct;
struct DsStockSongRecords;
struct DsPanelScratch;
struct DsBlankFinishTask;
struct DsStorageBootTask;
struct DsMode {
  DsModePhase phase;
  DsEngine* engine;
  DsGridState* grid;
  DsPanelState* panel;
  DsPanelDeferredSession* deferredPanel;
  DsAsyncEngine* asyncEngine;
  DsStockSongRecords* stockRecords;
  DsLiveArrangerShift* liveShift;
  DsLiveChordRotation* liveChord;
  DsChordEditor* chordEditor;
  DsMappedShift* mappedShift;
  DsMappedEventPhase* mappedPhase;
  DsMappedEventEdit* mappedEvent;
  DsMappedEventEditor* mappedEditor;
  DsMappedEventGrid* mappedEventGrid;
  DsMaskBankTransfer* maskTransfer;
  DsBlankFinishTask* storageFence;
  DsStorageBootTask* storageBoot;
  DsSnapshot* maskStore;
  DsSnapshot* chordStore;
  DsSnapshot* shiftStore;
  uint32_t chordPatternOffset, chordDataOffset;
  uint32_t shiftArrangerOffset, shiftEventOffset;
  DsPanelResult rotationFeedback;
  uint8_t rotationFeedbackColumn, rotationFeedbackRow;
  uint32_t liveShiftLastService;
  uint16_t copyQueue[128];
  uint16_t maskBaseline[9][8];
  uint8_t maskPresetBaseline[9][8];
  uint8_t copyQueueHead, copyQueueCount, copySource;
  bool copyQueueFailed;
  bool faultExitConfirm;
  bool liveShiftServicing;
  bool directGeneratorPending;
  bool directGeneratorReset;
  bool directGeneratorMidiStopped;
  bool directGeneratorQueued;
  uint8_t directGeneratorTarget;
  bool midiStopPending;
  bool midiTransportStarted;
  bool midiTransportActive;
  bool midiResumePending;
  // Also marks an ordered start from stopped while its sync is pending.
  bool surfaceStartFromPause;
  bool transportResetReady;
  bool transportStartAfterReset;
  bool midiInputSelected;
  bool midiTimelineServicing;
  // Owned for the full mode lifetime; not selected until the owner installs it.
  DsMidiClockInput midiInputClock;
  DsMidiTransportQueue midiInputQueue;
  uint16_t stockStripPositions[9];
  DsMidiTransportDriver midiInputDriver;
  DsOrdinaryCleanup ordinaryCleanup;
  DsSequencerCleanup sequencerCleanup;
};
bool dsStockFileSurfaceAttached(const DsMode& mode);
bool dsStockFileSurfaceBusy(const DsMode& mode);
bool dsStockFileSongLocked(const DsMode& mode);
bool dsStockFileSurfaceDetach(DsMode& mode);
void dsSurfaceRebaseStoppedClock(DsEngine& engine, uint32_t now);
bool dsModeCancelEntry(DsMode& mode);
bool dsStockProductBoot();
bool dsStockProductTransitioning();
void dsStockProductService();
bool dsModeBeginMidiInputCapture(DsMode& mode, uint32_t now,
                                DsMidiTransportCommandCallback command, void* context);
bool dsModeEndMidiInputCapture(DsMode& mode);
bool dsModeRecoverMidiInputCapture(DsMode& mode, bool discardQueuedEvents);
bool dsModeAttachMidiInputClock(DsMode& mode);
DsAsyncMidiClockResult dsModeResolveMidiInputLoss(DsMode& mode, uint32_t now);
DsMidiTransportService dsModeServiceMidiInputCapture(DsMode& mode, uint8_t budget);
enum DsModeMidiTimelineResult { DS_MODE_MIDI_TIMELINE_READY, DS_MODE_MIDI_TIMELINE_WAIT,
  DS_MODE_MIDI_TIMELINE_LOST, DS_MODE_MIDI_TIMELINE_FAULT, DS_MODE_MIDI_TIMELINE_INVALID };
DsModeMidiTimelineResult dsModeServiceMidiInputTimeline(DsMode& mode, uint32_t now,
                                                        uint32_t& previous, uint8_t stageBudget);
bool dsSurfaceMidiInputSelected();
bool dsSurfaceCaptureMidiTransport(uint8_t kind, uint16_t data, uint32_t now);

// Both this coordinator and DsMode must outlive either member of the arena.
enum DsWorkspaceTransferPhase { DS_TRANSFER_IDLE, DS_TRANSFER_INITIALIZING,
  DS_TRANSFER_READY, DS_TRANSFER_RESTORING, DS_TRANSFER_RESTORED, DS_TRANSFER_ACTIVE };
struct DsWorkspaceTransfer {
  DsWorkspaceTransferPhase phase;
  uint16_t cursor;
  DsMode* mode;
};
enum DsSurfacePlayback { DS_SURFACE_STOPPED, DS_SURFACE_PLAYING,
  DS_SURFACE_STOP_REQUESTED, DS_SURFACE_STOPPING, DS_SURFACE_FAULT, DS_SURFACE_START_REQUESTED,
  DS_SURFACE_PAUSE_REQUESTED, DS_SURFACE_PAUSED, DS_SURFACE_RESET_REQUESTED };
struct DsModeSelector {
  void* context;
  bool (*available)(void*);
  bool (*request)(void*);
};
extern DsModeSelector dsModeSelector;
bool dsModeSelectorInstall(void* context, bool (*available)(void*), bool (*request)(void*));
bool dsModeSelectorRemove(void* context);
bool dsModeSelectorAvailable();
bool dsModeSelectorRequest();
bool dsWorkspaceOutsideArena(const void* object, size_t length);
bool dsWorkspaceEventObject(const DsMode& mode, const void* object, size_t length);
bool dsWorkspacePanelObject(const DsMode& mode, const void* object, size_t length);

// A binding owns the active union member and must be removed on mode exit.
bool dsSurfaceBind(DsMode& mode);
bool dsSurfaceOrderedShuffleAllowed(const DsMode& mode);
DsPanelResult dsSurfaceOrderedBackground(DsMode& mode, uint16_t target);
void dsSurfaceUnbind(DsMode& mode);
bool dsModeFreezeForSave(DsMode& mode);
bool dsModeFreezeForCheckpoint(DsMode& mode);
bool dsModeBeginStorageFence(DsMode& mode, DsBlankFinishTask& task);
bool dsModeBeginQueuedStorageFence(DsMode& mode, DsBlankFinishTask& task);
bool dsModeEndStorageFence(DsMode& mode, DsBlankFinishTask& task);
bool dsModeStoragePending(const DsMode& mode);
bool dsModeAttachDeferredPanel(DsMode& mode, DsPanelDeferredSession& session);
bool dsModeDetachDeferredPanel(DsMode& mode, DsPanelDeferredSession& session);
bool dsModeOwnerAttachDeferredScratch(DsModeOwner& owner, DsPanelScratch& scratch, DsPanelDeferredSession& session);
bool dsModeOwnerReleaseDeferredScratch(DsModeOwner& owner);
bool dsModeOwnerConfigureDeferredScratch(DsModeOwner& owner, DsPanelScratch& scratch, DsPanelDeferredSession& session);
bool dsModeOwnerConfigureArenaDeferredScratch(DsModeOwner& owner);
bool dsModeOwnerConfigureEventEditor(DsModeOwner& owner, DsMappedShift& shift,
                                     DsMappedEventEdit& edit, DsMappedEventGrid& grid);
bool dsModeOwnerConfigureArenaEventEditor(DsModeOwner& owner);
bool dsModeOwnerRequestCheckpoint(DsModeOwner& owner);
bool dsModeOwnerRetryBackground(DsModeOwner& owner, bool producersStopped);
bool dsModeOwnerPrepareBackgroundRecovery(DsModeOwner& owner, bool producersStopped);
bool dsSurfaceActive();
bool dsEngineMidiInput(DsEngine& engine, uint8_t note, uint8_t velocity);
bool dsSurfaceOwns(uint8_t column, uint8_t row);
void dsSurfaceDown();
void dsSurfaceMove();
void dsSurfaceRelease();
struct DsTouchEvent;
bool dsStockCaptureTouch(const DsTouchEvent& touch);
// Snapshot dispatch accepts previously captured scan values. The optional
// nine strip positions must reflect the same ordered touch history; NULL uses
// live cells and is suitable only for immediate dispatch. A physical down
// capture must clear the original sensor cell's musical data at capture time.
void dsSurfaceDownSnapshot(const DsTouchEvent& touch);
void dsSurfaceMoveSnapshot(const DsTouchEvent& touch);
void dsSurfaceReleaseSnapshot(const DsTouchEvent& touch, const uint16_t* stripPositions);
struct DsTouchQueue;
// Capture from the current scan cell. The caller applies display and mode
// eligibility checks and filters move events to the strip. A failed capture
// must fault the mode, stop outputs and clean up the queue; no physical scanner
// binding exists yet.
bool dsSurfaceCaptureTouch(DsTouchQueue& queue, uint8_t kind, uint32_t nowMicros, uint32_t nowMillis);
void dsSurfaceService(uint32_t now);
bool dsSurfaceRuntimeBusy();
bool dsModeAttachLiveShift(DsMode& mode, DsLiveArrangerShift& task);
bool dsModeAttachLiveChord(DsMode& mode, DsLiveChordRotation& task);
bool dsModeAttachMappedShift(DsMode& mode, DsMappedShift& task, DsMappedEventPhase& phase);
bool dsModeAttachMappedEventEdit(DsMode& mode, DsMappedEventEdit& task);
bool dsModeAttachMaskStore(DsMode& mode, DsMaskBankTransfer& task, DsSnapshot& snapshot);
bool dsModeMaskLoadBusy(const DsMode& mode);
bool dsModeMaskTransferBusy(const DsMode& mode);
bool dsModeMasksDirty(const DsMode& mode);
DsPanelResult dsModeDiscardMaskEdits(DsMode& mode);
DsPanelResult dsModeRequestMaskTransfer(DsMode& mode, bool load);
bool dsMappedEventEditorClose(DsMappedEventEditor& editor, bool exiting);
void dsMappedEventEditorService(DsMappedEventEditor& editor);
bool dsMappedEventGridClose(DsMappedEventGrid& grid);
void dsMappedEventGridService(DsMappedEventGrid& grid);
bool dsMappedEventGridPause(DsMappedEventGrid& grid);
bool dsMappedEventGridBegin(DsMappedEventGrid& grid, DsMode& mode, uint8_t segment);
bool dsMappedEventGridAttach(DsMappedEventGrid& grid, DsMode& mode);
bool dsMappedEventGridFresh(const DsMappedEventGrid& grid);
bool dsMappedEventEditorOpen(DsMappedEventEditor& editor, DsMode& mode, uint8_t segment, uint8_t step, uint8_t lane);
bool dsMappedEventEditorSet(DsMappedEventEditor& editor, const DsEventRecord* event);
bool dsMappedEventEditorUndo(DsMappedEventEditor& editor);
DsPanelResult dsMappedEventEditorSave(DsMappedEventEditor& editor);
bool dsEventViewBegin(DsMode& mode, uint8_t segment);
void dsEventViewGridDown(DsMode& mode, uint8_t column, uint8_t row);
void dsEventViewGridUp(DsMode& mode, uint8_t column, uint8_t row);
DsPanelResult dsEventViewKey(DsMode& mode, DsPanelKey key);
DsPanelResult dsEventViewDelta(DsMode& mode, int16_t delta);
bool dsEventViewDescribe(DsMode& mode, DsPanelReadout& readout);
bool dsPanelTargetLabel(uint16_t target, char* output, size_t capacity);
void dsEventViewAfterService(DsMode& mode);
void dsEventViewPaint(DsMode& mode);
DsPanelResult dsModeRequestMappedEventEdit(DsMode& mode, uint8_t segment, uint8_t step, uint8_t lane,
                                          const DsEventRecord* event);
DsPanelResult dsModeRequestMappedSegmentCopy(DsMode& mode, uint8_t source, uint8_t destination, uint8_t pattern = 0);
bool dsModeArrangerShiftAvailable(const DsMode& mode);
bool dsModeArrangerShiftBusy(const DsMode& mode);
bool dsModeServiceLiveShift(DsMode& mode, uint32_t now);
bool dsModeDrainLiveShift(DsMode& mode);
bool dsModeReleaseFinishedEdit(DsMode& mode);
bool dsModeConfigureChordStorage(DsMode& mode, DsSnapshot& snapshot, uint32_t patternOffset, uint32_t chordOffset);
DsPanelResult dsModeRequestCustomChord(DsMode& mode, uint8_t scale, uint8_t pattern,
                                       uint8_t degree, uint8_t step, uint8_t name, uint32_t intervals);
bool dsChordEditorBegin(DsMode& mode, uint8_t column, uint8_t row);
bool dsChordQuickBegin(DsMode& mode, uint8_t column, uint8_t row);
void dsChordQuickUnbind(DsMode& mode);
DsPanelResult dsChordQuickDelta(DsMode& mode, int16_t delta);
DsPanelResult dsChordQuickPropagate(DsMode& mode);
DsPanelResult dsChordQuickRestorePreload(DsMode& mode);
DsPanelResult dsModeRequestChordPropagationValue(DsMode& mode, uint8_t scale, uint8_t degree, uint8_t name, uint32_t intervals);
void dsChordQuickRelease(DsMode& mode, uint8_t column, uint8_t row);
DsCustomChordStatus dsChordQuickLookup(void* context, uint8_t scale, uint8_t pattern,
                                       uint8_t degree, uint8_t step, uint32_t& intervals);
bool dsChordEditorClose(DsMode& mode);
void dsChordEditorService(DsMode& mode);
void dsChordEditorGridDown(DsMode& mode, uint8_t column, uint8_t row);
DsPanelResult dsChordEditorDelta(DsMode& mode, int16_t delta);
DsPanelResult dsChordEditorAudition(DsMode& mode);
DsPanelResult dsChordEditorKey(DsMode& mode, DsPanelKey key);
bool dsChordEditorDescribe(DsMode& mode, DsPanelReadout& readout);
void dsChordEditorPaint(DsMode& mode);
DsPanelResult dsModeRequestChordRotation(DsMode& mode, int8_t delta, bool loop);
DsPanelResult dsModeRequestChordTranspose(DsMode& mode, int8_t delta);
bool dsModeConfigureArrangerStorage(DsMode& mode, DsSnapshot& snapshot, uint32_t arrangerOffset, uint32_t eventOffset);
DsPanelResult dsModeRequestArrangerShift(DsMode& mode, uint8_t segment, int8_t amount);
DsPanelResult dsModeRequestMappedArrangerPattern(DsMode& mode, uint8_t segment, uint8_t pattern);
bool dsSurfaceRequestStart(uint32_t now);
bool dsSurfaceRequestStop();
bool dsSurfaceRequestPause();
void dsSurfaceRuntimeService(uint32_t now);

#endif

/* Dreamsequence integration interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_RUNTIME_H
#define LS_DS_RUNTIME_H

#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
#define DS_EXPERIMENTAL_ORDERED_RUNTIME
#endif

struct DsRuntime {
  DsInternalClock clock;
  DsLattice lattice;
  DsMidiNotes notes;
  bool fault;
  bool outputBlocked;
  bool asyncOwned;
};

struct DsGenerationHarmonyScratch;
struct DsTimedClock;
struct DsAsyncRuntime;
struct DsSurfaceOrderedNotePin;
struct DsAsyncNoteBridge {
  DsAsyncRuntime* owner;
  void* context;
  bool (*begin)(void*);
  DsLatticeAsyncResult (*service)(void*);
  DsLatticeAsyncResult (*pump)(void*);
  bool (*quiescent)(void*);
  bool (*abort)(void*);
  bool stageActive, downstreamStarted, servicing, abortPending, abortStarted, abortComplete;
};
struct DsAsyncRuntime {
  DsRuntime* runtime;
  DsLatticeContinuation continuation;
  DsLatticeAsyncCallback callback;
  void (*cancel)(void*);
  void* context;
  DsMidiClockInput* midiClock;
  DsAsyncNoteBridge* noteBridge;
  bool servicing;
  bool cancelled;
  bool midiSyncLost;
  bool midiRestartRequired;
  bool timelineOwned;
  DsTimedClock* timelineClock;
  void* timelineDependent;
};

enum DsAsyncMidiClockResult { DS_ASYNC_MIDI_CLOCK_READY, DS_ASYNC_MIDI_CLOCK_LOST,
  DS_ASYNC_MIDI_CLOCK_ERROR, DS_ASYNC_MIDI_CLOCK_INVALID };
bool dsAsyncRuntimeAttachMidiClock(DsAsyncRuntime& task, DsMidiClockInput& clock);
bool dsAsyncRuntimeDetachMidiClock(DsAsyncRuntime& task, uint32_t now);
bool dsAsyncRuntimeAgeAfterMidiClockLoss(DsAsyncRuntime& task, uint32_t now);
bool dsAsyncRuntimeClearMidiClockLoss(DsAsyncRuntime& task, uint32_t now);
DsAsyncMidiClockResult dsAsyncRuntimeServiceMidiClock(DsAsyncRuntime& task, uint32_t now,
                                                      uint16_t pulseBudget, uint8_t stageBudget, uint16_t seekPulses = 0);

struct DsRuntimeDispatch {
  DsRuntime* runtime;
  DsLatticeCallback callback;
  void* context;
};

typedef uint8_t (*DsRandomDraw)(void*, uint8_t);
enum DsCustomChordStatus { DS_CUSTOM_DEFAULT, DS_CUSTOM_PRESENT, DS_CUSTOM_BUSY, DS_CUSTOM_CORRUPT };
enum DsChordAdvanceResult { DS_CHORD_ADVANCE_DONE, DS_CHORD_ADVANCE_BUSY, DS_CHORD_ADVANCE_ERROR };
typedef DsCustomChordStatus (*DsCustomChordLookup)(void*, uint8_t, uint8_t, uint8_t, uint8_t, uint32_t&);

struct DsEngineTrack {
  double dynamics;
  double accent;
  DsSeqTrack sequence;
  // The active pattern's history also holds the current transform values.
  DsSeqTransforms transforms;
  DsSeqPending pending;
  uint16_t duration;
  uint8_t durationIndex; // 0 follows the selected step division.
  uint8_t channel;
  uint8_t voice;
};

struct DsEngineChord {
  double dynamics;
  double ramp;
  uint8_t steps[4][16];
  uint8_t lengths[4];
  uint8_t activePattern;
  uint8_t queuedPattern;
  uint8_t position;
  uint8_t range;
  uint8_t maxNotes;
  uint8_t inversion;
  int8_t octave;
  uint8_t channel;
  uint8_t voice;
  uint8_t strumStyle;
  uint8_t strumLength;
  int8_t strumCurve;
  DsStrumScheduler strum;
  uint16_t duration;
  uint8_t durationIndex; // 0 follows the selected step division.
  bool muted;
  uint8_t pendingNotes[64];
  uint8_t pendingVelocities[64];
  uint8_t pendingCount;
  uint8_t pendingNext;
  uint8_t lastPattern;
  uint8_t lastStep;
  bool hasCurrentChord;
  uint8_t pendingChannel;
  uint8_t pendingVoice;
  uint8_t pendingDedupe;
  uint16_t pendingDuration;
};

// Stage copies every custom record, including absence and metadata, from the
// original source step to the destination for all scales and degrees. Until
// commit succeeds, readers must see the original data. A failed or busy
// operation must not expose staged changes; abort must discard or hide them,
// even if begin has not succeeded. Calls must be bounded and non-blocking.
enum DsChordEditResult { DS_CHORD_EDIT_READY, DS_CHORD_EDIT_BUSY, DS_CHORD_EDIT_ERROR };
typedef DsChordEditResult (*DsChordEditBegin)(void*, uint8_t);
typedef DsChordEditResult (*DsChordEditStage)(void*, uint8_t, uint8_t);
typedef DsChordEditResult (*DsChordEditCommit)(void*);
typedef void (*DsChordEditAbort)(void*);
struct DsChordEditStore {
  void* context;
  DsChordEditBegin begin;
  DsChordEditStage stage;
  DsChordEditCommit commit;
  DsChordEditAbort abort;
};
enum DsChordRotationStatus : uint8_t { DS_CHORD_ROTATION_IDLE, DS_CHORD_ROTATION_BEGIN,
  DS_CHORD_ROTATION_STAGE, DS_CHORD_ROTATION_COMMIT, DS_CHORD_ROTATION_DONE,
  DS_CHORD_ROTATION_FAILED };
struct DsChordRotation {
  DsChordEditStore store;
  uint8_t original[16];
  uint8_t rotated[16];
  uint8_t pattern;
  uint8_t patternLength;
  uint8_t length;
  uint8_t rotation;
  uint8_t next;
  DsChordRotationStatus status;
};

struct DsArranger {
  uint8_t raw[64];
  uint8_t padded[64];
  uint8_t length;
  uint8_t position;
  uint8_t queued;
  bool loop;
};

enum DsArrangerResult { DS_ARRANGER_STEP, DS_ARRANGER_END, DS_ARRANGER_INVALID };

struct DsEngine;
struct DsAsyncEngine;
struct DsVirtualClockBus;
const uint8_t DS_VOICE_SILENT = 18;
typedef bool (*DsArrangerEvents)(void*, DsEngine&, uint8_t, uint8_t, uint8_t);

struct DsEventRecord {
  double value;
  double minimum;
  double maximum;
  uint16_t target;
  uint8_t operation;
  uint8_t order;
  uint8_t probability;
  uint8_t flags;
};

enum DsEventRead { DS_EVENT_ABSENT, DS_EVENT_READY, DS_EVENT_BUSY, DS_EVENT_CORRUPT };
typedef DsEventRead (*DsEventReader)(void*, uint8_t, uint8_t, uint8_t, DsEventRecord&);
typedef bool (*DsEventApply)(void*, DsEngine&, const DsEventRecord&);

struct DsEventRunner {
  DsEventReader read;
  DsEventApply apply;
  DsRandomDraw randomDraw;
  void* context;
};

enum DsParamEventOp { DS_PARAM_SET, DS_PARAM_INCREMENT, DS_PARAM_WANDER, DS_PARAM_TRIGGER, DS_PARAM_RANDOM };
const uint8_t DS_EVENT_INVOKE = 5;
enum DsParamEventLimit { DS_PARAM_LIMIT_OFF, DS_PARAM_LIMIT_CLAMP, DS_PARAM_LIMIT_WRAP };
enum DsParamCall { DS_PARAM_READY, DS_PARAM_BUSY, DS_PARAM_ERROR };
typedef DsParamCall (*DsParamGet)(void*, uint16_t, bool, double&);
typedef DsParamCall (*DsParamSet)(void*, uint16_t, bool, double);
typedef DsParamCall (*DsParamDelta)(void*, uint16_t, double);
typedef DsParamCall (*DsParamDraw)(void*, uint8_t, uint8_t&);
struct DsParamEventOps {
  void* context;
  DsParamGet get;
  DsParamSet set;
  DsParamDelta delta;
  DsParamDraw draw;
};
enum DsParamEventStatus : uint8_t { DS_PARAM_EVENT_IDLE, DS_PARAM_EVENT_RUNNING,
  DS_PARAM_EVENT_DONE, DS_PARAM_EVENT_FAILED, DS_PARAM_EVENT_CANCELLED };
struct DsParamEventTask {
  DsParamEventOps ops;
  double value;
  double minimum;
  double maximum;
  uint32_t remaining[32];
  uint16_t target;
  uint8_t operation;
  uint8_t limit;
  uint8_t stage;
  uint8_t highest;
  bool raw;
  bool infinite;
  DsParamEventStatus status;
};

enum DsEventOperationResult { DS_EVENT_OP_ACCEPTED, DS_EVENT_OP_BUSY, DS_EVENT_OP_FAILED };
enum DsEventOperationProgress { DS_EVENT_OP_DONE, DS_EVENT_OP_PENDING, DS_EVENT_OP_ERROR };
typedef DsEventOperationResult (*DsEventOperationBegin)(void*, DsEngine&, const DsEventRecord&);
typedef DsEventOperationProgress (*DsEventOperationPoll)(void*, DsEngine&);
typedef void (*DsEventOperationCancel)(void*);
typedef DsEventOperationResult (*DsEventLease)(void*, DsEngine&, bool);
struct DsEventAsyncOps {
  void* context;
  DsEventReader read;
  DsRandomDraw draw;
  DsEventOperationBegin begin;
  DsEventOperationPoll poll;
  DsEventOperationCancel cancel;
  DsEventLease lease;
};
enum DsEventAsyncStatus : uint8_t { DS_EVENT_ASYNC_IDLE, DS_EVENT_ASYNC_RUNNING, DS_EVENT_ASYNC_DONE,
  DS_EVENT_ASYNC_FAILED, DS_EVENT_ASYNC_CANCELLED };
struct DsEventAsyncTask {
  DsEventAsyncOps ops;
  DsEngine* leaseEngine;
  DsEventRecord record;
  uint16_t present;
  uint8_t segment;
  uint8_t step;
  uint8_t order;
  uint8_t lane;
  uint8_t stage;
  DsEventAsyncStatus status;
};

// Flags are an in-memory parameter-event contract, not a serialized format.
const uint8_t DS_EVENT_PARAM_RAW = 1;
const uint8_t DS_EVENT_PARAM_LIMIT_MASK = 6;
struct DsEventParamAdapter {
  DsParamEventTask task;
  DsParamEventOps ops;
};

struct DsEngineNumberRef {
  uint8_t* unsignedValue;
  int8_t* signedValue;
  int16_t* wideValue;
  double* floatingValue;
  DsEngineTrack* transformTrack;
  uint8_t transformPattern;
  uint8_t transformKind; // 1 pattern rotation, 2 loop rotation, 3 shift.
  bool wrap;
  DsSprocket* sprocket;
  uint16_t* durationTicks;
  uint8_t* durationIndex;
  bool divisionTarget;
  int16_t minimum;
  int16_t maximum;
};

struct DsGeneratorEvent;

struct DsEngine {
  DsRuntime runtime;
  DsLfo lfos[4];
  DsModRoute routes[4];
  DsCcRoute ccRoutes[4];
  DsCcOutputState ccState[4];
  uint32_t serviceMicros;
  DsEngineTrack tracks[3];
  DsEngineChord chord;
  DsArranger arranger;
  double nextArrangerPosition;
  DsNoteMapContext harmony;
  uint16_t scaleMasks[9][8];
  uint8_t scaleMaskPresets[9][8];
  DsCvHarmonizer cvHarmonizer;
  DsCvPending cvPending;
  DsHarmonizerConfig midiHarmonizer;
  DsCvPending midiPending[8];
  uint8_t midiPendingHead, midiPendingCount, midiVoice, midiDurationIndex, midiInputPort;
  uint8_t midiEventValues[16][3]; // transient bank MSB, bank LSB, program values, 1..128
  int32_t cvCenter;
  int32_t cvAmplitude;
  uint8_t cvSource;
  uint8_t cvVoice;
  uint8_t cvDivisionIndex;
  uint8_t cvDurationIndex;
  uint8_t crowOutputMode[4]; // 1 Off, 2 CV, 3 Env, 4 Events, 5 Clock on output 4.
  DsRandomDraw randomDraw;
  void* randomContext;
  void* randomOwner;
  DsGeneratorEvent* generator;
  DsAsyncEngine* asyncEngine;
  DsVirtualCvBank* virtualCv;
  DsMidiNotes* virtualNotes;
  DsLatticeCallback otherCallback;
  void* otherContext;
  DsCustomChordLookup chordLookup;
  void* chordLookupContext;
  DsArrangerEvents arrangerEvents;
  void* arrangerEventsContext;
  bool arrangerEnabled;
  bool arrangementEnded;
  bool midiSongContinue;
  bool midiClockOutput;
  bool transportPauseRequested;
  bool transportPaused;
  bool transportSeeking;
  uint8_t selectedTrack;
  uint8_t dedupeTicks;
  uint8_t dedupeIndex;
  uint8_t meterNumerator;
  uint8_t meterDenominator;
};

// Prepared reset is experimental and is not a product transaction yet.
struct DsPreparedGeneratorReset {
  DsSeqCursor cursors[3];
  DsArranger arranger;
  DsNoteMapContext harmony;
  uint8_t chordPattern;
  bool ready;
};
DsParamCall dsGeneratorPrepareReset(DsEngine& engine, const DsGeneratorSession& session,
  const DsGeneratorEngineGuard& guard, DsPreparedGeneratorReset& result,
  bool (*ownerCheck)(void*), void* ownerContext);
// Private transaction scratch: the caller initializes scratch.harmony and
// scratch.arranger with the pinned originals. The check pins every reset input and
// is called before and after the chord lookup. On failure, discard the plan.
DsParamCall dsGeneratorPrepareResetPinned(DsEngine& engine, const DsGeneratorSession& session,
  const DsGeneratorEngineGuard& guard, DsPreparedGeneratorReset& scratch,
  bool (*snapshotCheck)(void*), void* snapshotContext);
// Caller retains exclusive engine and storage ownership without yielding or
// invoking callbacks between preparation, applying the staged song and commit.
DsParamCall dsGeneratorCommitPreparedReset(DsEngine& engine, const DsGeneratorSession& session,
  const DsGeneratorEngineGuard& guard, DsPreparedGeneratorReset& plan);

// Experimental cooperative generation. The caller owns this object, its engine,
// and the ordered commit point until completion or cancellation.
enum DsBackgroundGenerationResult { DS_BG_PENDING, DS_BG_READY, DS_BG_APPLIED,
  DS_BG_CONFLICT, DS_BG_FAILED, DS_BG_CANCELLED };
struct DsBackgroundGenerator {
  DsEngine* engine;
  DsGeneratorSong song;
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  DsBackgroundGenerationResult status;
  bool active, servicing;
};
bool dsBackgroundGeneratorBegin(DsBackgroundGenerator& task, DsEngine& engine,
  const DsGeneratorSong& defaults, DsGeneratorScope scope, uint16_t watchdog);
DsBackgroundGenerationResult dsBackgroundGeneratorService(DsBackgroundGenerator& task);
DsBackgroundGenerationResult dsBackgroundGeneratorCommit(DsBackgroundGenerator& task,
  uint32_t timestamp, uint16_t maxBacklog, bool (*guard)(void*), void* guardContext);
DsBackgroundGenerationResult dsBackgroundGeneratorCommitTransactionBorrowed(DsBackgroundGenerator& task,
  uint32_t timestamp, uint16_t maxBacklog, bool (*guard)(void*), void* guardContext,
  DsParamCall (*prepare)(void*), void* prepareContext, DsGenerationHarmonyScratch& scratch);
DsBackgroundGenerationResult dsBackgroundGeneratorCommitTransaction(DsBackgroundGenerator& task,
  uint32_t timestamp, uint16_t maxBacklog, bool (*guard)(void*), void* guardContext,
  DsParamCall (*prepare)(void*), void* prepareContext);
bool dsBackgroundGeneratorCancel(DsBackgroundGenerator& task);

// A bound experimental clock sink exclusively owns its MIDI CC route.
bool dsEngineClockCcReserved(const DsEngine& engine, uint8_t channel, uint8_t control);

// One-based indices in the pinned upstream events_lookup, not a disk format.
const uint16_t DS_TARGET_TONIC = 1;
const uint16_t DS_TARGET_SCALE = 2;
const uint16_t DS_TARGET_TEMPO = 3;
const uint16_t DS_TARGET_CROW_OUTPUT_1 = 4;
const uint16_t DS_TARGET_NEXT_ARRANGER = 10;
const uint16_t DS_TARGET_CHORD_ALGORITHM = 11;
const uint16_t DS_TARGET_SEQ_ALGORITHM = 12;
const uint16_t DS_TARGET_CHORD_MUTE = 18;
const uint16_t DS_TARGET_CHORD_VOICE = 19;
const uint16_t DS_TARGET_CROW_CLOCK_DIVISION = 8;
const uint16_t DS_TARGET_CROW_CLOCK_SWING = 9;
const uint16_t DS_TARGET_CHORD_LENGTH = 17;
const uint16_t DS_TARGET_CHORD_DIVISION = 16;
const uint16_t DS_TARGET_CHORD_CHANNEL = 20;
const uint16_t DS_TARGET_CHORD_OCTAVE = 21;
const uint16_t DS_TARGET_CHORD_RANGE = 22;
const uint16_t DS_TARGET_CHORD_NOTES = 23;
const uint16_t DS_TARGET_CHORD_INVERSION = 24;
const uint16_t DS_TARGET_CHORD_DURATION = 25;
const uint16_t DS_TARGET_CHORD_SWING = 26;
const uint16_t DS_TARGET_CHORD_DYNAMICS = 27;
const uint16_t DS_TARGET_CHORD_RAMP = 28;
const uint16_t DS_TARGET_CHORD_STRUM = 29;
const uint16_t DS_TARGET_CHORD_STRUM_LENGTH = 30;
const uint16_t DS_TARGET_CHORD_STRUM_CURVE = 31;
const uint16_t DS_TARGET_CHORD_GENERATE = 13;
const uint16_t DS_TARGET_SEQ_GENERATE = 14;
const uint16_t DS_TARGET_GENERATE = 15;
const uint16_t DS_TARGET_SEQ_MUTE_1 = 32;
const uint16_t DS_TARGET_SEQ_CHANNEL_1 = 34;
const uint16_t DS_TARGET_SEQ_GRID_1 = 35;
const uint16_t DS_TARGET_SEQ_POLYPHONY_1 = 36;
const uint16_t DS_TARGET_SEQ_START_ON_1 = 37;
const uint16_t DS_TARGET_SEQ_RESET_ON_1 = 38;
const uint16_t DS_TARGET_SEQ_CHANGE_1 = 39;
const uint16_t DS_TARGET_SEQ_PATTERN_1 = 40;
const uint16_t DS_TARGET_SEQ_LENGTH_1 = 41;
const uint16_t DS_TARGET_SEQ_START_1 = 42;
const uint16_t DS_TARGET_SEQ_RESET_1 = 43;
const uint16_t DS_TARGET_SEQ_DIVISION_1 = 44;
const uint16_t DS_TARGET_SEQ_ROTATE_1 = 45;
const uint16_t DS_TARGET_SEQ_LOOP_ROTATE_1 = 46;
const uint16_t DS_TARGET_SEQ_SHIFT_1 = 47;
const uint16_t DS_TARGET_SEQ_SHUFFLE_1 = 48;
const uint16_t DS_TARGET_SEQ_SHUFFLE_LOOP_1 = 49;
const uint16_t DS_TARGET_SEQ_NOTE_MAP_1 = 50;
const uint16_t DS_TARGET_SEQ_OCTAVE_1 = 51;
const uint16_t DS_TARGET_SEQ_DURATION_1 = 52;
const uint16_t DS_TARGET_SEQ_SWING_1 = 53;
const uint16_t DS_TARGET_SEQ_ACCENT_1 = 54;
const uint16_t DS_TARGET_SEQ_DYNAMICS_1 = 55;
const uint16_t DS_TARGET_SEQ_PROBABILITY_1 = 56;
const uint16_t DS_TARGET_CV_SWING = 121;
const uint16_t DS_TARGET_MIDI_VOICE = 107;
const uint16_t DS_TARGET_MIDI_CHANNEL = 108;
const uint16_t DS_TARGET_MIDI_PORT = 109;
const uint16_t DS_TARGET_MIDI_MAP = 110;
const uint16_t DS_TARGET_MIDI_OCTAVE = 111;
const uint16_t DS_TARGET_MIDI_DURATION = 112;
const uint16_t DS_TARGET_MIDI_DYNAMICS = 113;
// Native stable IDs for the single selected DIN/USB route, three per channel.
const uint16_t DS_TARGET_MIDI_EVENT_BASE = 256;
const uint16_t DS_TARGET_MIDI_EVENT_END = DS_TARGET_MIDI_EVENT_BASE + 16 * 3;
const uint16_t DS_TARGET_CV_VOICE = 114;
const uint16_t DS_TARGET_CV_CHANNEL = 115;
const uint16_t DS_TARGET_CV_DIVISION = 116;
const uint16_t DS_TARGET_CV_AUTO_REST = 117;
const uint16_t DS_TARGET_CV_MAP = 118;
const uint16_t DS_TARGET_CV_OCTAVE = 119;
const uint16_t DS_TARGET_CV_DURATION = 120;
const uint16_t DS_TARGET_CV_DYNAMICS = 122;
const uint16_t DS_TARGET_SEQ_STRIDE = 25;
// Native preferences, outside the pinned upstream event registry.
const uint16_t DS_TARGET_MIDI_CLOCK_OUTPUT = 240;
const uint16_t DS_TARGET_MIDI_CONTINUE_MODE = 241;
const uint16_t DS_TARGET_METER_NUMERATOR = 242;
const uint16_t DS_TARGET_METER_DENOMINATOR = 243;
const uint16_t DS_TARGET_DEDUPE = 244;

struct DsAsyncEngine {
  DsEngine* engine;
  DsVirtualClockBus* virtualClock;
  DsAsyncRuntime runtime;
  DsMidiClockOutput midiClock;
  DsEventAsyncTask events;
  DsEventAsyncOps eventOps;
  uint8_t eventBudget;
  uint8_t midiTransportPending;
  bool awaitingEvents;
  bool awaitingChord;
  bool chordSelectionPrepared;
  bool afterChordEvents;
  bool modeAttached;
  bool midiClockEnabled;
};

enum DsMidiTransportPending { DS_MIDI_TRANSPORT_NONE, DS_MIDI_TRANSPORT_START,
  DS_MIDI_TRANSPORT_SONG_CONTINUE };

struct DsEngineEventAdapter;
struct DsVirtualPulseSource;
struct DsGeneratorEvent {
  DsEngineEventAdapter* adapter;
  DsGeneratorSong* song;
  DsGeneratorSession* session;
  DsGeneratorEngineGuard guard;
  uint16_t watchdog;
  uint16_t maxBacklog;
  bool bound;
  bool pending;
  bool resetPosition;
};

struct DsEngineEventAdapter {
  DsEngine* engine;
  DsEventReader read;
  void* readContext;
  DsEventParamAdapter parameter;
  DsGeneratorEvent* generator;
  DsVirtualPulseSource* pulseSource;
  uint32_t pulseTimestamp;
  uint64_t randomWidth;
  uint64_t randomSample;
  int64_t randomLow;
  int64_t randomValue;
  uint16_t triggerTarget;
  uint16_t actionTarget;
  uint16_t midiActionTarget;
  uint8_t midiActionValue;
  uint8_t randomDigits;
  uint8_t shuffleTrack;
  uint8_t shufflePattern;
  uint8_t shuffleLength;
  uint8_t shuffleIndex;
  bool triggerPending;
  bool pulseResume;
  bool randomPending;
  bool shufflePending;
  bool midiActionPending;
  bool standaloneLease;
};

void dsAsyncRuntimeAbort(DsAsyncRuntime& task);
bool dsAsyncEngineRelease(DsAsyncEngine& task);
// Experimental timeline-owned Crow clock connection. The caller must route
// bus 4 only while its output mode is Clock, service the deadline source, and
// give a due low priority over a clock pulse at the same timestamp. This tie
// policy is not proven identical to every upstream scheduler execution.
bool dsAsyncEngineAttachVirtualClock(DsAsyncEngine& task, DsVirtualClockBus& bus);
bool dsAsyncEngineDetachVirtualClock(DsAsyncEngine& task);
bool dsAsyncEngineAttachMidiClock(DsAsyncEngine& task, DsMidiClockInput& clock);
bool dsAsyncEngineDetachMidiClock(DsAsyncEngine& task, uint32_t now);
bool dsAsyncEngineClearMidiClockLoss(DsAsyncEngine& task, uint32_t now);
bool dsEngineMidiClockOnsetsBlocked(const DsEngine& engine);
void dsEngineDiscardPendingOnsets(DsEngine& engine);
DsAsyncMidiClockResult dsAsyncEngineServiceMidiClock(DsAsyncEngine& task, uint32_t now,
                                                     uint16_t pulseBudget, uint8_t stageBudget, uint16_t seekPulses = 0);
DsAsyncMidiClockResult dsAsyncEngineResolveMidiClockLoss(DsAsyncEngine& task, uint32_t now);

#endif

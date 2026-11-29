/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_PANEL_H
#define LS_DS_PANEL_H
#include <stdint.h>
#include <stddef.h>
#include "ls_ds_lfo.h"
#include "ls_ds_virtual_cv.h"
bool dsPanelFormatNumber(double value, char* output, size_t capacity);
const uint16_t DS_PANEL_LFO_TARGET_BASE = 256;
const uint8_t DS_PANEL_LFO_FIELDS = 12;
const uint16_t DS_PANEL_CV_TARGET_BASE = 400;
const uint8_t DS_PANEL_CV_FIELDS = 4;
const uint16_t DS_PANEL_BUS_TARGET_BASE = 500;
const uint8_t DS_PANEL_BUS_FIELDS = 15;
const uint16_t DS_PANEL_DEFERRED_SLOTS = 18 + 16 + 3 * 25 + 9 + 9 +
  4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 4 * DS_PANEL_BUS_FIELDS;
enum DsPanelKey {
  DS_PANEL_NONE, DS_PANEL_SONG, DS_PANEL_CHORD, DS_PANEL_SEQ1, DS_PANEL_SEQ2,
  DS_PANEL_SEQ3, DS_PANEL_MIDI, DS_PANEL_MOD, DS_PANEL_EVENTS, DS_PANEL_FILE,
  DS_PANEL_PREVIOUS, DS_PANEL_NEXT, DS_PANEL_GRID_UP, DS_PANEL_GRID_DOWN,
  DS_PANEL_INFO, DS_PANEL_MINUS, DS_PANEL_STRIP, DS_PANEL_PLUS,
  DS_PANEL_K1, DS_PANEL_K2, DS_PANEL_K3
};
enum DsPanelPage { DS_PAGE_SONG, DS_PAGE_CHORD, DS_PAGE_SEQ1, DS_PAGE_SEQ2,
  DS_PAGE_SEQ3, DS_PAGE_MIDI, DS_PAGE_MOD, DS_PAGE_EVENTS, DS_PAGE_FILE, DS_PAGE_COUNT };
enum DsPanelResult { DS_PANEL_APPLIED, DS_PANEL_IGNORED, DS_PANEL_UNSUPPORTED,
  DS_PANEL_PARTIAL, DS_PANEL_BUSY, DS_PANEL_ERROR, DS_PANEL_INVALID, DS_PANEL_STOP_REQUIRED,
  DS_PANEL_EVENT_POOL_FULL, DS_PANEL_CHORD_POOL_FULL };
struct DsMode;
typedef bool (*DsFileAvailable)(void*, uint8_t);
typedef DsPanelResult (*DsFileStart)(void*, uint8_t, uint8_t);
enum DsFileAction { DS_FILE_SAVE, DS_FILE_LOAD, DS_FILE_DELETE, DS_FILE_SET_STARTUP, DS_FILE_NEW };
const uint8_t DS_FILE_ACTION_START = 3;
const uint8_t DS_FILE_STARTUP_SELECTION = DS_FILE_ACTION_START + DS_FILE_SET_STARTUP;
const uint8_t DS_FILE_NEW_SELECTION = DS_FILE_ACTION_START + DS_FILE_NEW;
const uint8_t DS_FILE_DIAGNOSTICS_SELECTION = DS_FILE_NEW_SELECTION + 1;
const uint8_t DS_FILE_DIAGNOSTICS_MAXIMA = DS_FILE_DIAGNOSTICS_SELECTION + 1;
const uint8_t DS_FILE_SYNC_SELECTION = DS_FILE_DIAGNOSTICS_MAXIMA + 1;
const uint8_t DS_FILE_PREVIEW_SELECTION = DS_FILE_SYNC_SELECTION + 1;
const uint8_t DS_FILE_NOTIFICATION_SELECTION = DS_FILE_PREVIEW_SELECTION + 1;
const uint8_t DS_FILE_ENCODER_FIRST = DS_FILE_NOTIFICATION_SELECTION + 1;
const uint8_t DS_FILE_ENCODER_LAST = DS_FILE_ENCODER_FIRST + 2;
const uint8_t DS_FILE_DASHBOARD_FIRST = DS_FILE_ENCODER_LAST + 1;
const uint8_t DS_FILE_DASHBOARD_LAST = DS_FILE_DASHBOARD_FIRST + 3;
const uint8_t DS_FILE_CAPACITY_SELECTION = DS_FILE_DASHBOARD_LAST + 1;
enum DsDashboard { DS_DASH_OFF = 1, DS_DASH_ARRANGER, DS_DASH_CHORD_NAME, DS_DASH_KEYBOARD,
  DS_DASH_CHORD_PROGRESS, DS_DASH_METRO_REMAINING, DS_DASH_METRO_ELAPSED };
enum DsPanelNotice { DS_NOTICE_NONE, DS_NOTICE_SYNC, DS_NOTICE_ARRANGER, DS_NOTICE_LOOP, DS_NOTICE_COPY };
enum DsFileProgress { DS_FILE_READY, DS_FILE_PENDING, DS_FILE_WORKING, DS_FILE_DONE,
  DS_FILE_CANCELLED, DS_FILE_FAILED, DS_FILE_RECOVERY, DS_FILE_EMPTY, DS_FILE_INVALID, DS_FILE_UNSUPPORTED };
enum DsSongExit { DS_SONG_EXIT_IDLE, DS_SONG_EXIT_STOP, DS_SONG_EXIT_CHECK, DS_SONG_EXIT_CHOOSE,
  DS_SONG_EXIT_SAVE, DS_SONG_EXIT_LEAVE };
typedef DsFileProgress (*DsFileStatus)(void*);
typedef bool (*DsFileCancel)(void*);
typedef void (*DsFileService)(void*);
bool dsFileActionsInstall(DsMode& mode, void* context, DsFileAvailable available, DsFileStart start,
                          DsFileStatus status, DsFileCancel cancel, DsFileService service = NULL);
bool dsFileActionsRemove(DsMode& mode, void* context);
void dsFileActionsService(DsMode& mode);
bool dsFileActionsOwnsMode(const DsMode& mode);
bool dsFileActionsAvailable(const DsMode& mode, uint8_t action);
DsPanelResult dsFileActionsStart(DsMode& mode, uint8_t action, uint8_t slot);
DsFileProgress dsFileActionsProgress(const DsMode& mode);
bool dsFileActionsMatch(const DsMode& mode, uint8_t action, uint8_t slot);
bool dsFileActionsCancel(DsMode& mode);
struct DsPanelScratch;
struct DsPanelDeferred {
  double* values;
  DsPanelScratch* scratch;
  uint8_t present[(DS_PANEL_DEFERRED_SLOTS + 7) / 8];
  uint16_t count;
  void* owner;
};
struct DsEngine;
enum DsPanelDeferredCommitStatus : uint8_t { DS_DEFER_COMMIT_IDLE, DS_DEFER_COMMIT_RUNNING,
  DS_DEFER_COMMIT_WAIT, DS_DEFER_COMMIT_ERROR, DS_DEFER_COMMIT_UNSUPPORTED,
  DS_DEFER_COMMIT_DONE, DS_DEFER_COMMIT_CANCELLED };
struct DsPanelDeferredCommit {
  DsPanelDeferred* pending;
  DsEngine* engine;
  DsVirtualCvBank* routeBank;
  DsModRoute routes[4], originalRoutes[4];
  DsCcRoute cc[4], originalCc[4];
  DsVirtualCvCcRoute busRoutes[4], originalBusRoutes[4];
  uint16_t cursor, applied;
  DsPanelDeferredCommitStatus status;
  uint8_t routeCursor;
  bool servicing, routeActive;
};
struct DsPanelCorePreview {
  double value;
  uint8_t page, selection;
  bool valid;
};
enum DsPanelDeferredSessionState : uint8_t { DS_DEFER_SESSION_IDLE, DS_DEFER_SESSION_EDITING,
  DS_DEFER_SESSION_COMMITTING, DS_DEFER_SESSION_FINISHED, DS_DEFER_SESSION_CANCELLED };
// Allocate persistently; this is too large for the instrument's stack.
struct DsPanelDeferredSession {
  DsPanelDeferred pending;
  DsPanelCorePreview preview;
  DsPanelDeferredCommit commit;
  DsEngine* engine;
  DsEngine* boundEngine;
  DsPanelDeferredSessionState state;
};
bool dsPanelDeferredSessionRetry(DsPanelDeferredSession& session);
bool dsPanelDeferredSessionCancel(DsPanelDeferredSession& session);
enum DsPanelAlt : uint8_t { DS_ALT_UNUSED, DS_ALT_USED, DS_ALT_EDITING };
struct DsPanelState {
  uint16_t held[4];
  int16_t stripPosition;
  int16_t stripRemainder;
  uint16_t stripOwner;
  bool stripActive;
  uint8_t page;
  uint8_t selection[DS_PAGE_COUNT];
  uint8_t selectedTrack;
  uint8_t fileResult;
  uint8_t fileSlot;
  uint8_t fileChoice;
  uint8_t songExit;
  uint8_t decimalPlaces;
  bool syncViews, previewNotes, previewActive;
  bool infoHeld;
  DsPanelAlt alt;
  bool fileConfirm;
  uint32_t infoStartMillis;
  uint32_t noticeExpiry;
  byte notifications, noticeKind, noticeCell;
  uint32_t repeatDue;
  byte encoders[3], repeatKey, repeatCount;
  uint32_t metroElapsed, metroStamp;
  byte dashboards[4], dashboardHeld;
  bool metroPlaying;
};
struct DsPanelEvent { DsPanelKey key; uint8_t column; bool down; bool valid; };
struct DsPanelReadout {
  char label[32];
  char value[32];
  int16_t integer;
  bool supported;
  bool option;
  bool percent;
  bool compact;
};
#endif

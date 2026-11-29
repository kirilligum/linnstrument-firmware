/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

struct DsFileActionBinding {
  DsMode* mode;
  void* context;
  DsFileAvailable available;
  DsFileStart start;
  DsFileStatus status;
  DsFileCancel cancel;
  DsFileService service;
  byte lastAction, lastSlot;
  bool hasLast;
  bool stockManaged;
};
static DsFileActionBinding dsFileActionBinding = {};

// The owner keeps the binding context and mode alive and removes the binding
// after all initiated operations finish. Song destinations are zero-based.
boolean dsFileActionsInstall(DsMode& mode, void* context, DsFileAvailable available, DsFileStart start,
                             DsFileStatus status, DsFileCancel cancel, DsFileService service) {
  if (dsFileActionBinding.context || !context || !available || !start || !status || !cancel) return false;
  dsFileActionBinding.mode = &mode;
  dsFileActionBinding.context = context;
  dsFileActionBinding.available = available;
  dsFileActionBinding.start = start;
  dsFileActionBinding.status = status;
  dsFileActionBinding.cancel = cancel;
  dsFileActionBinding.service = service;
  return true;
}

void dsFileActionsService(DsMode& mode) {
  if (dsFileActionBinding.mode == &mode && dsFileActionBinding.service)
    dsFileActionBinding.service(dsFileActionBinding.context);
}

boolean dsFileActionsRemove(DsMode& mode, void* context) {
  if (dsFileActionBinding.mode != &mode || !context || dsFileActionBinding.context != context) return false;
  memset(&dsFileActionBinding, 0, sizeof(dsFileActionBinding));
  return true;
}

boolean dsFileActionsOwnsMode(const DsMode& mode) {
  return dsFileActionBinding.mode == &mode && dsFileActionBinding.context;
}

boolean dsFileActionsAvailable(const DsMode& mode, byte action) {
  DsFileActionBinding binding = dsFileActionBinding;
  if ((!binding.stockManaged && action > DS_FILE_DELETE) ||
      binding.mode != &mode || !binding.context || !binding.available || !binding.start ||
      !binding.available(binding.context, action)) return false;
  return dsFileActionBinding.mode == binding.mode && dsFileActionBinding.context == binding.context &&
    dsFileActionBinding.available == binding.available && dsFileActionBinding.start == binding.start &&
    dsFileActionBinding.status == binding.status && dsFileActionBinding.cancel == binding.cancel;
}

DsFileProgress dsFileActionsProgress(const DsMode& mode) {
  DsFileActionBinding binding = dsFileActionBinding;
  if (binding.mode != &mode || !binding.context || !binding.status) return DS_FILE_READY;
  DsFileProgress result = binding.status(binding.context);
  return dsFileActionBinding.mode == binding.mode && dsFileActionBinding.context == binding.context &&
    dsFileActionBinding.status == binding.status ? result : DS_FILE_RECOVERY;
}

boolean dsFileActionsMatch(const DsMode& mode, byte action, byte slot) {
  return dsFileActionBinding.mode == &mode && dsFileActionBinding.context && dsFileActionBinding.hasLast &&
    dsFileActionBinding.lastAction == action && dsFileActionBinding.lastSlot == slot;
}

boolean dsFileActionsCancel(DsMode& mode) {
  DsFileActionBinding binding = dsFileActionBinding;
  return binding.mode == &mode && binding.context && binding.cancel && binding.cancel(binding.context);
}

DsPanelResult dsFileActionsStart(DsMode& mode, byte action, byte slot) {
  if (slot >= 16 || !dsFileActionsAvailable(mode, action)) return DS_PANEL_UNSUPPORTED;
  DsFileActionBinding binding = dsFileActionBinding;
  DsPanelResult result = binding.start(binding.context, action, slot);
  if (result == DS_PANEL_APPLIED && dsFileActionBinding.mode == binding.mode &&
      dsFileActionBinding.context == binding.context && dsFileActionBinding.start == binding.start &&
      dsFileActionBinding.status == binding.status && dsFileActionBinding.cancel == binding.cancel &&
      dsFileActionBinding.available == binding.available) {
    dsFileActionBinding.lastAction = action;
    dsFileActionBinding.lastSlot = slot;
    dsFileActionBinding.hasLast = true;
  }
  return result;
}

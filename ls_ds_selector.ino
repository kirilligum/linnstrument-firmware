/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

DsModeSelector dsModeSelector = {};

// The owner keeps the context alive and removes the selector before teardown.
boolean dsModeSelectorInstall(void* context, bool (*available)(void*), bool (*request)(void*)) {
  if (dsModeSelector.context || !context || !available || !request) return false;
  dsModeSelector.context = context;
  dsModeSelector.available = available;
  dsModeSelector.request = request;
  return true;
}

boolean dsModeSelectorRemove(void* context) {
  if (!context || dsModeSelector.context != context) return false;
  memset(&dsModeSelector, 0, sizeof(dsModeSelector));
  return true;
}

boolean dsModeSelectorAvailable() {
  DsModeSelector selected = dsModeSelector;
  if (LINNMODEL != 200 || NUMCOLS != MAXCOLS || !selected.context || !selected.available || !selected.request ||
      !selected.available(selected.context)) return false;
  return dsModeSelector.context == selected.context && dsModeSelector.available == selected.available &&
    dsModeSelector.request == selected.request;
}

boolean dsModeSelectorRequest() {
  if (!dsModeSelectorAvailable()) return false;
  DsModeSelector selected = dsModeSelector;
  return selected.request(selected.context);
}

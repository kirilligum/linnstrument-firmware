/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsClockCcInit(DsClockCcSink& sink, byte channel, byte control, byte lowValue, byte highValue) {
  if (!dsVirtualBankClearAllowsSink(sink)) return false;
  if (sink.active || channel < 1 || channel > 16 || control > 127 ||
      lowValue > 127 || highValue > 127 || lowValue == highValue) return false;
  memset(&sink, 0, sizeof(sink));
  sink.channel = channel; sink.control = control;
  sink.lowValue = lowValue; sink.highValue = highValue; sink.active = true;
  return true;
}

DsTimelineDispatch dsClockCcEmit(DsClockCcSink& sink, uint32_t timestamp, boolean high, boolean resume) {
  if (!dsVirtualBankClearAllowsSink(sink)) return DS_TIMELINE_DISPATCH_ERROR;
  if (!sink.active || sink.channel < 1 || sink.channel > 16 || sink.control > 127 ||
      sink.lowValue > 127 || sink.highValue > 127 || sink.lowValue == sink.highValue ||
      resume != sink.pending ||
      (sink.pending && (timestamp != sink.pendingTime || high != sink.pendingHigh)) ||
      (sink.sent && (uint32_t)(timestamp - sink.lastTime) > 0x7fffffffu))
    return DS_TIMELINE_DISPATCH_ERROR;
  if (!dsMidiQueueCc(sink.channel, sink.control, high ? sink.highValue : sink.lowValue)) {
    sink.pending = true; sink.pendingTime = timestamp; sink.pendingHigh = high;
    return DS_TIMELINE_PENDING;
  }
  sink.sent = true; sink.high = high; sink.lastTime = timestamp; sink.pending = false;
  return DS_TIMELINE_ACCEPTED;
}

boolean dsClockCcCancelPending(DsClockCcSink& sink) {
  if (!dsVirtualBankClearAllowsSink(sink)) return false;
  if (!sink.active || !sink.pending) return false;
  sink.pending = false;
  return true;
}

boolean dsClockCcClose(DsClockCcSink& sink) {
  if (!dsVirtualBankClearAllowsSink(sink)) return false;
  if (!sink.active || sink.owner || sink.pending || sink.high) return false;
  sink.active = false;
  return true;
}

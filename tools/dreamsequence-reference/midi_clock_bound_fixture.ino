// Link-only fixture. This is not a MIDI input implementation or firmware image.
extern DsProductIntegration dsBoundProduct;
volatile byte dsBoundMidiClockOperation;
volatile byte dsBoundMidiKind;
volatile uint16_t dsBoundMidiPosition;
volatile uint32_t dsBoundMidiTicks;
volatile byte dsBoundMidiDispatch;
volatile byte dsBoundMidiCommandKind;
#define dsBoundMidiClock (dsBoundProduct.mram.integration.mode.midiInputClock)
#define dsBoundMidiTransport (dsBoundProduct.mram.integration.mode.midiInputQueue)
#define dsBoundMidiDriver (dsBoundProduct.mram.integration.mode.midiInputDriver)

DsMidiTransportDispatch dsBoundMidiTransportCallback(void*, const DsMidiTransportEvent&) {
  byte result = dsBoundMidiDispatch;
  return result == 0 ? DS_MIDI_TRANSPORT_ACCEPTED :
    result == 1 ? DS_MIDI_TRANSPORT_BUSY : DS_MIDI_TRANSPORT_ERROR;
}

DsMidiTransportDispatch dsBoundMidiCommand(void*, byte command, uint32_t ticks) {
  dsBoundMidiCommandKind = command;
  dsBoundMidiTicks = ticks;
  return dsBoundMidiDispatch == 0 ? DS_MIDI_TRANSPORT_ACCEPTED :
    dsBoundMidiDispatch == 1 ? DS_MIDI_TRANSPORT_BUSY : DS_MIDI_TRANSPORT_ERROR;
}

void dsBoundMidiClockProbe() {
  byte operation = dsBoundMidiClockOperation;
  if (!operation) return;
  uint32_t now = micros();
  DsAsyncEngine* engine = dsBoundProduct.mram.integration.mode.asyncEngine;
  if (operation == 1) dsMidiClockInputStart(dsBoundMidiClock, now, 32);
  else if (operation == 2) dsMidiClockInputEdge(dsBoundMidiClock, now);
  else if (operation == 3) dsMidiClockInputService(dsBoundMidiClock, now);
  else if (operation == 4) dsMidiClockInputTake(dsBoundMidiClock, 1);
  else if (operation == 5) dsMidiClockInputStop(dsBoundMidiClock);
  else if (engine && operation == 6) dsAsyncEngineAttachMidiClock(*engine, dsBoundMidiClock);
  else if (engine && operation == 7) dsAsyncEngineServiceMidiClock(*engine, now, 1, 16);
  else if (engine && operation == 8) dsAsyncRuntimeAgeAfterMidiClockLoss(engine->runtime, now);
  else if (engine && operation == 9) dsAsyncEngineClearMidiClockLoss(*engine, now);
  else if (engine && operation == 10) dsAsyncEngineDetachMidiClock(*engine, now);
  else if (engine && operation == 11) dsAsyncEngineResolveMidiClockLoss(*engine, now);
  else if (operation == 12) dsMidiTransportQueueInit(dsBoundMidiTransport);
  else if (operation == 13) dsMidiTransportQueuePush(dsBoundMidiTransport, dsBoundMidiKind, dsBoundMidiPosition, now);
  else if (operation == 14) dsMidiTransportQueuePush(dsBoundMidiTransport, DS_MIDI_INPUT_SPP, dsBoundMidiPosition, now);
  else if (operation == 15) {
    DsMidiTransportEvent event;
    uint64_t token;
    if (dsMidiTransportQueuePeek(dsBoundMidiTransport, event, token)) dsMidiTransportQueueCommit(dsBoundMidiTransport, token);
  }
  else if (operation == 16) {
    uint32_t ticks;
    if (dsMidiTransportSppTicks(dsBoundMidiPosition, ticks)) dsBoundMidiTicks = ticks;
  }
  else if (operation == 17) dsMidiTransportQueueService(dsBoundMidiTransport, 4, dsBoundMidiTransportCallback, NULL);
  else if (operation == 18) dsMidiTransportDriverInit(dsBoundMidiDriver, dsBoundMidiClock, 32, dsBoundMidiCommand, NULL);
  else if (operation == 19) dsMidiTransportQueueService(dsBoundMidiTransport, 4, dsMidiTransportDriverDispatch, &dsBoundMidiDriver);
  else if (operation == 20) dsModeBeginMidiInputCapture(dsBoundProduct.mram.integration.mode, now, dsBoundMidiCommand, NULL);
  else if (operation == 21) dsModeEndMidiInputCapture(dsBoundProduct.mram.integration.mode);
  else if (operation == 22) dsSurfaceCaptureMidiTransport(dsBoundMidiKind, dsBoundMidiPosition, now);
  else if (operation == 23) dsModeServiceMidiInputCapture(dsBoundProduct.mram.integration.mode, 4);
  else if (operation == 24) {
    uint32_t horizon;
    if (dsMidiTransportServiceHorizon(dsBoundMidiTransport, now - 1000, now, horizon)) dsBoundMidiTicks = horizon;
  }
  else if (operation == 25) {
    uint32_t previous = now - 1000;
    dsModeServiceMidiInputTimeline(dsBoundProduct.mram.integration.mode, now, previous, 16);
    dsBoundMidiTicks = previous;
  }
  else if (operation == 26) dsModeRecoverMidiInputCapture(dsBoundProduct.mram.integration.mode, dsBoundMidiKind != 0);
  else if (operation == 27) dsModeResolveMidiInputLoss(dsBoundProduct.mram.integration.mode, now);
  else if (operation == 28) dsModeAttachMidiInputClock(dsBoundProduct.mram.integration.mode);
}

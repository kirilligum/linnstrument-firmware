/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Restores editable modulation configuration into an idle, quarantined
// candidate. Runtime phase, envelopes, bus voltages and MIDI history restart
// from their idle state; this function does not service routes or send MIDI.
boolean dsSongModulationApply(DsSongInspectTask& inspection, DsEngine& candidate, boolean quarantined) {
  if (!dsSongCandidateGuard(inspection, candidate, quarantined) || !candidate.virtualCv ||
      candidate.virtualCv->owner != &candidate) return false;
  const void* objects[] = {&inspection, &candidate, inspection.image, inspection.scratch, inspection.lease, inspection.lease->snapshot};
  const size_t sizes[] = {sizeof(inspection), sizeof(candidate), sizeof(*inspection.image), sizeof(*inspection.scratch),
    sizeof(*inspection.lease), sizeof(*inspection.lease->snapshot)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(candidate.virtualCv, sizeof(*candidate.virtualCv), objects[i], sizes[i])) return false;
  return dsSongApplyModulation(candidate, *inspection.image, *inspection.scratch);
}

boolean dsSongApplyModulation(DsEngine& candidate, const DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  DsVirtualCvBank& bank = *candidate.virtualCv;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  if (!dsVirtualPulseAllowsBankTrigger(bank)) return false;
#endif
  for (byte i = 0; i < 16; ++i) if (bank.players[i].activeNotes) return false;
  for (byte i = 0; i < 4; ++i)
    if (bank.envelopeActive[i] || bank.envelopes[i].activeNotes || bank.slews[i].active || bank.buses[i].pulseActive) return false;
  if (!dsLfoConfigDecode(scratch.modulation.lfo, image.lfo, sizeof(image.lfo)) ||
      !dsVirtualConfigDecode(scratch.modulation.virtualCv, image.virtualCv, sizeof(image.virtualCv)) ||
      !dsModulationConfigsCompatible(scratch.modulation.lfo, scratch.modulation.virtualCv)) return false;
  DsLfo initialized[4];
  DsVirtualEnvelope envelopes[4];
  for (byte i = 0; i < 4; ++i) {
    const DsLfoConfigRecord& lfo = scratch.modulation.lfo.records[i];
    const DsVirtualConfigRecord& cv = scratch.modulation.virtualCv.records[i];
    if (!dsLfoInit(initialized[i], candidate.serviceMicros, lfo.rateMilliHz, lfo.wave, i + 1) ||
        !dsVirtualEnvelopeInit(envelopes[i], cv.envelope, candidate.serviceMicros)) return false;
    initialized[i].phaseOffset = lfo.phaseOffset;
    initialized[i].syncDivision = lfo.syncDivision;
    initialized[i].resetPolicy = lfo.resetPolicy;
  }
  for (byte i = 0; i < 4; ++i) {
    const DsLfoConfigRecord& lfo = scratch.modulation.lfo.records[i];
    const DsVirtualConfigRecord& cv = scratch.modulation.virtualCv.records[i];
    candidate.lfos[i] = initialized[i];
    candidate.routes[i] = lfo.route;
    candidate.ccRoutes[i] = lfo.cc;
    memset(&candidate.ccState[i], 0, sizeof(candidate.ccState[i]));
    dsVirtualCvBusInit(bank.buses[i]);
    bank.envelopes[i] = envelopes[i];
    memset(&bank.slews[i], 0, sizeof(bank.slews[i]));
    bank.envelopeActive[i] = false;
    memcpy(bank.eventValues[i], cv.values, sizeof(cv.values));
    bank.tuningMilliHz[i] = cv.tuningMilliHz;
    bank.portamentoMicros[i] = cv.portamentoMicros;
    bank.ccRoutes[i].minimum = cv.minimum;
    bank.ccRoutes[i].maximum = cv.maximum;
    bank.ccRoutes[i].channel = cv.channel;
    bank.ccRoutes[i].control = cv.control;
    bank.ccRoutes[i].enabled = cv.enabled;
    bank.ccRoutes[i].sent = false;
    bank.ccRoutes[i].lastSentMicros = 0;
    bank.ccRoutes[i].lastValue = 0;
  }
  return true;
}

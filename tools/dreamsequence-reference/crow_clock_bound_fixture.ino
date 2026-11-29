/* Link-only Crow clock diagnostic. Never install on an instrument. */
volatile uint32_t dsCrowClockProbeTempoTenths = 1200;
volatile uint32_t dsCrowClockProbeDivision = 48;
volatile uint32_t dsCrowClockProbeSwing = 50;
volatile uint32_t dsCrowClockProbeDownbeat = 0;
volatile uint32_t dsCrowClockProbeResult = 0;

extern "C" __attribute__((noinline, used)) uint32_t dsCrowClockArmProbe(
    uint32_t tempoTenths, uint32_t division, uint32_t swing, uint32_t downbeat) {
  if (division > 65535 || swing > 255 || downbeat > 1) return 0;
  uint32_t duration = 0;
  if (!dsVirtualCvClockPulseDuration(tempoTenths / 10.0, division, swing, downbeat != 0, duration)) return 0;
  return duration;
}

void dsBoundCrowClockProbe() {
  dsCrowClockProbeResult = dsCrowClockArmProbe(dsCrowClockProbeTempoTenths,
    dsCrowClockProbeDivision, dsCrowClockProbeSwing, dsCrowClockProbeDownbeat);
}

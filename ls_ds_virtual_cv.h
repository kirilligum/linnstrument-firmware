/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_CV_H
#define LS_DS_VIRTUAL_CV_H
#include <stdint.h>
#include "ls_ds_midi.h"

enum DsVirtualCvShape { DS_CV_LINEAR, DS_CV_SINE, DS_CV_LOG, DS_CV_EXP, DS_CV_NOW };
struct DsEngine;
bool dsVirtualCvShapeSample(uint8_t shape, uint16_t phase, uint16_t& sample);
// Virtual volts in signed Q16.16, clamped to Crow's -5 to +10 V range.
bool dsVirtualCvPitch(uint8_t note, uint32_t tuningMilliHz, int32_t& voltage);
// Experimental upstream-ordered choice mapping for one physical MIDI player.
// Raw identities are 1 MIDI, 2..17 virtual players, 18 NONE. The engine uses
// these mappings for visible options while pending notes retain raw identities.
bool dsVirtualCvVoiceCount(const uint8_t modes[4], uint8_t& count);
bool dsVirtualCvVoiceToOption(const uint8_t modes[4], uint8_t voice, uint8_t& option);
bool dsVirtualCvOptionToVoice(const uint8_t modes[4], uint8_t option, uint8_t& voice);
// Preserve a raw player that remains available; otherwise select NONE.
bool dsVirtualCvReconcileVoice(const uint8_t modes[4], uint8_t previous, uint8_t& voice);

struct DsVirtualCvBus {
  int32_t voltage;
  uint32_t pulseStart;
  uint32_t pulseDuration;
  bool pulseActive;
};
void dsVirtualCvBusInit(DsVirtualCvBus& bus);
void dsVirtualCvBusSet(DsVirtualCvBus& bus, int32_t voltage);
void dsVirtualCvBusGate(DsVirtualCvBus& bus, bool high);
void dsVirtualCvBusTrigger(DsVirtualCvBus& bus, uint32_t now);
bool dsVirtualCvBusTimedTrigger(DsVirtualCvBus& bus, uint32_t now, uint32_t durationMicros);
bool dsVirtualCvClockPulseDuration(double tempo, uint16_t division, uint8_t swing,
                                   bool downbeat, uint32_t& durationMicros);
bool dsVirtualCvBusStepped(DsVirtualCvBus& bus, uint8_t index);
bool dsVirtualCvBusService(DsVirtualCvBus& bus, uint32_t now);

enum DsVirtualEnvelopeStage { DS_CV_ENV_IDLE, DS_CV_ENV_ATTACK, DS_CV_ENV_DECAY,
  DS_CV_ENV_SUSTAIN, DS_CV_ENV_RELEASE };
struct DsVirtualEnvelopeConfig {
  uint32_t attackMicros, decayMicros, releaseMicros;
  uint16_t sustain;
  uint8_t attackShape, decayShape, releaseShape;
  bool legato;
};
struct DsVirtualEnvelope {
  DsVirtualEnvelopeConfig config;
  uint32_t stageStart, duration;
  int32_t current, start, target, peak;
  uint16_t activeNotes;
  uint8_t stage, shape;
};
bool dsVirtualEnvelopeInit(DsVirtualEnvelope& envelope, const DsVirtualEnvelopeConfig& config, uint32_t now);
bool dsVirtualEnvelopeService(DsVirtualEnvelope& envelope, uint32_t now);
bool dsVirtualEnvelopeOn(DsVirtualEnvelope& envelope, uint8_t velocity, uint32_t now);
bool dsVirtualEnvelopeOff(DsVirtualEnvelope& envelope, uint32_t now);

struct DsVirtualCvPlayer {
  uint16_t activeNotes;
  uint8_t pitchBus, envelopeBus; // pitch is zero-based; envelope 0 means none.
};
struct DsVirtualCvSlew {
  int32_t start, target;
  uint32_t startMicros, durationMicros;
  bool active;
};
struct DsVirtualCvCcRoute {
  int32_t minimum, maximum;
  uint32_t lastSentMicros;
  uint8_t channel, control, lastValue;
  bool enabled, sent;
};
struct DsVirtualCvBank {
  DsEngine* owner;
  DsVirtualCvBus buses[4];
  DsVirtualEnvelope envelopes[4];
  DsVirtualCvSlew slews[4];
  DsVirtualCvCcRoute ccRoutes[4];
  double eventValues[4][6];
  DsVirtualCvPlayer players[16];
  uint32_t tuningMilliHz[4], portamentoMicros[4];
  bool envelopeActive[4];
};
bool dsVirtualCvBankInit(DsVirtualCvBank& bank, uint32_t now);
bool dsEngineAttachVirtualCv(DsEngine& engine, DsVirtualCvBank& bank);
bool dsEngineAttachVirtualNotes(DsEngine& engine, DsMidiNotes& notes);
bool dsEngineDetachVirtualCv(DsEngine& engine);
bool dsEngineShutdownVirtual(DsEngine& engine, uint32_t now, uint16_t budget, bool disableRoutes);
bool dsVirtualCvBankService(DsVirtualCvBank& bank, uint32_t now);
bool dsVirtualCvBankSet(DsVirtualCvBank& bank, uint8_t bus, int32_t voltage, uint32_t now);
bool dsVirtualCvBankTrigger(DsVirtualCvBank& bank, uint8_t bus, uint32_t now);
DsMidiResult dsVirtualCvClockPulse(DsVirtualCvBank& bank, uint32_t now, uint32_t duration);
bool dsVirtualCvReleaseClockGate(DsVirtualCvBank& bank);
bool dsVirtualCvCommitCcRoute(DsVirtualCvBank& bank, uint8_t bus, const DsVirtualCvCcRoute& route);
bool dsVirtualCvBankSetCcRoute(DsVirtualCvBank& bank, uint8_t bus, const DsVirtualCvCcRoute& route);
bool dsVirtualCvBankServiceCc(DsVirtualCvBank& bank, uint32_t now);
// Releases at most budget held notes per call, then waits for actions and CCs.
bool dsVirtualCvBankShutdown(DsVirtualCvBank& bank, uint32_t now, uint16_t budget, bool disableRoutes);
bool dsVirtualCvEventGet(const DsVirtualCvBank& bank, uint16_t target, double& value);
bool dsVirtualCvEventSet(DsVirtualCvBank& bank, uint16_t target, double value, uint32_t now);
bool dsVirtualCvEventTrigger(DsVirtualCvBank& bank, uint16_t target, uint32_t now);
bool dsVirtualCvIsTrigger(uint16_t target);
bool dsVirtualCvPlayerOn(DsVirtualCvBank& bank, uint8_t player, uint8_t note, uint8_t velocity, uint32_t now);
bool dsVirtualCvPlayerOff(DsVirtualCvBank& bank, uint8_t player, uint32_t now);
DsMidiResult dsVirtualCvNoteRequest(DsMidiNotes& notes, DsVirtualCvBank& bank, uint8_t player,
                                   uint8_t note, uint8_t velocity, uint16_t duration,
                                   uint8_t dedupeTicks, uint32_t now);
bool dsVirtualCvNotesService(DsMidiNotes& notes, DsVirtualCvBank& bank, uint16_t scanBudget, uint32_t now);

#endif

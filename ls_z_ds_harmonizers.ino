/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

boolean dsHarmonizerValid(const DsHarmonizerConfig& config) {
  return config.map >= 1 && config.map <= 25 && config.channel >= 1 && config.channel <= 16 &&
    config.dynamics >= 0 && config.dynamics <= 100 && config.duration >= 1 && config.duration <= 1536 &&
    config.dedupeTicks <= 48 && config.octave >= -4 && config.octave <= 4;
}

DsHarmonizerResult dsHarmonizerPlay(const DsHarmonizerConfig& config, DsMidiNotes& notes,
                                    int32_t mappedNote) {
  if (mappedNote < 0 || mappedNote > 127 || !config.dynamics) return DS_HARM_SILENT;
  byte velocity;
  if (!dsVelocityUnramped(config.dynamics, velocity)) return DS_HARM_INVALID;
  if (!velocity) return DS_HARM_SILENT;
  DsMidiResult result = dsMidiRequest(notes, mappedNote, velocity, config.channel,
                                      config.duration, config.dedupeTicks);
  if (result == DS_MIDI_BUSY) return DS_HARM_BUSY;
  if (result == DS_MIDI_INVALID) return DS_HARM_INVALID;
  return DS_HARM_PLAYED;
}

DsHarmonizerResult dsHarmonizerMidi(const DsHarmonizerConfig& config,
                                    const DsNoteMapContext& harmony, DsMidiNotes& notes,
                                    byte status, byte note, byte velocity) {
  if (!dsHarmonizerValid(config) || note > 127 || velocity > 127) return DS_HARM_INVALID;
  if (!config.enabled || (status & 0xf0) != 0x90 || !velocity) return DS_HARM_SILENT;
  int32_t mapped;
  if (!dsMapNote(harmony, config.map, (int32_t)note - 35, config.octave, mapped)) return DS_HARM_INVALID;
  return dsHarmonizerPlay(config, notes, mapped + 36);
}

// Voltage units are 1/12000000 V, so a semitone and its midpoint are exact.
int32_t dsHarmonizerVoltageIndex(int32_t voltage) {
  int64_t shifted = (int64_t)voltage + 500000;
  int32_t rounded = shifted / 1000000;
  if (shifted < 0 && shifted % 1000000) --rounded;
  return rounded + 1;
}

boolean dsHarmonizerLfoVoltage(const DsLfo& lfo, int32_t center, int32_t amplitude,
                                int32_t& voltage) {
  if (amplitude < 0 || lfo.wave > DS_LFO_RANDOM_GLIDE) return false;
  int32_t sample = dsLfoSample(lfo);
  if (sample < -32767) sample = -32767;
  int64_t result = (int64_t)center + ((int64_t)sample * amplitude) / 32767;
  if (result < INT32_MIN || result > INT32_MAX) return false;
  voltage = result;
  return true;
}

DsHarmonizerResult dsHarmonizerCvSample(DsCvHarmonizer& cv, const DsNoteMapContext& harmony,
                                        DsMidiNotes& notes, int32_t voltage) {
  if (!dsHarmonizerValid(cv.config)) return DS_HARM_INVALID;
  if (!cv.config.enabled) return DS_HARM_SILENT;
  int32_t mapped;
  if (!dsMapNote(harmony, cv.config.map, dsHarmonizerVoltageIndex(voltage), cv.config.octave, mapped))
    return DS_HARM_INVALID;
  mapped += 36;
  DsHarmonizerResult result = DS_HARM_SILENT;
  if (cv.chordRetrigger || !cv.autoRest || !cv.hasPrevious || cv.previousNote != mapped)
    result = dsHarmonizerPlay(cv.config, notes, mapped);
  if (result == DS_HARM_BUSY || result == DS_HARM_INVALID) return result;
  if (mapped < INT16_MIN || mapped > INT16_MAX) return DS_HARM_INVALID;
  cv.previousNote = mapped;
  cv.hasPrevious = true;
  cv.chordRetrigger = false;
  return result;
}

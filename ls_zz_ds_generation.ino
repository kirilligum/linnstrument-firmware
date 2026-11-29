/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/generator.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

boolean dsGeneratorSessionBegin(DsGeneratorSession& session, const DsGeneratorSong& song,
                                 DsGeneratorScope scope, uint16_t watchdog) {
  if (scope > DS_GEN_SEQUENCE || !watchdog || !(song.tempo >= 1 && song.tempo <= 300) ||
      song.scale < 1 || song.scale > 9 || song.tonic < -12 || song.tonic > 12 ||
      song.chordOctave < -4 || song.chordOctave > 4 || song.chordLength < 1 || song.chordLength > 16 ||
      song.chordDivision < 1 || song.chordDivision > 57 || song.chordDuration > 57 ||
      song.chordAlgorithm < 1 || song.chordAlgorithm > 4 || song.sequenceAlgorithm < 1 || song.sequenceAlgorithm > 10 ||
      song.selectedTrack > 2 || song.firstTrackDivision < 1 || song.firstTrackDivision > 57 ||
      song.previousThird > 7 || song.sequence.octave < -4 || song.sequence.octave > 4) return false;
  DsGeneratorSession next = {};
  next.original = song;
  next.staged = song;
  next.scope = scope;
  next.watchdog = watchdog;
  next.status = DS_GEN_BUSY;
  next.stage = scope == DS_GEN_CHORD ? 7 : (scope == DS_GEN_SEQUENCE ? 9 : 0);
  session = next;
  return true;
}

boolean dsGeneratorSessionCancel(DsGeneratorSession& session) {
  if (session.status != DS_GEN_BUSY) return false;
  session.status = DS_GEN_CANCELLED;
  return true;
}

boolean dsGeneratorSessionCommit(const DsGeneratorSession& session, DsGeneratorSong& song) {
  if (session.status != DS_GEN_DONE) return false;
  song = session.staged;
  return true;
}

DsGeneratorStatus dsGeneratorSessionService(DsGeneratorSession& session, DsRandomDraw draw,
                                             void* context, byte budget) {
  if (session.status != DS_GEN_BUSY || !draw || !budget) return DS_GEN_INVALID;
  while (budget--) {
    DsGeneratorSong& song = session.staged;
    int value;
    switch (session.stage) {
      case 0:
        if (!dsChordGeneratorDraw(draw, context, -1, 0, value)) return session.status = DS_GEN_INVALID;
        song.chordOctave = value;
        session.stage = session.scope == DS_GEN_FULL ? 1 : 2;
        break;
      case 1:
        if (!dsChordGeneratorDraw(draw, context, -1, 1, value)) return session.status = DS_GEN_INVALID;
        song.sequence.octave = value;
        session.stage = 2;
        break;
      case 2:
        if (!dsChordGeneratorDraw(draw, context, -6, 6, value)) return session.status = DS_GEN_INVALID;
        song.tonic = value;
        session.stage = 3;
        break;
      case 3:
        if (song.internalClock) {
          if (!dsChordGeneratorDraw(draw, context, 50, 140, value)) return session.status = DS_GEN_INVALID;
          song.tempo = value;
        }
        session.stage = 4;
        break;
      case 4:
        if (!dsChordGeneratorDraw(draw, context, 1, 9, value)) return session.status = DS_GEN_INVALID;
        song.scale = value;
        session.stage = session.scope == DS_GEN_FULL ? 5 : 6;
        break;
      case 5:
        if (!dsChordGeneratorDraw(draw, context, 1, 2, value)) return session.status = DS_GEN_INVALID;
        song.sequence.noteMap = value;
        song.sequence.startMode = 1;
        song.sequence.resetMode = 4;
        session.stage = 6;
        break;
      case 6:
        song.chordDivision = song.chordDuration = 15;
        session.stage = 7;
        break;
      case 7:
        if (!dsChordGeneratorBegin(session.chord, song.scale, song.chordAlgorithm,
                                    song.chordDivision, song.previousThird, session.watchdog)) return session.status = DS_GEN_INVALID;
        session.stage = 8;
        break;
      case 8: {
        DsChordGenerationResult status = dsChordGeneratorService(session.chord, draw, context, 1);
        if (status == DS_CHORD_GEN_WATCHDOG) return session.status = DS_GEN_WATCHDOG;
        if (status == DS_CHORD_GEN_INVALID) return session.status = DS_GEN_INVALID;
        if (status == DS_CHORD_GEN_DONE) {
          memcpy(song.chordRows, session.chord.result.rows, sizeof(song.chordRows));
          song.chordLength = session.chord.result.length;
          song.chordDivision = session.chord.result.division;
          song.previousThird = session.chord.result.previousThird;
          session.stage = session.scope == DS_GEN_FULL ? 9 : 10;
        }
        break;
      }
      case 9:
        if (!dsGenerateSequence(song.sequence, draw, context, song.tempo, song.selectedTrack,
                                song.firstTrackDivision, song.sequenceAlgorithm, song.sequence.octave)) return session.status = DS_GEN_INVALID;
        if (song.selectedTrack == 0) song.firstTrackDivision = song.sequence.division;
        session.stage = 10;
        break;
      case 10:
        return session.status = DS_GEN_DONE;
      default:
        return session.status = DS_GEN_INVALID;
    }
  }
  return DS_GEN_BUSY;
}

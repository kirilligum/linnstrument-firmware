/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/generator.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

byte dsChordGeneratorType(byte scale, int degree, boolean wrap) {
  static const byte diminished[9] = {64, 2, 66, 96, 32, 16, 8, 4, 1};
  static const byte augmented[9] = {0, 0, 4, 4, 0, 0, 0, 0, 0};
  if (scale < 1 || scale > 9) return 0;
  if (wrap) { degree = (degree - 1) % 7; if (degree < 0) degree += 7; ++degree; }
  if (degree < 1 || degree > 7) return 0;
  byte bit = 1u << (degree - 1);
  return diminished[scale - 1] & bit ? 2 : (augmented[scale - 1] & bit ? 3 : 1);
}

boolean dsChordGeneratorBegin(DsChordGenerationTask& task, byte scale, byte algorithm,
                               byte division, byte previousThird, uint16_t watchdog) {
  if (scale < 1 || scale > 9 || algorithm < 1 || algorithm > 4 || division < 1 ||
      division > 57 || previousThird > 7 || !watchdog) return false;
  DsChordGenerationTask next = {};
  next.scale = scale;
  next.result.algorithm = algorithm;
  next.result.division = division;
  next.third = previousThird;
  next.watchdog = watchdog;
  next.running = true;
  for (byte degree = 1; degree <= 7; ++degree) {
    if (dsChordGeneratorType(scale, degree, false) == 1) next.safe[next.safeCount++] = degree;
  }
  if (next.safeCount < 4) return false;
  task = next;
  return true;
}

boolean dsChordGeneratorCancel(DsChordGenerationTask& task) {
  if (!task.running) return false;
  task.running = false;
  return true;
}

boolean dsChordGeneratorDraw(DsRandomDraw draw, void* context, int low, int high, int& result) {
  if (!draw || low > high || high - low >= 255) return false;
  byte width = high - low + 1;
  byte value = draw(context, width);
  if (!value || value > width) return false;
  result = low + value - 1;
  return true;
}

DsChordGenerationResult dsChordGeneratorService(DsChordGenerationTask& task, DsRandomDraw draw,
                                                 void* context, byte budget) {
  if (!task.running || !draw || !budget) return DS_CHORD_GEN_INVALID;
  while (budget--) {
    if (task.operations >= task.watchdog) { task.running = false; return DS_CHORD_GEN_WATCHDOG; }
    ++task.operations;
    int value;
    switch (task.stage) {
      case 0:
        if (task.result.algorithm == 1) {
          if (!dsChordGeneratorDraw(draw, context, 2, 4, value)) return DS_CHORD_GEN_INVALID;
          task.result.algorithm = value;
        }
        task.index = 0;
        task.stage = task.result.algorithm == 2 ? 1 : (task.result.algorithm == 3 ? 4 : 8);
        break;
      case 1:
        if (!dsChordGeneratorDraw(draw, context, 1, task.safeCount, value)) return DS_CHORD_GEN_INVALID;
        task.progression[0] = task.safe[value - 1];
        task.index = 1;
        task.stage = 2;
        break;
      case 2: {
        byte kind = dsChordGeneratorType(task.scale, task.progression[task.index - 1], true);
        if (kind == 2) value = task.progression[task.index - 1] - 1;
        else if (kind == 3) value = task.progression[task.index - 1] + 1;
        else if (!dsChordGeneratorDraw(draw, context, 1, 7, value)) return DS_CHORD_GEN_INVALID;
        task.progression[task.index++] = value;
        if (task.index == 4) {
          kind = dsChordGeneratorType(task.scale, task.progression[3], false);
          if (kind == 2) task.progression[0] = task.progression[3] - 1;
          else if (kind == 3) task.progression[0] = task.progression[3] + 1;
          kind = dsChordGeneratorType(task.scale, task.progression[0], true);
          task.stage = kind == 2 || kind == 3 ? 1 : 3;
        }
        break;
      }
      case 3:
        if (!dsChordGeneratorDraw(draw, context, 1, 8, value)) return DS_CHORD_GEN_INVALID;
        task.result.length = 4;
        for (byte i = 0; i < 4; ++i) task.result.rows[i] = task.progression[i] < value ? task.progression[i] + 7 : task.progression[i];
        task.stage = 13;
        break;
      case 4:
        if (!dsChordGeneratorDraw(draw, context, 1, 100, value)) return DS_CHORD_GEN_INVALID;
        task.octave = value > 50 ? 0 : 7;
        task.stage = 5;
        break;
      case 5:
        if (!dsChordGeneratorDraw(draw, context, 1, task.safeCount, value)) return DS_CHORD_GEN_INVALID;
        task.first = value;
        task.stage = task.third && task.third != task.first ? 7 : 6;
        break;
      case 6:
        if (!dsChordGeneratorDraw(draw, context, 1, task.safeCount, value)) return DS_CHORD_GEN_INVALID;
        task.third = value;
        if (task.third != task.first) task.stage = 7;
        break;
      case 7: {
        int first = task.first + task.octave, third = task.third + task.octave;
        int low = 1 - (first < third ? first : third);
        int high = 14 - (first > third ? first : third);
        if (low < -10) low = -10;
        if (high > 10) high = 10;
        if (!dsChordGeneratorDraw(draw, context, low, high, value)) return DS_CHORD_GEN_INVALID;
        if (!value || value == 7 || value == -7) break;
        task.progression[0] = first; task.progression[1] = first + value;
        task.progression[2] = third; task.progression[3] = third + value;
        boolean unsafe = false;
        for (byte i = 0; i < 4; ++i) if (dsChordGeneratorType(task.scale, task.progression[i], true) != 1) unsafe = true;
        if (unsafe) task.stage = 4;
        else {
          task.result.length = 4;
          for (byte i = 0; i < 4; ++i) task.result.rows[i] = task.progression[i];
          task.stage = 13;
        }
        break;
      }
      case 8:
        task.result.length = 8;
        task.result.division = 10;
        for (byte i = 0; i < task.safeCount; ++i) task.progression[i] = task.safe[i];
        task.index = task.safeCount;
        task.stage = 9;
        break;
      case 9:
        if (task.index > 1) {
          if (!dsChordGeneratorDraw(draw, context, 1, task.index, value)) return DS_CHORD_GEN_INVALID;
          int8_t swap = task.progression[task.index - 1];
          task.progression[task.index - 1] = task.progression[value - 1];
          task.progression[value - 1] = swap;
          --task.index;
          break;
        }
        if (task.progression[0] - task.progression[1] > 3) task.progression[1] += 7;
        if (task.progression[1] - task.progression[0] > 3) task.progression[0] += 7;
        task.result.rows[0] = task.progression[0];
        task.result.rows[4] = task.progression[1];
        task.stage = 10;
        break;
      case 10:
        task.picked = 0;
        if (task.progression[0] < 14 && dsChordGeneratorType(task.scale, (task.progression[0] - 1) % 7 + 2, false) == 2) task.picked = 1;
        if (!task.picked) { task.stage = 11; break; }
        if (!dsChordGeneratorDraw(draw, context, 1, 100, value)) return DS_CHORD_GEN_INVALID;
        if (value <= 25) { task.result.rows[3] = task.progression[1]; task.result.rows[7] = task.progression[0] + 1; task.stage = 13; }
        else task.stage = 11;
        break;
      case 11:
        task.picked = 0;
        if (task.progression[0] > 1 && dsChordGeneratorType(task.scale, (task.progression[0] - 1) % 7, false) == 3) task.picked = 1;
        if (!task.picked) { task.stage = 12; break; }
        if (!dsChordGeneratorDraw(draw, context, 1, 100, value)) return DS_CHORD_GEN_INVALID;
        if (value <= 25) { task.result.rows[7] = task.progression[0] - 1; task.stage = 13; }
        else task.stage = 12;
        break;
      case 12: {
        if (!dsChordGeneratorDraw(draw, context, 1, 100, value)) return DS_CHORD_GEN_INVALID;
        int root = task.progression[0], a = task.progression[2], b = task.progression[3];
        int deltaA = root > a ? root - a : a - root;
        int deltaB = root > b ? root - b : b - root;
        int highA = root > a + 7 ? root - a - 7 : a + 7 - root;
        int highB = root > b + 7 ? root - b - 7 : b + 7 - root;
        if (deltaA >= highA) a += 7;
        if (deltaB >= highB) b += 7;
        if (value <= 20) task.result.rows[3] = a;
        else if (value <= 40) task.result.rows[7] = a;
        else if (value <= 60) task.result.rows[3] = task.result.rows[7] = a;
        else if (value <= 80) { task.result.rows[3] = a; task.result.rows[7] = b; }
        task.stage = 13;
        break;
      }
      case 13:
        task.result.previousThird = task.third;
        task.running = false;
        return DS_CHORD_GEN_DONE;
      default:
        task.running = false;
        return DS_CHORD_GEN_INVALID;
    }
  }
  return DS_CHORD_GEN_BUSY;
}

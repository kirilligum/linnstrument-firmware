/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

#include <float.h>

void dsParamEventInit(DsParamEventTask& task) {
  memset(&task, 0, sizeof(task));
}

void dsParamEventCancel(DsParamEventTask& task) {
  if (task.status == DS_PARAM_EVENT_RUNNING) task.status = DS_PARAM_EVENT_CANCELLED;
}

// Exact integer part of any finite binary64 magnitude, up to 1024 bits.
void dsParamEventInitCount(DsParamEventTask& task) {
  static_assert(sizeof(double) == sizeof(uint64_t) && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
                "parameter counts require binary64 doubles");
  memset(task.remaining, 0, sizeof(task.remaining));
  task.highest = 255;
  task.infinite = false;
  uint64_t bits = 0;
  memcpy(&bits, &task.value, sizeof(bits));
  uint16_t exponent = (bits >> 52) & 0x7ffu;
  if (exponent == 0x7ffu) { task.infinite = true; return; }
  if (exponent < 1023) return;
  uint64_t significand = (bits & 0x000fffffffffffffull) | (1ull << 52);
  int16_t shift = (int16_t)exponent - 1023 - 52;
  for (byte bit = 0; bit <= 52; ++bit) {
    int16_t position = shift + bit;
    if (position < 0 || !(significand & (1ull << bit))) continue;
    byte limb = position / 32;
    task.remaining[limb] |= 1ul << (position % 32);
    if (task.highest == 255 || limb > task.highest) task.highest = limb;
  }
}

void dsParamEventConsumeCount(DsParamEventTask& task) {
  if (task.infinite || task.highest == 255) return;
  for (byte limb = 0; limb <= task.highest; ++limb) {
    if (task.remaining[limb]) { --task.remaining[limb]; break; }
    task.remaining[limb] = 0xffffffffu;
  }
  while (task.highest && !task.remaining[task.highest]) --task.highest;
  if (!task.highest && !task.remaining[0]) task.highest = 255;
}

// The caller must serialize target edits until this task ends. Busy callbacks
// must leave their target and random state unchanged, and must not block.
boolean dsParamEventBegin(DsParamEventTask& task, const DsParamEventOps& ops,
                          uint16_t target, byte operation, byte limit, boolean raw,
                          double value, double minimum, double maximum) {
  if (task.status == DS_PARAM_EVENT_RUNNING || operation > DS_PARAM_WANDER ||
      limit > DS_PARAM_LIMIT_WRAP || value != value || minimum != minimum || maximum != maximum ||
      !ops.get || !ops.set || !ops.delta || !ops.draw) return false;
  task.ops = ops;
  task.target = target;
  task.operation = operation;
  task.limit = limit;
  task.raw = raw;
  task.value = value;
  task.minimum = minimum;
  task.maximum = maximum;
  task.stage = 0;
  task.status = DS_PARAM_EVENT_RUNNING;
  return true;
}

DsParamEventStatus dsParamEventService(DsParamEventTask& task, byte budget) {
  if (task.status != DS_PARAM_EVENT_RUNNING || !budget) return task.status;
  for (byte work = 0; work < budget && task.status == DS_PARAM_EVENT_RUNNING; ++work) {
    DsParamCall result = DS_PARAM_READY;
    if (task.stage == 0) {
      if (task.operation == DS_PARAM_WANDER) {
        byte draw = 0;
        result = task.ops.draw(task.ops.context, 2, draw);
        if (result == DS_PARAM_READY) {
          if (draw < 1 || draw > 2) result = DS_PARAM_ERROR;
          else if (draw == 1) task.value = -task.value;
        }
      }
      if (result == DS_PARAM_READY) {
        dsParamEventInitCount(task);
        task.stage = 1;
      }
    }
    else if (task.stage == 1) {
      if (task.operation == DS_PARAM_SET) {
        result = task.ops.set(task.ops.context, task.target, task.raw, task.value);
        if (result == DS_PARAM_READY) task.status = DS_PARAM_EVENT_DONE;
      }
      else if (task.limit == DS_PARAM_LIMIT_OFF) {
        result = task.ops.delta(task.ops.context, task.target, task.value);
        if (result == DS_PARAM_READY) task.status = DS_PARAM_EVENT_DONE;
      }
      else if (task.value == 0) task.status = DS_PARAM_EVENT_DONE;
      else {
        double current = 0;
        result = task.ops.get(task.ops.context, task.target, task.raw, current);
        if (result == DS_PARAM_READY) {
          boolean outside = task.value > 0 ? current < task.minimum : current > task.maximum;
          if (outside) {
            result = task.ops.set(task.ops.context, task.target, task.raw,
                                  task.value > 0 ? task.minimum : task.maximum);
            if (result == DS_PARAM_READY) task.status = DS_PARAM_EVENT_DONE;
          }
          else task.stage = 2;
        }
      }
    }
    else {
      if (!task.infinite && task.highest == 255) { task.status = DS_PARAM_EVENT_DONE; continue; }
      double current = 0;
      result = task.ops.get(task.ops.context, task.target, task.raw, current);
      if (result == DS_PARAM_READY) {
        boolean boundary = task.value > 0 ? current >= task.maximum : current <= task.minimum;
        if (boundary) {
          double bound = task.value > 0 ? task.maximum : task.minimum;
          if (task.limit == DS_PARAM_LIMIT_WRAP)
            bound = task.value > 0 ? task.minimum : task.maximum;
          result = task.ops.set(task.ops.context, task.target, task.raw, bound);
          if (result == DS_PARAM_READY && task.limit == DS_PARAM_LIMIT_CLAMP)
            task.status = DS_PARAM_EVENT_DONE;
        }
        else result = task.ops.delta(task.ops.context, task.target, task.value > 0 ? 1 : -1);
        if (result == DS_PARAM_READY && task.status == DS_PARAM_EVENT_RUNNING)
          dsParamEventConsumeCount(task);
      }
    }
    if (result != DS_PARAM_READY && result != DS_PARAM_BUSY) task.status = DS_PARAM_EVENT_FAILED;
    if (result == DS_PARAM_BUSY) break;
  }
  return task.status;
}

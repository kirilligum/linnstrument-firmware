/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <float.h>
#include <math.h>

// This registry reflects targets currently executable by this firmware. The
// upstream lookup contains additional targets which remain unavailable.
DsEventDraftSpec dsEventDraftTarget(DsEngine& engine, uint16_t target, boolean generatorAvailable) {
  DsEventDraftSpec result = {DS_EVENT_DRAFT_UNAVAILABLE, 0, 0};
  DsEngineNumberRef numeric;
  if (dsEngineNumberTarget(engine, target, numeric)) {
    result.kind = DS_EVENT_DRAFT_NUMBER;
    result.minimum = numeric.minimum;
    result.maximum = numeric.maximum;
    result.fractional = numeric.floatingValue != NULL;
    return result;
  }
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  if (dsEngineOptionTarget(engine, target, maximum, number, muted)) {
    result.kind = DS_EVENT_DRAFT_OPTION;
    result.minimum = 1;
    result.maximum = maximum;
    return result;
  }
  byte track = 0;
  DsSeqSignal signal = DS_SEQ_TRIGGER_START;
  if (dsEngineTriggerTarget(target, track, signal) ||
      (engine.virtualCv && engine.virtualCv->owner == &engine && dsVirtualCvIsTrigger(target))) result.kind = DS_EVENT_DRAFT_TRIGGER;
  else if (target >= DS_TARGET_SEQ_SHUFFLE_1 && target <= DS_TARGET_SEQ_SHUFFLE_LOOP_1 + 2 * DS_TARGET_SEQ_STRIDE) {
    uint16_t offset = target - DS_TARGET_SEQ_SHUFFLE_1;
    if (offset / DS_TARGET_SEQ_STRIDE < 3 && offset % DS_TARGET_SEQ_STRIDE <= 1) result.kind = DS_EVENT_DRAFT_ACTION;
  }
  else if (generatorAvailable && target >= DS_TARGET_CHORD_GENERATE && target <= DS_TARGET_GENERATE)
    result.kind = DS_EVENT_DRAFT_ACTION;
  return result;
}

static boolean dsEventDraftFinite(double value) { return value == value && value >= -DBL_MAX && value <= DBL_MAX; }
static boolean dsEventDraftInteger(double value) { return dsEventDraftFinite(value) && trunc(value) == value; }

boolean dsEventDraftValidate(DsEngine& engine, const DsEventRecord& record, boolean generatorAvailable) {
  if (record.order < 1 || record.order > 2 || record.probability > 100 ||
      !dsEventDraftFinite(record.value) || !dsEventDraftFinite(record.minimum) || !dsEventDraftFinite(record.maximum))
    return false;
  DsEventDraftSpec spec = dsEventDraftTarget(engine, record.target, generatorAvailable);
  if (spec.kind == DS_EVENT_DRAFT_TRIGGER) return record.operation == DS_PARAM_TRIGGER && !record.flags;
  if (spec.kind == DS_EVENT_DRAFT_ACTION) return record.operation == DS_EVENT_INVOKE && !record.flags;
  if (spec.kind != DS_EVENT_DRAFT_NUMBER && spec.kind != DS_EVENT_DRAFT_OPTION) return false;
  if (record.flags & ~(DS_EVENT_PARAM_RAW | DS_EVENT_PARAM_LIMIT_MASK) || record.flags & DS_EVENT_PARAM_RAW) return false;
  byte limit = (record.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1;
  if (limit > DS_PARAM_LIMIT_WRAP || (record.operation == DS_PARAM_RANDOM && limit == DS_PARAM_LIMIT_WRAP)) return false;
  if (record.operation > DS_PARAM_WANDER && record.operation != DS_PARAM_RANDOM) return false;
  if (record.operation != DS_PARAM_RANDOM && spec.kind == DS_EVENT_DRAFT_NUMBER && !spec.fractional && !dsEventDraftInteger(record.value)) return false;
  if (record.operation == DS_PARAM_SET && (record.value < spec.minimum || record.value > spec.maximum)) return false;
  if (limit != DS_PARAM_LIMIT_OFF &&
      ((!spec.fractional && (!dsEventDraftInteger(record.minimum) || !dsEventDraftInteger(record.maximum))) ||
       record.minimum < spec.minimum || record.maximum > spec.maximum || record.minimum > record.maximum)) return false;
  return true;
}

boolean dsEventDraftDefault(DsEngine& engine, uint16_t target, boolean generatorAvailable, DsEventRecord& record) {
  DsEventDraftSpec spec = dsEventDraftTarget(engine, target, generatorAvailable);
  if (spec.kind == DS_EVENT_DRAFT_UNAVAILABLE) return false;
  DsEventRecord next = {};
  next.target = target;
  next.order = target == DS_TARGET_CHORD_DIVISION ? 1 : 2;
  next.probability = 100;
  next.minimum = spec.minimum;
  next.maximum = spec.maximum;
  if (spec.kind == DS_EVENT_DRAFT_TRIGGER) next.operation = DS_PARAM_TRIGGER;
  else if (spec.kind == DS_EVENT_DRAFT_ACTION) next.operation = DS_EVENT_INVOKE;
  else {
    next.operation = DS_PARAM_SET;
    if (dsEngineParamGet(&engine, target, false, next.value) != DS_PARAM_READY) return false;
  }
  if (!dsEventDraftValidate(engine, next, generatorAvailable)) return false;
  record = next;
  return true;
}

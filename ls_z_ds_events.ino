/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

// The caller provides a coherent snapshot for all reads within this call.
boolean dsEventRunStep(void* raw, DsEngine& engine, byte segment, byte step, byte order) {
  if (!raw || segment < 1 || segment > 64 || step < 1 || step > 16 || order < 1 || order > 2) return false;
  DsEventRunner& runner = *(DsEventRunner*)raw;
  if (!runner.read || !runner.apply || !runner.randomDraw) return false;
  DsEventRecord records[15];
  uint16_t present = 0;
  for (byte lane = 0; lane < 15; ++lane) {
    DsEventRead result = runner.read(runner.context, segment, step, lane + 1, records[lane]);
    if (result == DS_EVENT_ABSENT) continue;
    if (result != DS_EVENT_READY || records[lane].order < 1 || records[lane].order > 2 ||
        records[lane].probability > 100) return false;
    present |= 1u << lane;
  }
  for (byte lane = 0; lane < 15; ++lane) {
    if (!(present & (1u << lane)) || records[lane].order != order) continue;
    byte probability = records[lane].probability;
    if (probability != 100) {
      byte draw = runner.randomDraw(runner.context, 100);
      if (draw < 1 || draw > 100) return false;
      if (draw > probability) continue;
    }
    if (!runner.apply(runner.context, engine, records[lane])) return false;
  }
  return true;
}

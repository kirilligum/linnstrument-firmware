/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/lattice.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

void dsLatticeContinuationInit(DsLatticeContinuation& task) {
  memset(&task, 0, sizeof(task));
}

boolean dsLatticeAsyncBegin(DsLatticeContinuation& task, DsLattice& lattice,
                            DsLatticeAsyncCallback callback, void* context) {
  if (task.active || task.servicing || lattice.pulsing || lattice.fault || !callback) return false;
  task.lattice = &lattice;
  task.callback = callback;
  task.context = context;
  task.part = 0;
  task.paused = !lattice.enabled;
  task.stage = task.paused ? 4 : 0;
  task.resuming = false;
  task.active = true;
  lattice.pulsing = true;
  return true;
}

void dsLatticeAsyncAbort(DsLatticeContinuation& task) {
  if (!task.active) return;
  task.lattice->fault = true;
  if (task.servicing) return;
  task.lattice->pulsing = false;
  task.active = false;
}

// A pending callback resumes with the same arguments and resume=true. It must
// not repeat work already performed before returning pending.
DsLatticeAsyncResult dsLatticeAsyncService(DsLatticeContinuation& task, byte budget) {
  if (!task.active || task.servicing || !task.lattice || !task.callback || !budget)
    return DS_LATTICE_ASYNC_INVALID;
  DsLattice& lattice = *task.lattice;
  if (lattice.fault || !lattice.pulsing) {
    lattice.fault = true;
    lattice.pulsing = false;
    task.active = false;
    return DS_LATTICE_ASYNC_ERROR;
  }
  task.servicing = true;
  for (byte work = 0; work < budget && task.active; ++work) {
    if (task.stage == 0) {
      if (task.part == DS_LATTICE_PARTS) {
        ++lattice.transport;
        lattice.pulsing = false;
        task.active = false;
        continue;
      }
      boolean pre = false;
      if (!dsSprocketBegin(lattice.parts[task.part], lattice.transport, pre)) {
        lattice.fault = true;
        break;
      }
      task.stage = pre && task.part == DS_LATTICE_CHORD ? 1 : 2;
    }
    else if (task.stage == 2) {
      boolean action = false;
      if (!dsSprocketEnd(lattice.parts[task.part], action)) { lattice.fault = true; break; }
      if (action) task.stage = 3;
      else { ++task.part; task.stage = 0; }
    }
    else {
      DsLatticePart part = task.stage == 4 ? DS_LATTICE_NOTES : (DsLatticePart)task.part;
      boolean pre = task.stage == 1;
      if (task.stage == 3) lattice.parts[task.part].downbeat = !lattice.parts[task.part].downbeat;
      DsLatticeAsyncResult result = task.callback(task.context, lattice, part, pre,
                                                   lattice.transport, task.resuming);
      if (task.stage == 3) lattice.parts[task.part].downbeat = !lattice.parts[task.part].downbeat;
      if (lattice.fault) break;
      if (result == DS_LATTICE_ASYNC_PENDING) { task.resuming = true; break; }
      if (result != DS_LATTICE_ASYNC_READY) { lattice.fault = true; break; }
      task.resuming = false;
      if (task.stage == 4) { lattice.pulsing = false; task.active = false; }
      else if (task.stage == 1) task.stage = 2;
      else { ++task.part; task.stage = 0; }
    }
  }
  task.servicing = false;
  if (lattice.fault) {
    lattice.pulsing = false;
    task.active = false;
    return DS_LATTICE_ASYNC_ERROR;
  }
  return task.active ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_READY;
}

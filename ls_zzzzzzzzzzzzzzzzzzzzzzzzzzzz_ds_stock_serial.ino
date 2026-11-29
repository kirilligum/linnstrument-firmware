/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

enum DsStockSerialPhase {
  DS_STOCK_SERIAL_IDLE, DS_STOCK_SERIAL_OBJECT, DS_STOCK_SERIAL_LENGTH,
  DS_STOCK_SERIAL_DATA, DS_STOCK_SERIAL_CHECK, DS_STOCK_SERIAL_CRC,
  DS_STOCK_SERIAL_CONFIRM, DS_STOCK_SERIAL_DONE, DS_STOCK_SERIAL_RESTORE_LENGTH,
  DS_STOCK_SERIAL_RESTORE_READY, DS_STOCK_SERIAL_RESTORE_DATA, DS_STOCK_SERIAL_RESTORE_CHECK,
  DS_STOCK_SERIAL_RESTORE_CRC, DS_STOCK_SERIAL_RESTORE_CONFIRM, DS_STOCK_SERIAL_RESTORE_VALIDATE,
  DS_STOCK_SERIAL_RESTORE_RELEASE
};

struct DsStockSerial {
  DsMemorySource source;
  uint32_t lastProgress;
  uint16_t offset;
  byte object;
  byte sent;
  byte word[4];
  DsStockSerialPhase phase;
  DsStockFileStatus outcome;
  bool restoring;
  bool valid;
  byte globals[sizeof(DsStockLibraryPreferences) + DS_MASK_BANK_BYTES];
};
static DsStockSerial dsStockSerial = {};

void dsStockSerialAbort() {
  if (dsStockSerial.phase == DS_STOCK_SERIAL_IDLE) return;
  if (dsStockSerial.restoring) dsStockFileCancel(dsStockProduct.files.file);
  dsStockSerial.phase = DS_STOCK_SERIAL_IDLE;
  waitingForCommands = false;
}

void dsStockSerialBegin(bool restoring) {
  dsStockSerial.restoring = restoring;
  dsStockSerial.phase = DS_STOCK_SERIAL_OBJECT;
  dsStockSerial.lastProgress = millis();
}

static bool dsStockSerialObject(byte index) {
  DsStockSerial& transfer = dsStockSerial;
  const DsStockProduct& product = dsStockProduct;
  if (LINNMODEL != 200 || product.mode.phase != DS_MODE_INACTIVE || product.library.busy) return false;
  if (index < DS_STOCK_LIBRARY_SLOTS) return dsStockLibrarySong(product.library, index, transfer.source);
  if (index != DS_STOCK_LIBRARY_SLOTS) return false;
  DsStockLibraryPreferences preferences;
  DsMemorySource masks;
  if (!dsStockLibraryGlobals(product.library, preferences, masks)) return false;
  memcpy(transfer.globals, &preferences, sizeof(preferences));
  if (masks.length) memcpy(transfer.globals + sizeof(preferences), masks.bytes, masks.length);
  transfer.source = {transfer.globals, sizeof(preferences) + masks.length};
  return true;
}

static bool dsStockSerialWriteWord(uint32_t value) {
  byte wire[4];
  if (Serial.availableForWrite() < (int)sizeof(wire)) return false;
  dsStorePut32(wire, value);
  Serial.write(wire, sizeof(wire));
  return true;
}

static bool dsStockSerialRead(byte* output, byte count) {
  DsStockSerial& transfer = dsStockSerial;
  while (transfer.sent < count && Serial.available()) {
    output[transfer.sent++] = Serial.read();
    transfer.lastProgress = millis();
  }
  return transfer.sent == count;
}

static bool dsStockSerialBeginRestore(byte index, uint32_t length) {
  DsStockProduct& product = dsStockProduct;
  if (LINNMODEL != 200 || product.mode.phase != DS_MODE_INACTIVE ||
      !dsStockFileAvailable(product.library, product.files.file)) return false;
  if (index == DS_STOCK_LIBRARY_SLOTS)
    return length == sizeof(DsStockLibraryPreferences) || length == sizeof(dsStockSerial.globals);
  return index < DS_STOCK_LIBRARY_SLOTS &&
    (!length || dsStockReceiveBegin(product.library, product.files.file, index, length));
}

// The serial route has no running MIDI producer. Refuse to borrow the
// ordinary arena if the player entered it with live or queued notes.
static bool dsStockSerialBorrowWorkspace() {
  DsStockProduct& product = dsStockProduct;
  if (!dsOrdinaryMappingsAvailable() || product.transfer.phase != DS_TRANSFER_IDLE ||
      !midiOutQueue.empty() || !sysexOutQueue.empty() || guitarTuningPreviewNote != -1) return false;
  for (byte split = 0; split < NUMSPLITS; ++split) {
    if (noteTouchMapping[split].noteCount || (Split[split].sequencer && seqState[split].running)) return false;
    for (const auto& channels : lastValueMidiNotesOn[split]) {
      for (byte count : channels) if (count) return false;
    }
  }
  dsWorkspaceInitialize(product.transfer, NULL);
  return true;
}

static DsStockFileStatus dsStockSerialValidate() {
  const DsStockSerial& transfer = dsStockSerial;
  DsStockProduct& product = dsStockProduct;
  DsStockFileSurface& files = product.files;
  DsStockFile& file = files.file;
  DsEngine& engine = dsWorkspaceArena.dreamsequence.engine;
  if (file.status == DS_STOCK_FILE_RECEIVE || !product.library.busy) {
    dsStockFileBeginImage(files);
    if (!dsWorkspaceSeedRestoreCandidate(micros(), 120, DS_DEFAULT_DIVISIONS, DS_DEFAULT_SWINGS))
      return DS_STOCK_FILE_INVALID;
    if (file.status == DS_STOCK_FILE_RECEIVE) file.status = DS_STOCK_FILE_FLUSH;
    else if (transfer.object == DS_STOCK_LIBRARY_SLOTS) {
      DsStockLibraryPreferences preferences;
      memcpy(&preferences, transfer.globals, sizeof(preferences));
      DsMemorySource masks = {};
      if (transfer.source.length > sizeof(preferences))
        masks = {transfer.globals + sizeof(preferences), DS_MASK_BANK_BYTES};
      if (!dsStockLibraryGlobalsBegin(product.library, file, preferences, masks, engine)) return DS_STOCK_FILE_INVALID;
    }
    else if (!dsStockLibraryDeleteBegin(product.library, file, transfer.object, engine)) return DS_STOCK_FILE_INVALID;
  }
  return dsStockFileService(file, engine, product.records, files.image, files.scratch);
}

static const char* dsStockSerialResult(DsStockFileStatus outcome) {
  if (outcome == DS_STOCK_FILE_DONE) return ackCode;
  if (outcome == DS_STOCK_FILE_INVALID) return "INV\n";
  if (outcome == DS_STOCK_FILE_UNSUPPORTED) return "VER\n";
  return "ERR\n";
}

// Use the updater's 96-byte CRC batches without waiting in the scanner loop.
bool dsStockSerialService() {
  DsStockSerial& transfer = dsStockSerial;
  if (transfer.phase == DS_STOCK_SERIAL_IDLE) return false;
  uint32_t now = millis();
  if (dsOrdinaryMappingsAvailable()) {
    if (!Device.serialMode || calcTimeDelta(now, transfer.lastProgress) > 2000) {
      dsStockSerialAbort();
      return false;
    }
  }
  uint32_t remaining = transfer.source.length - transfer.offset;
  byte batch = remaining < 96 ? remaining : 96;
  switch (transfer.phase) {
    case DS_STOCK_SERIAL_OBJECT:
      if (!Serial.available()) return true;
      transfer.source = {};
      transfer.offset = transfer.sent = 0;
      transfer.object = Serial.read();
      if (transfer.restoring) transfer.phase = DS_STOCK_SERIAL_RESTORE_LENGTH;
      else {
        transfer.valid = dsStockSerialObject(transfer.object);
        transfer.phase = DS_STOCK_SERIAL_LENGTH;
      }
      break;
    case DS_STOCK_SERIAL_LENGTH:
      if (!dsStockSerialWriteWord(transfer.valid ? transfer.source.length : UINT32_MAX)) return true;
      transfer.phase = !transfer.valid ? DS_STOCK_SERIAL_IDLE :
        transfer.source.length ? DS_STOCK_SERIAL_DATA : DS_STOCK_SERIAL_DONE;
      break;
    case DS_STOCK_SERIAL_DATA: {
      int room = Serial.availableForWrite();
      if (room <= 0) return true;
      byte pending = batch - transfer.sent;
      byte count = room < pending ? room : pending;
      size_t sent = Serial.write(transfer.source.bytes + transfer.offset + transfer.sent, count);
      if (!sent) return true;
      transfer.sent += sent;
      if (transfer.sent == batch) transfer.phase = DS_STOCK_SERIAL_CHECK;
      break;
    }
    case DS_STOCK_SERIAL_CHECK:
      if (!Serial.available()) return true;
      if (Serial.read() != CRCCheck) { dsStockSerialAbort(); return true; }
      transfer.phase = DS_STOCK_SERIAL_CRC;
      break;
    case DS_STOCK_SERIAL_CRC:
      if (!dsStockSerialWriteWord(crc_byte_array(transfer.source.bytes + transfer.offset, batch))) return true;
      transfer.phase = DS_STOCK_SERIAL_CONFIRM;
      break;
    case DS_STOCK_SERIAL_CONFIRM: {
      if (!Serial.available()) return true;
      int answer = Serial.read();
      if (answer == CRCOk) transfer.offset += batch;
      else if (answer != CRCWrong) { dsStockSerialAbort(); return true; }
      transfer.sent = 0;
      transfer.phase = transfer.offset == transfer.source.length ? DS_STOCK_SERIAL_DONE : DS_STOCK_SERIAL_DATA;
      break;
    }
    case DS_STOCK_SERIAL_DONE:
      if (Serial.availableForWrite() < 4) return true;
      Serial.write(transfer.restoring ? dsStockSerialResult(transfer.outcome) : ackCode);
      transfer.phase = DS_STOCK_SERIAL_IDLE;
      break;
    case DS_STOCK_SERIAL_RESTORE_LENGTH: {
      if (!dsStockSerialRead(transfer.word, sizeof(transfer.word))) return true;
      const uint32_t length = dsStoreGet32(transfer.word);
      if (!dsStockSerialBeginRestore(transfer.object, length)) {
        transfer.outcome = DS_STOCK_FILE_INVALID;
        transfer.phase = DS_STOCK_SERIAL_DONE;
        break;
      }
      transfer.source.length = length;
      transfer.sent = 0;
      transfer.phase = DS_STOCK_SERIAL_RESTORE_READY;
      break;
    }
    case DS_STOCK_SERIAL_RESTORE_READY:
      if (Serial.availableForWrite() < 4) return true;
      Serial.write(ackCode);
      transfer.phase = remaining ? DS_STOCK_SERIAL_RESTORE_DATA : DS_STOCK_SERIAL_RESTORE_VALIDATE;
      break;
    case DS_STOCK_SERIAL_RESTORE_DATA:
      if (!dsStockSerialRead(transfer.globals + (transfer.object == DS_STOCK_LIBRARY_SLOTS ? transfer.offset : 0), batch))
        return true;
      transfer.sent = 0;
      transfer.phase = DS_STOCK_SERIAL_RESTORE_CHECK;
      break;
    case DS_STOCK_SERIAL_RESTORE_CHECK:
      if (!Serial.availableForWrite()) return true;
      Serial.write(CRCCheck);
      transfer.phase = DS_STOCK_SERIAL_RESTORE_CRC;
      break;
    case DS_STOCK_SERIAL_RESTORE_CRC:
      if (!dsStockSerialRead(transfer.word, sizeof(transfer.word))) return true;
      transfer.phase = DS_STOCK_SERIAL_RESTORE_CONFIRM;
      break;
    case DS_STOCK_SERIAL_RESTORE_CONFIRM: {
      if (!Serial.availableForWrite()) return true;
      const bool globals = transfer.object == DS_STOCK_LIBRARY_SLOTS;
      const byte* data = transfer.globals + (globals ? transfer.offset : 0);
      transfer.valid = dsStoreGet32(transfer.word) == crc_byte_array(data, batch);
      if (transfer.valid && !globals && !dsStockSaveChunk(&dsStockProduct.files.file, transfer.offset, data, batch)) {
        dsStockFileCancel(dsStockProduct.files.file);
        Serial.write('x');
        transfer.phase = DS_STOCK_SERIAL_IDLE;
        break;
      }
      Serial.write(transfer.valid ? CRCOk : CRCWrong);
      if (transfer.valid) transfer.offset += batch;
      transfer.sent = 0;
      transfer.phase = transfer.offset == transfer.source.length ? DS_STOCK_SERIAL_RESTORE_VALIDATE :
        DS_STOCK_SERIAL_RESTORE_DATA;
      break;
    }
    case DS_STOCK_SERIAL_RESTORE_VALIDATE: {
      DsStockProduct& product = dsStockProduct;
      DsWorkspaceTransfer& workspace = product.transfer;
      if (workspace.phase == DS_TRANSFER_IDLE && !dsStockSerialBorrowWorkspace()) {
        dsStockFileCancel(product.files.file);
        transfer.outcome = DS_STOCK_FILE_IO;
        transfer.phase = DS_STOCK_SERIAL_DONE;
      }
      else if (workspace.phase == DS_TRANSFER_INITIALIZING) dsWorkspaceServiceTakeover(workspace, 512);
      else {
        const DsStockFileStatus result = dsStockSerialValidate();
        if (result >= DS_STOCK_FILE_DONE) {
          dsStockFileCancel(product.files.file);
          dsWorkspaceBeginOrdinaryRestore(workspace);
          transfer.outcome = result;
          transfer.phase = DS_STOCK_SERIAL_RESTORE_RELEASE;
        }
      }
      break;
    }
    case DS_STOCK_SERIAL_RESTORE_RELEASE: {
      DsWorkspaceTransfer& workspace = dsStockProduct.transfer;
      dsWorkspaceServiceRestore(workspace, 64);
      if (workspace.phase == DS_TRANSFER_RESTORED) {
        dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
        dsWorkspaceTransferInit(workspace);
        transfer.phase = DS_STOCK_SERIAL_DONE;
      }
      break;
    }
    default:
      break;
  }
  transfer.lastProgress = now;
  return true;
}

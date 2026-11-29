/* Desktop-only stock library fixture, GPL-3.0. */
#include <atomic>
#include <thread>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

LinnTest* linnTests = NULL;
int linnChecks = 0;
int linnFailures = 0;

static void stockBridgeOutput(const uint8_t* bytes, size_t length) {
  std::fwrite(bytes, 1, length, stdout);
  std::fflush(stdout);
}

static bool stockBridgeSeed() {
  if (!writeInitialProjectSettings() || !dsStockProductBoot() || !dsModeSelectorRequest()) return false;
  Device.calCols[0][0].minY += 1;
  Device.calCols[0][0].fxdRatio = FXD_DIV(FXD_FROM_INT(Device.calCols[0][0].maxY - Device.calCols[0][0].minY), FXD_CALY_FULL_UNIT);
  if (!validateAndHealCalibrationData()) return false;
  Device.calibrated = true;
  Device.calibrationHealed = false;
  Device.calCrc = calculateCalibrationCRC();
  Device.calCrcCalculated = true;
  for (byte project = 0; project < MAX_PROJECTS; ++project) {
    Project.sequencer[0].patterns[0].length = project + 1;
    if (!writeProjectToFlashRaw(project)) return false;
  }
  for (int i = 0; i < 700 && dsStockProductTransitioning(); ++i) {
    dsStockProductService();
    host::advanceMicros(1000);
  }
  if (!dsSurfaceActive()) return false;
  DsStockProduct& product = dsStockProduct;
  DsEngine& engine = *product.mode.engine;
  DsStockFileSurface& files = product.files;
  auto finish = [&]() {
    for (int i = 0; i < 2000 && product.library.busy; ++i)
      dsFileActionsService(product.mode);
    return files.file.status == DS_STOCK_FILE_DONE;
  };
  const byte firstSlot = std::getenv("DS_TEST_STOCK_DEMO_DIR") ? 3 : 0;
  for (byte index = firstSlot; index < DS_STOCK_LIBRARY_SLOTS; ++index) {
    engine.chord.steps[0][0] = index + 2;
    if (dsFileActionsStart(product.mode, DS_FILE_SAVE, index) != DS_PANEL_APPLIED ||
        !finish()) return false;
  }
  DsStockLibraryPreferences preferences = dsStockLibraryDefaults();
  preferences.startup = 3;
  preferences.lastSlot = 2;
  byte encodedMasks[DS_MASK_BANK_BYTES];
  if (!dsMaskBankEncode(engine, encodedMasks, sizeof(encodedMasks))) return false;
  DsMemorySource masks = {encodedMasks, sizeof(encodedMasks)};
  if (!dsStockLibraryGlobalsBegin(product.library, files.file, preferences, masks, engine) || !finish())
    return false;
  if (!dsModeSelectorRequest()) return false;
  for (int i = 0; i < 700 && !dsOrdinaryMappingsAvailable(); ++i) {
    dsStockProductService();
    if (dsSurfaceActive()) dsFileActionsService(product.mode);
    host::advanceMicros(1000);
  }
  return dsOrdinaryMappingsAvailable();
}

static bool stockBridgeBoot(const char* backing) {
  if (!backing) return stockBridgeSeed();
  FILE* input = std::fopen(backing, "rb");
  if (input) {
    size_t read = std::fread(dueFlashStorage.storage, 1, LINN_FAKE_FLASH_SIZE, input);
    std::fclose(input);
    if (read != LINN_FAKE_FLASH_SIZE) return false;
  }
  return initializeStorage() && dsStockProductBoot();
}

int main() {
#if defined(_WIN32)
  if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1) return 2;
#endif
  linn::reset(200);
  const char* backing = std::getenv("LINN_TEST_STOCK_LIBRARY_FLASH");
  if (!stockBridgeBoot(backing) || linnFailures) return 3;
  switchSerialMode(true);
  waitingForCommands = true;
  host::useRealClock(true);
  host::setSerialSink(stockBridgeOutput);

  std::atomic<bool> ended(false);
  std::thread input([&]() {
    byte value;
    while (std::fread(&value, 1, 1, stdin) == 1) host::feedSerial(&value, 1);
    ended = true;
  });
  while (!ended) {
    handleSerialIO();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  input.join();
  if (backing) {
    FILE* output = std::fopen(backing, "wb");
    if (!output) return 4;
    size_t written = std::fwrite(dueFlashStorage.storage, 1, LINN_FAKE_FLASH_SIZE, output);
    if (std::fclose(output) || written != LINN_FAKE_FLASH_SIZE) return 4;
  }
}

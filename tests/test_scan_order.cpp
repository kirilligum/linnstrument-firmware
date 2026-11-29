/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */

TEST(sensor_scan_keeps_the_calibrated_order_on_both_models) {
  for (byte model : {byte(128), byte(200)}) {
    linn::reset(model);
    cellCount = 0;
    const uint16_t expectedCount = model == 200 ? 201 : 129;
    CHECK_EQ(CELLCOUNT, expectedCount);
    uint32_t crc = 0xffffffffu;
    for (uint16_t index = 0; index < expectedCount; ++index) {
      nextSensorCell();
      // The control column keeps its independently rotating row.
      const byte coordinate[] = {sensorCol, sensorCol ? sensorRow : byte(0)};
      crc = dsStoreCrc(crc, coordinate, sizeof(coordinate));
    }
    CHECK_EQ(~crc, model == 200 ? 0x7b808f66u : 0x5388a912u);
    CHECK_EQ(cellCount, 0);
  }
}

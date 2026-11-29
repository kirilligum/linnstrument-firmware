/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_virtual_config_round_trip_and_route_conflicts) {
  linn::reset();
  DsVirtualCvBank bus;
  CHECK(dsVirtualCvBankInit(bus, 0));
  for (byte i = 0; i < 4; ++i) {
    bus.eventValues[i][0] = 0.25 * i;
    bus.eventValues[i][1] = -12.25 + i;
    bus.eventValues[i][2] = -30.125 + i;
    bus.eventValues[i][3] = 500.125 + i;
    bus.eventValues[i][4] = -4000.5 + i;
    bus.eventValues[i][5] = 1.25 + i;
    bus.envelopes[i].config.attackMicros = 100 + i * 1000;
    bus.envelopes[i].config.decayMicros = 100000 + i * 1000;
    bus.envelopes[i].config.releaseMicros = 200000 + i * 1000;
    bus.envelopes[i].config.sustain = 30000 + i;
    bus.envelopes[i].config.attackShape = i;
    bus.envelopes[i].config.legato = i & 1;
    bus.tuningMilliHz[i] = 440000 + i;
    bus.portamentoMicros[i] = i * 1000;
    bus.ccRoutes[i].minimum = -327680 + i;
    bus.ccRoutes[i].maximum = 655360 - i;
    bus.ccRoutes[i].channel = i + 4;
    bus.ccRoutes[i].control = i + 10;
    bus.ccRoutes[i].enabled = true;
  }
  DsVirtualConfigBank captured = {}, decoded = {};
  CHECK(dsVirtualConfigCapture(bus, captured));
  byte encoded[DS_VIRTUAL_CONFIG_BYTES] = {}, repeated[DS_VIRTUAL_CONFIG_BYTES] = {};
  CHECK(dsVirtualConfigEncode(captured, encoded, sizeof(encoded)));
  CHECK(dsVirtualConfigDecode(decoded, encoded, sizeof(encoded)));
  CHECK(decoded.records[3].values[4] == -3997.5);
  CHECK_EQ(decoded.records[3].tuningMilliHz, 440003u);
  CHECK_EQ(decoded.records[3].minimum, -327677);
  CHECK(decoded.records[3].envelope.legato);
  CHECK(dsVirtualConfigEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  for (byte i = 0; i < 4; ++i) {
    bus.buses[i].voltage = 12345;
    bus.envelopes[i].current = 54321;
    bus.ccRoutes[i].sent = true;
    bus.ccRoutes[i].lastSentMicros = 42;
  }
  CHECK(dsVirtualConfigCapture(bus, decoded));
  CHECK(dsVirtualConfigEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  CHECK(!dsVirtualConfigEncode(decoded, (byte*)&decoded, sizeof(encoded)));
  CHECK(!dsVirtualConfigDecode(decoded, (const byte*)&decoded, sizeof(encoded)));
  const struct { uint16_t offset; byte value; } invalid[] = {
    {0, 0}, {66, 5}, {69, 2}, {77, 0xff}, {86, 0}, {87, 128}, {88, 2}
  };
  for (const auto& fault : invalid) {
    memcpy(repeated, encoded, sizeof(repeated));
    repeated[fault.offset] = fault.value;
    CHECK(!dsVirtualConfigDecode(decoded, repeated, sizeof(repeated)));
    CHECK(dsVirtualConfigEncode(decoded, repeated, sizeof(repeated)));
    CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  }
  memcpy(repeated, encoded, sizeof(repeated));
  memset(repeated + 4, 0xff, 8);
  CHECK(!dsVirtualConfigDecode(decoded, repeated, sizeof(repeated)));
  memcpy(repeated, encoded, sizeof(repeated));
  memset(repeated + 70, 0, 4);
  CHECK(!dsVirtualConfigDecode(decoded, repeated, sizeof(repeated)));
  memcpy(repeated, encoded, sizeof(repeated));
  memcpy(repeated + 78, repeated + 82, 4);
  CHECK(!dsVirtualConfigDecode(decoded, repeated, sizeof(repeated)));
  memcpy(repeated, encoded, sizeof(repeated));
  repeated[4 + 85 + 82] = repeated[4 + 82];
  repeated[4 + 85 + 83] = repeated[4 + 83];
  CHECK(!dsVirtualConfigDecode(decoded, repeated, sizeof(repeated)));
  CHECK(dsVirtualConfigEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));

  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsLfoConfigBank lfos;
  CHECK(dsLfoConfigCapture(engine, lfos));
  CHECK(dsModulationConfigsCompatible(lfos, decoded));
  DsCcRoute conflict = {0, 50, 100, 4, 10, 64, true};
  CHECK(dsEngineSetCcRoute(engine, 0, conflict));
  CHECK(dsLfoConfigCapture(engine, lfos));
  CHECK(!dsModulationConfigsCompatible(lfos, decoded));
}

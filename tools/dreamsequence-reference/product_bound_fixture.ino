// Link-only fixture. Both buses are unconfigured. Never flash or run.
volatile bool dsBoundProductProbeEnabled;
volatile DsFramBus dsBoundProductMramBus;
volatile DsFramBus dsBoundProductNorBus;
DsProductIntegration dsBoundProduct = {};
void dsBoundProbe() {
  if (!dsBoundProductProbeEnabled) return;
  DsFramBus mram, nor;
  memcpy(&mram, (const void*)&dsBoundProductMramBus, sizeof(mram));
  memcpy(&nor, (const void*)&dsBoundProductNorBus, sizeof(nor));
  if (dsBoundProduct.status == DS_PRODUCT_IDLE) {
#ifdef DS_BOUND_NETSOL_PROBE
    dsProductBeginNetsol(dsBoundProduct, mram, nor);
#else
    dsProductBegin(dsBoundProduct, mram, nor);
#endif
  }
  if (dsBoundProductProbeEnabled && dsBoundProduct.status == DS_PRODUCT_READY) dsProductRemove(dsBoundProduct);
}

/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_store_overlap_distinguishes_adjacent_and_intersecting_ranges) {
  linn::reset();
  byte bytes[32] = {};
  CHECK(!dsStoreOverlaps(bytes, 10, bytes + 10, 5));
  CHECK(!dsStoreOverlaps(bytes + 10, 5, bytes, 10));
  CHECK(dsStoreOverlaps(bytes, 10, bytes + 9, 5));
  CHECK(dsStoreOverlaps(bytes + 9, 5, bytes, 10));
  CHECK(dsStoreOverlaps(bytes + 5, 4, bytes + 6, 1));
}

# Retained integration: largest emitted function sections

Map: `build/clock-diag-drain-target/diagnostic.map`. The linker failed; this is a synthetic fixture, not a product image.
Section sizes below are post-LTO emitted function sections, including inlined code.
They are not source-file attribution and cannot be added to an overall savings estimate.

| Bytes | Output section | Linker input section |
| ---: | --- | --- |
| 10,040 | text | `.text._Z15handleMidiInputm` |
| 8,172 | text | `.text._Z15handleXYZupdatev` |
| 8,156 | text | `.text.startup.main` |
| 7,788 | ds_text | `.text._Z18dsModeOwnerServiceR11DsModeOwnermtbb.part.0.constprop.0.isra.0` |
| 7,772 | ds_text | `.text._Z16dsProductServicev` |
| 7,580 | text | `.text._Z21dsSurfaceDownSnapshotRK12DsTouchEvent` |
| 7,244 | ds_text | `.text._Z20dsFileStorageServiceR13DsFileStoragemtbb.constprop.0.isra.0` |
| 7,160 | text | `.text._Z18handleTouchReleasev` |
| 6,680 | text | `.text._Z28dsSurfaceOrderedOwnerServiceR21DsSurfaceOrderedOwnermb.constprop.0` |
| 5,988 | text | `.text._Z21handleNonPlayingTouchv` |
| 5,952 | ds_text | `.text._Z23dsSurfaceRuntimeServicem` |
| 5,520 | text | `.text._Z13updateDisplayv` |
| 5,404 | text | `.text._ZL20dsPanelDescribeValueRK12DsPanelStateR8DsEngineR14DsPanelReadoutPKd` |
| 5,304 | ds_text | `.text._Z26dsSurfaceOrderedOwnerAbortR21DsSurfaceOrderedOwnerb.constprop.0.isra.0` |
| 5,240 | ds_text | `.text._Z33dsSurfaceOrderedCompositionActionPvhmyb` |
| 4,972 | text | `.text._Z19modeLoopPerformancev` |
| 4,476 | text | `.text._Z22performContinuousTasksm` |
| 4,476 | ds_text | `.text._Z16dsSurfaceServicem.part.0` |
| 4,400 | ds_text | `.text._Z28dsProductRetryProjectRestoreR20DsProductIntegration.isra.0` |
| 4,384 | ds_text | `.text._Z27dsSurfaceOrderedOwnerAttachR21DsSurfaceOrderedOwnerR6DsModeP19DsPulseTimeIntervaltP12DsTouchEventtth` |
| 3,740 | ds_text | `.text._Z25dsGeneratorSessionServiceR18DsGeneratorSessionPFhPvhES1_h.part.0.constprop.0` |
| 3,196 | ds_text | `.text._ZL26dsSongSettingsEncodeBlocksR8DsEngineR19DsSongSettingsImageR21DsSongSettingsScratch.lto_priv.0` |
| 3,188 | text | `.text.setup` |
| 3,060 | ds_text | `.text._Z21dsSlotWorkflowServiceR14DsSlotWorkflowmtbb.constprop.0` |
| 2,868 | text | `.text._Z20handleSequencerTouchb` |
| 2,656 | ds_text | `.text._Z20dsSongRestoreServiceR17DsSongRestoreTask` |
| 2,584 | ds_probe_rom | `.text._Z16dsEngineDispatchPvR9DsLattice13DsLatticePartby` |
| 2,504 | text | `.text._Z20drawTouchedAnimationhh11CellDisplaya` |
| 2,504 | ds_text | `.text._Z17dsEngineEventPollPvR8DsEngine` |
| 2,488 | ds_text | `.text._Z25dsTimelineClockRunServiceR18DsTimelineClockRun` |
| 2,380 | text | `.text._ZL20dsCommitCaptureStartR17DsBlankFinishTaskR19DsSongSettingsImageR21DsSongSettingsScratch.lto_priv.0` |
| 2,160 | ds_text | `.text._Z21dsAsyncEngineDispatchPvR9DsLattice13DsLatticePartbyb` |
| 2,148 | ds_text | `.text._Z16dsEngineParamSetPvtbd` |
| 2,104 | ds_text | `.text._ZL27dsSurfaceOrderedOwnerUnwindR21DsSurfaceOrderedOwner.lto_priv.0` |
| 1,860 | text | `.text._Z18dsPanelEditDeltaAtR12DsPanelStateR8DsEnginesm` |
| 1,760 | text | `.text._Z27dsWorkspaceActivateBootSongR19DsWorkspaceTransferR6DsModeR14DsBootLoadTaskR18DsMappedEventPhaseR21DsChordSnapshotReaderh` |
| 1,696 | text | `.text._Z18playSleepAnimationv` |
| 1,668 | text | `.text._ZL20dsSerialSongDispatchR12DsSerialSong.lto_priv.0` |
| 1,644 | ds_text | `.text._Z20dsSongHandoffServiceR13DsSongHandoffmtbb.constprop.0` |
| 1,602 | text | `.text._Z19dsSharedBootServiceR12DsSharedBoot` |

The largest Dreamsequence-named functions span owner service, file storage, surface and ordering. Investigate their inlined callees and exact reachability before optimizing. Removing an entire function would remove behavior; its full size is not a realistic saving. Existing one-flag inlining experiments already failed to close the link deficit.

The `DS_TARGET_LIFECYCLE_PROBE` fixture compiles diagnostic-only branches in
`dsProductService`, and that function supports both legacy and shared file
storage at runtime. The table therefore cannot show the size of one chosen
physical binding. A useful next comparison must retain all required recovery,
legacy-data preservation and musical paths in both builds while selecting a
single real storage architecture. Removing a backend from this synthetic
fixture alone would measure fixture specialization, not establish that the
product is complete or safe.

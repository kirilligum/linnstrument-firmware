import unittest

from footprint_probe import (MAPPING_DECLARATION, PROBE_ENGINE_DECLARATION, PROBE_FIELDS, RAM_BASE, RAM_END,
                             WORKSPACE_DECLARATION,
                             include_deferred_probe, include_nor_probe, include_song_probe, overlay_mappings, overlay_probe, ram_extent)


class FootprintProbeTest(unittest.TestCase):
    def test_deferred_probe_keeps_session_and_readout_paths(self):
        probe = include_deferred_probe('void dsFootprintProbe() {\n}')
        self.assertIn('static DsPanelDeferredSession footprintDeferredPanel;', probe)
        self.assertIn('dsPanelDeferredSessionStage(footprintDeferredPanel, dsProbePanel, sensorCol);', probe)
        self.assertIn('dsPanelDescribeDeferred(dsProbePanel, dsProbeEngine, footprintDeferredPanel', probe)
        self.assertIn('dsPanelDeferredSessionService(footprintDeferredPanel, micros(), 8);', probe)
        self.assertIn('dsModeAttachDeferredPanel(dsProbeMode, footprintDeferredPanel);', probe)
        self.assertIn('dsModeDetachDeferredPanel(dsProbeMode, footprintDeferredPanel);', probe)
        external = include_deferred_probe('void dsFootprintProbe() {\n}', external=True)
        self.assertIn('static DsPanelScratch footprintDeferredScratch;', external)
        self.assertIn('dsPanelDeferredSessionInitScratch(footprintDeferredPanel, footprintDeferredScratch);', external)
        self.assertNotIn('footprintDeferredValues', external)
        owner = include_deferred_probe('void dsFootprintProbe() {\n}', external=True, owner=True)
        self.assertIn('dsModeOwnerAttachDeferredScratch(footprintModeOwner, footprintDeferredScratch, footprintDeferredPanel);', owner)
        self.assertIn('dsModeOwnerReleaseDeferredScratch(footprintModeOwner);', owner)
        self.assertIn('dsModeOwnerConfigureArenaDeferredScratch(footprintModeOwner);', owner)
        self.assertIn('dsModeOwnerRequestCheckpoint(footprintModeOwner);', owner)
        self.assertIn('dsModeOwnerConfigureArenaEventEditor(footprintModeOwner);', owner)
        with self.assertRaises(ValueError):
            include_deferred_probe('void dsFootprintProbe() {}', owner=True)
        with self.assertRaises(ValueError):
            include_deferred_probe('no function')

    def test_nor_probe_adds_explicit_unshared_state_and_calls(self):
        probe = include_nor_probe('void dsFootprintProbe() {\n}')
        self.assertIn('static DsNorWrite footprintNorWrite;', probe)
        self.assertIn('dsNorWriteService(footprintNorWrite);', probe)
        with self.assertRaises(ValueError):
            include_nor_probe('no function')

    def test_song_probe_adds_blocks_and_cross_validation(self):
        probe = include_song_probe('void dsFootprintProbe() {\n}')
        self.assertIn('static DsPatternBank footprintPattern;', probe)
        self.assertIn('static DsOwnerTaskWorkspace footprintOwnerTasks;', probe)
        self.assertIn('#define footprintBootLoad (footprintOwnerTasks.load)', probe)
        self.assertIn('#define footprintBlankFinish (footprintOwnerTasks.save)', probe)
        self.assertIn('dsModulationConfigsCompatible(footprintLfo, footprintVirtual);', probe)
        with self.assertRaises(ValueError):
            include_song_probe('no function')

    def test_shared_song_fixture_is_explicitly_overlaid(self):
        probe = include_song_probe('void dsFootprintProbe() {\n}', shared=True)
        self.assertIn('union DsProbeSongScratch', probe)
        self.assertIn('#define footprintPattern (footprintSongScratch.codec.footprintPattern)', probe)
        self.assertIn('#define footprintOwnerImages (footprintSongScratch.capture.footprintOwnerImages)', probe)
        self.assertIn('#define footprintSongSettingsImage (footprintOwnerImages.image)', probe)
        self.assertIn('#define footprintRecoveredBoot (footprintOwnerImages.scan)', probe)
        self.assertNotIn('static DsPatternBank footprintPattern;', probe)

    def test_counts_relocated_data_bss_and_gap(self):
        sections = [(2, 0x80000, 159044), (2, RAM_BASE, 5412),
                    (2, RAM_BASE + 5416, 80896), (0, RAM_BASE, 200000)]
        self.assertEqual(ram_extent(sections), 86312)

    def test_rejects_absent_and_crossing_sections(self):
        with self.assertRaises(ValueError):
            ram_extent([])
        with self.assertRaises(ValueError):
            ram_extent([(2, RAM_END - 1, 2)])

    def test_overlay_requires_exact_declarations(self):
        mapping = overlay_mappings('before\n' + MAPPING_DECLARATION + '\nafter')
        self.assertIn('NoteTouchMapping ordinary[NUMSPLITS];', mapping)
        self.assertIn('DsEngine dreamsequence;', mapping)
        self.assertIn('#define noteTouchMapping (dsFootprintArena.ordinary)', mapping)
        probe = overlay_probe(PROBE_ENGINE_DECLARATION)
        self.assertIn('#define dsProbeEngine (dsFootprintArena.dreamsequence)', probe)
        all_mapping = overlay_mappings(MAPPING_DECLARATION, True)
        self.assertIn('DsFootprintDreamsequence dreamsequence;', all_mapping)
        declarations = '\n'.join(f'{kind} {name};' for kind, name, _ in PROBE_FIELDS)
        all_probe = overlay_probe(declarations, True)
        for _, name, field in PROBE_FIELDS:
            self.assertIn(f'#define {name} (dsFootprintArena.dreamsequence.{field})', all_probe)
        self.assertEqual(overlay_mappings(WORKSPACE_DECLARATION, True), WORKSPACE_DECLARATION)
        workspace_probe = overlay_probe(declarations, True, True)
        for _, name, field in PROBE_FIELDS:
            self.assertIn(f'#define {name} (dsWorkspaceArena.dreamsequence.{field})', workspace_probe)
        outside = '\nDsMode dsProbeMode;\nDsWorkspaceTransfer dsProbeTransfer;'
        with_coordinators = overlay_probe(declarations + outside, True, True)
        self.assertIn('DsMode dsProbeMode;', with_coordinators)
        self.assertIn('DsWorkspaceTransfer dsProbeTransfer;', with_coordinators)
        with self.assertRaises(ValueError):
            overlay_probe(declarations + outside + outside, True, True)
        workspace_engine = overlay_probe(PROBE_ENGINE_DECLARATION, False, True)
        self.assertIn('#define dsProbeEngine (dsWorkspaceArena.dreamsequence.engine)', workspace_engine)
        with self.assertRaises(ValueError):
            overlay_probe(PROBE_ENGINE_DECLARATION, True)
        with self.assertRaises(ValueError):
            overlay_probe(declarations + '\nDsEngine dsProbeExtra;', True)
        for rewrite, marker in ((overlay_mappings, MAPPING_DECLARATION),
                                (overlay_probe, PROBE_ENGINE_DECLARATION)):
            with self.assertRaises(ValueError):
                rewrite('absent')
            with self.assertRaises(ValueError):
                rewrite(marker + '\n' + marker)


if __name__ == '__main__':
    unittest.main()

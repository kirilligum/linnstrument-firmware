#!/usr/bin/env python3
"""Build isolated Due control and partial-DS link probes; never flash either."""
import argparse
import contextlib
import hashlib
import json
import pathlib
import re
import shutil
import struct
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
PROBE = pathlib.Path(__file__).with_name('footprint_probe.ino')
RAM_BASE = 0x20070000
RAM_END = RAM_BASE + 98304
MAPPING_DECLARATION = 'NoteTouchMapping noteTouchMapping[NUMSPLITS];'
WORKSPACE_DECLARATION = 'DsWorkspaceArena dsWorkspaceArena;'
PROBE_ENGINE_DECLARATION = 'DsEngine dsProbeEngine;'
DEFERRED_PROBE_GLOBALS = '''
static DsPanelDeferredSession footprintDeferredPanel;
static double footprintDeferredValues[DS_PANEL_DEFERRED_SLOTS];
static DsPanelReadout footprintDeferredReadout;
'''
DEFERRED_PROBE_CALLS = '''
  switch (dsProbeGate) {
    case 238: dsModeDetachDeferredPanel(dsProbeMode, footprintDeferredPanel); break;
    case 239: dsModeAttachDeferredPanel(dsProbeMode, footprintDeferredPanel); break;
    case 241: dsPanelDeferredSessionInit(footprintDeferredPanel, footprintDeferredValues); break;
    case 242: dsPanelDeferredSessionBegin(footprintDeferredPanel, dsProbePanel, dsProbeEngine); break;
    case 243: dsPanelDeferredSessionSelect(footprintDeferredPanel, dsProbePanel); break;
    case 244: dsPanelDeferredSessionStage(footprintDeferredPanel, dsProbePanel, sensorCol); break;
    case 245:
      if (dsPanelDescribeDeferred(dsProbePanel, dsProbeEngine, footprintDeferredPanel, footprintDeferredReadout))
        dsProbeGate = footprintDeferredReadout.value[0];
      break;
    case 246: dsPanelDeferredSessionRelease(footprintDeferredPanel); break;
    case 247: dsPanelDeferredSessionService(footprintDeferredPanel, micros(), 8); break;
    case 248: dsPanelDeferredSessionCancel(footprintDeferredPanel); break;
    case 249: dsPanelDeferredCommitRetry(footprintDeferredPanel.commit); break;
  }
'''
NOR_PROBE_GLOBALS = '''
static DsWinbondNor footprintNorChip;
static DsFramBus footprintNorBus;
static DsStoreDevice footprintNorDevice;
static DsNorIo footprintNorIo;
static DsNorScan footprintNorScan;
static bool footprintSelectorReady(void* context) { return ((DsNorScan*)context)->found; }
static DsNorWrite footprintNorWrite;
static DsNorReadLease footprintNorLease;
static DsNorStageTask footprintNorStage;
static DsSnapshot footprintNorStageSnapshot;
static DsNorArchiveTask footprintNorArchive;
static DsSnapshotSliceLease footprintNorArchiveLease;
static DsMram footprintMram;
static DsStorageLayout footprintStorageLayout;
static DsStorageBootTask footprintStorageBoot;
static DsBlankInitTask footprintBlankInit;
static byte footprintBlankArranger[64];
static DsRootPublishTask footprintRootPublish;
static DsRootRecord footprintRootRecord;
static DsRootRecoveryTask footprintRootRecovery;
static DsSnapshot* footprintRootSnapshots[4];
static const DsSnapshot* footprintRootReadSnapshots[4];
'''
NOR_PROBE_CALLS = '''
  if (dsProbeGate == 250) {
    dsWinbondInit(footprintNorChip, footprintNorBus);
    dsModeSelectorInstall(&footprintNorScan, footprintSelectorReady, footprintSelectorReady);
    dsWinbondProbe(footprintNorChip);
    dsWinbondDevices(footprintNorChip, footprintNorDevice, footprintNorIo);
    dsNorSongSlot(footprintNorDevice, 0, footprintNorStageSnapshot.device);
    dsNorScanInit(footprintNorScan, footprintNorDevice);
    dsNorScanBegin(footprintNorScan);
    dsNorScanService(footprintNorScan);
    dsNorWriteInit(footprintNorWrite);
    dsNorWriteBegin(footprintNorWrite, footprintNorScan, footprintNorIo, 0, 0, dsWinbondRead, &footprintNorChip);
    dsNorWriteService(footprintNorWrite);
    dsNorWriteCancel(footprintNorWrite);
    dsNorReadLeaseInit(footprintNorLease);
    dsNorReadLeaseBegin(footprintNorLease, footprintNorScan);
    dsNorStageInit(footprintNorStage);
    dsNorStageBegin(footprintNorStage, footprintNorLease, footprintNorStageSnapshot);
    dsNorStageService(footprintNorStage);
    dsNorStageCancel(footprintNorStage);
    dsNorReadLeaseRelease(footprintNorLease);
    dsNorArchiveInit(footprintNorArchive);
    dsNorArchiveBegin(footprintNorArchive, footprintNorArchiveLease, footprintNorScan, footprintNorIo);
    dsNorArchiveService(footprintNorArchive);
    dsNorArchiveCancel(footprintNorArchive);
    dsMramInit(footprintMram, footprintNorBus);
    dsMramProbe(footprintMram);
    dsMramStoreDevice(footprintMram, footprintNorDevice);
    dsStorageLayoutInit(footprintStorageLayout, footprintNorDevice);
    dsStorageBootInit(footprintStorageBoot, footprintNorDevice);
    dsStorageBootBegin(footprintStorageBoot);
    dsStorageBootService(footprintStorageBoot);
    dsStorageBootCancel(footprintStorageBoot);
    dsBlankInitInit(footprintBlankInit);
    dsBlankInitBegin(footprintBlankInit, footprintStorageBoot, footprintBlankArranger);
    dsBlankInitService(footprintBlankInit);
    dsBlankInitCancel(footprintBlankInit);
    dsMramRead(&footprintMram, 0, footprintNorScan.buffer, 1);
    dsMramWrite(&footprintMram, 0, footprintNorScan.buffer, 1);
    dsRootRecordCapture(footprintRootRecord, footprintRootReadSnapshots);
    dsRootRecordEncode(footprintRootRecord, footprintRootPublish.bytes, sizeof(footprintRootPublish.bytes));
    dsRootRecordDecode(footprintRootRecord, footprintRootPublish.bytes, sizeof(footprintRootPublish.bytes));
    dsRootRecordBeginSelect(footprintRootRecord, 0, footprintNorStageSnapshot);
    dsRootPublishInit(footprintRootPublish);
    dsRootPublishBegin(footprintRootPublish, footprintNorStageSnapshot, footprintRootSnapshots);
    dsRootPublishService(footprintRootPublish);
    dsRootPublishCancel(footprintRootPublish);
    dsRootRecoveryInit(footprintRootRecovery);
    dsRootRecoveryBegin(footprintRootRecovery, footprintNorStageSnapshot, footprintRootSnapshots);
    dsRootRecoveryService(footprintRootRecovery);
    dsRootRecoveryCancel(footprintRootRecovery);
  }
'''
COMBINED_PROBE_GLOBALS = """static DsMappedEventPhase footprintBootPhase;
static DsChordSnapshotReader footprintBootChords;
static DsModeOwner footprintModeOwner;
static DsOwnerFreshWorkspace footprintFresh;
static char footprintChordLabel[48];
"""
COMBINED_PROBE_CALLS = '''
  if (dsProbeGate == 250) {
    dsProbeGate = dsRecognizeCustomChord((uint32_t)dsProbeGate << 8);
    dsModeRequestCustomChord(dsProbeMode, 1, 0, 1, 0, 2, 145);
    if (dsCustomChordLabel(1, dsProbeGate, 1, dsProbeGate % 35, footprintChordLabel, sizeof(footprintChordLabel)))
      dsProbeGate = footprintChordLabel[0];
    dsChordSnapshotLabel(footprintBootChords, 1, dsProbeGate, 0, 1, 0,
                         footprintChordLabel, sizeof(footprintChordLabel));
    dsStorageStartupInit(footprintFresh.startup);
    dsStorageStartupBegin(footprintFresh.startup, footprintStorageBoot, footprintFresh.blank, footprintBlankFinish,
      dsProbeEngine, footprintSongSettingsImage, footprintSongSettingsScratch, footprintNorDevice, true);
    dsStorageStartupService(footprintFresh.startup);
    dsStorageStartupCancel(footprintFresh.startup);
    dsWorkspacePrepareBlankCandidate(dsProbeTransfer, dsProbeMode, footprintStorageBoot,
      footprintBootPhase, footprintBootChords, micros(), 120, dsProbeDivs, dsProbeSwings, 1, 4096, 32);
    dsWorkspaceBindFreshBoot(dsProbeTransfer, dsProbeMode, footprintStorageBoot, footprintBootPhase, footprintBootChords);
    dsBootLoadInit(footprintBootLoad);
    dsBootLoadBegin(footprintBootLoad, footprintStorageBoot, dsProbeEngine,
                    footprintSongSettingsImage, footprintSongSettingsScratch, true);
    dsBootLoadService(footprintBootLoad);
    dsBootLoadCancel(footprintBootLoad);
    dsWorkspacePrepareBootCandidate(dsProbeTransfer, dsProbeMode, footprintStorageBoot,
      footprintBootPhase, footprintBootChords, micros(), 120, dsProbeDivs, dsProbeSwings, 1, 4096, 32);
    dsWorkspaceActivateBootSong(dsProbeTransfer, dsProbeMode, footprintBootLoad, footprintBootPhase, footprintBootChords, 4);
    dsModeOwnerInit(footprintModeOwner);
    dsModeOwnerInstall(footprintModeOwner, dsProbeMode, dsProbeTransfer, footprintStorageBoot,
      footprintOwnerTasks, footprintOwnerImages, footprintSongSettingsScratch,
      footprintBootPhase, footprintBootChords, 120, dsProbeDivs, dsProbeSwings, 1, 4096, 32, 4);
    dsModeOwnerConfigureFresh(footprintModeOwner, footprintFresh);
    dsModeOwnerService(footprintModeOwner, micros(), 512, (dsProbeGate & 1) != 0, (dsProbeGate & 1) != 0);
    dsModeOwnerRetrySave(footprintModeOwner, (dsProbeGate & 1) != 0);
    dsModeOwnerRetryBackground(footprintModeOwner, true);
    dsModeOwnerPrepareBackgroundRecovery(footprintModeOwner, true);
    dsModeOwnerBeginRecovery(footprintModeOwner, (dsProbeGate & 1) != 0);
    dsModeOwnerCancelRecovery(footprintModeOwner);
    footprintRecoveredBoot.status = (DsStorageBootStatus)dsProbeGate;
    footprintRecoveredBoot.recovery.status = (DsRootRecoveryStatus)dsProbeGate;
    dsModeOwnerAdoptVerifiedSave(footprintModeOwner, footprintRecoveredBoot, (dsProbeGate & 1) != 0);
    dsModeOwnerRestorePreviousRoot(footprintModeOwner, footprintRecoveredBoot, (dsProbeGate & 1) != 0);
    dsModeBeginStorageFence(dsProbeMode, footprintBlankFinish);
    dsModeEndStorageFence(dsProbeMode, footprintBlankFinish);
    dsModeFreezeForSave(dsProbeMode);
    dsModeOwnerRequestExit(footprintModeOwner);
    dsModeOwnerRemove(footprintModeOwner);
    dsLiveEditReserve(footprintStorageBoot);
    dsLiveCommitBegin(footprintBlankFinish, footprintStorageBoot, dsProbeEngine,
                      footprintBootLoad.manifest, footprintSongSettingsImage, footprintSongSettingsScratch);
    dsLiveBackgroundCommitBegin(footprintBlankFinish, footprintStorageBoot, dsProbeEngine,
                      footprintBootLoad.manifest, footprintSongSettingsImage, footprintSongSettingsScratch, true);
    dsLiveEditRollbackBegin(footprintRootRecovery, footprintStorageBoot);
  }
'''
SONG_PROBE_GLOBALS = '''
static DsPatternBank footprintPattern;
static DsLfoConfigBank footprintLfo;
static DsVirtualConfigBank footprintVirtual;
static DsMidiHarmonizerSettings footprintMidiHarmonizer;
static DsCoreSettings footprintCoreSettings;
static DsCvSourceSettings footprintCvSource;
static DsGeneratorSettings footprintGeneratorSettings;
static DsCanonicalEventSource footprintCanonicalEvents;
static DsJoinedSource footprintJoinedSource;
static DsSnapshotStream footprintSnapshotStream;
static DsSnapshot footprintSnapshot;
static DsMemorySource footprintMemorySource;
static DsSongEventLease footprintEventLease;
static DsMappedEventPhase footprintMappedPhase;
static DsOwnerImageWorkspace footprintOwnerImages;
#define footprintSongSettingsImage (footprintOwnerImages.image)
#define footprintRecoveredBoot (footprintOwnerImages.scan)
static DsSongSettingsScratch footprintSongSettingsScratch;
static DsSnapshotSliceLease footprintSliceLease;
static DsSongSource footprintSongSource;
static DsSongSaveTask footprintSongSave;
static DsSongInspectTask footprintSongInspect;
static DsSongExtractTask footprintSongExtract;
static DsSongCoreApplyTask footprintSongCoreApply;
static DsSongApplyTask footprintSongApply;
static DsOwnerTaskWorkspace footprintOwnerTasks;
#define footprintBootLoad (footprintOwnerTasks.load)
#define footprintBlankFinish (footprintOwnerTasks.save)
static DsBlankInitTask footprintFinishBlank;
static DsSongTransaction footprintSongTransaction;
static DsSnapshot* footprintTransactionStores[5];
static byte footprintPreparedManifest[DS_MAPPED_MANIFEST_BYTES];
static byte footprintPatternBytes[DS_PATTERN_BANK_BYTES];
static byte footprintLfoBytes[DS_LFO_CONFIG_BYTES];
static byte footprintVirtualBytes[DS_VIRTUAL_CONFIG_BYTES];
static byte footprintMaskBytes[DS_MASK_BANK_BYTES];
static byte footprintMidiHarmonizerBytes[DS_MIDI_HARMONIZER_CONFIG_BYTES];
static byte footprintCoreSettingsBytes[DS_CORE_SETTINGS_BYTES];
static byte footprintCvSourceBytes[DS_CV_SOURCE_CONFIG_BYTES];
static byte footprintGeneratorSettingsBytes[DS_GENERATOR_CONFIG_BYTES];
static byte footprintCanonicalBytes[64];
'''
SONG_PROBE_CALLS = '''
  if (dsProbeGate == 251) {
    dsPatternBankCapture(dsProbeEngine, footprintPattern);
    dsPatternBankEncode(footprintPattern, footprintPatternBytes, sizeof(footprintPatternBytes));
    dsPatternBankDecode(footprintPattern, footprintPatternBytes, sizeof(footprintPatternBytes));
    dsLfoConfigCapture(dsProbeEngine, footprintLfo);
    dsLfoConfigEncode(footprintLfo, footprintLfoBytes, sizeof(footprintLfoBytes));
    dsLfoConfigDecode(footprintLfo, footprintLfoBytes, sizeof(footprintLfoBytes));
    dsVirtualConfigCapture(dsProbeVirtualCv, footprintVirtual);
    dsVirtualConfigEncode(footprintVirtual, footprintVirtualBytes, sizeof(footprintVirtualBytes));
    dsVirtualConfigDecode(footprintVirtual, footprintVirtualBytes, sizeof(footprintVirtualBytes));
    dsModulationConfigsCompatible(footprintLfo, footprintVirtual);
    dsMaskBankEncode(dsProbeEngine, footprintMaskBytes, sizeof(footprintMaskBytes));
    dsMaskBankDecode(dsProbeEngine, footprintMaskBytes, sizeof(footprintMaskBytes));
    dsMidiHarmonizerSettingsCapture(dsProbeEngine, footprintMidiHarmonizer);
    dsMidiHarmonizerSettingsEncode(footprintMidiHarmonizer, footprintMidiHarmonizerBytes, sizeof(footprintMidiHarmonizerBytes));
    dsMidiHarmonizerSettingsDecode(footprintMidiHarmonizer, footprintMidiHarmonizerBytes, sizeof(footprintMidiHarmonizerBytes));
    dsCoreSettingsCapture(dsProbeEngine, footprintCoreSettings);
    dsCoreSettingsEncode(dsProbeEngine, footprintCoreSettings, footprintCoreSettingsBytes, sizeof(footprintCoreSettingsBytes));
    dsCoreSettingsDecode(dsProbeEngine, footprintCoreSettings, footprintCoreSettingsBytes, sizeof(footprintCoreSettingsBytes));
    dsCvSourceSettingsCapture(dsProbeEngine, footprintCvSource);
    dsCvSourceSettingsEncode(footprintCvSource, footprintCvSourceBytes, sizeof(footprintCvSourceBytes));
    dsCvSourceSettingsDecode(footprintCvSource, footprintCvSourceBytes, sizeof(footprintCvSourceBytes));
    dsCvSourceSettingsCompatible(footprintCvSource, footprintCoreSettings);
    dsGeneratorSettingsCapture(dsProbeEngine, footprintGeneratorSettings);
    dsGeneratorSettingsEncode(footprintGeneratorSettings, footprintGeneratorSettingsBytes, sizeof(footprintGeneratorSettingsBytes));
    dsGeneratorSettingsDecode(footprintGeneratorSettings, footprintGeneratorSettingsBytes, sizeof(footprintGeneratorSettingsBytes));
    footprintCanonicalEvents.read = dsProbeEventRead;
    dsCanonicalEventSourceRead(&footprintCanonicalEvents, 0, footprintCanonicalBytes, sizeof(footprintCanonicalBytes));
    DsJoinedSourcePart part = {dsCanonicalEventSourceRead, &footprintCanonicalEvents, DS_EVENT_STORE_BYTES};
    dsJoinedSourceInit(footprintJoinedSource, &part, 1);
    dsJoinedSourceRead(&footprintJoinedSource, 0, footprintCanonicalBytes, sizeof(footprintCanonicalBytes));
    footprintMemorySource.bytes = footprintGeneratorSettingsBytes;
    footprintMemorySource.length = sizeof(footprintGeneratorSettingsBytes);
    dsMemorySourceRead(&footprintMemorySource, 0, footprintCanonicalBytes, 1);
    dsSnapshotStreamInit(footprintSnapshotStream);
    dsSnapshotStreamBegin(footprintSnapshotStream, footprintSnapshot, footprintJoinedSource);
    dsSnapshotStreamService(footprintSnapshotStream);
    dsSnapshotStreamCancel(footprintSnapshotStream, true);
    dsSongEventLeaseInit(footprintEventLease);
    dsSongEventLeaseBegin(footprintEventLease, footprintMappedPhase);
    dsSongEventLeaseRead(&footprintEventLease, 0, footprintCanonicalBytes, sizeof(footprintCanonicalBytes));
    dsSongSettingsCapture(dsProbeEngine, footprintEventLease, footprintSongSettingsImage, footprintSongSettingsScratch);
    dsSongEventLeaseRelease(footprintEventLease);
    dsSnapshotSliceLeaseInit(footprintSliceLease);
    dsSnapshotSliceLeaseBegin(footprintSliceLease, footprintSnapshot, 0, DS_CHORD_STORE_BYTES);
    dsSnapshotSliceLeaseRead(&footprintSliceLease, 0, footprintCanonicalBytes, sizeof(footprintCanonicalBytes));
    dsSongSourceInit(footprintSongSource);
    dsSongSourceBegin(footprintSongSource, footprintSongSettingsImage, footprintEventLease, footprintSliceLease);
    dsSongSourceRead(&footprintSongSource, 0, footprintCanonicalBytes, sizeof(footprintCanonicalBytes));
    dsSnapshotStreamBeginSource(footprintSnapshotStream, footprintSnapshot, dsSongSourceRead, &footprintSongSource, DS_SONG_SOURCE_BYTES);
    dsSongSaveInit(footprintSongSave);
    dsSongSaveBegin(footprintSongSave, footprintSongSource, footprintSnapshot);
    dsSongSaveService(footprintSongSave);
    dsSongSaveCancel(footprintSongSave);
    dsSongSourceEnd(footprintSongSource);
    dsSongInspectInit(footprintSongInspect);
    dsSongInspectBegin(footprintSongInspect, footprintSliceLease, dsProbeEngine, footprintSongSettingsImage, footprintSongSettingsScratch);
    dsSongInspectService(footprintSongInspect);
    dsSongInspectCancel(footprintSongInspect);
    dsSongExtractInit(footprintSongExtract);
    dsSongExtractBegin(footprintSongExtract, footprintSongInspect, footprintSliceLease, footprintSnapshot, false);
    dsSongExtractService(footprintSongExtract);
    dsSongExtractCancel(footprintSongExtract);
    dsSongManifestPrepare(footprintSongInspect, footprintSnapshot, footprintPreparedManifest, sizeof(footprintPreparedManifest));
    dsSongCoreApplyInit(footprintSongCoreApply);
    dsSongCoreApplyBegin(footprintSongCoreApply, footprintSongInspect, dsProbeEngine, true);
    dsSongCoreApplyService(footprintSongCoreApply);
    dsSongCoreApplyCancel(footprintSongCoreApply);
    dsSongPatternApply(footprintSongInspect, dsProbeEngine, true);
    dsSongAuxApply(footprintSongInspect, dsProbeEngine, true);
    dsSongModulationApply(footprintSongInspect, dsProbeEngine, true);
    dsSongApplyInit(footprintSongApply);
    dsSongApplyBegin(footprintSongApply, footprintSongInspect, dsProbeEngine, true);
    dsSongApplyService(footprintSongApply);
    dsSongApplyCancel(footprintSongApply);
    dsSongTransactionInit(footprintSongTransaction);
    dsSongTransactionBegin(footprintSongTransaction, footprintSongInspect, dsProbeEngine, footprintTransactionStores, true);
    dsSongTransactionService(footprintSongTransaction);
    dsSongTransactionCancel(footprintSongTransaction);
    dsSongTransactionRollbackBegin(footprintSongTransaction);
    dsSongTransactionRollbackService(footprintSongTransaction);
    dsBlankFinishInit(footprintBlankFinish);
    dsBlankFinishBegin(footprintBlankFinish, footprintFinishBlank, dsProbeEngine,
                       footprintSongSettingsImage, footprintSongSettingsScratch);
    dsBlankFinishService(footprintBlankFinish);
    dsBlankFinishCancel(footprintBlankFinish);
    dsSnapshotSliceLeaseRelease(footprintSliceLease);
  }
'''
SONG_CODEC_FIXTURES = (
    ('DsPatternBank', 'footprintPattern', ''),
    ('DsLfoConfigBank', 'footprintLfo', ''),
    ('DsVirtualConfigBank', 'footprintVirtual', ''),
    ('DsMidiHarmonizerSettings', 'footprintMidiHarmonizer', ''),
    ('DsCoreSettings', 'footprintCoreSettings', ''),
    ('DsCvSourceSettings', 'footprintCvSource', ''),
    ('DsGeneratorSettings', 'footprintGeneratorSettings', ''),
    ('byte', 'footprintPatternBytes', '[DS_PATTERN_BANK_BYTES]'),
    ('byte', 'footprintLfoBytes', '[DS_LFO_CONFIG_BYTES]'),
    ('byte', 'footprintVirtualBytes', '[DS_VIRTUAL_CONFIG_BYTES]'),
    ('byte', 'footprintMaskBytes', '[DS_MASK_BANK_BYTES]'),
    ('byte', 'footprintMidiHarmonizerBytes', '[DS_MIDI_HARMONIZER_CONFIG_BYTES]'),
    ('byte', 'footprintCoreSettingsBytes', '[DS_CORE_SETTINGS_BYTES]'),
    ('byte', 'footprintCvSourceBytes', '[DS_CV_SOURCE_CONFIG_BYTES]'),
    ('byte', 'footprintGeneratorSettingsBytes', '[DS_GENERATOR_CONFIG_BYTES]'),
)
SONG_CAPTURE_FIXTURES = (
    ('DsOwnerImageWorkspace', 'footprintOwnerImages', ''),
    ('DsSongSettingsScratch', 'footprintSongSettingsScratch', ''),
)


def shared_song_probe_globals():
    # Hypothetical diagnostic only: the two groups are used sequentially by
    # the probe. A production owner still has to enforce these lifetimes.
    globals_text = SONG_PROBE_GLOBALS
    for kind, name, suffix in SONG_CODEC_FIXTURES + SONG_CAPTURE_FIXTURES:
        declaration = f'static {kind} {name}{suffix};\n'
        if globals_text.count(declaration) != 1:
            raise ValueError(f'expected exactly one {name} declaration')
        globals_text = globals_text.replace(declaration, '', 1)
    def fields(items):
        return '\n'.join(f'  {kind} {name}{suffix};' for kind, name, suffix in items)
    aliases = '\n'.join(f'#define {name} (footprintSongScratch.{group}.{name})'
                        for group, items in (('codec', SONG_CODEC_FIXTURES), ('capture', SONG_CAPTURE_FIXTURES))
                        for _, name, _ in items)
    return (globals_text + f'''\nstruct DsProbeCodecScratch {{
{fields(SONG_CODEC_FIXTURES)}
}};
struct DsProbeCaptureScratch {{
{fields(SONG_CAPTURE_FIXTURES)}
}};
union DsProbeSongScratch {{ DsProbeCodecScratch codec; DsProbeCaptureScratch capture; }};
static DsProbeSongScratch footprintSongScratch;
''' + aliases + '\n')
PROBE_FIELDS = (
    ('DsEngine', 'dsProbeEngine', 'engine'),
    ('DsGridState', 'dsProbeGrid', 'grid'),
    ('DsPanelState', 'dsProbePanel', 'panel'),
    ('DsGeneratorSession', 'dsProbeSession', 'session'),
    ('DsGeneratorSong', 'dsProbeSong', 'song'),
    ('DsGeneratorEngineGuard', 'dsProbeGuard', 'guard'),
    ('DsGeneratorEvent', 'dsProbeGeneratorEvent', 'generatorEvent'),
    ('DsGeneratorRandom', 'dsProbeRandom', 'random'),
    ('DsEventRunner', 'dsProbeEvents', 'events'),
    ('DsChordRotation', 'dsProbeRotation', 'rotation'),
    ('DsChordEditStore', 'dsProbeChordStore', 'chordStore'),
    ('DsEngineEventAdapter', 'dsProbeEventAdapter', 'eventAdapter'),
    ('DsAsyncEngine', 'dsProbeAsyncEngine', 'asyncEngine'),
    ('DsVirtualCvBank', 'dsProbeVirtualCv', 'virtualCv'),
    ('DsMidiNotes', 'dsProbeVirtualNotes', 'virtualNotes'),
)


def overlay_mappings(source, all_state=False):
    if source.count(WORKSPACE_DECLARATION) == 1 and MAPPING_DECLARATION not in source:
        return source
    if source.count(MAPPING_DECLARATION) != 1:
        raise ValueError('expected exactly one ordinary note mapping declaration')
    if all_state:
        fields = '\n'.join(f'  {kind} {field};' for kind, _, field in PROBE_FIELDS)
        replacement = f'''struct DsFootprintDreamsequence {{
{fields}
}};
union DsFootprintArena {{
  NoteTouchMapping ordinary[NUMSPLITS];
  DsFootprintDreamsequence dreamsequence;
}};
static_assert(sizeof(DsFootprintDreamsequence) <= sizeof(((DsFootprintArena*)0)->ordinary), "DS state exceeds mapping arena");
DsFootprintArena dsFootprintArena;
#define noteTouchMapping (dsFootprintArena.ordinary)'''
    else:
        replacement = '''union DsFootprintArena {
  NoteTouchMapping ordinary[NUMSPLITS];
  DsEngine dreamsequence;
};
static_assert(sizeof(DsEngine) <= sizeof(((DsFootprintArena*)0)->ordinary), "engine exceeds mapping arena");
DsFootprintArena dsFootprintArena;
#define noteTouchMapping (dsFootprintArena.ordinary)'''
    return source.replace(MAPPING_DECLARATION, replacement, 1)


def overlay_probe(source, all_state=False, workspace=False):
    fields = PROBE_FIELDS if all_state else (PROBE_FIELDS[0],)
    for kind, name, field in fields:
        declaration = f'{kind} {name};'
        if source.count(declaration) != 1:
            raise ValueError(f'expected exactly one {name} declaration')
        if workspace:
            target = f'dsWorkspaceArena.dreamsequence.{field}'
        else:
            target = f'dsFootprintArena.dreamsequence.{field}' if all_state else 'dsFootprintArena.dreamsequence'
        source = source.replace(declaration, f'#define {name} ({target})', 1)
    if all_state:
        # These must survive changing the active union member.
        remaining = source
        for declaration in ('DsMode dsProbeMode;', 'DsWorkspaceTransfer dsProbeTransfer;'):
            if remaining.count(declaration) > 1:
                raise ValueError('duplicate external transition coordinator')
            remaining = remaining.replace(declaration, '')
        if re.search(r'(?m)^\s*(?:static\s+)?Ds\w+\s*[*&]?\s+dsProbe\w+(?:\[[^;]+\])?\s*;', remaining):
            raise ValueError('unmapped DS probe state remains outside the arena')
    return source


def include_nor_probe(source):
    marker = 'void dsFootprintProbe() {'
    if source.count(marker) != 1:
        raise ValueError('expected exactly one footprint probe function')
    return NOR_PROBE_GLOBALS + source.replace(marker, marker + NOR_PROBE_CALLS, 1)


def include_song_probe(source, shared=False):
    marker = 'void dsFootprintProbe() {'
    if source.count(marker) != 1:
        raise ValueError('expected exactly one footprint probe function')
    globals_text = shared_song_probe_globals() if shared else SONG_PROBE_GLOBALS
    return globals_text + source.replace(marker, marker + SONG_PROBE_CALLS, 1)


def include_deferred_probe(source, external=False, owner=False):
    marker = 'void dsFootprintProbe() {'
    if source.count(marker) != 1:
        raise ValueError('expected exactly one footprint probe function')
    globals_text = DEFERRED_PROBE_GLOBALS
    calls = DEFERRED_PROBE_CALLS
    if external:
        globals_text = globals_text.replace('static double footprintDeferredValues[DS_PANEL_DEFERRED_SLOTS];',
            'static DsPanelScratch footprintDeferredScratch;\nstatic DsStoreDevice footprintDeferredDevice;')
        calls = calls.replace('    case 241: dsPanelDeferredSessionInit(footprintDeferredPanel, footprintDeferredValues); break;',
            '    case 240: dsPanelScratchDevice(footprintNorDevice, footprintDeferredDevice); dsPanelScratchInit(footprintDeferredScratch, footprintDeferredDevice); break;\n'
            '    case 241: dsPanelDeferredSessionInitScratch(footprintDeferredPanel, footprintDeferredScratch); break;')
    if owner:
        if not external:
            raise ValueError('owner fixture requires external scratch')
        globals_text = globals_text.replace('static DsPanelDeferredSession footprintDeferredPanel;',
            '#define footprintDeferredPanel (dsWorkspaceArena.dreamsequence.deferredPanel)')
        globals_text = globals_text.replace('static DsPanelScratch footprintDeferredScratch;',
            '#define footprintDeferredScratch (dsWorkspaceArena.dreamsequence.panelScratch)')
        calls = calls.replace('    case 238:',
                              '    case 235: dsModeOwnerConfigureArenaEventEditor(footprintModeOwner); break;\n    case 236: dsModeOwnerRequestCheckpoint(footprintModeOwner); break;\n    case 237: dsModeOwnerConfigureArenaDeferredScratch(footprintModeOwner); break;\n    case 238:')
        calls = calls.replace('dsModeDetachDeferredPanel(dsProbeMode, footprintDeferredPanel);',
                              'dsModeOwnerReleaseDeferredScratch(footprintModeOwner);')
        calls = calls.replace('dsModeAttachDeferredPanel(dsProbeMode, footprintDeferredPanel);',
                              'dsModeOwnerAttachDeferredScratch(footprintModeOwner, footprintDeferredScratch, footprintDeferredPanel);')
    return globals_text + source.replace(marker, marker + calls, 1)


def ram_extent(sections):
    high = RAM_BASE
    for flags, address, size in sections:
        if not flags & 2 or not size:
            continue
        end = address + size
        if address < RAM_END and end > RAM_BASE:
            if address < RAM_BASE or end > RAM_END:
                raise ValueError('allocated ELF section crosses SRAM boundary')
            high = max(high, end)
    if high == RAM_BASE:
        raise ValueError('ELF has no allocated Due SRAM sections')
    return high - RAM_BASE


def read_elf(path):
    data = path.read_bytes()
    if data[:6] != b'\x7fELF\x01\x01':
        raise ValueError('expected 32-bit little-endian ELF')
    offset = struct.unpack_from('<I', data, 32)[0]
    entry_size, count = struct.unpack_from('<HH', data, 46)
    if entry_size < 40 or not count or offset + entry_size * count > len(data):
        raise ValueError('invalid ELF section table')
    sections = []
    for index in range(count):
        fields = struct.unpack_from('<IIIIIIIIII', data, offset + index * entry_size)
        sections.append((fields[2], fields[3], fields[5]))
    return ram_extent(sections)


def make_copy(destination):
    destination.mkdir(parents=True)
    for pattern in ('*.ino', '*.h'):
        for path in ROOT.glob(pattern):
            shutil.copy2(path, destination / path.name)
    shutil.copytree(ROOT / 'libraries', destination / 'libraries')


def build(cli, parent, name, with_probe, prepack=False, overlay=False, all_state=False, include_nor=False, include_song=False, share_song=False, lto=False, include_deferred=False, external_deferred=False, deferred_owner=False):
    sketch = parent / name / 'linnstrument-firmware'
    make_copy(sketch)
    if prepack:
        for filename in ('ls_ds_midi.ino', 'ls_ds_midi.h'):
            shutil.copy2(PROBE.parent / 'prepack-note-state' / filename, sketch / filename)
    workspace = False
    if overlay:
        main = sketch / 'linnstrument-firmware.ino'
        source = main.read_text()
        workspace = source.count(WORKSPACE_DECLARATION) == 1 and MAPPING_DECLARATION not in source
        main.write_text(overlay_mappings(source, all_state))
    if with_probe:
        main = sketch / 'linnstrument-firmware.ino'
        source = main.read_text()
        marker = 'void loop() {'
        if source.count(marker) != 1:
            raise ValueError('expected exactly one firmware loop')
        main.write_text(source.replace(marker, 'void dsFootprintProbe();\nvoid loop() {\n  dsFootprintProbe();', 1))
        probe_source = PROBE.read_text()
        probe_source = overlay_probe(probe_source, all_state, workspace) if overlay else probe_source
        if include_nor:
            probe_source = include_nor_probe(probe_source)
        if include_song:
            probe_source = include_song_probe(probe_source, share_song)
        if include_nor and include_song:
            probe_source = COMBINED_PROBE_GLOBALS + probe_source.replace(
                'void dsFootprintProbe() {', 'void dsFootprintProbe() {' + COMBINED_PROBE_CALLS, 1)
        if include_deferred:
            probe_source = include_deferred_probe(probe_source, external_deferred, deferred_owner)
        (sketch / 'ls_zzz_ds_footprint.ino').write_text(probe_source)
    build_dir = parent / (name + '-build')
    output = parent / (name + '-output')
    command = [cli, 'compile', '--fqbn', 'arduino:sam:arduino_due_x',
               '--libraries', str(sketch / 'libraries'), '--build-path', str(build_dir),
               '--output-dir', str(output), '--build-property',
               'compiler.cpp.extra_flags=-fstack-usage' + (' -flto' if lto else '')]
    if lto:
        command += ['--build-property', 'compiler.c.extra_flags=-flto',
                    '--build-property', 'compiler.c.elf.extra_flags=-flto',
                    '--build-property', 'compiler.ar.cmd=arm-none-eabi-gcc-ar']
    command.append(str(sketch))
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    artifact = output / 'linnstrument-firmware.ino'
    usage = {'binary_bytes': artifact.with_suffix('.ino.bin').stat().st_size,
             'static_ram_bytes': read_elf(artifact.with_suffix('.ino.elf'))}
    if with_probe:
        stack = build_dir / 'sketch' / 'linnstrument-firmware.ino.cpp.su'
        frames = []
        for line in stack.read_text().splitlines():
            fields = line.split('\t')
            if len(fields) >= 3 and re.search(r'\bds[A-Z]', fields[0]):
                frames.append({'function': fields[0], 'bytes': int(fields[1]), 'kind': fields[2]})
        usage['largest_ds_stack_frames'] = sorted(frames, key=lambda item: item['bytes'], reverse=True)[:10]
    return usage


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arduino-cli', default=shutil.which('arduino-cli'), help='path to arduino-cli')
    parser.add_argument('--retain-dir', type=pathlib.Path,
                        help='create this new directory and retain diagnostic build artifacts')
    parser.add_argument('--prepack-note-state', action='store_true',
                        help='use the previous note-table fixture in the temporary copies')
    overlays = parser.add_mutually_exclusive_group()
    overlays.add_argument('--overlay-note-mappings', action='store_true',
                          help='measure an unsafe temporary engine/mapping union, never run the probe')
    overlays.add_argument('--overlay-all-ds-state', action='store_true',
                          help='measure an unsafe temporary union with all current probe state, never run it')
    parser.add_argument('--include-nor', action='store_true',
                        help='also link the NOR prototype and its separate state; never run the probe')
    parser.add_argument('--include-song-codecs', action='store_true',
                        help='also link song-block codecs and separate buffers; never run the probe')
    parser.add_argument('--share-song-fixtures', action='store_true',
                        help='overlay sequential codec and capture fixtures; unsafe diagnostic only')
    parser.add_argument('--lto', action='store_true',
                        help='experiment with link-time optimization and the GCC archiver; not a production build')
    parser.add_argument('--include-deferred-panel', action='store_true',
                        help='link the detached deferred panel session as an extra fixture; never run the probe')
    parser.add_argument('--external-deferred-panel', action='store_true',
                        help='use external scratch for the deferred fixture; requires --include-deferred-panel and --include-nor')
    parser.add_argument('--include-deferred-owner', action='store_true',
                        help='link the owner scratch claim and release; requires external scratch and song codecs')
    args = parser.parse_args()
    if not args.arduino_cli:
        parser.error('arduino-cli is not on PATH; provide --arduino-cli')
    if args.share_song_fixtures and not args.include_song_codecs:
        parser.error('--share-song-fixtures requires --include-song-codecs')
    if args.external_deferred_panel and not (args.include_deferred_panel and args.include_nor):
        parser.error('--external-deferred-panel requires --include-deferred-panel and --include-nor')
    if args.include_deferred_owner and not (args.external_deferred_panel and args.include_song_codecs):
        parser.error('--include-deferred-owner requires --external-deferred-panel and --include-song-codecs')
    digest = hashlib.sha256()
    sources = list(ROOT.glob('*.ino')) + list(ROOT.glob('*.h')) + [PROBE]
    if args.prepack_note_state:
        sources += list((PROBE.parent / 'prepack-note-state').iterdir())
    for path in sorted(sources):
        digest.update(path.name.encode() + b'\0' + path.read_bytes())
    if args.overlay_note_mappings:
        digest.update(b'\0diagnostic-note-mapping-overlay-v1')
    if args.overlay_all_ds_state:
        digest.update(b'\0diagnostic-all-ds-state-overlay-v1')
    if args.include_nor:
        digest.update(NOR_PROBE_GLOBALS.encode() + NOR_PROBE_CALLS.encode())
    if args.include_song_codecs:
        digest.update(SONG_PROBE_GLOBALS.encode() + SONG_PROBE_CALLS.encode())
    if args.include_nor and args.include_song_codecs:
        digest.update(COMBINED_PROBE_GLOBALS.encode() + COMBINED_PROBE_CALLS.encode())
    if args.share_song_fixtures:
        digest.update(shared_song_probe_globals().encode())
    if args.lto:
        digest.update(b'\0diagnostic-lto-gcc-ar-v1')
    if args.include_deferred_panel:
        digest.update(include_deferred_probe('void dsFootprintProbe() {}', args.external_deferred_panel, args.include_deferred_owner).encode())
    with contextlib.ExitStack() as cleanup:
        if args.retain_dir:
            args.retain_dir.mkdir()
            parent = args.retain_dir.resolve()
        else:
            parent = pathlib.Path(cleanup.enter_context(tempfile.TemporaryDirectory(prefix='linn-ds-footprint-')))
        overlay = args.overlay_note_mappings or args.overlay_all_ds_state
        control = build(args.arduino_cli, parent, 'control', False, args.prepack_note_state, overlay, args.overlay_all_ds_state, lto=args.lto)
        probe = build(args.arduino_cli, parent, 'probe', True, args.prepack_note_state, overlay,
                      args.overlay_all_ds_state, args.include_nor, args.include_song_codecs, args.share_song_fixtures, args.lto,
                      args.include_deferred_panel, args.external_deferred_panel, args.include_deferred_owner)
    print(json.dumps({'scope': 'partial DS link probe; not a runnable or qualified feature',
                      'unsafe_note_mapping_overlay': overlay,
                      'overlay_all_current_probe_state': args.overlay_all_ds_state,
                      'includes_unshared_nor_prototype': args.include_nor,
                      'includes_song_codecs': args.include_song_codecs,
                      'includes_unshared_song_codecs': args.include_song_codecs and not args.share_song_fixtures,
                      'unsafe_shared_song_fixtures': args.share_song_fixtures,
                      'experimental_lto': args.lto,
                      'includes_detached_deferred_panel_fixture': args.include_deferred_panel,
                      'deferred_panel_uses_external_scratch': args.external_deferred_panel,
                      'includes_deferred_scratch_owner': args.include_deferred_owner,
                      'sketch_probe_sha256': digest.hexdigest(), 'control': control, 'probe': probe,
                      'difference': {'binary_bytes': probe['binary_bytes'] - control['binary_bytes'],
                                     'static_ram_bytes': probe['static_ram_bytes'] - control['static_ram_bytes']}}, indent=2))


if __name__ == '__main__':
    main()

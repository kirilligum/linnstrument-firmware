# Target integration workspace sizes

An isolated GCC 14/C++17 build emitted `sizeof` values as an ARM assembly
comment (`build/overlay-size-probe/objects/linnstrument-firmware.ino.elf.ltrans8.ltrans.s`).
The target still failed its diagnostic link and is not flashable. Values are
bytes for this exact probe and compiler:

| Type | Bytes |
| --- | ---: |
| DsProductIntegration | 9,584 |
| DsIntegration | 6,368 |
| DsOwnerTaskWorkspace | 876 |
| DsOwnerImageWorkspace | 2,008 |
| DsOwnerFreshWorkspace | 304 |
| DsSongSettingsScratch | 656 |
| DsSlotCheckpointTask | 448 |
| DsSlotDeleteTask | 344 |
| DsSlotLoadTask | 248 |
| DsProductTransferWorkspace | 1,188 |
| DsSerialSong | 596 |
| DsSongExport | 124 |

The owner task, owner image and product transfer workspaces are already unions.
The three slot tasks total 1,040 bytes; even ideal reuse occupying only their
largest member would save at most 592 bytes before any new tag or alignment.
They are initialized together, and `dsProductSerialTransitionReady` reads the
states of all three. The file runner also holds pointers to them. Overlaying
them requires a new explicit lifecycle, proof of all readers and recovery
paths, and tests for reentry and interrupted operations. It cannot alone
close the 4,100-byte planning deficit. No such overlay has been implemented.

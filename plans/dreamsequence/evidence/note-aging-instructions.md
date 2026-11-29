# ARM note aging instruction probe

The diagnostic partial Due link uses the actual linked `dsMidiAgeNotes`
function, compiled with the Arduino SAM toolchain's `-Os` settings. The
`arm_note_probe.py` tool runs that function in Unicorn and checks its output.
These are executed instruction counts for one call, not cycles or physical
latency; interrupts, sensor scans, flash wait states and the rest of the
scheduler are outside the measurement.

| Active note identities | Before packing | Initial packed scan | Grouped scan with idle fast path |
| ---: | ---: | ---: | ---: |
| 0 | 1,795 | 2,052 | 6 |
| 1 | 1,860 | 2,149 | 2,401 |
| 8 | 2,315 | 2,828 | 3,024 |
| 128 | 10,115 | 14,468 | 13,704 |
| 2,048 | 41,731 | 107,524 | 60,936 |

The cases distribute active identities evenly among the 2,048 MIDI
channel/note combinations, start with 1,536 ticks remaining and elapsed age
zero, and check the resulting lifetime and active status. Other tested ages
are 31, 32, 47 and 48. The packed representation saves 1,792 bytes of SRAM;
grouping improves its dense case, but that case still executes more instructions
than the old representation. Actual throughput and deadline behavior remain
unverified, particularly under dense playback.

The fast-path probe used sketch/probe SHA-256
`79786e8108f7aad10b771f57df73dee2281b697bc5d27b61d0023ffdbb4cb735`.
The optional `--max-empty-instructions 16` check passes this build and fails
the immediately preceding grouped build, whose empty pass used 2,308
instructions. The pre-packing source snapshot is retained only as a diagnostic
fixture; it is not compiled into the firmware.

# Partial Dreamsequence link footprint

## Selector coordinator probe

With the boot-load and save-task union and retained manifest, diagnostic digest
`bcaa4a6f23d6b6be4d7c666ea93aae0819b9fff89fb3afd639e8c3b6617eede3`
uses 275,124 flash bytes and 95,340 static SRAM bytes. Relative to the prior
same-options probe this saves 424 static SRAM bytes and 276 flash bytes. It is
12,980 bytes above the protected program boundary and leaves 2,964 bytes before
stack. This remains an incomplete, non-runnable artificial link.

With the owner song-image and recovery-scan union, diagnostic digest
`07ef5e23352a8667e6b13f919105f0d61b4518b01c43356a885b2279efa73fcb`
uses 275,400 flash bytes and 95,764 static SRAM bytes. Relative to the prior
same-options probe this saves 1,068 static SRAM bytes and adds 176 flash bytes.
It is 13,256 bytes over the protected program boundary and leaves 2,540 bytes
before stack. This is an incomplete, non-runnable artificial link; it does not
establish total stack depth, sensor timing or production memory use.

After sharing recovery validation, diagnostic digest
`63a7f5c2ad9110ba409576cbd84d7760c45c1cf7cce7b19c96c7d2c690ed1099`
uses 275,224 flash bytes and 96,832 static SRAM bytes. Compared with the
preceding same-options probe, this saves 672 flash bytes and 4 static SRAM
bytes. It remains 13,080 bytes over the protected program boundary and leaves
1,472 bytes before stack. The shared validator has a 240-byte compiler frame,
not a bound on its full call stack. This artificial link is incomplete and
non-runnable.

With desktop recovery-scan cancellation, diagnostic digest
`2d8258264bd155840d04f0422c048ea98c7487542daac0118b8b18b95642987d`
uses 275,896 flash bytes and 96,836 static SRAM bytes. It is 13,752 bytes over
the protected program boundary and leaves 1,468 bytes before stack. The probe
is an incomplete, non-runnable artificial link with fixture overlays.

With owner-bound scanning and previous-root recovery, diagnostic digest
`5d6860adaa932aac243e5a2d28278cc649aeacb946d770767e0bfe7f4f857d39`
uses 275,952 flash bytes and 96,840 static SRAM bytes. It is 13,808 bytes over
the protected program boundary and leaves 1,464 bytes before stack. The probe
is an incomplete, non-runnable artificial link with fixture overlays.

The probe now includes a second storage boot task and the verified-root
adoption path with variable probe inputs. Digest
`6200cc8a88dd4ceb710ae5a0120fcea9cdc94ed648985b9503e415aa122518a1`
uses 274,216 flash bytes and 96,840 static SRAM bytes. This is 12,072 bytes
beyond the protected program boundary and leaves 1,464 bytes before stack.
The diagnostic uses artificial fixture overlays and is not a runnable or
complete product image; actual integration and stack use remain unmeasured.

The diagnostic including pre-publication save retry has digest
`6adf3a5a558afeccceedb8d34b76d5223cf074d99bf0310f6312f9320f0fd371`.
It reports 272,992 flash bytes and 95,748 static SRAM bytes, 10,848 bytes
past the protected program boundary and 2,556 bytes before stack. It remains
an incomplete and non-runnable artificial link.

After connecting desktop owner exit to save, diagnostic digest
`0102e459f4dbf9c871bc3e8c985a1d18fab4b63ae877edc8e98daafb95548ad8`
uses 273,024 flash bytes and 95,760 static SRAM bytes. This exceeds the
protected 262,144-byte boundary by 10,880 bytes and leaves 2,544 bytes before
stack. The diagnostic remains an incomplete, non-runnable artificial link.

Including the stopped-surface save freeze yields diagnostic digest
`92d3a7afff1a135afa86243ac3dcd6e60a6ec5d04d8823a1e2deefd642154531`,
272,856 flash bytes and 95,740 static SRAM bytes. The image is 10,712 bytes
past the protected program boundary and leaves 2,564 bytes before stack. The
diagnostic is artificial, incomplete and not runnable.

After the live-save admission change, the diagnostic digest is
`3ec49014051b9ab94372773a76ce625fc26dc142af19c1159112e0923ca1945e`.
It reports 272,444 flash bytes and 95,736 static SRAM bytes, 10,300 bytes
past the protected program boundary and 2,568 bytes remaining before stack.
The diagnostic is not a runnable or complete product image.

After adding settings-cell exit, the same partial diagnostic has digest
`a72ad9184492d11efe3719b98ed43bccfe3ca14866af45e5a131c2293de2cc1b`,
272,472 flash bytes, and 95,748 static SRAM bytes. It exceeds the protected
program boundary by 10,328 bytes and leaves 2,556 bytes before stack. The
qualification and artificial-call-site limitations below still apply.

The LTO all-state diagnostic including NOR, shared song fixtures and the
selector coordinator has sketch digest
`e6baca2edfa61e735719a5599b007c2d583c59751d7f3f7cec6f6f3da683e576`.
It uses 272,320 flash bytes and 95,744 static SRAM bytes. This is 10,176 bytes
past the protected 262,144-byte program boundary and leaves 2,560 SRAM bytes
before stack. The diagnostic has artificial fixture overlays and is not a
runnable image. It excludes the real storage bus, physical MIDI fence and other
remaining product paths, and does not prove stack depth or timing.
The retained ELF includes an 8,484-byte `dsFootprintProbe()` symbol. LTO
inlines production paths into this artificial caller, so its full size cannot
be subtracted as test overhead or assumed to exist in a real integration.
An actual linked product is needed to establish its precise flash cost.

## Probe including NOR and song blocks

The all-state overlay diagnostic with `--include-nor --include-song-codecs`
(`13b7e93caa0910c4d27c3ded6ebe22d7589cc648f7b961110e67d99b91a0201e`)
uses 88,500 static SRAM bytes and a 250,612-byte binary. It leaves 9,804 bytes
of SRAM before stack and 11,532 bytes before the protected second flash bank.
The matching control uses 85,188 static SRAM and 230,748 flash bytes. This
diagnostic includes separate static NOR state and separate pattern, LFO,
virtual-bus and mask codec buffers. It is not a runnable mode, omits the song
owner and other features, and does not prove measured stack or timing margins.

## Earlier NOR probe with bounded formatting

The all-state overlay diagnostic with `--include-nor`
(`80ed7663fb424e17a1458874ee5f6452cf14ec398f7ae2441dd034947e8712f4`)
uses 86,188 static SRAM bytes and a 246,876-byte binary. It remains 15,268
bytes below the 262,144-byte first-bank boundary. Its matching control uses
85,188 static SRAM bytes and 230,740 flash bytes. Compared with the preceding
control, replacing the firmware's standard formatted-print calls with a
bounded integer/string formatter reduced the complete binary by 15,436 bytes.
The test suite compares the supported formats and truncation behavior with
the standard library. This remains an unsafe diagnostic: the complete song
codec, production owner, actual stack depth and physical timing are excluded.

## Earlier probe including unshared NOR prototype

The all-state overlay diagnostic with `--include-nor` (`a6a4d52fe231ad8bef726b26908b5e846f4d6c9e650b420825d5c79f3ab27fe0`)
uses 87,344 static SRAM bytes and a 262,296-byte binary. The latter exceeds
the 262,144-byte first-bank boundary by 152 bytes. The control uses 86,336
static SRAM bytes and 246,176 flash bytes. The diagnostic adds separate NOR
chip, scan and writer state outside the shared workspace, and forces references
to their current APIs. It excludes the complete song codec and production
mode, and it is never safe to run or flash. Actual integration may have
different sharing and compiler elimination, but must fit below the protected
legacy bank and satisfy the remaining RAM, stack and timing requirements.
The retained ELF's symbol table includes the NOR scan and write services and
the Winbond read, erase, program and poll functions, so those paths were not
all discarded by the linker.

## Probe including strum engine

The all-state overlay diagnostic (`590d0e30a28db623f32274593c3bbc63236b7f2a1208e348a7db3fcd6df16dfe`)
uses 86,936 bytes static SRAM and a 259,304-byte binary, leaving 11,368 bytes
before stack and 7,272 after the 4,096-byte planning reserve. The matching
control uses 86,344 static SRAM and 246,168 flash bytes. This is an unsafe
partial diagnostic, not a runnable mode; it excludes the complete song store
and production owner, and does not measure actual stack use or timing. Its
binary ends 2,840 bytes before the 262,144-byte second-bank boundary, where
protected legacy data begins. A complete build must measure and enforce that
boundary; the remaining 2,840 bytes are not a demonstrated sufficient budget.

## Current probe including virtual bus controls

The all-state overlay diagnostic (`a5c3b7a825992174b236da26396065ebdd52d63ce88b72547f0598c282283c85`)
uses 86,928 bytes static SRAM and a 257,464-byte binary, leaving 11,376 bytes
before stack and 7,280 after the 4,096-byte planning reserve. The matching
ordinary control uses 86,328 static SRAM and 244,384 flash bytes. This partial
link includes virtual bus and envelope controls, but is not a runnable or
qualified instrument mode. The full song store, production ownership, actual
stack depth and hardware timing are still unproved.

## Current probe including virtual voices and LFO harmonizer

The all-state overlay diagnostic (`3237057e7ab45bd21bad0970241df5fe8e6fda11431d95d8edcbe7c987f02d37`)
uses 86,928 bytes static SRAM and a 255,088-byte binary, leaving 11,376 bytes
before stack and 7,280 after the 4,096-byte planning reserve. The matching
control uses 86,328 static SRAM and 241,856 flash bytes. The partial link now
includes selectable virtual chord and sequence voices, event operations,
virtual note histories, CC output, shutdown and LFO harmonizer controls. It
is not a complete or runnable instrument mode and excludes the full song store,
production ownership, measured stack use and hardware timing qualification.

## Current probe including virtual note lifecycle

The all-state overlay diagnostic (`b102173bc81d34313250d6b942ae8f8e9b46599cf7bc08defc5e886c329dce55`)
uses 86,928 bytes static SRAM and a 253,064-byte binary. It includes the
virtual bank, its full player/pitch note history, engine clock attachment and
shutdown path. It leaves 11,376 bytes before stack, or 7,280 after the planned
4,096-byte reserve. The matching ordinary control uses 86,328 static bytes and
237,560 flash bytes. This remains a partial diagnostic, not a safe runnable
instrument mode; the complete song store, production ownership, real stack
depth and hardware timing are not established.

## Current probe including engine-bound virtual events

The all-state overlay diagnostic (`c7675075073579296972edc488418fbc0263f07142ddfb705432977d6557473a`)
uses 86,928 bytes static SRAM and a 252,288-byte binary. It includes the
virtual note history, bank, CC adapter, engine attachment and Crow event
operations. It leaves 11,376 bytes before stack and 7,280 after the planned
4,096-byte reserve. The matching ordinary control uses 86,320 static bytes and
236,680 flash bytes. This remains a non-runnable partial link: production mode,
safe shared-workspace ownership, the full song store, actual stack depth and
hardware timing remain unproved.

## Current probe including virtual note history

The all-state overlay diagnostic (`6e8547aeaaeb5d1592f1e022ff4fcd8073f40f8f042179ce07d4b3eb79dfafb6`)
uses 86,928 bytes static SRAM and a 250,784-byte binary, leaving 11,376 bytes
before stack and 7,280 after the 4,096-byte reserve. It now includes the
virtual bank, its CC adapter and packed histories for all 2,048 virtual
player/pitch identities. The matching control uses 86,320 static SRAM bytes.
The corresponding non-overlaid probe fails to link because `.bss` extends past
the Due RAM region. The overlay is not a runnable firmware, and the full song
store, safe production ownership, actual stack depth and timing remain open.

## Current probe including virtual CV bank

The unoverlaid partial probe (`5b4478e469a98d6a37af643a9992e7335f036ecc4526fded4d76269f0d398ecc`)
uses 95,272 bytes static SRAM and a 249,704-byte binary. The matching control
uses 86,328 static bytes. Only 3,032 bytes remain before stack, below the
4,096-byte reserve. This diagnostic links the isolated virtual bank and its
player, envelope, pitch and event functions, alongside the earlier partial
engine and surface probe.

The all-state overlay diagnostic (`f45bc26f4850d02ddebf84102c577059f8461ccbab2f9bc09848c3ccae368187`)
uses 86,920 bytes static SRAM and a 249,736-byte binary. It leaves 11,384 bytes
before stack and 7,288 after the 4,096-byte reserve. It is not runnable or
safe to flash. The production mode, complete storage, actual stack depth,
hardware timing and further feature state are still absent.

## Current transport implementation

The current partial probe (`6cf6b23850707f88fae614c0e4be19bb0be9eb185ecff74f24550ebd415fff3b`)
uses 94,856 bytes static SRAM and a 243,712-byte binary, leaving 3,448 bytes
before stack. Its matching control uses 86,336 static bytes and 232,152 binary
bytes. This unoverlaid probe misses the 4,096-byte stack reserve.

The unsafe all-state overlay diagnostic (`f66c22902600bdac28ce4ac1fa00ce479449bfd66b97cd86044f25316d152ba9`)
uses 86,936 bytes static SRAM and a 243,752-byte binary, leaving 11,368 bytes
before stack and 7,272 after the reserve. It is a partial link, not a complete
or runnable mode. It omits the production song store and remaining feature
state, and it does not establish ownership safety or actual stack depth.

## Diagnostic link with preliminary mapping guards

For sketch/probe SHA-256
`f61892ce2c38675c8171452a8a4582d5c06844e30bde4d5bd6a2b87d8eca9d46`,
the `--overlay-all-ds-state` diagnostic uses 86,312 bytes static SRAM and a
193,896-byte binary. The matching control uses 86,312 static SRAM bytes and a
164,856-byte binary. The diagnostic leaves 11,992 bytes before stack, 7,896
after a 4,096-byte stack allowance, and 3,800 after a further 4,096-byte
planning margin.

This diagnostic must not be run or flashed. The new guards cover identified
ordinary mapping accesses, but real union ownership, complete routing, the
restore path, the song store, full stack depth and hardware timing are not
proved. The link is not a playable port or proof of full song capacity.

## Declared shared workspace, diagnostic link

The firmware now declares `dsWorkspaceArena`, a union whose ordinary member is
the existing two touch mappings and whose alternate member holds the current DS
workspace. The normal firmware only uses the ordinary member. Its Due control
image uses 86,304 static SRAM bytes and 164,680 binary bytes. The ELF reports a
16,432-byte `dsWorkspaceArena`; the assertion that the DS workspace fits also
passes for the Due build.

The diagnostic `--overlay-all-ds-state` link uses that alternate member for
the current probe objects. Its sketch/probe SHA-256 is
`3560487475e78dd823fa906dfc5372ee9a337fa335692f305d9159309ed7a281`.
The probe uses 86,312 static SRAM bytes and 193,592 binary bytes. The same
current source with separately allocated probe objects uses 93,880 static SRAM
bytes, a 7,568-byte difference. The diagnostic leaves 11,992 bytes before
stack, 7,896 after a 4,096-byte stack allowance, and 3,800 after the further
4,096-byte planning margin.

The diagnostic remains unsafe and must never be run or flashed. No real mode
switches union members, and ordinary access is not yet guarded. Song storage,
remaining feature state, complete stack depth and hardware timing are absent.
Neither this declaration nor the measurement proves full-port capacity.

## Diagnostic overlay of all currently allocated probe state

`--overlay-all-ds-state` temporarily overlays the ordinary touch mappings with
the probe's engine, grid, panel, mode, generator session and metadata, event
adapter, async engine and other probe objects. The generated union asserts at
compile time that these objects fit inside the mapping allocation. The Due ELF
has one `dsFootprintArena` BSS symbol of 16,432 bytes, with no separate global
probe engine, grid, panel, mode, session, song, event adapter or async engine.

This unsafe diagnostic has sketch/probe SHA-256
`14f906332a809237080c4d9408a9f665ba68f9f91848aed396eb81d55ffeda71`.
The control uses 86,304 static SRAM bytes; the partial probe uses 86,308 and
has a 193,592-byte binary. Compared with the unoverlaid partial probe below,
the diagnostic uses 7,568 fewer static SRAM bytes. It leaves 11,996 bytes before
stack, 7,900 after a 4,096-byte stack allowance, and 3,804 after the further
4,096-byte planning margin.

**Do not run or flash this diagnostic.** It has no ownership guards or safe
transition between union members. It also omits the production song store,
remaining feature state and a playable mode. Stack depth, scanner timing and
the complete storage contract are unproved. This result measures a possible
allocation, not a safe or complete implementation and not proof that full
upstream song capacity fits.

## Diagnostic engine and ordinary-mapping overlay

The earlier `--overlay-note-mappings` experiment made a union in temporary
build copies. The union shared the two existing `NoteTouchMapping` allocations
with the current `DsEngine`; a compile-time assertion checked that the engine
fit. At that point it did not install the union in the firmware. Ordinary code still
accesses the mapping and no production mode owns the union, so **the diagnostic
image must never be run or flashed**.

The overlay scenario has sketch/probe SHA-256
`94f597609b97dcae52cd04472a10ee48a7c00fb221885b272f1fb6216e6e0a9f`.
Its control uses 86,304 static SRAM bytes, and its partial probe uses 87,468,
with a 193,568-byte binary. The unoverlaid probe immediately below uses 93,876
static SRAM bytes, so this diagnostic saves 6,408 bytes in that link. The
overlay leaves 10,836 bytes before stack, 6,740 after a 4,096-byte stack
allowance, and 2,644 after the additional 4,096-byte planning margin. Neither
complete stack depth nor song storage, the full registry, real mode state or
all remaining features are included. This is not a proof of full-port fit or
of safe state reuse, and it does not resolve the two-song storage lower bound.

## Latest measurement including ordinary mapping cleanup

Sketch/probe SHA-256
`d03be2f1f0077c042c50b411ac0f6d8dc0ab4b768e8d763b91865130d6af9d87`
has a 164,680-byte control binary and 86,300 bytes static SRAM. The partial
probe is 193,568 binary bytes and 93,876 static SRAM bytes, leaving 4,428
before stack and 332 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths. The ordinary note mapping
has not been overlaid with Dreamsequence memory.

## Latest measurement including event-phase random ownership

Sketch/probe SHA-256
`e3ae9908f4d86389c5b3c381de4ff0b1d8960876239b642e6836dbe20ebb1d4b`
has a 164,688-byte control binary and 86,316 bytes static SRAM. The partial
probe is 193,392 binary bytes and 93,880 static SRAM bytes, leaving 4,424
before stack and 328 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths.

## Latest measurement including generator event binding

Sketch/probe SHA-256
`99a5ca80c6ab9eae2bcf5e4000e45fedea371c042a1c34d6da35ded4ca7c98e8`
has a 164,680-byte control binary and 86,308 bytes static SRAM. The partial
probe is 193,000 binary bytes and 93,864 static SRAM bytes, leaving 4,440
before stack and 344 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths. It allocates a generator
binding and reuses the probe's existing generator song and session.

## Latest measurement including sequence shuffle actions

Sketch/probe SHA-256
`afb913fb900ff393925a21c8e35243dbd1a292272b03cc657ffe4af167a62f91`
has a 164,672-byte control binary and 86,312 bytes static SRAM. The partial
probe is 192,496 binary bytes and 93,832 static SRAM bytes, leaving 4,472
before stack and 376 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths.

## Latest measurement including option Random events

Sketch/probe SHA-256
`d7163dd70f148cccdc4a5dbe030d69ee0cd02a389d63b58b1e78b428ecdc8062`
has a 164,672-byte control binary and 86,308 bytes static SRAM. The partial
probe is 192,072 binary bytes and 93,820 static SRAM bytes, leaving 4,484
before stack and 388 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths.

## Latest measurement including direct pattern-selection events

Sketch/probe SHA-256
`6713965ee12e5bee792b5a669040d491c9fa721264a4c60862d35f17cd9292ab`
has a 164,664-byte control binary and 86,300 bytes static SRAM. The partial
probe is 191,304 binary bytes and 93,792 static SRAM bytes, leaving 4,512
before stack and 416 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths.

## Latest measurement including pattern-change events

Sketch/probe SHA-256
`b2c76f8fe7d9861e7c7926c6fdb9db6a996672187cc99bbca5cea7a6222e4f3b`
has a 164,680-byte control binary and 86,300 bytes static SRAM. The partial
probe is 191,144 binary bytes and 93,792 static SRAM bytes, leaving 4,512
before stack and 416 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks song storage and a playable mode,
and retains both synchronous and asynchronous paths.

## Latest measurement including engine pattern synchronization

Sketch/probe SHA-256
`ef73f232bca5535f043579c14e1ee4d90feb9152be86fd27aafa1c31aad10c72`
has a 164,680-byte control binary and 86,312 bytes static SRAM. The partial
probe is 190,960 binary bytes and 93,780 static SRAM bytes, leaving 4,524
before stack and 428 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin and lacks song storage and a playable
instrument mode. The transform synchronization frame is 216 bytes; this is
not a measurement of complete call-chain stack usage. The probe retains both
synchronous and asynchronous paths, and now uses the engine's transform
history instead of allocating a separate diagnostic copy.

## Latest measurement including sequence trigger events

Sketch/probe SHA-256
`016a2da0b0612d9c5b2240af5ab7118a725732326e40c7aae093795f9b4695f7`
has a 164,672-byte control binary and 86,304 bytes static SRAM. The partial
probe is 190,768 binary bytes and 93,740 static SRAM bytes, leaving 4,564
before stack and 468 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin and lacks actual song storage and a
usable instrument mode. Both synchronous and asynchronous paths are retained.

## Earlier measurement with engine-backed option parameters

Sketch/probe SHA-256
`0fb22f04228bdd54b1a54785b3c4d5f1ec934ebdbcaa9e2c3f7e0479923debaf`
has a 164,688-byte control binary and 86,316 bytes static SRAM. The partial
probe is 190,520 binary bytes and 93,736 static SRAM bytes, leaving 4,568
before stack and 472 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin and has no real song store or usable
instrument mode. The probe retains synchronous and async paths; the source
reader is a diagnostic stub.

## Earlier measurement with mode ownership guards

Sketch/probe SHA-256
`5c2567821e31287ab167b2c20b092a2662810b9c980ace6d150526f1ef561629`
has a 164,672-byte control binary and 86,308 bytes static SRAM. The partial
probe is 189,368 binary bytes and 93,720 static SRAM bytes, leaving 4,584
before stack and 488 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode. Both synchronous and async engine paths are retained,
and event callbacks are diagnostic stubs, not a real song store.

## Earlier measurement with exclusive runtime ownership

Sketch/probe SHA-256
`aa63ff2cbdaf41956d351b8a4a511de16fc05f8c1b35d30f612c2c7c1aa4b8bf`
has a 164,680-byte control binary and 86,308 bytes static SRAM. The partial
probe is 189,312 binary bytes and 93,728 static SRAM bytes, leaving 4,576
before stack and 480 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode. Both synchronous and async engine paths are retained,
and event callbacks are diagnostic stubs, not a real song store.

## Earlier measurement with asynchronous engine integration

Sketch/probe SHA-256
`896d7c2931504d5d58ed64db9919c677b83ab781f40721d2a7aa08936839f715`
has a 164,672-byte control binary and 86,308 bytes static SRAM. The partial
probe is 189,216 binary bytes and 93,712 static SRAM bytes, leaving 4,592
before stack and 496 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode. The probe retains synchronous and async engine paths;
its event callbacks are diagnostic stubs rather than a real song store.

## Earlier measurement with resumable lattice and clock service

Sketch/probe SHA-256
`37f51728475c9fa219b5016c5b9b4e5cc23db0b83e3a6898910bba6bd8c68f1f`
has a 164,672-byte control binary and 86,312 bytes static SRAM. The partial
probe is 187,944 binary bytes and 93,696 static SRAM bytes, leaving 4,608
before stack and 512 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode. The probe retains the synchronous and async clock and
event paths; the async callback is a diagnostic stub, not the production
engine dispatcher.

## Earlier measurement with asynchronous event runner

Sketch/probe SHA-256
`c6cb50413a5feb41ae52c5bd0babe160524435150a1701555cff95b7d292530f`
has a 164,680-byte control binary and 86,304 bytes static SRAM. The partial
probe is 186,808 binary bytes and 93,644 static SRAM bytes, leaving 4,660
before stack and 564 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode. The probe retains both the older synchronous event
runner and the new asynchronous runner, but not a real provider.

## Earlier measurement with full-width event iteration counter

Sketch/probe SHA-256
`1e7860cc9a3d86d49b1b9990457e44c38d5ac8c26c62461e457c45da866280ba`
has a 164,672-byte control binary and 86,308 bytes static SRAM. The partial
probe is 186,088 binary bytes and 93,564 static SRAM bytes, leaving 4,740
before stack and 644 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode.

## Earlier measurement including parameter-event task

Sketch/probe SHA-256
`0c3369c511ac77d422d8d83e0cbc371ffb1685180ba8293b5b61b907ac980fc2`
has a 164,672-byte control binary and 86,308 bytes static SRAM. The partial
probe is 185,784 binary bytes and 93,436 static SRAM bytes, leaving 4,868
before stack and 772 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode.

## Earlier measurement after MIDI tracking corrections

Sketch/probe SHA-256
`055be2517760ff9ca463ef97c3285e73a63368762ae48f1055a2e0d04bc11f9c`
has a 164,680-byte control binary and 86,308 bytes static SRAM. The partial
probe is 184,792 binary bytes and 93,344 static SRAM bytes, leaving 4,960
before stack and 864 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode.

## Earlier measurement including ordinary note cleanup

Sketch/probe SHA-256
`fca1afffbb253dfb19962c20081bf44a154fcb6128eff9051fd11764ce617d20`
has a 164,496-byte control binary and 86,308 bytes static SRAM. The partial
probe is 184,656 binary bytes and 93,356 static SRAM bytes, leaving 4,948
before stack and 852 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode.

## Earlier measurement including held-touch quarantine

Sketch/probe SHA-256
`38357f921c76e3a60b2377fc0b1ab243bb9f2c5250ca678b0e5bb89558259913`
has a 164,488-byte control binary and 86,312 bytes static SRAM. The partial
probe is 184,432 binary bytes and 93,344 static SRAM bytes, leaving 4,960
before stack and 864 after the planned 4,096-byte stack reserve. It remains
below the additional 4,096-byte margin, lacks actual storage and is not a
usable instrument mode.

## Earlier measurement including chord rotation transaction

Sketch/probe SHA-256
`b397a7d65f30c490a984f9a2a48fabb30086814a5842a8da346fb9fcb83a39e4`
has a 164,464-byte control binary and 86,308 bytes static SRAM. The partial
probe, now retaining the chord rotation task and callback interface, has a
184,312-byte binary and 93,336 bytes static SRAM. It leaves 4,968 bytes before
stack and 872 bytes after the planned 4,096-byte stack reserve, below the
additional 4,096-byte margin. No custom-chord storage implementation is linked
by this probe, and it is not a usable instrument mode.

## Earlier measurement after grouped aging and idle fast path

Sketch/probe SHA-256
`79786e8108f7aad10b771f57df73dee2281b697bc5d27b61d0023ffdbb4cb735`
has a 164,464-byte control binary and 86,308 bytes static SRAM. The partial
probe has a 183,784-byte binary and 93,260 bytes static SRAM, leaving 5,044
bytes before stack. With the 4,096-byte stack reserve, 948 bytes remain,
below the additional 4,096-byte target margin. See
[note aging instructions](note-aging-instructions.md) for an instruction
count comparison; actual device timing is not established.

## Previous measurement after packed note lifetimes

For sketch/probe SHA-256
`1741f59acbfa580c6db2699a5f38efc8ac451d143da1400b1b49c12c3cf585de`,
the same reproducible probe reports a 164,480-byte control binary and 86,308
bytes static SRAM. The partial probe is 183,744 binary bytes and 93,264 static
SRAM bytes. It leaves 5,040 bytes before stack, 1,792 more than the earlier
probe, and adds 19,264 binary bytes and 6,956 static SRAM bytes over its control.

After a 4,096-byte stack reserve, 944 bytes remain, below the plan's additional
4,096-byte target margin. Neither the full stack depth nor the per-pulse CPU
cost of the packed representation has been measured on the instrument. The
storage gap and unimplemented functionality described below remain open.

## Earlier measurement

`python3 tools/dreamsequence-reference/footprint_probe.py --arduino-cli PATH`
copies the current sketch and libraries into temporary directories and builds
a control and a diagnostic link probe with the same Due toolchain. It adds a
volatile-gated call to the copied loop, forces references to the existing
Dreamsequence engine, grid, panel, mode, generator, event and harmonizer
components, and allocates their current caller-owned state. It does not change
the workspace sketch, flash a device, or make a usable instrument mode.

Measured for sketch/probe SHA-256
`b3043f02fe494fddc39970ac7b304cfe47812a8a8cca31740213df6091807b18`:

| | Control | Partial probe | Increase |
| --- | ---: | ---: | ---: |
| Complete binary | 164,464 | 183,600 | 19,136 |
| Static SRAM | 86,308 | 95,056 | 8,748 |
| Remaining SRAM before stack | 11,996 | 3,248 | -8,748 |

The probe keeps the normal sequencer and note mapping allocated; it does not
implement the proposed exclusive-mode arena. Its allocated `DsEngine` is
8,120 bytes, the grid state 262 bytes and the generator session 198 bytes.
It includes no full event or custom-chord store, no full parameter registry,
no persistence workspace and no actual scanner integration. The 3,248 bytes
remaining are 848 bytes less than the plan's 4,096-byte minimum stack reserve,
even before the additional 4,096-byte target margin. The probe therefore does
not meet the resource gate. Reusing ordinary-mode memory may improve RAM but
does not itself solve persistent capacity.

The compiler's `-fstack-usage` file reports individual static frames of 544
bytes for `dsEventRunStep`, 376 for `dsGeneratorEngineApply`, 224 for
`dsGeneratorSessionBegin`, 216 for `dsSeqSyncTransforms` and 184 for
`dsEngineAdvanceChord`. These are per-function compiler estimates, not a
summed call-chain bound or measured interrupt/physical stack high-water mark.
No timing or hardware acceptance follows from them.

2026-11-03 refresh after MIDI harmonizer integration and its 13-byte settings
codec: the unsafe, non-runnable `--overlay-all-ds-state --include-nor
--include-song-codecs` probe has source digest
`c7b46b1dca3ab87d0403a33470c9bf28096cf6bab4293d5b6244e6271767b09e`.
The matching control is 232,124 flash bytes and 85,188 static RAM bytes; the
probe is 252,724 flash bytes and 88,532 static RAM bytes. That leaves 9,420
bytes before the updater's first-bank limit and 9,772 bytes of RAM before
stack. This links the NOR prototype and separate codec buffers but still
omits the complete song owner and physical driver integration, and does not
qualify stack depth, runtime or hardware.

A subsequent refresh includes the separate DSC1 core-settings buffer and
codec. Digest `7549accdfc3fcae350b06e71627f5b556abe7cf9e4e924c4a925e2396e8fbdf0`;
control 232,132 flash and 85,180 RAM bytes; probe 253,604 flash and 89,860
static RAM bytes. This leaves 8,540 bytes in the updater bank and 8,444 bytes
before stack, excluding the still-missing full song owner and hardware driver
integration. The diagnostic has deliberately unshared staging buffers; future
sharing requires an ownership design and a fresh measurement.

Refresh including DSI1, DSH1, DSG1, canonical-event and joined-stream code,
plus a separate FRAM snapshot-stream coordinator and its test buffers:
`f32de98863bc2b9c664765feae8afaa651987940008f1e84699e322d7735f081`.
Control: 232,148 flash and 85,196 static RAM bytes. Unsafe partial probe:
255,908 flash and 90,284 static RAM bytes, leaving 6,236 bytes in the updater
bank and 8,020 bytes before stack. It deliberately includes unshared staging
objects; it still omits a complete song owner, physical driver integration and
physical qualification. Compiler stack frames are individual frames, not an
end-to-end worst-case stack bound.

Refresh with the event lease and its separate metadata-phase fixture:
`53a4380fa62d05d139f8881cdba9244535324eecee34ed2f07a6f7dc4507a964`.
Control: 232,164 flash and 85,188 static RAM bytes. Unsafe partial probe:
256,692 flash and 90,628 static RAM bytes, leaving 5,452 bytes in the updater
bank and 7,676 bytes before stack. The lease begin function has a 256-byte
individual static stack frame; nesting and interrupt usage have not been
bounded. The final song owner and hardware binding remain absent. The separate
probe fixtures are intentionally conservative and need ownership-based sharing
before a production memory claim.

Refresh with the combined settings image and reusable typed scratch:
`6998c9466370353689911efff13b766a4b8d83f581173505c5e623ab02c71b8a`.
Control: 232,148 flash and 85,172 static RAM bytes. Unsafe partial probe:
257,892 flash and 93,260 static RAM bytes, leaving 4,252 bytes in the updater
bank and 5,044 bytes before stack. This deliberately retains the older separate
codec test buffers as well as the combined capture image and scratch; safe
lifetime-based sharing could recover space, but no such final owner exists yet.
Full save/load, physical storage wiring and worst-case stack remain excluded.

Refresh including the provisional song source and FRAM save coordinator:
`c491dd152398aa99dc8c289cb3cdd878f5300541b05e40f9c4b64491628025df`.
Control: 232,156 flash and 85,196 static RAM bytes. Unsafe partial probe:
261,076 flash and 93,612 static RAM bytes. This leaves only 1,068 flash bytes
in the updater bank and 4,692 RAM bytes before stack. The probe has duplicate
codec fixtures and the combined image/scratch; sharing can reduce RAM, not
necessarily flash. It omits complete loading, production ownership, physical
bindings and any end-to-end stack bound. Additional production functionality
will require measured code-size reduction or a justified memory/layout change;
this result is not a build of a usable or qualified firmware.

Two isolated compiler experiments used the same source digest as the preceding
probe and did not change the repository build flags. Reducing GCC's
`max-inline-insns-single` from 500 to 20 produced the same 261,076 flash and
93,612 static RAM bytes. Disabling several automatic inlining options produced
260,192 flash and 93,748 static RAM bytes: 884 fewer flash bytes but 136 more
static RAM bytes, and one generator reset frame increased to 440 bytes. Neither
experiment establishes timing or end-to-end stack safety; these flags were not
adopted.

A matching pair after save-ownership changes compared unshared fixtures
(`de090e06baa793f00f159ed1356853c78280555d0cbd9cf1b8a4c93f2ad75b6c`)
with an unsafe diagnostic overlay of sequential codec and capture fixtures
(`898ab0321e0b2bdc7e0b4abf4f233630b24bfef0b2d378c95d13be7c2787d625`).
Both have the same 232,156-byte flash and 85,196-byte RAM control. The
unshared probe is 261,612 flash and 93,612 static RAM bytes; the shared probe
is 261,636 flash and 90,972 static RAM bytes. The hypothetical overlay saves
2,640 static RAM bytes, at a 24-byte flash cost, leaving 7,332 bytes before
stack but only 508 bytes in the updater bank. The union is never safe to run
as this probe is written and no production owner yet enforces these lifetimes.
Full load/apply and other missing features remain outside both builds.

Consolidating repeated overlap checks into one out-of-line function reduced the
matching unsafe shared-fixture probe from 261,636 to 260,444 flash bytes, a
1,192-byte reduction. The new digest is
`9414ee66808b2dcc877a109bf709e0e0bc583ad5205f35d9b934bc3df30307eb`.
Control is 232,156 flash and 85,188 static RAM bytes; the probe is 260,444
flash and 90,980 static RAM bytes. It leaves 1,700 bytes in the updater bank
and 7,324 before stack. The shared-fixture assumptions, absent production owner,
remaining load/apply and lack of timing and stack qualification still apply.

Replacing the virtual-CV tuning logarithm with a range-reduced degree-19
atanh series removed 800 flash bytes from the matching shared-fixture probe.
Digest `378581a00a3cd3ea665b00f8d5715d6a7309201566976c3b720e250f08332ef0`;
control 231,356 flash and 85,188 static RAM bytes; unsafe partial probe 259,644
flash and 90,972 static RAM bytes. That leaves 2,500 bytes in the updater bank
and 7,332 before stack. The diagnostic command
`python3 tools/dreamsequence-reference/check_pitch_exhaustive.py` extracts the
production functions and compared all 3,980,001 integer mHz tuning values at
12 unclamped pitch classes against host libm: maximum unrounded approximation
error was 0.000000958128 Q16 voltage units and maximum rounded error was
0.499999963 Q16 units, with zero errors above the 0.501-unit test bound. This
host result and the series bound do not establish actual Due execution time,
full call-stack use or hardware output accuracy. Remaining product code is
still absent from this probe.

With the provisional read-only song inspector linked, the unsafe shared-fixture
probe digest `a00d985bef01d006693429daa7ef21c8c23c4a7eb91a55a5b3a5d592ace5e52a`
reports a 231,388-byte flash / 85,188-byte static RAM control and a 261,060-byte
flash / 91,068-byte static RAM probe. The latter leaves 1,084 flash bytes in the
updater bank and 7,236 bytes before stack. This still excludes live application,
production mode/owner, real device binding and any worst-case timing/stack proof.

The range-wrap path now uses an exact binary64 remainder implementation for
its existing 12- and 16-value ranges, retaining the original subsequent clamp
and fractional behavior. The production helper was compared with host
`fmod` on 5,997,024 deterministic finite binary64 cases by
`python3 tools/dreamsequence-reference/check_wrap_random.py`, with no
mismatches; this randomized sample is not exhaustive. The matching unsafe
shared-fixture probe digest is
`0e00127b8329ec9c823ac6c7fc3956d0d1e6064c677dfe22e814cde13a290c18`:
control 230,640 flash / 85,180 RAM bytes, partial probe 260,352 flash /
91,068 RAM bytes, leaving 1,792 bytes in the updater bank and 7,236 before
stack. The probe reports a 344-byte individual frame for `dsEngineParamSet`;
nesting, timing, load/apply and physical hardware remain unqualified.

An isolated follow-up forcing the remainder helper out of line reduced the
individual `dsEngineParamSet` frame from 344 to 336 bytes but increased the
shared-fixture probe by 72 flash bytes and introduces a nested helper frame.
It therefore does not establish a lower full-stack peak and was not retained.

After adding explicit MIDI bank/program events on all 16 channels, the unsafe
shared-fixture probe digest is
`249487e6feb6d890ccbcc4a2688751adb9910a9fa36a1c798637eedaa64f126b`.
Control: 231,480 flash / 85,188 static RAM bytes. Partial probe: 261,152 flash /
91,068 static RAM bytes, leaving 992 bytes in the updater bank and 7,236 before
stack. The artificial probe entry code and fixture overlay make this neither a
finished image nor proof that remaining features fit. Live application,
production ownership, physical storage and call-chain timing remain absent.

After the native song settings and dedupe consistency checks, the unsafe
shared-fixture probe digest is
`4c9e0e5c9e1f26292729c00f3bc01fb7df9de9043efc3eb22d7d21c63df94f7e`.
Control: 231,600 flash / 85,180 static RAM bytes. Partial probe: 261,784 flash /
91,060 static RAM bytes, leaving 360 bytes below the 262,144-byte protected bank
boundary and 7,244 bytes before stack. The artificial probe entry and shared
fixture overlay are not a production image. Live song application, production
ownership, physical storage, stack nesting and real-time behavior remain open;
the remaining space is not a demonstrated budget for those features.

The subsequent diagnostic includes the NOR read lease and staging coordinator,
with a separate diagnostic staging snapshot. Digest
`38654567cea715c94254269bee99d15a129cf913baf3dc892dbaad40445578ef`:
control 231,608 flash / 85,180 RAM bytes, partial probe 262,680 flash /
91,268 RAM bytes. The probe exceeds the 262,144-byte protected-bank boundary
by 536 bytes and leaves 7,036 RAM bytes before stack. Its fixture sharing,
probe call sites, and separate staging snapshot are diagnostic assumptions,
not a production layout; it still omits live apply and mode ownership. Size
reduction and an actual production link are required before safe updater use.

On the retained copy of that same diagnostic probe, a separate experiment using
`-flto` for C, C++ and the link, together with
`compiler.ar.cmd=arm-none-eabi-gcc-ar`, produced a 252,556-byte binary and
90,428 static RAM bytes. Compared with the preceding 262,680 / 91,268 result,
that is 10,124 fewer flash bytes and 840 fewer static RAM bytes, leaving 9,588
bytes below the protected bank in this artificial probe. Using `-flto` with the
plain `arm-none-eabi-ar` failed at link time with `core.a: could not read
symbols: Bad value`; the GCC-aware archiver was required for this experiment.
Neither variant is a production image; LTO has not been adopted into the build,
and the effect on full call-stack use, runtime behavior, actual production
integration and hardware remains unqualified.

The probe now also calls the NOR archive coordinator, and `--lto` makes the
experimental flags and GCC archiver reproducible without changing the normal
build. With digest
`6f72a097554715298d423b008efaafad7b030839487f46a058c66920dc44459c`, the
LTO control is 220,196 flash / 84,348 static RAM bytes and the partial probe is
252,892 flash / 90,684 static RAM bytes. This leaves 9,252 flash bytes below the
protected bank and 7,620 RAM bytes before stack in the artificial layout.
Individual frame reports are not whole call-chain or interrupt stack bounds,
and the LTO build, production integration and hardware remain unqualified.

The LTO diagnostic also includes the experimental 2 MiB MRAM driver. Digest
`78dd3d42d2ae0b7c360f5f39dcf89e9018b7a1596d386884dbb667cffd2dc4f9`:
control 220,196 flash / 84,348 static RAM bytes; partial probe 253,684 flash /
90,708 static RAM bytes. Its artificial fixture layout leaves 8,460 bytes in
the protected flash bank and 7,596 static RAM bytes before stack. Production
mode, full apply, actual bus bindings, LTO runtime and stack remain unqualified.

Adding the provisional storage layout to the same LTO diagnostic gives digest
`6acd275955fb349774bc250ce97fdf9e81a4d5380203df5d9e27409a283cfe8d`:
control 220,196 flash / 84,348 static RAM bytes; partial probe 254,164 flash /
90,788 static RAM bytes. That is 7,980 bytes below the flash boundary and
7,516 bytes before stack in the artificial probe, which retains the same
production, LTO, stack, real-time and physical-hardware limitations.

Including the root record, root publisher and bounded recovery prototype yields
LTO diagnostic digest
`28316762953414470192143ced65462042beed8b708956426a9013ee1d4e44a5`:
control 220,196 flash / 84,348 static RAM bytes; partial probe 256,572 flash /
91,572 static RAM bytes. It leaves 5,572 bytes below the first-bank boundary
and 6,732 bytes before stack in this artificial fixture layout. It does not
include the final production owner or complete song application; actual LTO,
physical storage, timing and stack behavior are not qualified.

After adding the core, pattern, auxiliary and modulation candidate-load
helpers, the LTO diagnostic digest
`dba8cc58cd6233fe38834e8669a4c7b44670a87fe65afa8f0fc6c4d410558fbd`
reports 262,484 flash / 91,804 static RAM bytes, exceeding the first-bank
boundary by 340 bytes and leaving 6,500 before stack. The artificial probe
still omits the production owner. Its largest reported individual frames are
512 bytes for manifest preparation and 432 bytes for modulation application;
these do not bound nested calls or interrupts. LTO and hardware remain
unqualified.

Sharing candidate-load validation reduced the matching LTO diagnostic to
261,348 flash / 91,796 static RAM bytes, digest
`00a3be6a9e06058377346fa5bf756bc4364a068a11fe37a48f88ac963b235ca5`.
That is 1,136 flash bytes below the preceding 262,484-byte result and leaves
796 bytes before the protected bank and 6,508 before stack in the artificial
fixture layout. Production mode, final application/ownership and hardware are
still absent, so this is not proof of a shippable firmware image.

Sharing the inspected-image proof check across candidate loading, section
extraction and manifest preparation reduced the LTO diagnostic by a further
472 flash bytes. Digest
`6b2910f757e0bea54beebd2fcdc6b3f23bb6edc23d472ad09500243e44132c8f`:
control 220,196 flash / 84,348 static RAM bytes; probe 260,876 flash / 91,812
static RAM bytes. The diagnostic leaves 1,268 bytes before the flash bank and
6,492 before stack; its largest reported individual frame is 504 bytes. These
figures retain the artificial fixture overlay and omit the production owner,
physical bus binding and full stack/timing qualification.

Using `gdb -batch build/linnstrument-firmware.ino.elf` on the current ordinary
Due build reports these type sizes: `DsWorkspaceArena` 16,432 bytes,
`DsWorkspace` 13,448, `DsEngine` 6,904, `DsMode` 588,
`DsSongSettingsImage` 2,004, `DsSongSettingsScratch` 656, `DsSnapshot` 136,
`DsRootPublishTask` 344 and `DsRootRecoveryTask` 292. These are ABI sizes, not
live allocation or a stack measurement. The 6,904-byte engine alone exceeds
by 412 bytes the preceding artificial LTO probe's 6,492 bytes of unallocated
SRAM before stack. The probe contains diagnostic fixtures and unsafe overlays,
so this comparison is not a production RAM proof. It does rule out treating a
second permanent engine as free within that particular measured layout. An
owner could instead stop and quarantine the existing workspace, construct the
candidate there, and reconstruct the old song from a retained root on failure;
that lifecycle and its recovery have not yet been implemented or qualified.

Additional compiler experiments were performed only on a retained copy of the
`5371ce7f4e1f4177f63ccf7ab7c8ec3358c9c3cd91e17f5cedd90154eaab1ecf`
LTO diagnostic (261,364 flash / 91,824 RAM bytes): disabling three inlining
optimizations increased it to 267,664 / 91,868; disabling only single-use
inlining increased it to 261,476 / 91,824; reducing the inline threshold to 20
produced 261,204 / 91,828. The installed ARM compiler rejected
`-flto-partition=one` as unrecognized. None of these flags was adopted: the
160-byte best reduction does not establish safe full stack or runtime behavior.

Adding the read-only storage boot coordinator to the LTO diagnostic gives
digest `28b84e265427bb7690de53982af87b43ad8739a32c05d684a0370145abefbae6`:
control 220,180 flash / 84,348 static RAM bytes; probe 262,524 flash / 92,892
static RAM bytes. The partial probe is 380 bytes over the protected flash bank
and leaves 5,412 bytes before stack. It allocates several diagnostic objects
separately and still uses unsafe fixture overlays; this is neither an optimized
owner layout nor proof that the final integration fits. Physical timing and
stack remain unqualified.

After direct root-referenced bank recovery, LTO probe digest
`15c01bd2689661ff91e37c4baaabdde649c73737b3fcc7d7ba89f40398a7d303`
reports 262,500 flash / 92,900 static RAM bytes, 356 bytes above the protected
flash bank and 5,404 bytes below physical SRAM before stack. This still uses
artificial fixture allocation and omits the final owner, bus and live mode.

With the guarded selector, song slots, direct-root boot and the smaller
manifest helper linked, digest
`a3a46db55c8a28b86d0306b3d0234fa2be6face21d47fcc0a2deed58bbd49c80`
reports control 220,252 flash / 84,340 static RAM bytes and partial LTO probe
262,844 flash / 92,908 static RAM bytes. The probe exceeds the protected flash
boundary by 700 bytes and leaves 5,396 bytes before stack. Removing temporary
manifest and segment-map copies reduced that helper's reported individual
frame from 504 to 280 bytes. Full call-chain and interrupt stack use remain
unmeasured; fixture overlays and missing production ownership still apply.

After adding root-referenced bank protection, partial LTO probe digest
`8a85d89dd3c2ad0f1a2c3b9124d118ae5ffe9ebf986a5f99622a5827a85157c2`
reports 262,924 flash and 92,904 static RAM bytes. That is 780 bytes over the
protected flash bank and leaves 5,400 bytes before stack. This is still a
non-runnable diagnostic with unsafe fixture sharing and without the production
owner or physical bus.

Sharing setup for verified bank selection and unscanned recovery reduced the
same partial probe to 262,892 flash / 92,888 static RAM bytes (digest
`45f4e920dbf697192781e59d485ea18e3be7791d94b4595792bb3ac2cc2714e8`).
The 32-byte flash reduction leaves it 748 bytes above the protected bank.
The result remains an incomplete diagnostic with the limitations above.

Including the new song transaction coordinator, the partial LTO diagnostic
with separately allocated transaction and component fixtures reports 264,340
flash / 93,544 static RAM bytes (digest
`f0662a0265388e3c016d2357fe5588baf60e53e61b10d65d4e0ea23cfc5637a0`).
It exceeds the protected flash bank by 2,196 bytes and leaves 4,760 bytes
before stack. Its independent component fixtures overstate some task lifetime
sharing, but the production owner, bus, UI and complete feature set remain
absent, and no real lifetime overlay is yet demonstrated.

Sharing the transaction's mutually exclusive stage tasks reduces the same
partial diagnostic to 264,308 flash / 93,472 static RAM bytes (digest
`6e44ef2abe48a18edd635bda1b0886e2904bf429377ceac7e69e8d5c6d8eee51`).
This saves 32 flash and 72 static RAM bytes relative to the preceding probe;
the diagnostic still exceeds the protected bank by 2,164 bytes and leaves
4,832 bytes before stack. Its provisional fixture assumptions still apply.

Explicitly constructing the active shared stage yields partial LTO digest
`53c4eb7c3f582f81204d9809ce6cb90cfd774d7afda7b0c064b0afdf02e13cbd`:
263,852 flash / 93,468 static RAM bytes, 1,708 bytes over the protected bank
and 4,836 bytes before stack. The fixture-sharing and missing-integration
limitations still apply. The desktop fixture poisons stage storage before a
transition and catches removal of the manifest stage's construction.

With transaction rollback linked, partial LTO digest
`dead0bf4ae42a5f8c4491c339915a5b544eaea68875b4e6bb293d271dcc9412c`
reports 264,500 flash / 93,476 static RAM bytes, 2,356 bytes over the
protected bank and 4,828 bytes before stack. Fixture sharing is provisional;
mode ownership, bus binding and other required features remain absent.

Including the first-use empty-bank task, partial LTO digest
`4b73ac629a74baf6308dd2571158f4ae5155ee86141b22785774570f26db77c5`
reports 264,604 flash / 93,500 static RAM bytes, 2,460 bytes above the
protected bank and 4,804 bytes before stack. The diagnostic still uses
provisional fixture sharing and excludes the production owner and physical
bus binding.

With the default manifest preparation linked, partial LTO digest
`7d8464bdac7f70945a50901b82bf5f63334958b466129febcbcc061edd03a06a`
reports 264,892 flash / 93,784 static RAM bytes. This is 2,748 bytes over the
protected bank and leaves 4,520 bytes before stack. The reported individual
blank-init service frame is 280 bytes; full stack depth and the provisional
fixture overlay remain unverified, and the final owner and bus are absent.

Including first-use song capture and root publication, partial LTO digest
`5e6795c2b7a3cf2f9fe8b6b9d38461e7b4548fb0dceb3c850f55dfead47715bc`
reports 266,028 flash / 95,280 static RAM bytes. This is 3,884 bytes beyond
the protected bank and 3,024 bytes before stack. The probe separately allocates
a second blank-init fixture and several other tasks that may have nonoverlapping
lifetimes; it also uses unsafe fixture overlays and omits the production owner
and bus. It is not a final firmware image or proof of a safe memory layout.

Sharing the first-use capture and root task storage yields partial LTO digest
`1c3d96de67aa1d7257f8af014650a4d8fddc5bf75a2404621a010dff5ed19777`:
266,140 flash / 94,912 static RAM bytes. Compared with the preceding probe,
this saves 368 static RAM bytes and adds 112 flash bytes. It remains 3,996
bytes above the protected bank and leaves 3,392 bytes before stack. The probe
still separately allocates some nonconcurrent fixtures and omits the production
owner and physical bus, so it is not a final resource qualification.

With boot-load validation linked, partial LTO digest
`1bb6961978f0a0944ca6e6013d3c718b57f0757540d078a47e4536c790f26720`
reports 267,268 flash / 95,672 static RAM bytes, 5,124 bytes above the
protected bank and 2,632 bytes before stack. The probe allocates boot-load,
first-use and other fixtures separately despite possible nonconcurrent
lifetimes, uses unsafe diagnostic overlays, and does not link the actual owner
or physical bus. It is not a runnable image or proof of final resource use.

Reusing inspection scratch for boot-load manifest bytes yields partial LTO
digest `b693e0be35f7ce266f68e9afd72fb5a8c6848790c995c71afb38f3982ad91a66`:
267,352 flash / 95,500 static RAM bytes. This saves 172 static RAM bytes and
adds 84 flash bytes relative to the preceding probe. It exceeds the protected
bank by 5,208 bytes and leaves 2,804 bytes before stack. The diagnostic retains
separate mutually exclusive fixtures, uses unsafe overlays, and omits the
production owner and bus; it is not a final resource or timing measurement.

With live-edit reservation, capture and post-publication checks linked, partial
LTO digest `2a0794182c91bebfd9fdab4f8c5f41b740cd56403f948a608986244c735cd7c6`
reports 268,404 flash / 95,516 static RAM bytes, 6,260 bytes above the
protected bank and 2,788 bytes before stack. Some mutually exclusive fixtures
are allocated separately, while other overlays are intentionally unsafe. The
production owner and physical bus are absent; neither timing nor a final
resource layout is established.

With workspace boot preparation and playback binding linked, partial LTO digest
`3328d5b19f3dfe4e2c6976f6c938281d85354ddacf5ace1738533cde196e3230`
reports 270,824 flash / 95,672 static RAM bytes, 8,680 bytes above the
protected bank and 2,632 bytes before stack. It includes separately allocated
nonconcurrent fixtures and unsafe diagnostic overlays while omitting the real
owner and bus. It is neither runnable nor a final resource qualification.

A current experimental LTO link of the probe with the candidate NOR/MRAM,
song codecs, mode owner and the diagnostic fixture overlays reports 275,116
flash and 95,336 static RAM bytes, digest
`be25706774619b0e59f7100d5a50bdebfff41dfdbb1a4f576f40e7483b32282f`.
This is 12,972 bytes beyond the 262,144-byte protected program boundary and
leaves 2,968 bytes before stack. Its fixtures include extra independent
objects and its overlays are intentionally unsafe. The result therefore is
not the footprint of a production implementation or proof that a different
layout cannot fit. The physical bus and remaining product paths are absent.

The scale parameter now passes the live harmony as the output of the existing
transactional preparation helper, which already computes a temporary and
assigns the output only after success. This avoids a second full harmony copy
in that caller. Under the same diagnostic flags, the probe reports 275,084
flash and 95,336 static RAM bytes, digest
`3ac5ef965e0ea02be248ec0b1681b5da73cae88525a9f091c5cdb6cd2f1a2296`.
The reported `dsEngineParamSet` frame was 344 bytes before the change and is
at most 216 bytes afterward, since it no longer appears among the ten largest
reported DS frames. The `dsEnginePrepareScale` frame remains 264 bytes. These
are individual compiler frame reports, not a measured total stack depth or
interrupt margin. The desktop test checks the complete harmony remains
unchanged on a busy custom-chord lookup, and a mutation that modifies one of
its masks on that path was caught. The full desktop suite passes 641 tests and
1,832,088 checks; the normal Due control build reports 231,760 flash and
85,188 static RAM bytes. The full port and its hardware integration remain
unqualified.

## Deferred panel diagnostic

An updated `--overlay-all-ds-state --include-nor --include-song-codecs
--share-song-fixtures --lto` diagnostic without the deferred fixture reports
275,492 flash and 95,332 static RAM bytes, digest
`6cc015f0152bb5dd8054557c44bc6ff632f82a9643711d860f56969e92f1778c`.
Adding `--include-deferred-panel` retains the detached session's initialization,
selection, staging, readout, release, service, retry and cancellation paths.
It reports 283,436 flash and 97,408 static RAM bytes, digest
`5234d73e714a70901ba04e6006e1344639c2cd7d4b96e3ab6d55a05ac270bd1b`.
The difference in these artificial links is 7,944 flash and 2,076 static RAM
bytes. The instrument's protected program boundary is exceeded by 21,292
bytes and 896 bytes remain before stack. The Due ELF identifies the additional
session fixture as 1,992 bytes and the readout fixture as 70 bytes; alignment
and linker effects account for the rest of the static difference.

These are diagnostic comparisons, not a production design or proof of its
minimum size. Both builds retain artificial fixture allocations and unsafe
overlays; the deferred store is separately allocated and the real owner,
physical bus, timing and full stack depth remain unqualified. Nevertheless,
the 896-byte headroom cannot be treated as safe runtime stack. The detached
session must not be installed in this layout on the basis of this probe.

The GCC 4.8 manual describes the `gcc-ar` wrapper for archives participating
in LTO and the linker-plugin requirement: [GCC 4.8 optimization options](https://gcc.gnu.org/onlinedocs/gcc-4.8.1/gcc/Optimize-Options.html).
Arduino CLI documents overriding compile properties with `--build-property`:
[Arduino CLI compile reference](https://arduino.github.io/arduino-cli/latest/commands/arduino-cli_compile/).
These references explain the experiment's flags; they do not establish target
correctness or qualify changing the production build.

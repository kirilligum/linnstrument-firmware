# A lower bound for full song storage

This calculation covers a restricted family of editable songs, rather than a
specific proposed encoding. It assumes a lossless native representation of the
chosen event fields and custom chords. It does not prove that the whole port
cannot fit the instrument's flash.

For each of 15,360 event addresses, choose an Increment event on the first
sequencer's loop-rotation parameter. The source declares that parameter's
range as -9,999 through 9,999 and exposes it as an event target. Restrict the
event's independent fields to these values:

- Increment: any signed 32-bit integer, 2^32 choices. The source event-value
  parameter has infinite bounds, and the pinned Norns number parameter stores
  the supplied value without imposing an integer-width limit.
- Lower clamp limit: -9,999 through -1, 9,999 choices.
- Upper clamp limit: 1 through 9,999, 9,999 choices.
- Probability: 0 through 100, 101 choices.

This subset contains `2^32 * 9999 * 9999 * 101` choices per event. The
restrictions keep lower limits strictly below upper limits. All 8,064 custom
chord addresses can independently hold a present 24-interval selection, adding
2^24 choices per address. The count treats distinct editable values as distinct
song states, even if some happen to produce the same notes in one playback.

The exact number of bytes needed to distinguish all states in this subset is:

```
ceil(log2((2^32 * 9999^2 * 101)^15360 * 2^(24*8064)) / 8)
= 149,441 bytes
```

`python3 tools/dreamsequence-reference/capacity_bound.py` computes the answer
using integer arithmetic, without a floating-point rounding assumption. This
excludes song parameters, patterns, indexes, metadata, filesystem overhead,
space for interrupted-write recovery and every other kind of event. It is a
lower bound, not a complete storage design or a proven optimum codec.

The baseline second flash bank has 132,980 bytes free after the existing
settings and projects, so that area alone is short by at least 16,461 bytes.
The complete baseline binary leaves about 97,680 bytes before the second bank,
but any usable portion must share that space with the port's program code and
must respect flash erase boundaries. Thus this result rules out the second-bank
remainder alone; it does not settle the feasibility of using both banks or
other safe layouts. Plan 01 still needs a complete design and measurements.

Accounting for page boundaries reduces the second-bank region to 132,864
independent bytes. See `flash-page-audit.md` for the shared-page and first-bank
constraints.

Source anchors: pinned `dreamsequence.lua` parameter definitions and event
editor around lines 703-712, 1126-1143 and 6520-6560; `lib/events.lua` around
line 51; `lib/theory.lua` around lines 406-429; Norns v2.8.4
`lua/core/params/number.lua`. Both repositories and relevant hashes are in
`source-manifest.json`.

## Wider integer increments

The earlier 32-bit range was deliberately conservative. `event_value` is a
Norns number with infinite declared bounds, and the Increment editor changes
it without clamping it to the target parameter's range. For a stronger
restricted family, allow each increment to be any integer from -2^52 through
2^52-1, giving 2^53 choices. Keep the same 9,999 negative lower bounds, 9,999
positive upper bounds, 101 probabilities and 24-bit custom-chord masks. Every
integer in that interval is exactly representable by binary64. The pinned
Norns number class and table serializer were run under the host's Lua 5.3:
both extreme values and values just outside int32 survived an event-shaped
table save/load. This confirms those samples on the host implementation; it
does not measure a particular Norns device or establish every float behavior.

The host fixture above supplies Lua 5.3 integer values, not floating-point
values of the same magnitude. A separate fixture against the pinned Norns
`Number` and `tab.save`/`tab.load` code found that the integer
`4503599627370495` round-trips, while the float `4503599627370495.0` reloads
as `4503599627370500`; `0.12345678901234567` also changes on save/load. The
serializer uses `tostring`, whose formatting differs by numeric subtype.
This demonstrates only these host Lua 5.3 samples, not the exact behavior of
all Norns builds or the reachability of each float through the DS interface.
It does not disprove the integer-family bound, but the integer fixture must not
be cited as evidence of exact upstream float persistence. The reproducible
reference is `tools/dreamsequence-reference/event_numeric_float.lua`; both
numeric reference tests passed against the pinned checkouts and host Lua 5.3.

`tools/dreamsequence-reference/capacity_song_sample.lua` additionally builds
event-shaped and chord-shaped tables with all 15,360 event addresses and all
8,064 chord addresses populated, using different integer values and interval
selections. The pinned Norns table serializer round-trips the tested fields of
that sample on host Lua 5.3. This is one constructed sample, not a proof that
all combinations can be reached through the DS editor, a complete upstream
song, a production codec, or a hardware memory measurement. The editor source
separately shows a 24-position chord selection and storage indexed by scale,
pattern, degree and step, and event lane metadata does not restrict a lane to
one event value. A full editor-to-save reachability proof is still open.

`python3 tools/dreamsequence-reference/capacity_bound.py --increment-bits 53`
returns **189,761 bytes** for one such state. With `--copies 2`, two independently
chosen states require **379,521 bytes**. These are information-theoretic lower
bounds for this restricted family, not expected compressed sizes. They exclude
the rest of the song, record headers, indexes and recovery metadata.

For the current firmware image and existing protected flash layout, an extremely
generous ceiling is:

```
524,288 flash + 98,304 SRAM - 164,464 baseline binary - 129,164 legacy data
= 328,964 bytes available for both states
379,521 - 328,964 = 50,557 bytes short
```

This treats every byte of SRAM as song storage, assumes all remaining flash is
usable without page alignment, and reserves nothing for the Dreamsequence code,
stack, sensors, display, MIDI, indexes or write recovery. The stated saved-song
plus arbitrarily edited live-song contract therefore cannot fit alongside the
current baseline image and fixed legacy layout, even with ideal lossless coding.
This is not a proof against a redesigned smaller firmware or a different legacy
data representation, and it is not a measurement on the instrument. Those
alternatives must preserve the requested features and existing user data.

## Conditional bound including byte-identical legacy project backups

The current serial protocol accepts a `SequencerProject` payload after checking
its version, size and batch CRCs, stores the payload bytes, and returns the raw
project bytes on request. A desktop test now exercises that restore/readback
path with a pseudorandom 6,214-byte payload. The code exposes 16 user project
slots. The test uses a single slot and fake flash; it is not a hardware test
and does not establish that every arbitrary payload is a playable project.

If compatibility requires preserving **all possible accepted raw payloads**
byte for byte for all 16 slots, independently of the two DS states, those
payloads have `2^(16*6214*8)` possible combinations. Under that explicit
contract, even an ideal compression or different storage layout needs:

```
two restricted DS states + 16 arbitrary raw projects = 478,945 bytes
plus the existing 164,464-byte firmware binary        = 643,409 bytes
total flash and SRAM                                  = 622,592 bytes
shortfall                                             =  20,817 bytes
```

`python3 tools/dreamsequence-reference/capacity_bound.py --copies 2
--increment-bits 53 --raw-project-count 16` computes the exact combined state
bound. The calculation assigns all remaining RAM to data and omits calibration,
settings, stack, running state and all added code. Keeping that same executable
would therefore fail even if the original flash layout were redesigned. A
complete firmware smaller than 143,647 bytes could only begin to close this
particular bound before accounting for the omitted requirements.

This is deliberately a **byte-identical raw-backup** requirement. The serial
protocol does not validate individual project fields, so it includes malformed
or unused bit patterns. The result does not prove that every one of those
payloads is user-creatable or musically meaningful. A design that preserves
only validated musical project content may have a smaller lower bound, but it
would need an explicit compatibility contract and migration tests; no such
scope change has been selected.

## NFC buffer candidate (not yet qualified)

The SAM3X8E also has a separate NAND Flash Controller SRAM buffer at
`0x20100000`. The [Microchip SAM3X/A datasheet, sections 1.1 and 7.2.1](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf)
states that it is available to the application when NFC is unused. The part
table describes 4 KiB; section 7.2.1 also mentions 4,224 bytes, including
spare area, and contains a unit typo. For a conservative upper-bound calculation
we count only 4,096 bytes. The firmware source search found no NFC or SMC
usage in first-party sketch code; that is not yet a complete library, startup,
bootloader, clock-gating, sleep and peripheral ownership audit.

If all 4,096 bytes were safely available for the same accounting purpose, the
328,964-byte theoretical ceiling above would become 333,060 bytes, and the
379,521-byte two-state bound would still exceed it by **46,461 bytes**. The
conditional byte-identical-backup bound's shortfall would become 16,721 bytes.
These remain extremely generous bounds: they assume all RAM is usable for
song state and no added code or stack. The buffer is non-contiguous with normal
SRAM and is not included in the stock Due linker region. An opt-in candidate now claims and initializes it after the FWUP check, but
it has not been tested on the instrument or included in product memory
numbers. It may help runtime workspace, but it does not by itself resolve the
full-capacity backing-store requirement.

## Four independent full-capacity song states

### Three durable saved songs

The same restricted family also gives a tighter storage-specific limit when
three independently chosen songs must all remain available after power loss:

```
python3 tools/dreamsequence-reference/capacity_bound.py --increment-bits 53 --copies 3
4554241 bits; 569281 bytes minimum
```

That is **44,993 bytes more than the SAM3X8E's entire 524,288-byte internal
flash**. Ordinary SRAM and the NFC buffer are volatile and cannot count toward
this durable-storage comparison. The comparison assumes ideal lossless coding
and assigns the entire flash to song data, leaving no firmware, boot recovery,
calibration, existing projects, metadata or interrupted-save protection.
Consequently rewriting the firmware or relocating legacy data cannot satisfy
this particular three-song contract on internal flash alone.

This is conditional on the same 53-bit increment and independent editable
state assumptions explained above, including the open question of whether
every combination is reachable through the upstream editor. It is not a claim
that a typical song uses 189,761 bytes or that the user expressly chose three
maximum-size slots. The native storage plan explicitly permits a measured
slot-count limit, while the existing experimental NOR backend has 16 slots.
Dreamsequence upstream saves numbered presets and a separate template, but
those facts alone do not establish a minimum number of full-capacity slots for
this port. A product with fewer slots would need an explicit capacity contract;
this calculation must not be used to silently change it.

The same integer calculation gives a stronger conditional result when four
independent saved songs must each support this full restricted family:

```
python3 tools/dreamsequence-reference/capacity_bound.py --increment-bits 53 --copies 4
6072321 bits; 759041 bytes minimum
```

Even assigning the entire 524,288-byte internal flash, all 98,304 bytes of
ordinary SRAM, and the conservatively counted 4,096-byte NFC buffer to the
four song states provides at most 626,688 bytes, a deficit of **132,353 bytes**.
That ceiling unrealistically treats volatile memory as if it preserved saved
songs across power loss and leaves no space for code, stack, calibration,
legacy projects, indices or recovery. Using nonvolatile internal flash alone
makes the deficit larger. Thus, under the stated lossless numeric and
independent-song assumptions, four simultaneously retained full states cannot
fit on the stock SAM3X8E, even with an ideal encoding and a rewritten firmware.
This is not a statement about typical songs or a proof of the exact capacity
of a physical board. It also does not establish that an internal memory
upgrade can be installed on the user's particular board or solve execution,
timing and power-failure behavior. Any design depending on more storage must
prove its physical attachment and durability separately.

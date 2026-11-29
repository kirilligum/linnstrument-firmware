# Provisional serial song staging v1

This is an internal staging exchange, not a complete restore. It uses the
response envelope in `serial-song-export-v1.md` after the same handshake and
requires the inactive, committed-song storage owner. The only supported input
is a 510,418-byte provisional DST4 snapshot. The host must independently check
its archive and retain the original until a complete restore is implemented.

`H` is a read-only preflight. It reports OK only when the runner is compiled in,
installed with an idle handoff target, the song owner is ready, and DIN MIDI is
selected. It does not prove a physical storage connection, timing or stack
safety. The companion checks it before sending any song bytes.

`U` takes the four-byte little-endian snapshot length and four-byte IEEE CRC-32.
`W` takes a four-byte offset, one-byte count, and that many bytes. The count
must be 64 except for the final chunk, which is the exact remaining length.
Both requests end with a four-byte IEEE CRC-32 over the complete request,
including `D` and the opcode, and excluding the CRC itself.

`U` returns OK when the upload is reserved, and may be repeated with identical
metadata before any progress. `W` returns BUSY until the write succeeds; the
host repeats the exact frame and accepts it only when OK reports the next
offset. Repeating the most recently accepted chunk with identical bytes is
safe. A different duplicate or an out-of-order chunk is invalid. `F` returns
BUSY while receiving or verifying, DONE only when a candidate is staged, and
CORRUPT on a terminal error. DONE does not mean the song was applied or saved.

`G` takes a nonzero, host-generated eight-byte request ID and ends with a
four-byte IEEE CRC-32 over `DG` and that ID. It returns OK only when the
candidate is staged and an idle, exclusive handoff destination has been
configured. Retrying `G` with the same ID is safe; changing it after arming is
invalid.
OK arms a handoff; it does not validate or commit the song. When the response
has completed, the normal `m` command switches to MIDI and transfers ownership
to that destination. A separate owner must then drive the MIDI cleanup and
restore handoff to its verified terminal status. A timeout or unrelated legacy
command cancels the arm and discards the candidate. An unarmed serial exit also
discards it.

After the runner completes and serial mode is re-entered, `Q` returns OK with
a 21-byte receipt if a verified root or a live runner receipt is available. The
payload contains one outcome byte (1 committed, 0x81 earlier commit preserved
by a later save, 2 cancelled, 3 failed, 4 recovery failed), the eight-byte
request ID, the four-byte original candidate CRC, a four-byte root generation,
and a four-byte root CRC. For outcome 1 the root identifies the committed
import; for 0x81 it identifies the current verified root and does not claim
that the current song still equals the imported candidate. For other outcomes
both root values are zero. Integers are little-endian. The host matches request
ID and candidate CRC and accepts 1 or 0x81 as evidence of the named commit.
Outcomes 2 and 3 report non-commit; outcome 4 is unconfirmed.

The provisional `DSR2` root commits the request ID along with the imported song
references. Ordinary live saves carry that ID and original candidate CRC into
`DSR3`, authenticated by the current root checksum and atomic commit. Only the
most recent import receipt is retained; another restore or another publication
path may replace or remove it. `DSR1` roots remain readable. Older prototype
firmware cannot read `DSR2` or `DSR3`; downgrade migration is not qualified.
Missing receipts and failed recovery remain unconfirmed and do not authorize
replaying a restore. The receipt is not authentication. Opening the serial
port may reset the instrument, and recovery requires a working storage binding
and serial service.

`X` begins discard and reports BUSY while it reselects and checks the old root;
it returns OK once that recovery is complete. A serial timeout, an unrelated
legacy command, or an unarmed exit from serial mode also starts discard. Recovery continues
through the normal scheduler after serial mode is left. Recovery failures keep
Dreamsequence unavailable and require a fresh storage recovery. A malformed
length, checksum failure, transport interruption, or a failed readback must not
be treated as a successful restore. The companion implements provisional
`ds-import FILE TICKET` and `ds-import-check TICKET` commands. The first reads
and checks the complete archive, creates a new ticket without overwriting an
existing file, then requests the handoff. An acknowledged handoff is reported
as pending, not as a commit. After the runner finishes, the user must re-enter
serial mode before checking the ticket. An unavailable or mismatched receipt
is unconfirmed and must not be replayed automatically.

The ticket file is flushed before contacting the instrument. On Linux its
parent directory is also synced; on other platforms a crash may still lose the
file name despite the file flush. A lost ticket leaves the result unconfirmed.
The runner remains gated, and there is no production hardware binding or
qualified physical installation path.

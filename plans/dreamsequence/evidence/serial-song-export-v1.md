# Provisional serial song export v1

This documents the implemented firmware exchange for one committed provisional
song snapshot. It is not a complete Dreamsequence backup, restore, or updater.
The serial binding requires an installed, idle storage coordinator and has no
production board binding yet. Do not use this as an instrument test procedure.

After the existing serial handshake, send one request at a time. Each request
starts with ASCII `D`, then one opcode and any arguments shown below. All
integers are unsigned little-endian. The new command does not change existing
commands. If no Dreamsequence binding exists, `D` has the legacy unknown-command
behavior: no response and the handshake is reset. A client detecting no reply
must re-handshake before issuing another legacy command.

| Opcode | Arguments | Meaning |
| --- | --- | --- |
| `I` | none | Check whether an idle committed-song coordinator is available. |
| `B` | none | Begin export; success returns total bytes in the cursor field and snapshot CRC-32 as a four-byte payload. Retrying before progress returns the same metadata. |
| `R` | offset: 4 bytes | Read the next chunk, at most 64 bytes. Retry the same offset before acknowledgment to receive the same bytes. |
| `A` | offset: 4 bytes, count: 1 byte | Acknowledge the pending chunk. Retrying the most recently accepted acknowledgment returns the same result and cursor. The final acknowledgment returns DONE only after the full snapshot CRC matches. |
| `C` | none | Close the export and release its pin. Repeating close is safe. |

A response consists of ASCII `DS`, version byte `1`, opcode, result byte,
four-byte cursor, one-byte payload length, payload, and a four-byte IEEE CRC-32
covering everything before that CRC. The maximum response is 78 bytes. Results
are 0 OK, 1 unavailable, 2 busy, 3 invalid request, 4 corrupt export, and 5
DONE. For `R`, the cursor is the requested chunk offset. For `A`, it is the
next offset. `B` uses the cursor field for total length. Other replies report
the current cursor or zero after close.

A host must verify each response frame, the opcode, offset and length; handle
busy and retryable response loss without appending duplicate data; calculate
its own complete CRC against the `B` metadata; and keep the file provisional
until the final DONE response is verified. On failure it must close or discard
the partial file. CRC is an error check, not authentication. A partial request
or stalled response times out after two seconds; an idle open export times out
after 30 seconds. Either timeout releases the lease when possible and resets the
handshake. Leaving serial mode or issuing a legacy command also aborts the export.

The Go client's `ds-export` writes a provisional `LDSX0001` archive containing
the DST4 snapshot, its length, CRC-32 and SHA-256. It publishes the file only
after DONE, close, sync and a readback check. It retries fully received corrupt
success frames and busy responses, but abandons a truncated or unaligned frame
rather than guessing where the next response begins. The device timeout releases
an abandoned lease. No production storage binding is installed yet.

The archive header is 48 bytes: eight ASCII bytes `LDSX0001`, a four-byte
little-endian payload length, a four-byte little-endian IEEE CRC-32 of the
payload, and the 32-byte SHA-256 of the payload. The DST4 payload follows
immediately, with no trailing bytes. The current version requires the exact
510,418-byte DST4 layout; changing it requires updating the host format rather
than silently accepting a different schema. This envelope checks content
integrity, not authenticity or every musical parameter.

The format carries only the provisional DST4 song snapshot. DST3 is rejected
because its experimental voice automation used different option numbers. It does not include
NOR song slots, independent preferences or templates, nor does it provide import,
version migration, or update recovery. The memory and timing cost of a complete
integrated firmware remain unqualified.

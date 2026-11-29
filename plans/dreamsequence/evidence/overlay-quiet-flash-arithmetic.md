# Combined diagnostic flash arithmetic

This is an estimate from the failed `overlay-quiet-target` link map, not a
flashable image. The experimental split layout offers 262,144 bytes in the
lower region and 131,072 bytes in the upper region, preserving the intervening
flash gap. Summing the map's lower `.text` (0x3d7e0), `.ARM.exidx` (8),
initialized data load (0x280), `.ds_low` (0x3260), and `.ds_probe_rom` (0xa18)
produces 268,000 bytes, 5,856 over the lower region before placement and
alignment constraints. Upper `.ds_text` is 0x22f2c, 143,148 bytes, or 12,076
bytes over its 131,072-byte region. The sum exceeds the two regions by at least
17,932 bytes even with ideal redistribution of these measured sections.

This arithmetic assumes exactly the retained probe fixture and experimental
linker partition. Changing code placement can change linker veneers and
optimization, and configured board drivers or missing product behavior can
change the total. It does not prove that every possible implementation or
hardware configuration exceeds the chip. It does show that merely moving the
current measured sections between the two specified regions cannot make this
fixture fit without reducing the combined payload or changing the storage and
update architecture.

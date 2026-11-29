# Normalized assembly duplicate audit

The 15 saved GCC 14 LTO assembly partitions from the failed
`overlay-quiet-target` diagnostic contain 1,224 recognizable function bodies
with at least three normalized assembly lines. A read-only script removed
source locations, debug labels and comments, normalized local labels in order,
and compared the remaining instruction and directive text. It found one
identical-looking pair, `VirtualTouchInfo::hasNote` and `TouchInfo::hasNote`,
with seven normalized lines of duplicated text.

This is a rough opportunity scan, not a proof of machine-code equality or
linker-safe folding: local literals, relocation semantics, function addresses,
section placement, alignment, and bodies excluded by the parser require
separate analysis. The result does not suggest a path to recover the roughly
18 KB excess for this diagnostic through straightforward duplicate-function
folding. Nothing was changed based on this scan.

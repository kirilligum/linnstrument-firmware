# Storage specialization: retained symbol evidence

The `fractional-advanced-target` map contains both legacy DS slot and shared
storage code. Counting separately emitted function input sections by name gives
824 bytes for `dsSlotCheckpoint`, 14 for `dsSlotDelete`, and 94 for
`dsSlotLoad`. Corresponding separately emitted `dsSharedCheckpoint`,
`dsSharedDelete` and `dsSharedUpload` sections total 748, 482 and 100 bytes.
These values are not total code costs: link-time optimization inlines callees
into larger functions, and shared functions cannot be attributed to one
backend from their names. In particular, `dsFileStorageService` is a large
mixed dispatcher. These counts establish neither the savings from choosing one
backend nor that any particular named function may safely be removed.

`dsProductBeginKind` accepts separate MRAM and NOR bus contexts, and the
product service selects legacy DS slot tasks or shared storage based on the
runtime binding. The retained test fixture exercises shared storage and also
forces recovery-related entry points to be linked. The `legacy` name here
refers to an alternative Dreamsequence slot-storage implementation, not
permission to discard existing LinnStrument projects or settings.

A real specialization requires a mandatory shared-storage binding before
file actions, explicit fail-closed behavior on binding loss, retained
power-interruption recovery and existing instrument-data preservation, plus
both host tests and source-matched ARM measurements. The current design does
not yet have a verified physical board binding. Do not treat the counts above as
a 35 KB solution or disable either path in the product on this evidence.

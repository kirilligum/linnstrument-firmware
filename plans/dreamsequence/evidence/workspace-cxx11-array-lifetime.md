# Ordinary workspace array lifetime under the stock compiler

The workspace's ordinary member was an array inside a union. A direct placement
array-new expression against exactly that buffer is an unsafe portability
assumption for the old compiler: [CWG issue 476](https://cplusplus.github.io/CWG/issues/476.html)
records the historical unspecified array-allocation overhead and its later
resolution. The stock Arduino SAM compiler predates that resolution.

The isolated candidate wraps the existing array in a trivial struct, asserts the
wrapper has exactly the same size, and constructs the struct in the existing
union storage with non-allocating single-object placement new. It constructs the
Dreamsequence member the same way. Initialization and restoration remain
cooperative and guarded; the experiment does not add a heap allocation.

This handles only the two top-level union members. Other nested union member
lifetimes inside the Dreamsequence workspace still need explicit treatment for
C++11. Host tests cannot prove conformance, target behavior or physical timing.

# Song settings scratch union lifetime audit

The experimental C++17 integration defines `DsSongSettingsScratch` as a union
of generation, pattern, core and modulation workspaces. The earlier union
activation work does not by itself prove that every reference to these members
names an active object. In particular, `dsSongCapture` passes `scratch.pattern`
to a capture function, later passes `scratch.core` to another capture function,
and later passes `scratch.modulation` to two capture functions. The syntactic
writes occur inside those functions through references, rather than visibly as
assignments naming the union member at the call site. Similar patterns occur in
song inspection, manifest generation, boot load and pattern/core/modulation
apply paths.

This is a C++ object-lifetime concern, not a demonstrated musical failure.
The current desktop and sanitizer tests do not prove active-member lifetime.
Before a release, audit each transition and establish the intended active member
before it is passed by reference. Any redesign must preserve data across
multi-step tasks, avoid clearing a member whose values are still in use, and
retain both LFO and virtual-CV modulation data simultaneously. Then repeat the
host, mutation, target stack/size and final physical timing checks. Do not
blindly add zero-initialization on every access, since some functions read data
prepared in an earlier service call.

This concern also affects the remaining generation-scratch placement
constructions. Replacing them with casts or `memset` alone does not establish
the lifetime of the object stored in raw bytes under the current C++17 design.

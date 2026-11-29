# Dreamsequence source attribution

The Dreamsequence-derived firmware and reference fixtures in this workspace use
the upstream project by Dan Stroud at revision
`c279ac2f43a428b52c28e191958da1eb7c3b318e`:
https://github.com/dstroud/dreamsequence/tree/c279ac2f43a428b52c28e191958da1eb7c3b318e

The upstream project is licensed under GNU GPL version 3. Its license is
included verbatim in `dreamsequence-GPL-3.0.txt`. Existing LinnStrument files
retain their own copyright and Apache-2.0 notices. The native port is incomplete;
distribution packaging and corresponding source still need to be reviewed as
the port is integrated.

The chord voicing implementation also follows `lua/lib/er.lua` from monome/norns
revision `42961b9cf7e986933663e8e084c924e6caee3132`, distributed under GPL-3.0:
https://github.com/monome/norns/blob/42961b9cf7e986933663e8e084c924e6caee3132/lua/lib/er.lua

The event option parameter implementation follows the same Norns revision's
`lua/core/params/option.lua`, also GPL-3.0:
https://github.com/monome/norns/blob/42961b9cf7e986933663e8e084c924e6caee3132/lua/core/params/option.lua

The sequence trigger reference also executes that revision's
`lua/core/params/binary.lua`:
https://github.com/monome/norns/blob/42961b9cf7e986933663e8e084c924e6caee3132/lua/core/params/binary.lua

The virtual CV curve implementation follows `lib/shapes.c` from monome/crow
revision `4ca8b7d1b6ad8d07b368bcf18244054a5de0747c`, also GPL-3.0:
https://github.com/monome/crow/blob/4ca8b7d1b6ad8d07b368bcf18244054a5de0747c/lib/shapes.c

The system-beat sync calculation follows Norns `matron/src/clocks/clock_scheduler.c`
at revision `42961b9cf7e986933663e8e084c924e6caee3132`, also GPL-3.0:
https://github.com/monome/norns/blob/42961b9cf7e986933663e8e084c924e6caee3132/matron/src/clocks/clock_scheduler.c

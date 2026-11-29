#!/usr/bin/env python3
"""Generate reference vectors by running verified upstream Lua code."""
import argparse
import ctypes
import ctypes.util
import json
import os
import pathlib
import sys

from verify import verify
from crow_source import verify_crow

ROOT = pathlib.Path(__file__).resolve().parents[2]


def verify_norns(path, manifest):
    reference = {'dreamsequence_revision': manifest['norns_helper_revision'],
                 'upstream_files': manifest['norns_helper_files']}
    return verify(path, reference)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dreamsequence', type=pathlib.Path)
    parser.add_argument('norns', type=pathlib.Path)
    parser.add_argument('--kind', choices=('theory', 'chord_names', 'chord_custom_names', 'chord_recognition', 'chord_presets', 'lattice', 'lattice_full', 'lattice_pause', 'lattice_pause_zero', 'demo_anchors', 'midi_release', 'midi_release_order', 'midi_shared_order', 'events', 'event_ops', 'event_targets', 'event_groups', 'mask_presets', 'event_options', 'event_triggers', 'event_change_mode', 'event_pattern', 'event_random_options', 'event_shuffle', 'event_generators', 'maps', 'voicing', 'sequence', 'transforms', 'chord_rotation', 'chord_transpose', 'euclidean', 'generators', 'chord_generators', 'generator_sessions', 'event_numeric', 'event_numeric_float', 'capacity_song_sample', 'event_number_targets', 'event_random_number_targets', 'event_swing', 'event_timing', 'event_transform_targets', 'arranger_shrink', 'arranger_shift', 'arranger_cue', 'crow_clock', 'crow_overlap', 'crow_voice_options', 'key_transport', 'transport_start', 'sprocket_reset', 'grid_preview', 'grid_preview_lifetime'), default='theory')
    args = parser.parse_args()
    manifest = json.loads((ROOT / 'plans/dreamsequence/evidence/source-manifest.json').read_text())
    errors = verify(args.dreamsequence, manifest) + verify_norns(args.norns, manifest)
    if args.kind == 'crow_overlap':
        crow = os.getenv('DS_TEST_CROW_SOURCE')
        errors += verify_crow(pathlib.Path(crow)) if crow else ['set DS_TEST_CROW_SOURCE']
    if errors:
        print('\n'.join(errors), file=sys.stderr)
        return 1
    os.environ['DS_REFERENCE'] = str(args.dreamsequence.resolve())
    os.environ['DS_NORNS_REFERENCE'] = str(args.norns.resolve())
    os.environ['DS_PAUSE_ZERO'] = '1' if args.kind == 'lattice_pause_zero' else '0'
    libname = os.getenv('DS_LUA_LIBRARY') or ctypes.util.find_library('lua5.3')
    if not libname:
        print('Lua 5.3 shared library is required to run the reference.', file=sys.stderr)
        return 1
    try:
        lua = ctypes.CDLL(libname)
    except OSError as exc:
        print('Could not load Lua 5.3 shared library: ' + str(exc), file=sys.stderr)
        return 1
    lua.luaL_newstate.restype = ctypes.c_void_p
    lua.luaL_openlibs.argtypes = [ctypes.c_void_p]
    lua.luaL_loadfilex.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p]
    lua.lua_pcallk.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_longlong, ctypes.c_void_p]
    lua.lua_tolstring.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(ctypes.c_size_t)]
    lua.lua_tolstring.restype = ctypes.c_char_p
    lua.lua_close.argtypes = [ctypes.c_void_p]
    state = lua.luaL_newstate()
    if not state:
        print('Could not allocate Lua state.', file=sys.stderr)
        return 1
    try:
        lua.luaL_openlibs(state)
        script = pathlib.Path(__file__).with_name(('lattice_pause' if args.kind == 'lattice_pause_zero' else args.kind) + '.lua')
        result = lua.luaL_loadfilex(state, os.fsencode(script), None)
        if not result:
            result = lua.lua_pcallk(state, 0, 0, 0, 0, None)
        if result:
            error = lua.lua_tolstring(state, -1, None)
            print(error.decode('utf-8', errors='replace') if error else 'Lua error', file=sys.stderr)
            return 1
        return 0
    finally:
        lua.lua_close(state)


if __name__ == '__main__':
    sys.exit(main())

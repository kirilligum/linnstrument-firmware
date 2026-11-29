#!/usr/bin/env python3
"""Observe ARM instructions and stack use for one linked note-aging function.

This is not a cycle-accurate benchmark and does not run the instrument.
"""
import argparse
import json
import pathlib
import struct

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_SP

RAM = 0x20070000
RAM_SIZE = 98304
FLASH = 0x80000
FLASH_SIZE = 524288
NOTES = RAM + 1024
RETURN = FLASH
SYMBOL = b'_Z14dsMidiAgeNotesR11DsMidiNotes'


def load_elf(path, symbol=SYMBOL):
    data = path.read_bytes()
    if data[:6] != b'\x7fELF\x01\x01':
        raise ValueError('expected 32-bit little-endian ELF')
    phoff, shoff = struct.unpack_from('<II', data, 28)
    phsize, phnum, shsize, shnum = struct.unpack_from('<HHHH', data, 42)
    sections = [struct.unpack_from('<IIIIIIIIII', data, shoff + i * shsize) for i in range(shnum)]
    target = None
    for section in sections:
        _, kind, _, _, offset, size, link, _, _, entsize = section
        if kind != 2 or not entsize:
            continue
        strings = sections[link]
        names = data[strings[4]:strings[4] + strings[5]]
        for pos in range(offset, offset + size, entsize):
            name, value, _, _, _, _ = struct.unpack_from('<IIIBBH', data, pos)
            if names[name:names.find(b'\0', name)] == symbol:
                target = value
    if target is None:
        raise ValueError('requested function not found in ELF')
    segments = []
    for index in range(phnum):
        kind, offset, vaddr, _, filesz, _, _, _ = struct.unpack_from('<IIIIIIII', data, phoff + index * phsize)
        if kind == 1 and filesz:
            segments.append((vaddr, data[offset:offset + filesz]))
    return target, segments


def initial_notes(layout, count, elapsed):
    size = 6406 if layout == 'prepack' else 4614
    notes = bytearray(size)
    active_offset = 6144 if layout == 'prepack' else 4352
    for n in range(count):
        index = n * 2048 // count
        if layout == 'prepack':
            struct.pack_into('<H', notes, index * 2, 1536)
            notes[4096 + index] = elapsed
        else:
            struct.pack_into('<H', notes, index * 2, 1536 | ((elapsed & 31) << 11))
            if elapsed & 32:
                notes[4096 + index // 8] |= 1 << (index % 8)
        notes[active_offset + index // 8] |= 1 << (index % 8)
    struct.pack_into('<H', notes, active_offset + 256, count)
    return notes


def inspect_notes(layout, notes, count, elapsed):
    active_offset = 6144 if layout == 'prepack' else 4352
    if struct.unpack_from('<H', notes, active_offset + 256)[0] != count:
        raise AssertionError('active note count changed during aging')
    for n in range(count):
        index = n * 2048 // count
        packed = struct.unpack_from('<H', notes, index * 2)[0]
        if layout == 'prepack':
            remaining = packed
            age = notes[4096 + index]
        else:
            remaining = packed & 0x7ff
            age = (packed >> 11) | (32 if notes[4096 + index // 8] & (1 << (index % 8)) else 0)
        expected_age = min(255 if layout == 'prepack' else 48, elapsed + 1)
        if remaining != 1535 or age != expected_age:
            raise AssertionError(f'wrong lifetime at note identity {index}')
        if not notes[active_offset + index // 8] & (1 << (index % 8)):
            raise AssertionError(f'active identity {index} was lost')


def measure(target, segments, layout, count, elapsed, stats=None):
    machine = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    machine.mem_map(FLASH, FLASH_SIZE)
    machine.mem_map(RAM, RAM_SIZE)
    for address, contents in segments:
        machine.mem_write(address, contents)
    notes = initial_notes(layout, count, elapsed)
    machine.mem_write(NOTES, bytes(notes))
    machine.reg_write(UC_ARM_REG_R0, NOTES)
    initial_sp = RAM + RAM_SIZE - 16
    machine.reg_write(UC_ARM_REG_SP, initial_sp)
    machine.reg_write(UC_ARM_REG_LR, RETURN | 1)
    executed = 0
    stopped = False
    lowest_sp = initial_sp

    def hook(uc, address, size, context):
        nonlocal executed, stopped, lowest_sp
        lowest_sp = min(lowest_sp, uc.reg_read(UC_ARM_REG_SP))
        if address == RETURN:
            stopped = True
            uc.emu_stop()
        else:
            executed += 1

    machine.hook_add(UC_HOOK_CODE, hook)
    machine.emu_start(target | 1, 0, count=1000000)
    if not stopped:
        raise RuntimeError('function did not return within the instruction limit')
    inspect_notes(layout, machine.mem_read(NOTES, len(notes)), count, elapsed)
    if stats is not None:
        stats['stack_bytes'] = initial_sp - lowest_sp
    return executed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf', type=pathlib.Path)
    parser.add_argument('--layout', choices=('prepack', 'packed'), required=True)
    parser.add_argument('--max-empty-instructions', type=int,
                        help='fail when an empty aging pass exceeds this instruction count')
    args = parser.parse_args()
    target, segments = load_elf(args.elf)
    cases = []
    for count in (0, 1, 8, 128, 2048):
        for elapsed in (0, 31, 32, 47, 48):
            stats = {}
            instructions = measure(target, segments, args.layout, count, elapsed, stats)
            cases.append({'active_notes': count, 'elapsed_before': elapsed,
                          'instructions': instructions, 'stack_bytes': stats['stack_bytes']})
    if args.max_empty_instructions is not None and any(
            case['instructions'] > args.max_empty_instructions for case in cases if not case['active_notes']):
        raise SystemExit('empty note-aging pass exceeded the instruction limit')
    print(json.dumps({'layout': args.layout, 'scope': 'one routine only; not whole-program stack, cycles, or device timing',
                      'cases': cases}, indent=2))


if __name__ == '__main__':
    main()

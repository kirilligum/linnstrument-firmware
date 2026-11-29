#!/usr/bin/env python3
"""Run one isolated linked ARM clock calculation, not instrument firmware."""
import argparse
import csv
import json
import pathlib

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_R1,
                              UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_SP)

import arm_note_probe as arm

ROOT = pathlib.Path(__file__).resolve().parents[2]
SYMBOL = b'dsCrowClockArmProbe'


def check(elf, fixture):
    target, segments = arm.load_elf(elf, SYMBOL)
    machine = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    machine.mem_map(arm.FLASH, arm.FLASH_SIZE)
    machine.mem_map(arm.RAM, arm.RAM_SIZE)
    for address, contents in segments:
        machine.mem_write(address, contents)
    initial_sp = arm.RAM + arm.RAM_SIZE - 16
    state = {'instructions': 0, 'lowest_sp': initial_sp, 'stopped': False}

    def hook(uc, address, size, context):
        state['lowest_sp'] = min(state['lowest_sp'], uc.reg_read(UC_ARM_REG_SP))
        if address == arm.RETURN:
            state['stopped'] = True
            uc.emu_stop()
        else:
            state['instructions'] += 1

    machine.hook_add(UC_HOOK_CODE, hook)
    count = 0
    max_instructions = max_stack = 0
    with fixture.open(newline='') as stream:
        for row in csv.DictReader(stream):
            state.update(instructions=0, lowest_sp=initial_sp, stopped=False)
            machine.reg_write(UC_ARM_REG_R0, round(float(row['tempo']) * 10))
            machine.reg_write(UC_ARM_REG_R1, int(row['division']))
            machine.reg_write(UC_ARM_REG_R2, int(row['swing']))
            machine.reg_write(UC_ARM_REG_R3, int(row['downbeat']))
            machine.reg_write(UC_ARM_REG_SP, initial_sp)
            machine.reg_write(UC_ARM_REG_LR, arm.RETURN | 1)
            machine.emu_start(target | 1, 0, count=200000)
            if not state['stopped']:
                raise RuntimeError('clock calculation did not return')
            actual = machine.reg_read(UC_ARM_REG_R0)
            if abs(actual - float(row['microseconds'])) > 1.0:
                raise AssertionError(f'clock duration differs from upstream: {row}, got {actual}')
            count += 1
            max_instructions = max(max_instructions, state['instructions'])
            max_stack = max(max_stack, initial_sp - state['lowest_sp'])
    if count != 2784:
        raise AssertionError(f'expected 2784 cases, got {count}')
    return {'cases': count, 'max_instructions': max_instructions, 'max_stack_bytes': max_stack,
            'scope': 'isolated routine; not whole-program stack, device cycles, or output timing'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf', type=pathlib.Path)
    parser.add_argument('--fixture', type=pathlib.Path,
                        default=ROOT / 'tests/fixtures/dreamsequence/crow_clock.csv')
    args = parser.parse_args()
    print(json.dumps(check(args.elf, args.fixture), indent=2))


if __name__ == '__main__':
    main()

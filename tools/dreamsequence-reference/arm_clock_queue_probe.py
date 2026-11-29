#!/usr/bin/env python3
"""Measure isolated ARM timer-heap paths using a simulated store."""
import argparse
import json
import pathlib

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_SP

import arm_note_probe as arm


def measure(elf, symbol, count, expected=1, nfc_ram=False):
    target, segments = arm.load_elf(elf, symbol)
    machine = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    machine.mem_map(arm.FLASH, arm.FLASH_SIZE)
    machine.mem_map(arm.RAM, arm.RAM_SIZE)
    if nfc_ram:
        machine.mem_map(0x20100000, 4096)
        machine.mem_write(0x20100000, b'\xa5' * 4096)
        machine.mem_map(0x400e0000, 4096)  # Simulated PMC registers, not peripheral behavior.
    for address, contents in segments:
        machine.mem_write(address, contents)
    initial_sp = arm.RAM + arm.RAM_SIZE - 16
    machine.reg_write(UC_ARM_REG_R0, count)
    machine.reg_write(UC_ARM_REG_SP, initial_sp)
    machine.reg_write(UC_ARM_REG_LR, arm.RETURN | 1)
    state = {'instructions': 0, 'lowest_sp': initial_sp, 'stopped': False}

    def hook(uc, address, size, context):
        state['lowest_sp'] = min(state['lowest_sp'], uc.reg_read(UC_ARM_REG_SP))
        if address == arm.RETURN:
            state['stopped'] = True
            uc.emu_stop()
        else:
            state['instructions'] += 1

    machine.hook_add(UC_HOOK_CODE, hook)
    machine.emu_start(target | 1, 0, count=1000000)
    value = machine.reg_read(UC_ARM_REG_R0)
    if not state['stopped'] or (expected is not None and value != expected):
        raise AssertionError(f'{symbol.decode()} failed at synthetic count {count}')
    result = {'count': count, 'instructions': state['instructions'],
              'stack_bytes': initial_sp - state['lowest_sp'], 'value': value}
    if nfc_ram:
        result['nfc_zero'] = bytes(machine.mem_read(0x20100000, 4096)) == bytes(4096)
        result['pmc_enable'] = int.from_bytes(machine.mem_read(0x400e0610, 4), 'little')
    return result


def check(elf):
    insertion = [measure(elf, b'dsClockQueueArmProbe', n) for n in (0, 1, 127, 536870910)]
    expiration = [measure(elf, b'dsClockQueueServiceArmProbe', n) for n in (1, 2, 127, 536870911)]
    return {'insertion': insertion, 'expiration': expiration,
            'scope': 'simulated store and isolated routines; excludes SPI, interrupts, and device timing'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf', type=pathlib.Path)
    args = parser.parse_args()
    print(json.dumps(check(args.elf), indent=2))


if __name__ == '__main__':
    main()

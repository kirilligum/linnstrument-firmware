#!/usr/bin/env python3
"""Calculate a lossless lower bound for a restricted full Dreamsequence song."""
import argparse


def lower_bound(copies=1, increment_bits=32):
    if copies < 1:
        raise ValueError('copies must be positive')
    if increment_bits < 1 or increment_bits > 53:
        raise ValueError('increment_bits must be between 1 and 53')
    event_slots = 64 * 16 * 15
    chord_slots = 9 * 4 * 14 * 16
    # Each event independently selects an exactly represented integer increment,
    # one negative lower limit, one positive upper limit and a probability.
    event_choices = (1 << increment_bits) * 9999 * 9999 * 101
    states = pow(event_choices, event_slots * copies) << (24 * chord_slots * copies)
    bits = (states - 1).bit_length()
    return bits, (bits + 7) // 8


def lower_bound_with_raw_projects(copies=2, increment_bits=53, project_count=16, project_bytes=6214):
    if project_count < 0 or project_bytes < 0:
        raise ValueError('project count and size must be nonnegative')
    bits, _ = lower_bound(copies, increment_bits)
    bits += 8 * project_count * project_bytes
    return bits, (bits + 7) // 8


def assess_capacity(required_bytes, available_flash_bytes, available_ram_bytes,
                    stack_reserve_bytes=0, margin_bytes=0):
    """Compare a lower bound with an explicitly supplied, already-free budget."""
    values = (required_bytes, available_flash_bytes, available_ram_bytes,
              stack_reserve_bytes, margin_bytes)
    if any(value < 0 for value in values):
        raise ValueError('capacity and reserve values must be nonnegative')
    if stack_reserve_bytes + margin_bytes > available_ram_bytes:
        raise ValueError('stack and margin exceed the supplied available RAM')
    usable_ram = available_ram_bytes - stack_reserve_bytes - margin_bytes
    available = available_flash_bytes + usable_ram
    return usable_ram, available, max(0, required_bytes - available)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--copies', type=int, default=1)
    parser.add_argument('--increment-bits', type=int, default=32)
    parser.add_argument('--raw-project-count', type=int, default=0)
    parser.add_argument('--raw-project-bytes', type=int, default=6214)
    parser.add_argument('--available-flash', type=int, help='free, independently erasable flash bytes')
    parser.add_argument('--available-ram', type=int, help='free or safely reusable RAM bytes before reserves')
    parser.add_argument('--stack-reserve', type=int, default=0, help='RAM bytes reserved for stack')
    parser.add_argument('--ram-margin', type=int, default=0, help='additional RAM bytes left unused')
    args = parser.parse_args()
    if args.copies < 1:
        parser.error('--copies must be positive')
    if not 1 <= args.increment_bits <= 53:
        parser.error('--increment-bits must be between 1 and 53')
    if args.raw_project_count < 0 or args.raw_project_bytes < 0:
        parser.error('raw project count and size must be nonnegative')
    if (args.available_flash is None) != (args.available_ram is None):
        parser.error('--available-flash and --available-ram must be provided together')
    if args.available_flash is None and (args.stack_reserve or args.ram_margin):
        parser.error('RAM reserves require --available-flash and --available-ram')
    bits, size = lower_bound_with_raw_projects(args.copies, args.increment_bits,
                                              args.raw_project_count, args.raw_project_bytes)
    print(f'{bits} bits; {size} bytes minimum for {args.copies} restricted song state(s) '
          f'with {args.increment_bits}-bit integer increments and '
          f'{args.raw_project_count} raw project(s)')
    if args.available_flash is not None:
        try:
            usable_ram, available, deficit = assess_capacity(
                size, args.available_flash, args.available_ram, args.stack_reserve, args.ram_margin)
        except ValueError as exc:
            parser.error(str(exc))
        print(f'{usable_ram} bytes usable RAM; {available} combined bytes; '
              f'{deficit} bytes minimum deficit')
        print('A zero deficit does not prove fit, persistence, recovery, runtime or timing.')

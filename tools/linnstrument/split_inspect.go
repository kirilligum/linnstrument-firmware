// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
// Licensed under the Apache License, Version 2.0.

package main

import (
	"crypto/sha256"
	"debug/elf"
	"encoding/binary"
	"encoding/hex"
	"fmt"
	"io"
	"sort"
)

const (
	dueFlashStart = uint64(0x80000)
	dueFlashGap   = uint64(0xc0000)
	dueFlashHigh  = uint64(0xe0000)
	dueFlashEnd   = uint64(0x100000)
	dueSRAMEnd    = uint64(dueRAMBase + dueSRAM)
	dueFlashPage  = uint64(256)
)

type splitLoad struct {
	physical, virtual, memory uint64
	flags                     elf.ProgFlag
	data                      []byte
}

type splitRange struct {
	Address        uint64 `json:"address"`
	Length         uint64 `json:"length"`
	RuntimeAddress uint64 `json:"runtime_address"`
	MemoryLength   uint64 `json:"memory_length"`
	Flags          string `json:"flags"`
	SHA256         string `json:"sha256"`
}

type splitReport struct {
	Scope                string       `json:"scope"`
	Entry                uint64       `json:"entry"`
	Ranges               []splitRange `json:"load_ranges"`
	PageSize             uint64       `json:"page_size"`
	LowPages             int          `json:"low_pages"`
	HighPages            int          `json:"high_pages"`
	PartialPages         int          `json:"partial_pages"`
	PartialPageAddresses []uint64     `json:"partial_page_addresses"`
}

func within(start, size, low, high uint64) bool {
	return start >= low && start <= high && size <= high-start
}

// A Thumb instruction is one or two halfwords, potentially across adjacent
// loads. This checks its length, not whether the instruction itself is valid.
func executableInstruction(loads []splitLoad, address uint64) bool {
	var first [2]byte
	length := uint64(2)
	for offset := uint64(0); offset < length; offset++ {
		found := false
		for _, load := range loads {
			if load.flags&elf.PF_X != 0 && load.virtual == load.physical &&
				within(address+offset, 1, load.virtual, load.virtual+uint64(len(load.data))) {
				if offset < 2 {
					first[offset] = load.data[address+offset-load.virtual]
				}
				found = true
				break
			}
		}
		if !found {
			return false
		}
		if offset == 1 && binary.LittleEndian.Uint16(first[:])>>11 >= 0x1d {
			length = 4
		}
	}
	return true
}

// This describes file-backed bytes only. It never constructs a gap-filled image.
func inspectSplitLoads(entry uint64, loads []splitLoad) (splitReport, error) {
	return inspectFlashLoads(entry, loads, true)
}

// Recovery executes while bank 1 is rewritten. Every file-backed load, including
// RAM initializers and constants, must come from bank 0 for this diagnostic.
func inspectRecoveryLoads(entry uint64, loads []splitLoad) (splitReport, error) {
	report, err := inspectFlashLoads(entry, loads, false)
	if err != nil {
		return report, err
	}
	// The SAM3X8E vector table has 16 core and 45 peripheral entries.
	// Zero entries are allowed for unused or reserved exceptions. Every
	// nonzero handler must point at file-backed executable first-bank code.
	var vector []byte
	for _, load := range loads {
		if load.physical == dueFlashStart && load.virtual == dueFlashStart && len(load.data) >= 61*4 {
			vector = load.data[:61*4]
			break
		}
	}
	if vector == nil {
		return report, fmt.Errorf("recovery vector table is incomplete")
	}
	for i := 2; i < 61; i++ {
		handler := uint64(binary.LittleEndian.Uint32(vector[i*4:]))
		if handler == 0 {
			continue
		}
		if handler&1 == 0 {
			return report, fmt.Errorf("recovery vector %d is not Thumb code", i)
		}
		if !executableInstruction(loads, handler&^1) {
			return report, fmt.Errorf("recovery vector %d is outside loaded executable code", i)
		}
	}
	return report, nil
}

func inspectFlashLoads(entry uint64, loads []splitLoad, split bool) (splitReport, error) {
	scope := "read-only diagnostic, not a flashable package"
	if !split {
		scope = "read-only recovery placement diagnostic, not a flashable package"
	}
	report := splitReport{Scope: scope, Entry: entry, PageSize: dueFlashPage}
	if entry&1 == 0 {
		return report, fmt.Errorf("entry is not a Thumb address")
	}
	sort.Slice(loads, func(i, j int) bool { return loads[i].physical < loads[j].physical })
	var vector []byte
	var previousEnd uint64
	var highFound bool
	var ramRanges [][2]uint64
	pages := make(map[uint64]uint16)
	for _, load := range loads {
		size := uint64(len(load.data))
		if size > load.memory {
			return report, fmt.Errorf("load has more file bytes than memory bytes")
		}
		if within(load.virtual, load.memory, dueRAMBase, dueSRAMEnd) {
			if load.flags&elf.PF_X != 0 {
				return report, fmt.Errorf("executable RAM load is not supported")
			}
			if load.memory > 0 {
				end := load.virtual + load.memory
				for _, r := range ramRanges {
					if load.virtual < r[1] && r[0] < end {
						return report, fmt.Errorf("overlapping RAM loads")
					}
				}
				ramRanges = append(ramRanges, [2]uint64{load.virtual, end})
			}
		} else if load.virtual != load.physical || load.memory != size {
			return report, fmt.Errorf("load has an unsupported execution address or size")
		}
		if size == 0 {
			continue
		}
		low := within(load.physical, size, dueFlashStart, dueFlashGap)
		high := within(load.physical, size, dueFlashHigh, dueFlashEnd)
		if !low && (!split || !high) {
			return report, fmt.Errorf("load at %#x crosses protected or unsupported flash", load.physical)
		}
		if previousEnd != 0 && load.physical < previousEnd {
			return report, fmt.Errorf("overlapping flash loads")
		}
		previousEnd = load.physical + size
		if load.physical == dueFlashStart && size >= 8 && load.virtual == load.physical && load.flags&elf.PF_X != 0 {
			vector = load.data[:8]
		}
		highFound = highFound || high
		for cursor, remaining := load.physical, size; remaining > 0; {
			page := cursor &^ (dueFlashPage - 1)
			count := dueFlashPage - (cursor - page)
			if count > remaining {
				count = remaining
			}
			pages[page] += uint16(count)
			cursor += count
			remaining -= count
		}
		sum := sha256.Sum256(load.data)
		report.Ranges = append(report.Ranges, splitRange{load.physical, size, load.virtual, load.memory,
			load.flags.String(), hex.EncodeToString(sum[:])})
	}
	if len(vector) != 8 || !executableInstruction(loads, entry&^1) || (split && !highFound) {
		return report, fmt.Errorf("missing low-bank vector, executable entry, or required high-bank load")
	}
	stack := uint64(binary.LittleEndian.Uint32(vector[:4]))
	reset := uint64(binary.LittleEndian.Uint32(vector[4:8]))
	if stack <= dueRAMBase || stack > dueSRAMEnd || stack&7 != 0 || reset != entry {
		return report, fmt.Errorf("vector stack or reset address is invalid")
	}
	for address, covered := range pages {
		if address < dueFlashGap {
			report.LowPages++
		} else {
			report.HighPages++
		}
		if covered < uint16(dueFlashPage) {
			report.PartialPages++
			report.PartialPageAddresses = append(report.PartialPageAddresses, address)
		}
	}
	sort.Slice(report.PartialPageAddresses, func(i, j int) bool {
		return report.PartialPageAddresses[i] < report.PartialPageAddresses[j]
	})
	return report, nil
}

func readSplitELF(path string) (uint64, []splitLoad, error) {
	f, err := elf.Open(path)
	if err != nil {
		return 0, nil, err
	}
	defer f.Close()
	if f.Class != elf.ELFCLASS32 || f.Data != elf.ELFDATA2LSB || f.Machine != elf.EM_ARM || f.Type != elf.ET_EXEC {
		return 0, nil, fmt.Errorf("expected a little-endian ARM ELF32 executable")
	}
	if len(f.Progs) > 64 {
		return 0, nil, fmt.Errorf("too many program headers")
	}
	var loads []splitLoad
	var total uint64
	for _, program := range f.Progs {
		if program.Type == elf.PT_DYNAMIC || program.Type == elf.PT_INTERP || program.Type == elf.PT_TLS {
			return 0, nil, fmt.Errorf("dynamic or TLS segments are not supported")
		}
		if program.Type != elf.PT_LOAD {
			continue
		}
		if program.Filesz > dueFirstFlashBank || program.Filesz > program.Memsz {
			return 0, nil, fmt.Errorf("invalid or oversized load segment")
		}
		total += program.Filesz
		if total > dueFirstFlashBank+(dueFlashEnd-dueFlashHigh) {
			return 0, nil, fmt.Errorf("total load size exceeds available flash")
		}
		data := make([]byte, int(program.Filesz))
		if _, err := io.ReadFull(program.Open(), data); err != nil {
			return 0, nil, fmt.Errorf("reading load segment: %w", err)
		}
		loads = append(loads, splitLoad{program.Paddr, program.Vaddr, program.Memsz, program.Flags, data})
	}
	return f.Entry, loads, nil
}

func inspectSplitELF(path string) (splitReport, error) {
	entry, loads, err := readSplitELF(path)
	if err != nil {
		return splitReport{}, err
	}
	return inspectSplitLoads(entry, loads)
}

func inspectRecoveryELF(path string) (splitReport, error) {
	entry, loads, err := readSplitELF(path)
	if err != nil {
		return splitReport{}, err
	}
	return inspectRecoveryLoads(entry, loads)
}

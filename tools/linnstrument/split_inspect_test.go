// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
// Licensed under the Apache License, Version 2.0.

package main

import (
	"debug/elf"
	"encoding/binary"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func splitFixture() (uint64, []splitLoad) {
	entry := uint64(dueFlashStart + 9)
	vector := make([]byte, 32)
	binary.LittleEndian.PutUint32(vector, uint32(dueSRAMEnd))
	binary.LittleEndian.PutUint32(vector[4:], uint32(entry))
	return entry, []splitLoad{
		{dueFlashHigh, dueFlashHigh, 16, elf.PF_R | elf.PF_X, make([]byte, 16)},
		{dueFlashStart + 32, dueRAMBase, 128, elf.PF_R | elf.PF_W, make([]byte, 16)},
		{dueFlashStart, dueFlashStart, 32, elf.PF_R | elf.PF_X, vector},
	}
}

func TestSplitInspectAcceptsDisjointFlashAndRAMInitializers(t *testing.T) {
	entry, loads := splitFixture()
	report, err := inspectSplitLoads(entry, loads)
	if err != nil {
		t.Fatal(err)
	}
	if len(report.Ranges) != 3 || report.Ranges[0].Address != dueFlashStart ||
		report.Ranges[1].Address != dueFlashStart+32 || report.Ranges[2].Address != dueFlashHigh {
		t.Fatalf("unexpected ranges: %+v", report.Ranges)
	}
	if report.Ranges[1].RuntimeAddress != dueRAMBase || report.Ranges[1].MemoryLength != 128 {
		t.Fatalf("RAM initializer not reported: %+v", report.Ranges[1])
	}
	if len(report.Ranges[0].SHA256) != 64 || !strings.Contains(report.Scope, "not a flashable") {
		t.Fatalf("missing diagnostic identity: %+v", report)
	}
	if report.PageSize != 256 || report.LowPages != 1 || report.HighPages != 1 || report.PartialPages != 2 {
		t.Fatalf("incorrect page coverage: %+v", report)
	}
	if len(report.PartialPageAddresses) != 2 || report.PartialPageAddresses[0] != dueFlashStart ||
		report.PartialPageAddresses[1] != dueFlashHigh {
		t.Fatalf("incorrect partial pages: %+v", report.PartialPageAddresses)
	}
}

func TestSplitInspectCombinesAdjacentLoadsInTheSamePage(t *testing.T) {
	entry, loads := splitFixture()
	loads[1].memory = 224
	loads[1].data = make([]byte, 224)
	report, err := inspectSplitLoads(entry, loads)
	if err != nil {
		t.Fatal(err)
	}
	if report.LowPages != 1 || report.HighPages != 1 || report.PartialPages != 1 {
		t.Fatalf("adjacent loads should fill the low page: %+v", report)
	}
}

func TestSplitInspectRequiresCompleteEntryHalfword(t *testing.T) {
	entry, loads := splitFixture()
	loads[0].data = loads[0].data[:15]
	loads[0].memory = 15
	entry = dueFlashHigh + 15
	binary.LittleEndian.PutUint32(loads[2].data[4:], uint32(entry))
	if _, err := inspectSplitLoads(entry, loads); err == nil {
		t.Fatal("entry with a missing instruction byte was accepted")
	}
	loads = append(loads, splitLoad{dueFlashHigh + 15, dueFlashHigh + 15, 1, elf.PF_R | elf.PF_X, []byte{0}})
	if _, err := inspectSplitLoads(entry, loads); err != nil {
		t.Fatalf("halfword split across adjacent executable loads: %v", err)
	}
	for i := range loads {
		if loads[i].physical == dueFlashHigh+15 {
			loads[i].flags = elf.PF_R
		}
	}
	if _, err := inspectSplitLoads(entry, loads); err == nil {
		t.Fatal("entry with a non-executable second byte was accepted")
	}
}

func TestSplitInspectRequiresCompleteWideEntryInstruction(t *testing.T) {
	for _, prefix := range []byte{0xe8, 0xf0, 0xf8} {
		entry, loads := splitFixture()
		entry = dueFlashHigh + 15
		binary.LittleEndian.PutUint32(loads[2].data[4:], uint32(entry))
		loads[0].data[15] = prefix
		if _, err := inspectSplitLoads(entry, loads); err == nil {
			t.Fatalf("truncated 32-bit instruction prefix %#x was accepted", prefix)
		}
		loads = append(loads, splitLoad{dueFlashHigh + 16, dueFlashHigh + 16, 2, elf.PF_R | elf.PF_X, []byte{0, 0}})
		if _, err := inspectSplitLoads(entry, loads); err != nil {
			t.Fatalf("complete 32-bit instruction prefix %#x: %v", prefix, err)
		}
	}
}

func TestSplitInspectRejectsProtectedOverlapAndInvalidVectors(t *testing.T) {
	tests := []struct {
		name string
		edit func(*uint64, []splitLoad)
	}{
		{"protected gap", func(_ *uint64, l []splitLoad) { l[0].physical = dueFlashGap; l[0].virtual = dueFlashGap }},
		{"crosses bank", func(_ *uint64, l []splitLoad) { l[0].physical = dueFlashEnd - 8; l[0].virtual = l[0].physical }},
		{"overlap", func(_ *uint64, l []splitLoad) { l[1].physical = dueFlashStart + 16 }},
		{"RAM overflow", func(_ *uint64, l []splitLoad) { l[1].virtual = dueSRAMEnd - 64 }},
		{"executable RAM", func(_ *uint64, l []splitLoad) { l[1].flags |= elf.PF_X }},
		{"wrong reset", func(_ *uint64, l []splitLoad) { binary.LittleEndian.PutUint32(l[2].data[4:], 0x8000d) }},
		{"bad stack", func(_ *uint64, l []splitLoad) { binary.LittleEndian.PutUint32(l[2].data, uint32(dueSRAMEnd+8)) }},
		{"even entry", func(e *uint64, _ []splitLoad) { *e &^= 1 }},
		{"entry outside code", func(e *uint64, l []splitLoad) {
			*e = dueFlashStart + 49
			binary.LittleEndian.PutUint32(l[2].data[4:], uint32(*e))
		}},
		{"missing high bank", func(_ *uint64, l []splitLoad) { l[0].physical = dueFlashStart + 48; l[0].virtual = l[0].physical }},
		{"file larger than memory", func(_ *uint64, l []splitLoad) { l[0].memory = 1 }},
	}
	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			entry, loads := splitFixture()
			tt.edit(&entry, loads)
			if _, err := inspectSplitLoads(entry, loads); err == nil {
				t.Fatal("invalid split image was accepted")
			}
		})
	}
}

func TestSplitInspectRejectsNonELFWithoutDeviceAccess(t *testing.T) {
	path := filepath.Join(t.TempDir(), "not-elf")
	if err := os.WriteFile(path, []byte("not an ELF"), 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := inspectSplitELF(path); err == nil {
		t.Fatal("invalid input was accepted")
	}
}

func TestSplitInspectRejectsOverlappingRAMLoads(t *testing.T) {
	entry, loads := splitFixture()
	loads = append(loads, splitLoad{dueFlashStart + 64, dueRAMBase + 64, 128, elf.PF_R | elf.PF_W, make([]byte, 16)})
	if _, err := inspectSplitLoads(entry, loads); err == nil {
		t.Fatal("overlapping runtime RAM ranges were accepted")
	}
}

func splitELFFixture(t *testing.T) (string, []byte) {
	t.Helper()
	entry, loads := splitFixture()
	return elfFixture(t, entry, loads)
}

func elfFixture(t *testing.T, entry uint64, loads []splitLoad) (string, []byte) {
	t.Helper()
	image := make([]byte, 1024)
	copy(image, []byte{0x7f, 'E', 'L', 'F', 1, 1, 1})
	binary.LittleEndian.PutUint16(image[16:], uint16(elf.ET_EXEC))
	binary.LittleEndian.PutUint16(image[18:], uint16(elf.EM_ARM))
	binary.LittleEndian.PutUint32(image[20:], 1)
	binary.LittleEndian.PutUint32(image[24:], uint32(entry))
	binary.LittleEndian.PutUint32(image[28:], 52)
	binary.LittleEndian.PutUint16(image[40:], 52)
	binary.LittleEndian.PutUint16(image[42:], 32)
	binary.LittleEndian.PutUint16(image[44:], uint16(len(loads)))
	offset := uint32(256)
	for i, load := range loads {
		header := image[52+i*32:]
		binary.LittleEndian.PutUint32(header, uint32(elf.PT_LOAD))
		binary.LittleEndian.PutUint32(header[4:], offset)
		binary.LittleEndian.PutUint32(header[8:], uint32(load.virtual))
		binary.LittleEndian.PutUint32(header[12:], uint32(load.physical))
		binary.LittleEndian.PutUint32(header[16:], uint32(len(load.data)))
		binary.LittleEndian.PutUint32(header[20:], uint32(load.memory))
		binary.LittleEndian.PutUint32(header[24:], uint32(load.flags))
		binary.LittleEndian.PutUint32(header[28:], 4)
		copy(image[offset:], load.data)
		offset += uint32(len(load.data))
	}
	path := filepath.Join(t.TempDir(), "split.elf")
	if err := os.WriteFile(path, image, 0600); err != nil {
		t.Fatal(err)
	}
	return path, image
}

func TestSplitInspectReadsELFProgramHeaders(t *testing.T) {
	path, image := splitELFFixture(t)
	report, err := inspectSplitELF(path)
	if err != nil || len(report.Ranges) != 3 {
		t.Fatalf("inspect ELF: report=%+v, err=%v", report, err)
	}
	// Changing only the physical load address must not be hidden by the VMA.
	binary.LittleEndian.PutUint32(image[52+12:], uint32(dueFlashGap))
	if err := os.WriteFile(path, image, 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := inspectSplitELF(path); err == nil {
		t.Fatal("ELF with a protected physical load was accepted")
	}
	binary.LittleEndian.PutUint32(image[52+12:], uint32(dueFlashHigh))
	binary.LittleEndian.PutUint32(image[52:], uint32(elf.PT_DYNAMIC))
	if err := os.WriteFile(path, image, 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := inspectSplitELF(path); err == nil {
		t.Fatal("dynamic ELF was accepted")
	}
}

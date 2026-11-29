// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
// Licensed under the Apache License, Version 2.0.

package main

import (
	"debug/elf"
	"encoding/binary"
	"strings"
	"testing"
)

func recoveryFixture() (uint64, []splitLoad) {
	entry := dueFlashStart + 245
	vector := make([]byte, 248)
	binary.LittleEndian.PutUint32(vector, uint32(dueSRAMEnd))
	for i := 1; i < 61; i++ {
		binary.LittleEndian.PutUint32(vector[i*4:], uint32(entry))
	}
	return entry, []splitLoad{
		{dueFlashStart, dueFlashStart, uint64(len(vector)), elf.PF_R | elf.PF_X, vector},
		{dueFlashStart + 256, dueRAMBase, 128, elf.PF_R | elf.PF_W, make([]byte, 16)},
	}
}

func TestRecoveryInspectValidatesAllExceptionVectors(t *testing.T) {
	for _, tt := range []struct {
		name string
		edit func([]byte)
	}{
		{"interrupt in bank being restored", func(v []byte) { binary.LittleEndian.PutUint32(v[16*4:], uint32(dueFlashHigh+1)) }},
		{"non-Thumb interrupt", func(v []byte) { binary.LittleEndian.PutUint32(v[15*4:], uint32(dueFlashStart+244)) }},
		{"interrupt in unloaded low flash", func(v []byte) { binary.LittleEndian.PutUint32(v[3*4:], uint32(dueFlashStart+4097)) }},
		{"interrupt in RAM initializer", func(v []byte) { binary.LittleEndian.PutUint32(v[4*4:], uint32(dueFlashStart+257)) }},
		{"truncated vector table", func(v []byte) {}},
	} {
		t.Run(tt.name, func(t *testing.T) {
			entry, loads := recoveryFixture()
			tt.edit(loads[0].data)
			if tt.name == "truncated vector table" {
				loads[0].data = loads[0].data[:8]
				loads[0].memory = 8
				entry = dueFlashStart + 1
				binary.LittleEndian.PutUint32(loads[0].data[4:], uint32(entry))
			}
			if _, err := inspectRecoveryLoads(entry, loads); err == nil {
				t.Fatal("unsafe recovery vectors were accepted")
			}
		})
	}
}

func TestRecoveryInspectAllowsUnusedZeroVectors(t *testing.T) {
	entry, loads := recoveryFixture()
	binary.LittleEndian.PutUint32(loads[0].data[7*4:], 0)
	binary.LittleEndian.PutUint32(loads[0].data[60*4:], 0)
	if _, err := inspectRecoveryLoads(entry, loads); err != nil {
		t.Fatalf("unused vectors: %v", err)
	}
}

func TestRecoveryInspectRequiresCompleteExceptionHalfword(t *testing.T) {
	entry, loads := recoveryFixture()
	loads[0].data = loads[0].data[:247]
	loads[0].memory = 247
	binary.LittleEndian.PutUint32(loads[0].data[3*4:], uint32(dueFlashStart+247))
	if _, err := inspectRecoveryLoads(entry, loads); err == nil {
		t.Fatal("exception with a missing instruction byte was accepted")
	}
	loads = append(loads, splitLoad{dueFlashStart + 247, dueFlashStart + 247, 1, elf.PF_R | elf.PF_X, []byte{0}})
	if _, err := inspectRecoveryLoads(entry, loads); err != nil {
		t.Fatalf("handler split across adjacent executable loads: %v", err)
	}
	for i := range loads {
		if loads[i].physical == dueFlashStart+247 {
			loads[i].flags = elf.PF_R
		}
	}
	if _, err := inspectRecoveryLoads(entry, loads); err == nil {
		t.Fatal("exception with a non-executable second byte was accepted")
	}
}

func TestRecoveryInspectRequiresCompleteWideExceptionInstruction(t *testing.T) {
	entry, loads := recoveryFixture()
	binary.LittleEndian.PutUint32(loads[0].data[3*4:], uint32(dueFlashStart+247))
	loads[0].data[247] = 0xf0
	if _, err := inspectRecoveryLoads(entry, loads); err == nil {
		t.Fatal("truncated 32-bit exception instruction was accepted")
	}
	loads = append(loads, splitLoad{dueFlashStart + 248, dueFlashStart + 248, 2, elf.PF_R | elf.PF_X, []byte{0, 0}})
	if _, err := inspectRecoveryLoads(entry, loads); err != nil {
		t.Fatalf("complete 32-bit exception instruction: %v", err)
	}
}

func TestRecoveryInspectAcceptsFirstBankOnly(t *testing.T) {
	entry, loads := recoveryFixture()
	report, err := inspectRecoveryLoads(entry, loads)
	if err != nil {
		t.Fatal(err)
	}
	if len(report.Ranges) != 2 || report.HighPages != 0 || !strings.Contains(report.Scope, "not a flashable") {
		t.Fatalf("unexpected diagnostic: %+v", report)
	}
	if _, err := inspectSplitLoads(entry, loads); err == nil {
		t.Fatal("split inspection must still require a high-bank load")
	}
}

func TestRecoveryInspectRejectsBankOneAndUnsafeLoads(t *testing.T) {
	tests := []struct {
		name string
		edit func(*uint64, *[]splitLoad)
	}{
		{"high bank code", func(_ *uint64, loads *[]splitLoad) {
			*loads = append(*loads, splitLoad{dueFlashHigh, dueFlashHigh, 16, elf.PF_R | elf.PF_X, make([]byte, 16)})
		}},
		{"legacy region data", func(_ *uint64, loads *[]splitLoad) {
			*loads = append(*loads, splitLoad{dueFlashGap, dueFlashGap, 16, elf.PF_R, make([]byte, 16)})
		}},
		{"bank one RAM initializer", func(_ *uint64, loads *[]splitLoad) {
			*loads = append(*loads, splitLoad{dueFlashHigh, dueRAMBase + 256, 16, elf.PF_R | elf.PF_W, make([]byte, 16)})
		}},
		{"crosses bank boundary", func(_ *uint64, loads *[]splitLoad) {
			*loads = append(*loads, splitLoad{dueFlashGap - 8, dueFlashGap - 8, 16, elf.PF_R, make([]byte, 16)})
		}},
		{"executable RAM", func(_ *uint64, loads *[]splitLoad) { (*loads)[1].flags |= elf.PF_X }},
		{"entry outside code", func(entry *uint64, _ *[]splitLoad) { *entry = dueFlashHigh + 1 }},
	}
	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			entry, loads := recoveryFixture()
			tt.edit(&entry, &loads)
			if _, err := inspectRecoveryLoads(entry, loads); err == nil {
				t.Fatal("unsafe recovery load was accepted")
			}
		})
	}
}

func TestRecoveryInspectReadsELFAndRejectsHighBank(t *testing.T) {
	path, _ := splitELFFixture(t)
	if _, err := inspectRecoveryELF(path); err == nil {
		t.Fatal("high-bank ELF was accepted")
	}
	entry, loads := recoveryFixture()
	path, _ = elfFixture(t, entry, loads)
	if _, err := inspectRecoveryELF(path); err != nil {
		t.Fatalf("first-bank-only ELF: %v", err)
	}
}

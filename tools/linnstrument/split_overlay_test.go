// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
// Licensed under the Apache License, Version 2.0.

package main

import (
	"bytes"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestSplitOverlayPreservesEveryUnselectedByte(t *testing.T) {
	entry, loads := splitFixture()
	for i := range loads[0].data {
		loads[0].data[i] = byte(i + 1)
	}
	for i := range loads[1].data {
		loads[1].data[i] = byte(i + 91)
	}
	snapshot := make([]byte, dueFlashEnd-dueFlashStart)
	for i := range snapshot {
		snapshot[i] = byte((i*29 + i/251) & 255)
	}
	original := append([]byte(nil), snapshot...)
	firstLoad := loads[0].physical
	candidate, err := simulateSplitOverlay(entry, loads, snapshot)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(snapshot, original) || loads[0].physical != firstLoad {
		t.Fatal("simulation changed its inputs")
	}
	for i, got := range candidate {
		address := dueFlashStart + uint64(i)
		want := original[i]
		for _, load := range loads {
			if address >= load.physical && address-load.physical < uint64(len(load.data)) {
				want = load.data[address-load.physical]
			}
		}
		if got != want {
			t.Fatalf("address %#x: got %#x, want %#x", address, got, want)
		}
	}
	gapStart, gapEnd := dueFlashGap-dueFlashStart, dueFlashHigh-dueFlashStart
	if !bytes.Equal(candidate[gapStart:gapEnd], original[gapStart:gapEnd]) {
		t.Fatal("protected gap changed")
	}
}

func TestSplitOverlayReportReadsFilesAndNeverWritesCandidate(t *testing.T) {
	elfPath, _ := splitELFFixture(t)
	dir := t.TempDir()
	snapshotPath := filepath.Join(dir, "snapshot.bin")
	snapshot := bytes.Repeat([]byte{0x5a}, int(dueFlashEnd-dueFlashStart))
	if err := os.WriteFile(snapshotPath, snapshot, 0600); err != nil {
		t.Fatal(err)
	}
	report, err := reportSplitOverlay(elfPath, snapshotPath)
	if err != nil {
		t.Fatal(err)
	}
	entry, loads := splitFixture()
	candidate, err := simulateSplitOverlay(entry, loads, snapshot)
	if err != nil {
		t.Fatal(err)
	}
	var changed uint64
	for i := range snapshot {
		if snapshot[i] != candidate[i] {
			changed++
		}
	}
	if report.SnapshotSHA256 != splitDigest(snapshot) || report.CandidateSHA256 != splitDigest(candidate) ||
		report.ProtectedSHA256 != splitDigest(snapshot[dueFlashGap-dueFlashStart:dueFlashHigh-dueFlashStart]) ||
		report.ChangedBytes != changed || changed == 0 || !strings.Contains(report.Scope, "offline simulation") {
		t.Fatalf("incorrect simulation report: %+v", report)
	}
	files, err := os.ReadDir(dir)
	if err != nil || len(files) != 1 {
		t.Fatalf("unexpected output files: %v, %v", files, err)
	}
	after, err := os.ReadFile(snapshotPath)
	if err != nil || !bytes.Equal(after, snapshot) {
		t.Fatal("simulation changed its snapshot")
	}
	if err := os.WriteFile(snapshotPath, snapshot[:len(snapshot)-1], 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := reportSplitOverlay(elfPath, snapshotPath); err == nil {
		t.Fatal("accepted incomplete snapshot")
	}
	if _, err := reportSplitOverlay(elfPath, dir); err == nil {
		t.Fatal("accepted directory as snapshot")
	}
	if _, err := reportSplitOverlay(snapshotPath, snapshotPath); err == nil {
		t.Fatal("accepted invalid ELF")
	}
}

func TestSplitOverlayRejectsInvalidInputsWithoutChangingSnapshot(t *testing.T) {
	entry, loads := splitFixture()
	snapshot := bytes.Repeat([]byte{0x5a}, int(dueFlashEnd-dueFlashStart))
	original := append([]byte(nil), snapshot...)
	if candidate, err := simulateSplitOverlay(entry, loads, snapshot[:len(snapshot)-1]); err == nil || candidate != nil {
		t.Fatal("accepted incomplete flash snapshot")
	}
	loads[0].physical = dueFlashGap
	loads[0].virtual = dueFlashGap
	if candidate, err := simulateSplitOverlay(entry, loads, snapshot); err == nil || candidate != nil {
		t.Fatal("accepted protected-gap load")
	}
	if !bytes.Equal(snapshot, original) {
		t.Fatal("rejected input changed snapshot")
	}
}

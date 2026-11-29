// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
// Licensed under the Apache License, Version 2.0.

package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"fmt"
	"io"
	"os"
)

type splitOverlayReport struct {
	Scope           string      `json:"scope"`
	SnapshotSHA256  string      `json:"snapshot_sha256"`
	CandidateSHA256 string      `json:"candidate_sha256"`
	ProtectedSHA256 string      `json:"protected_gap_sha256"`
	ChangedBytes    uint64      `json:"changed_bytes"`
	Loads           splitReport `json:"firmware"`
}

func splitDigest(data []byte) string {
	sum := sha256.Sum256(data)
	return hex.EncodeToString(sum[:])
}

// reportSplitOverlay only reports hashes and counts. It never writes an image.
func reportSplitOverlay(elfPath, snapshotPath string) (splitOverlayReport, error) {
	var result splitOverlayReport
	entry, loads, err := readSplitELF(elfPath)
	if err != nil {
		return result, err
	}
	file, err := os.Open(snapshotPath)
	if err != nil {
		return result, err
	}
	defer file.Close()
	info, err := file.Stat()
	if err != nil {
		return result, err
	}
	const flashBytes = dueFlashEnd - dueFlashStart
	if !info.Mode().IsRegular() || info.Size() != int64(flashBytes) {
		return result, fmt.Errorf("snapshot must be a regular file covering the complete flash array")
	}
	snapshot, err := io.ReadAll(io.LimitReader(file, int64(flashBytes)+1))
	if err != nil || len(snapshot) != int(flashBytes) {
		return result, fmt.Errorf("could not read complete flash snapshot")
	}
	result.Loads, err = inspectSplitLoads(entry, append([]splitLoad(nil), loads...))
	if err != nil {
		return result, err
	}
	candidate, err := simulateSplitOverlay(entry, loads, snapshot)
	if err != nil {
		return result, err
	}
	for i := range snapshot {
		if snapshot[i] != candidate[i] {
			result.ChangedBytes++
		}
	}
	begin, end := dueFlashGap-dueFlashStart, dueFlashHigh-dueFlashStart
	result.Scope = "offline simulation only; not an update package or device verification"
	result.SnapshotSHA256 = splitDigest(snapshot)
	result.CandidateSHA256 = splitDigest(candidate)
	result.ProtectedSHA256 = splitDigest(snapshot[begin:end])
	return result, nil
}

// simulateSplitOverlay is an in-memory preservation proof, not an updater. The
// caller must independently establish snapshot identity and durability before
// any future use; this function does not read or write an instrument or file.
func simulateSplitOverlay(entry uint64, loads []splitLoad, snapshot []byte) ([]byte, error) {
	if uint64(len(snapshot)) != dueFlashEnd-dueFlashStart {
		return nil, fmt.Errorf("snapshot must cover the complete flash array")
	}
	checked := append([]splitLoad(nil), loads...)
	if _, err := inspectSplitLoads(entry, checked); err != nil {
		return nil, fmt.Errorf("invalid split firmware: %w", err)
	}
	candidate := append([]byte(nil), snapshot...)
	for _, load := range checked {
		if len(load.data) == 0 {
			continue
		}
		start := load.physical - dueFlashStart
		copy(candidate[start:start+uint64(len(load.data))], load.data)
	}
	// This is a defensive invariant in addition to the load-range validation.
	begin, end := dueFlashGap-dueFlashStart, dueFlashHigh-dueFlashStart
	if !bytes.Equal(candidate[begin:end], snapshot[begin:end]) {
		return nil, fmt.Errorf("protected flash changed during simulation")
	}
	return candidate, nil
}

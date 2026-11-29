//go:build dsqualification

// Copyright 2026 Roger Linn Design. Apache-2.0.
package main

import (
	"os/exec"
	"testing"
)

func TestStockCandidateSoak(t *testing.T) {
	runStockQualification(t, "soak")
}

func TestStockCandidateLibraryCapacity(t *testing.T) {
	runStockQualification(t, "capacity")
}

func TestStockCandidateMIDI(t *testing.T) {
	runStockQualification(t, "din-chords", "din-strums", "din-overload", "usb-chords", "usb-strums")
}

func runStockQualification(t *testing.T, scenarios ...string) {
	t.Helper()
	binary := compileStockDesktopFixture(t, "stock_qualification.cpp")
	for _, scenario := range scenarios {
		output, err := exec.CommandContext(t.Context(), binary, scenario).CombinedOutput()
		t.Logf("%s", output)
		if err != nil {
			t.Errorf("stock qualification %s: %v", scenario, err)
		}
	}
}

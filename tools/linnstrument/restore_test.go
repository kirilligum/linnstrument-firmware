// Copyright 2026 Roger Linn Design. Apache-2.0.
package main

import (
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
)

type recordingRestore struct {
	projects []int
	settings int
	failAt   int
	err      error
}

func (r *recordingRestore) RestoreStockLibrary(*StockLibraryBackup) error {
	return errors.New("unexpected native restore")
}

func TestRestorePreflightsEveryProjectBeforeWriting(t *testing.T) {
	valid := func() *Backup {
		projects := make([][]byte, serialProjectCount)
		for i := range projects {
			projects[i] = []byte{byte(i), 42}
		}
		return &Backup{SettingsVersion: 17, Settings: []byte{17, 1}, Projects: projects}
	}
	tests := map[string]func() *Backup{
		"nil":                     func() *Backup { return nil },
		"late empty project":      func() *Backup { b := valid(); b.Projects[15] = nil; return b },
		"late mismatched project": func() *Backup { b := valid(); b.Projects[15] = []byte{1}; return b },
		"too many projects":       func() *Backup { b := valid(); b.Projects = append(b.Projects, []byte{1, 2}); return b },
		"oversized settings": func() *Backup {
			b := valid()
			b.Settings = make([]byte, maxSerialPayload+1)
			b.Settings[0] = 17
			return b
		},
		"invalid project version": func() *Backup { b := valid(); b.SettingsVersion = 8; b.Settings[0] = 8; return b },
		"truncated version":       func() *Backup { b := valid(); b.SettingsVersion = 273; return b },
		"version mismatch":        func() *Backup { b := valid(); b.Settings[0] = 16; return b },
		"oversized total": func() *Backup {
			b := valid()
			for i := range b.Projects {
				b.Projects[i] = make([]byte, maxSerialPayload/serialProjectCount)
			}
			return b
		},
	}
	for name, makeBackup := range tests {
		t.Run(name, func(t *testing.T) {
			session := &recordingRestore{failAt: -1}
			if err := restore(session, makeBackup()); err == nil {
				t.Fatal("invalid backup was accepted")
			}
			if len(session.projects) != 0 || session.settings != 0 {
				t.Fatalf("invalid backup caused writes: projects %v, settings %d", session.projects, session.settings)
			}
		})
	}
}

func TestRestoreRejectsInvalidFileBeforeOpeningDevice(t *testing.T) {
	b := &Backup{SettingsVersion: 17, Settings: []byte{17}, Projects: [][]byte{{1}, nil}}
	data, err := json.Marshal(b)
	if err != nil {
		t.Fatal(err)
	}
	file := filepath.Join(t.TempDir(), "invalid.json")
	if err := os.WriteFile(file, data, 0o600); err != nil {
		t.Fatal(err)
	}
	if err := dispatch("nonexistent-device", "restore", []string{file}); err == nil || !strings.Contains(err.Error(), "backup project 2") {
		t.Fatalf("expected preflight error before device access, got %v", err)
	}
}

func TestRestoreAllowsLegacySettingsOnly(t *testing.T) {
	session := &recordingRestore{failAt: -1}
	if err := restore(session, &Backup{SettingsVersion: 1, Settings: []byte{1}}); err != nil {
		t.Fatal(err)
	}
	if len(session.projects) != 0 || session.settings != 1 {
		t.Fatalf("unexpected restore calls: projects %v, settings %d", session.projects, session.settings)
	}
}

func (r *recordingRestore) RestoreProject(_ byte, index int, _ []byte) error {
	r.projects = append(r.projects, index)
	if index == r.failAt {
		return r.err
	}
	return nil
}

func (r *recordingRestore) RestoreSettings(_ []byte) error {
	r.settings++
	return nil
}

func TestRestoreStopsOnUnclassifiedProjectFailure(t *testing.T) {
	cause := errors.New("connection lost after data was sent")
	session := &recordingRestore{failAt: 1, err: cause}
	backup := &Backup{SettingsVersion: 17, Settings: []byte{17}, Projects: [][]byte{{1}, {2}, {3}}}
	err := restore(session, backup)
	if !errors.Is(err, cause) || !strings.Contains(err.Error(), "remaining projects and settings were not sent") {
		t.Fatalf("failure not preserved: %v", err)
	}
	if !reflect.DeepEqual(session.projects, []int{0, 1}) || session.settings != 0 {
		t.Fatalf("restore continued after failure: projects %v, settings %d", session.projects, session.settings)
	}
}

func TestRestoreSendsSettingsOnlyAfterEveryProject(t *testing.T) {
	session := &recordingRestore{failAt: -1}
	backup := &Backup{SettingsVersion: 17, Settings: []byte{17}, Projects: [][]byte{{1}, {2}}}
	if err := restore(session, backup); err != nil {
		t.Fatal(err)
	}
	if !reflect.DeepEqual(session.projects, []int{0, 1}) || session.settings != 1 {
		t.Fatalf("unexpected restore sequence: projects %v, settings %d", session.projects, session.settings)
	}
}

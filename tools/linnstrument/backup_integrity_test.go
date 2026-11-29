// Copyright 2026 Roger Linn Design. Apache-2.0.
package main

import (
	"bytes"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"hash/crc32"
	"io"
	"os"
	"path/filepath"
	"testing"
	"time"

	"go.bug.st/serial"
)

type backupTestPort struct {
	input  bytes.Buffer
	writes bytes.Buffer
	short  bool
}

func (p *backupTestPort) SetMode(*serial.Mode) error { return nil }
func (p *backupTestPort) Read(b []byte) (int, error) { return p.input.Read(b) }
func (p *backupTestPort) Write(b []byte) (int, error) {
	if p.short && len(b) > 0 {
		return 0, nil
	}
	return p.writes.Write(b)
}
func (p *backupTestPort) Drain() error                                         { return nil }
func (p *backupTestPort) ResetInputBuffer() error                              { return nil }
func (p *backupTestPort) ResetOutputBuffer() error                             { return nil }
func (p *backupTestPort) SetDTR(bool) error                                    { return nil }
func (p *backupTestPort) SetRTS(bool) error                                    { return nil }
func (p *backupTestPort) GetModemStatusBits() (*serial.ModemStatusBits, error) { return nil, nil }
func (p *backupTestPort) SetReadTimeout(time.Duration) error                   { return nil }
func (p *backupTestPort) Close() error                                         { return nil }
func (p *backupTestPort) Break(time.Duration) error                            { return nil }

func TestSerialRejectsInvalidLengthsAndIncompleteWrites(t *testing.T) {
	for _, size := range [][]byte{{0, 0, 0, 0}, {255, 255, 255, 255}, {1, 0, 4, 0}} {
		p := &backupTestPort{}
		p.input.Write(ackCode)
		p.input.Write(size)
		s := &Session{port: p}
		if _, err := s.ReadSettings(); err == nil {
			t.Errorf("accepted settings length %v", size)
		}
	}
	for _, count := range []byte{0, 15, 17, 255} {
		p := &backupTestPort{}
		p.input.Write(ackCode)
		p.input.WriteByte(count)
		s := &Session{port: p}
		if _, err := s.ReadProjects(); err == nil {
			t.Errorf("accepted %d projects", count)
		}
	}
	for _, size := range [][]byte{{0, 0, 0, 0}, {255, 255, 255, 255}, {1, 64, 0, 0}} {
		p := &backupTestPort{}
		p.input.Write(ackCode)
		p.input.WriteByte(serialProjectCount)
		p.input.Write(size)
		s := &Session{port: p}
		if _, err := s.ReadProjects(); err == nil {
			t.Errorf("accepted project length %v", size)
		}
	}
	p := &backupTestPort{short: true}
	if err := (&Session{port: p}).write([]byte{1, 2}); !errors.Is(err, io.ErrShortWrite) {
		t.Fatalf("short serial write was not rejected: %v", err)
	}
}

func TestSerialReadsValidSettingsAndAllProjects(t *testing.T) {
	p := &backupTestPort{}
	settings := []byte{17, 2, 3}
	writeSize := func(n int) {
		var size [4]byte
		binary.LittleEndian.PutUint32(size[:], uint32(n))
		p.input.Write(size[:])
	}
	writeBatch := func(data []byte) {
		p.input.Write(data)
		var crc [4]byte
		binary.LittleEndian.PutUint32(crc[:], crc32.ChecksumIEEE(data))
		p.input.Write(crc[:])
	}
	p.input.Write(ackCode)
	writeSize(len(settings))
	writeBatch(settings)
	p.input.Write(ackCode)
	p.input.Write(ackCode)
	p.input.WriteByte(serialProjectCount)
	writeSize(3)
	for i := 0; i < serialProjectCount; i++ {
		writeBatch([]byte{byte(i), 42, 99})
	}
	p.input.Write(ackCode)
	s := &Session{port: p}
	got, err := s.ReadSettings()
	if err != nil || !bytes.Equal(got, settings) {
		t.Fatalf("settings %v: %v", got, err)
	}
	projects, err := s.ReadProjects()
	if err != nil || len(projects) != serialProjectCount {
		t.Fatalf("projects %d: %v", len(projects), err)
	}
	for i, project := range projects {
		if !bytes.Equal(project, []byte{byte(i), 42, 99}) {
			t.Fatalf("project %d: %v", i, project)
		}
	}
	want := []byte{'s', 'c', 'o', 'p'}
	for i := 0; i < serialProjectCount; i++ {
		want = append(want, 'c', 'o')
	}
	if !bytes.Equal(p.writes.Bytes(), want) {
		t.Fatalf("commands %q, want %q", p.writes.Bytes(), want)
	}
}

func TestSerialRejectsInvalidRestoreBeforeWriting(t *testing.T) {
	p := &backupTestPort{}
	s := &Session{port: p}
	if err := s.RestoreSettings(nil); err == nil {
		t.Fatal("empty settings accepted")
	}
	if err := s.RestoreSettings(make([]byte, maxSerialPayload+1)); err == nil {
		t.Fatal("oversized settings accepted")
	}
	for _, item := range []struct {
		version byte
		index   int
		data    []byte
	}{
		{8, 0, []byte{1}}, {17, -1, []byte{1}}, {17, serialProjectCount, []byte{1}}, {17, 0, nil},
		{17, 0, make([]byte, maxSerialPayload+1)},
	} {
		if err := s.RestoreProject(item.version, item.index, item.data); err == nil {
			t.Fatalf("invalid project accepted: %+v", item)
		}
	}
	if p.writes.Len() != 0 {
		t.Fatalf("invalid restore wrote %d bytes", p.writes.Len())
	}
}

type backupTestSession struct {
	settings      []byte
	projects      [][]byte
	dreamsequence *StockLibraryBackup
}

func (s *backupTestSession) ReadSettings() ([]byte, error)   { return s.settings, nil }
func (s *backupTestSession) ReadProjects() ([][]byte, error) { return s.projects, nil }
func (s *backupTestSession) ReadStockLibrary() (*StockLibraryBackup, error) {
	return s.dreamsequence, nil
}
func (s *backupTestSession) LightLed(byte, byte, byte) error { return nil }

func TestBackupRequiresAllProjectsAndPreservesExistingFileOnFailure(t *testing.T) {
	file := filepath.Join(t.TempDir(), "backup.json")
	if err := os.WriteFile(file, []byte("previous"), 0600); err != nil {
		t.Fatal(err)
	}
	valid := &backupTestSession{settings: []byte{17, 1}, projects: make([][]byte, serialProjectCount)}
	for i := range valid.projects {
		valid.projects[i] = []byte{byte(i), 42, 99}
	}
	for _, bad := range []*backupTestSession{
		{settings: nil, projects: valid.projects},
		{settings: []byte{9}, projects: valid.projects},
		{settings: valid.settings, projects: valid.projects[:15]},
		{settings: valid.settings, projects: append(append([][]byte(nil), valid.projects[:15]...), []byte{1})},
	} {
		if _, err := backup(bad, file); err == nil {
			t.Fatal("incomplete backup accepted")
		}
		got, err := os.ReadFile(file)
		if err != nil || string(got) != "previous" {
			t.Fatalf("previous backup changed: %q, %v", got, err)
		}
	}
	saved, err := backup(valid, file)
	if err != nil {
		t.Fatal(err)
	}
	loaded, err := loadBackup(file)
	if err != nil {
		t.Fatal(err)
	}
	if err := validateCompleteBackup(loaded); err != nil {
		t.Fatal(err)
	}
	if len(loaded.ChecksumSHA256) != 64 {
		t.Fatalf("new backup did not contain its content checksum: %q", loaded.ChecksumSHA256)
	}
	if !bytes.Equal(saved.Settings, loaded.Settings) {
		t.Fatal("settings changed on disk")
	}
	for i := range valid.projects {
		if !bytes.Equal(valid.projects[i], loaded.Projects[i]) {
			t.Fatalf("project %d changed on disk", i+1)
		}
	}
}

func TestRestoreRejectsChecksummedContentChangesBeforeWriting(t *testing.T) {
	makeBackup := func() *Backup {
		b := &Backup{SettingsVersion: 17, Settings: []byte{17, 2}, Projects: [][]byte{{1, 2}, {3, 4}}}
		digest := backupContentDigest(b)
		b.ChecksumSHA256 = hex.EncodeToString(digest[:])
		return b
	}
	changes := map[string]func(*Backup){
		"settings":           func(b *Backup) { b.Settings[1] ^= 1 },
		"late project":       func(b *Backup) { b.Projects[1][1] ^= 1 },
		"project order":      func(b *Backup) { b.Projects[0], b.Projects[1] = b.Projects[1], b.Projects[0] },
		"project removed":    func(b *Backup) { b.Projects = b.Projects[:1] },
		"version":            func(b *Backup) { b.SettingsVersion = 16; b.Settings[0] = 16 },
		"malformed checksum": func(b *Backup) { b.ChecksumSHA256 = "not-hex" },
	}
	for name, change := range changes {
		t.Run(name, func(t *testing.T) {
			b := makeBackup()
			change(b)
			session := &recordingRestore{failAt: -1}
			if err := restore(session, b); err == nil {
				t.Fatal("modified backup was accepted")
			}
			if len(session.projects) != 0 || session.settings != 0 {
				t.Fatalf("modified backup caused writes: projects %v, settings %d", session.projects, session.settings)
			}
		})
	}
	legacy := makeBackup()
	legacy.ChecksumSHA256 = ""
	if err := validateRestoreBackup(legacy); err != nil {
		t.Fatalf("legacy backup without a checksum rejected: %v", err)
	}
}

// Copyright 2026 Roger Linn Design. Apache-2.0.
package main

import (
	"bytes"
	"context"
	"encoding/binary"
	"fmt"
	"hash/crc32"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
	"time"
)

type dsFirmwareBridgePort struct {
	backupTestPort
	input  io.WriteCloser
	output io.ReadCloser
	cmd    *exec.Cmd
}

func (p *dsFirmwareBridgePort) Read(b []byte) (int, error)  { return p.output.Read(b) }
func (p *dsFirmwareBridgePort) Write(b []byte) (int, error) { return p.input.Write(b) }
func (p *dsFirmwareBridgePort) Close() error {
	closeErr := p.input.Close()
	waitErr := p.cmd.Wait()
	if closeErr != nil {
		return closeErr
	}
	return waitErr
}

func compileStockDesktopFixture(t *testing.T, fixture string) string {
	t.Helper()
	repo, err := repoRoot()
	if err != nil {
		t.Fatal(err)
	}
	cxx, err := findCompiler()
	if err != nil {
		t.Fatal(err)
	}
	merged, err := mergeSketch(repo)
	if err != nil {
		t.Fatal(err)
	}
	dir := t.TempDir()
	unit := filepath.Join(dir, "bridge.cpp")
	code := merged + fmt.Sprintf("\n#include %q\n#include %q\n#include %q\n",
		filepath.Join(repo, "tests", "framework.h"), filepath.Join(repo, "tests", "mocks.cpp"),
		filepath.Join(repo, "tools", "dreamsequence-reference", fixture))
	if err := os.WriteFile(unit, []byte(code), 0o600); err != nil {
		t.Fatal(err)
	}
	binaryPath := filepath.Join(dir, "bridge"+exeSuffix())
	compile := exec.Command(cxx, "-std=gnu++11", "-O1", "-w", "-I", filepath.Join(repo, "tests", "support"),
		"-I", repo, "-o", binaryPath, unit, filepath.Join(repo, "tests", "support", "arduino_mock.cpp"))
	if output, err := compile.CombinedOutput(); err != nil {
		t.Fatalf("compile %s: %v\n%s", fixture, err, output)
	}
	return binaryPath
}

func startStockLibraryBridge(t *testing.T) (*dsFirmwareBridgePort, *bytes.Buffer) {
	t.Helper()
	binaryPath := compileStockDesktopFixture(t, "stock_library_serial_bridge.cpp")
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Minute)
	t.Cleanup(cancel)
	cmd := exec.CommandContext(ctx, binaryPath)
	var stderr bytes.Buffer
	cmd.Stderr = &stderr
	input, err := cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	output, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err := cmd.Start(); err != nil {
		t.Fatal(err)
	}
	return &dsFirmwareBridgePort{input: input, output: output, cmd: cmd}, &stderr
}

func TestStockLibraryProbePreservesOrdinaryCommandMode(t *testing.T) {
	port := &backupTestPort{}
	port.input.Write(goCode)
	session := &Session{port: port}
	library, err := session.ReadStockLibrary()
	if err != nil || library != nil {
		t.Fatalf("ordinary firmware probe: library %v, error %v", library, err)
	}
	if !bytes.Equal(port.writes.Bytes(), append([]byte{'d'}, countdownCode...)) {
		t.Fatalf("unexpected ordinary firmware probe %q", port.writes.Bytes())
	}
}

func TestNativeRestoreRequiresCompatibleFirmware(t *testing.T) {
	port := &backupTestPort{}
	port.input.Write(goCode)
	if err := (&Session{port: port}).RestoreStockLibrary(&StockLibraryBackup{}); err == nil {
		t.Fatal("the ordinary firmware accepted native restore")
	}
	if !bytes.Equal(port.writes.Bytes(), append([]byte{'d'}, countdownCode...)) {
		t.Fatalf("sent writes after an ordinary firmware probe: %q", port.writes.Bytes())
	}
	image := filepath.Join(t.TempDir(), "firmware.bin")
	for _, profile := range []struct {
		identifier string
		supported  bool
	}{{"ordinary-image", false}, {stockLibraryProtocol, true}} {
		if err := os.WriteFile(image, []byte(profile.identifier), 0o600); err != nil {
			t.Fatal(err)
		}
		if err := verifyStockLibraryFirmware(image); (err == nil) != profile.supported {
			t.Fatalf("image %q supported = %v", profile.identifier, err == nil)
		}
	}
}

func TestStockLibraryBackupArchiveChecksumsAndIdentities(t *testing.T) {
	library := &StockLibraryBackup{Version: stockLibraryVersion}
	for i, id := range stockObjectIDs {
		var data []byte
		if i == 0 {
			data = []byte{51, 21, 8}
		} else if id == "globals" {
			data = make([]byte, stockGlobalsPreferencesBytes)
		}
		library.Objects = append(library.Objects, StockBackupObject{
			ID: id, Length: len(data), Data: data, CRC32: crc32.ChecksumIEEE(data),
		})
	}
	test := &backupTestSession{
		settings: []byte{17, 42}, projects: make([][]byte, serialProjectCount), dreamsequence: library,
	}
	for i := range test.projects {
		test.projects[i] = []byte{byte(i)}
	}
	file := filepath.Join(t.TempDir(), "backup.json")
	if _, err := backup(test, file); err != nil {
		t.Fatal(err)
	}
	for name, corrupt := range map[string]func(*Backup){
		"identity":        func(b *Backup) { b.Dreamsequence.Objects[0].ID = "slot-2" },
		"length":          func(b *Backup) { b.Dreamsequence.Objects[0].Length++ },
		"object checksum": func(b *Backup) { b.Dreamsequence.Objects[0].CRC32++ },
		"archive checksum": func(b *Backup) {
			obj := &b.Dreamsequence.Objects[0]
			obj.Data[0]++
			obj.CRC32 = crc32.ChecksumIEEE(obj.Data)
		},
		"missing checksum": func(b *Backup) { b.ChecksumSHA256 = "" },
	} {
		t.Run(name, func(t *testing.T) {
			loaded, err := loadBackup(file)
			if err != nil {
				t.Fatal(err)
			}
			corrupt(loaded)
			if err := validateRestoreBackup(loaded); err == nil {
				t.Fatal("accepted modified Dreamsequence archive")
			}
		})
	}
}

// TEST-011 exercises backup's serial transfers through the sketch's dispatcher.
func TestStockLibraryBackupFirmwareBridge(t *testing.T) {
	if os.Getenv("DS_TEST_FIRMWARE_BRIDGE") != "1" {
		t.Skip("set DS_TEST_FIRMWARE_BRIDGE=1 to compile the desktop firmware bridge")
	}
	port, stderr := startStockLibraryBridge(t)
	session := &Session{port: port}
	path := filepath.Join(t.TempDir(), "instrument.json")
	saved, err := backup(session, path)
	closeErr := port.Close()
	if err != nil || closeErr != nil {
		t.Fatalf("backup: %v, bridge: %v, stderr: %s", err, closeErr, stderr.String())
	}
	loaded, err := loadBackup(path)
	if err != nil {
		t.Fatal(err)
	}
	if loaded.Dreamsequence == nil || len(loaded.Projects) != serialProjectCount ||
		!bytes.Equal(saved.Settings, loaded.Settings) {
		t.Fatal("combined library and ordinary backup did not survive disk round trip")
	}
	for i, object := range loaded.Dreamsequence.Objects[:5] {
		if len(object.Data) < 19 || string(object.Data[:4]) != "LDSQ" ||
			string(object.Data[14:18]) != "DSP1" || object.Data[18] != byte(i+2) {
			t.Errorf("%s did not contain the saved chord edit", object.ID)
		}
	}
	globals := loaded.Dreamsequence.Objects[5].Data
	if len(globals) != stockGlobalsPreferencesBytes+stockGlobalsMaskBytes || globals[0] != 3 || globals[1] != 2 {
		t.Error("global preferences or masks are missing from the backup")
	}
}

// TEST-011 restores a stock archive after erasing flash and reads it after reboot.
func TestStockLibraryRoundTrip(t *testing.T) {
	if os.Getenv("DS_TEST_FIRMWARE_BRIDGE") != "1" {
		t.Skip("set DS_TEST_FIRMWARE_BRIDGE=1 to compile the desktop firmware bridge")
	}
	work := t.TempDir()
	port, stderr := startStockLibraryBridge(t)
	backupFile := filepath.Join(work, "backed-up.json")
	_, err := backup(&Session{port: port}, backupFile)
	closeErr := port.Close()
	if err != nil || closeErr != nil {
		t.Fatalf("backup: %v, bridge: %v, stderr: %s", err, closeErr, stderr.String())
	}
	archive, err := loadBackup(backupFile)
	if err != nil {
		t.Fatal(err)
	}
	if demoDir := os.Getenv("DS_TEST_STOCK_DEMO_DIR"); demoDir != "" {
		original := archive
		staged, err := stageStockSongs([]string{backupFile,
			"1", filepath.Join(demoDir, "base.ldsq"),
			"2", filepath.Join(demoDir, "events.ldsq"),
			"3", filepath.Join(demoDir, "modulation.ldsq"),
		})
		if err != nil {
			t.Fatal(err)
		}
		archive, err = loadBackup(staged)
		if err != nil {
			t.Fatal(err)
		}
		for i, object := range original.Dreamsequence.Objects[3:] {
			if !bytes.Equal(object.Data, archive.Dreamsequence.Objects[3+i].Data) {
				t.Fatalf("staging changed %s", object.ID)
			}
		}
		t.Log("staged base, event and modulation songs alongside the existing archive")
	}
	t.Setenv("LINN_TEST_STOCK_LIBRARY_FLASH", filepath.Join(work, "flash.bin"))
	port, stderr = startStockLibraryBridge(t)
	err = restore(&Session{port: port}, archive)
	closeErr = port.Close()
	if err != nil || closeErr != nil {
		t.Fatalf("erased-flash restore: %v, bridge: %v, stderr: %s", err, closeErr, stderr.String())
	}
	port, stderr = startStockLibraryBridge(t)
	restored, err := backup(&Session{port: port}, filepath.Join(work, "restored.json"))
	closeErr = port.Close()
	if err != nil || closeErr != nil {
		t.Fatalf("reboot backup: %v, bridge: %v, stderr: %s", err, closeErr, stderr.String())
	}
	if restored.ChecksumSHA256 != archive.ChecksumSHA256 {
		t.Fatal("restored instrument contents differ after reboot")
	}
}

func TestStageStockSongsPreservesSourceAndOccupiedSlots(t *testing.T) {
	library := &StockLibraryBackup{Version: stockLibraryVersion}
	for i, id := range stockObjectIDs {
		var data []byte
		if i == 0 {
			data = []byte{51, 21, 8}
		} else if id == "globals" {
			data = make([]byte, stockGlobalsPreferencesBytes)
		}
		library.Objects = append(library.Objects, StockBackupObject{
			ID: id, Length: len(data), Data: data, CRC32: crc32.ChecksumIEEE(data),
		})
	}
	device := &backupTestSession{
		settings: []byte{17, 42}, projects: make([][]byte, serialProjectCount), dreamsequence: library,
	}
	for i := range device.projects {
		device.projects[i] = []byte{byte(i)}
	}
	dir := t.TempDir()
	source := filepath.Join(dir, "backup.json")
	original, err := backup(device, source)
	if err != nil {
		t.Fatal(err)
	}

	// Only the envelope belongs to the offline command. The bridge checks actual songs.
	song := make([]byte, 18)
	copy(song, "LDSQ")
	binary.LittleEndian.PutUint16(song[4:6], 1)
	binary.LittleEndian.PutUint32(song[10:14], uint32(len(song)))
	binary.LittleEndian.PutUint32(song[14:], crc32.ChecksumIEEE(song[:14]))
	path := filepath.Join(dir, "song.ldsq")
	if err := os.WriteFile(path, song, 0o600); err != nil {
		t.Fatal(err)
	}

	staged, err := stageStockSongs([]string{source, "2", path})
	if err != nil {
		t.Fatal(err)
	}
	prepared, err := loadBackup(staged)
	if err != nil {
		t.Fatal(err)
	}
	for i, object := range prepared.Dreamsequence.Objects {
		want := original.Dreamsequence.Objects[i].Data
		if i == 1 {
			want = song
		}
		if !bytes.Equal(object.Data, want) {
			t.Errorf("unexpected data in %s", object.ID)
		}
	}
	prepared.Dreamsequence.Objects[1] = original.Dreamsequence.Objects[1]
	if backupContentDigest(prepared) != backupContentDigest(original) {
		t.Fatal("staging changed instrument settings or projects")
	}
	bad := filepath.Join(dir, "corrupt.ldsq")
	song[len(song)-1]++
	if err := os.WriteFile(bad, song, 0o600); err != nil {
		t.Fatal(err)
	}
	for _, args := range [][]string{
		{source, "1", path}, {source, "2", path, "2", path},
		{source, "0", path}, {source, "3", bad},
	} {
		if output, err := stageStockSongs(args); err == nil || output != "" {
			t.Fatalf("accepted invalid staging request %v", args)
		}
	}
	unchanged, err := loadBackup(source)
	if err != nil || unchanged.ChecksumSHA256 != original.ChecksumSHA256 {
		t.Fatalf("source backup changed: %v", err)
	}
	copies, err := filepath.Glob(filepath.Join(dir, "linnstrument-with-songs-*.json"))
	if err != nil || len(copies) != 1 || copies[0] != staged {
		t.Fatalf("unexpected staged backups %v: %v", copies, err)
	}
}

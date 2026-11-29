// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// linnstrument is the command line companion for LinnStrument firmware development: it builds
// the firmware and runs the desktop tests, flashes a connected instrument, speaks the Updater's
// serial protocol to back up and restore settings, and serves the browser pages in examples/browser/.
// Run it from the repository root:
//
//	go run ./tools/linnstrument <command>
package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"runtime/debug"
	"strconv"
	"time"

	"go.bug.st/serial/enumerator"
)

const usage = `Usage: go run ./tools/linnstrument [-port PORT] <command> [arguments]

Commands:
  build                  compile the firmware into build/, report flash and RAM use, and copy
                         the .bin to a name with the version and commit for the Updater
  check-image FILE       verify a raw firmware image fits before protected flash storage
  inspect-split ELF      inspect split flash load ranges without contacting an instrument
  inspect-recovery ELF   inspect first-bank recovery placement without contacting an instrument
  simulate-split ELF SNAPSHOT
                         report an offline overlay against a complete flash snapshot
  test [NAME]            build and run the desktop unit tests in tests/ (needs a C++ compiler),
                         NAME restricts the run to tests whose name contains it
                         LINN_TEST_SANITIZERS=1 enables address and undefined sanitizers
  mutate [NAME]          prove the tests can fail: apply each change in tests/mutations.tsv to the
                         firmware and check the named test fails, restoring the file afterwards
  merge [FILE]           write the sketch as the one C++ file the desktop builds compile
                         (default: build/sketch/linnstrument-firmware.cpp)
  nrpns [FILE]           write the NRPN table of midi.md as the JavaScript the settings editor
                         reads (default: examples/browser/nrpn_parameters.js)
  serve [PORT]           serve the browser pages in examples/browser/ over http (default port
                         8765, 0 picks a free one) and open them, unless LINN_NO_BROWSER is set;
                         served from one origin, the browser remembers the MIDI permission
  mcp [200|128]          serve the Virtual LinnStrument to an AI assistant as an MCP server over
                         stdio: touches, lights, screenshots and MIDI both ways (needs the app
                         built as tools/virtual/README.md says, or LINN_VIRTUAL naming it)
  version                print which build of this tool this is
  stage-songs BACKUP SLOT FILE [SLOT FILE ...]
                         create a separate backup with native songs in empty slots 1 to 4
  ports                  list serial ports and mark the LinnStrument
  probe                  handshake with the instrument and report its settings layout version
  led COL ROW COLOR      light one LED (color numbers as in linnstrument-firmware.ino)
  backup [FILE]          save settings and sequencer projects to a file
                         includes the native Dreamsequence library when available
                         (default: linnstrument-backup-<time>.json)
  restore FILE           send a backup back; the instrument then leaves serial mode
  flash [FIRMWARE.bin]   flash build/linnstrument-firmware.ino.bin;
                         ERASES settings and calibration
  update [FIRMWARE.bin]  backup, flash, restore: what the LinnStrument Updater does
  serialmode             switch a unit in MIDI mode to serial mode
                         (needs sendmidi and firmware with NRPN 271)
  midimode               switch a unit in serial mode back to MIDI mode
                         (firmware with the m command)

From probe on, the instrument must be in serial mode (OS Update in Global Settings), and for
serialmode in MIDI mode. -port overrides the automatic detection by USB id. The backup, restore
and update commands need firmware 2.0 or later.
`

// set by CI with -ldflags "-X main.version=..." to what tools/build-name.sh prints
var version = ""

func buildName() string {
	if version != "" {
		return version
	}
	info, ok := debug.ReadBuildInfo()
	if !ok {
		return "development build"
	}
	commit, modified := "", false
	for _, s := range info.Settings {
		switch s.Key {
		case "vcs.revision":
			commit = s.Value
		case "vcs.modified":
			modified = s.Value == "true"
		}
	}
	if len(commit) < 7 {
		return "development build"
	}
	if modified {
		return "development build of " + commit[:7] + " with local changes"
	}
	return "development build of " + commit[:7]
}

type Backup struct {
	Created         time.Time           `json:"created"`
	SettingsVersion int                 `json:"settingsVersion"`
	Settings        []byte              `json:"settings"`
	Projects        [][]byte            `json:"projects"`
	Dreamsequence   *StockLibraryBackup `json:"dreamsequence,omitempty"`
	ChecksumSHA256  string              `json:"sha256,omitempty"`
}

func main() {
	flag.Usage = func() { fmt.Fprint(os.Stderr, "linnstrument "+buildName()+"\n\n"+usage) }
	port := flag.String("port", "", "serial port of the LinnStrument")
	flag.Parse()
	args := flag.Args()
	if len(args) == 0 {
		flag.Usage()
		os.Exit(2)
	}
	if err := dispatch(*port, args[0], args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "error:", err)
		os.Exit(1)
	}
}

func dispatch(port, command string, args []string) error {
	switch command {
	case "check-image":
		if len(args) != 1 {
			return fmt.Errorf("check-image requires exactly one firmware file")
		}
		if err := validateFirmwareFile(args[0]); err != nil {
			return err
		}
		fmt.Printf("Firmware image fits the %d-byte first flash bank: %s\n", dueFirstFlashBank, args[0])
		return nil
	case "inspect-split":
		if len(args) != 1 {
			return fmt.Errorf("inspect-split requires exactly one ELF file")
		}
		report, err := inspectSplitELF(args[0])
		if err != nil {
			return err
		}
		encoder := json.NewEncoder(os.Stdout)
		encoder.SetIndent("", "  ")
		return encoder.Encode(report)
	case "inspect-recovery":
		if len(args) != 1 {
			return fmt.Errorf("inspect-recovery requires exactly one ELF file")
		}
		report, err := inspectRecoveryELF(args[0])
		if err != nil {
			return err
		}
		encoder := json.NewEncoder(os.Stdout)
		encoder.SetIndent("", "  ")
		return encoder.Encode(report)
	case "simulate-split":
		if len(args) != 2 {
			return fmt.Errorf("simulate-split requires an ELF file and a flash snapshot")
		}
		report, err := reportSplitOverlay(args[0], args[1])
		if err != nil {
			return err
		}
		encoder := json.NewEncoder(os.Stdout)
		encoder.SetIndent("", "  ")
		return encoder.Encode(report)
	case "build":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		return build(repo)
	case "test":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		filter := ""
		if len(args) > 0 {
			filter = args[0]
		}
		return runTests(repo, filter)
	case "merge":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		out := filepath.Join(repo, "build", "sketch", sketchName+".cpp")
		if len(args) > 0 {
			out = args[0]
		}
		return writeMergedSketch(repo, out)
	case "nrpns":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		out := filepath.Join(repo, "examples", "browser", "nrpn_parameters.js")
		if len(args) > 0 {
			out = args[0]
		}
		return writeNrpnTable(repo, out)
	case "serve":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		listen := "8765"
		if len(args) > 0 {
			listen = args[0]
		}
		return serveExamples(repo, listen, os.Getenv("LINN_NO_BROWSER") == "")
	case "mcp":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		model := "200"
		if len(args) > 0 {
			model = args[0]
		}
		return serveMcp(repo, model, os.Stdin, os.Stdout)
	case "mutate":
		repo, err := repoRoot()
		if err != nil {
			return err
		}
		only := ""
		if len(args) > 0 {
			only = args[0]
		}
		return runMutations(repo, only)
	case "version":
		fmt.Println("linnstrument " + buildName())
		return nil
	case "ports":
		return listPorts()
	case "serialmode":
		return enterSerialMode(port)
	case "midimode":
		return enterMidiMode(port)
	case "probe":
		return probe(port)
	case "led":
		if len(args) != 3 {
			return fmt.Errorf("led needs COL ROW COLOR")
		}
		var v [3]byte
		for i, a := range args {
			n, err := strconv.Atoi(a)
			if err != nil || n < 0 || n > 255 {
				return fmt.Errorf("led: %q is not a byte value", a)
			}
			v[i] = byte(n)
		}
		s, err := openSession(port, sessionAttempts)
		if err != nil {
			return err
		}
		defer s.Close()
		if err := s.LightLed(v[0], v[1], v[2]); err != nil {
			return err
		}
		fmt.Printf("lit column %d row %d with color %d\n", v[0], v[1], v[2])
		return nil
	case "backup":
		file := "linnstrument-backup-" + time.Now().Format("20060102-150405") + ".json"
		if len(args) > 0 {
			file = args[0]
		}
		s, err := openSession(port, sessionAttempts)
		if err != nil {
			return err
		}
		defer s.Close()
		_, err = backup(s, file)
		return err
	case "stage-songs":
		copyPath, err := stageStockSongs(args)
		if err != nil {
			return err
		}
		fmt.Printf("saved to %s\n", copyPath)
		return nil
	case "restore":
		if len(args) != 1 {
			return fmt.Errorf("restore needs the backup FILE")
		}
		b, err := loadBackup(args[0])
		if err != nil {
			return err
		}
		s, err := openSession(port, sessionAttempts)
		if err != nil {
			return err
		}
		defer s.Close()
		if err := restore(s, b); err != nil {
			return fmt.Errorf("restore incomplete; backup remains at %s: %w", args[0], err)
		}
		return nil
	case "flash":
		repo, firmware, err := firmwareArg(args)
		if err != nil {
			return err
		}
		return flash(repo, port, firmware)
	case "update":
		repo, firmware, err := firmwareArg(args)
		if err != nil {
			return err
		}
		return update(repo, port, firmware)
	default:
		flag.Usage()
		return fmt.Errorf("unknown command %q", command)
	}
}

func firmwareArg(args []string) (repo, firmware string, err error) {
	repo, err = repoRoot()
	if err != nil {
		return "", "", err
	}
	firmware = filepath.Join(repo, "build", sketchName+".ino.bin")
	if len(args) > 0 {
		firmware = args[0]
	}
	return repo, firmware, nil
}

func listPorts() error {
	ports, err := enumerator.GetDetailedPortsList()
	if err != nil {
		return err
	}
	for _, p := range ports {
		mark := ""
		if p.IsUSB {
			mark = fmt.Sprintf("  usb %s:%s %s", p.VID, p.PID, p.Product)
			if p.VID == linnVID && p.PID == linnPID {
				mark += "  <- LinnStrument"
			}
		}
		fmt.Printf("%s%s\n", p.Name, mark)
	}
	return nil
}

func probe(port string) error {
	s, err := openSession(port, sessionAttempts)
	if err != nil {
		return err
	}
	defer s.Close()
	settings, err := s.ReadSettings()
	if err != nil {
		return err
	}
	// reading the settings blanks the display, a LED command repaints it
	s.LightLed(0, 0, 0)
	fmt.Printf("LinnStrument on %s answered the handshake\n", s.Name)
	fmt.Printf("settings layout version: %d\n", settings[0])
	fmt.Printf("settings size: %d bytes\n", len(settings))
	return nil
}

type backupSession interface {
	ReadSettings() ([]byte, error)
	ReadProjects() ([][]byte, error)
	ReadStockLibrary() (*StockLibraryBackup, error)
	LightLed(col, row, color byte) error
}

// Length-prefix every field so that changed boundaries or project order alter
// the digest. Created is descriptive metadata and is not restored.
func backupContentDigest(b *Backup) [sha256.Size]byte {
	h := sha256.New()
	h.Write([]byte("linnstrument-backup-v1\x00"))
	var number [4]byte
	writeNumber := func(value uint32) {
		binary.LittleEndian.PutUint32(number[:], value)
		h.Write(number[:])
	}
	writeNumber(uint32(b.SettingsVersion))
	writeNumber(uint32(len(b.Settings)))
	h.Write(b.Settings)
	writeNumber(uint32(len(b.Projects)))
	for _, project := range b.Projects {
		writeNumber(uint32(len(project)))
		h.Write(project)
	}
	if library := b.Dreamsequence; library != nil {
		h.Write([]byte("dreamsequence\x00"))
		writeNumber(uint32(library.Version))
		writeNumber(uint32(len(library.Objects)))
		for _, object := range library.Objects {
			writeNumber(uint32(len(object.ID)))
			h.Write([]byte(object.ID))
			writeNumber(uint32(len(object.Data)))
			h.Write(object.Data)
		}
	}
	var digest [sha256.Size]byte
	copy(digest[:], h.Sum(nil))
	return digest
}

// Validate the whole restore before opening a device or writing any project.
// Settings-only and partial project backups remain supported.
func validateRestoreBackup(b *Backup) error {
	if b == nil || len(b.Settings) == 0 || len(b.Settings) > maxSerialPayload ||
		b.SettingsVersion < 1 || b.SettingsVersion > 255 || int(b.Settings[0]) != b.SettingsVersion {
		return fmt.Errorf("backup settings are empty, oversized, or have an unsupported layout")
	}
	if len(b.Projects) > serialProjectCount {
		return fmt.Errorf("backup has %d projects, maximum is %d", len(b.Projects), serialProjectCount)
	}
	if len(b.Projects) > 0 && b.SettingsVersion < 9 {
		return fmt.Errorf("settings layout %d does not support project restore", b.SettingsVersion)
	}
	total := int64(len(b.Settings))
	projectSize := 0
	for i, project := range b.Projects {
		if i == 0 {
			projectSize = len(project)
		}
		if len(project) == 0 || len(project) > maxSerialPayload {
			return fmt.Errorf("backup project %d has invalid size %d", i+1, len(project))
		}
		if len(project) != projectSize {
			return fmt.Errorf("backup project %d has size %d, expected %d", i+1, len(project), projectSize)
		}
		total += int64(len(project))
		if total > maxSerialPayload {
			return fmt.Errorf("backup project sizes exceed the supported flash capacity")
		}
	}
	if b.Dreamsequence != nil {
		if b.ChecksumSHA256 == "" {
			return fmt.Errorf("Dreamsequence backup is missing its archive checksum")
		}
		if err := validateStockLibraryBackup(b.Dreamsequence); err != nil {
			return err
		}
	}
	if b.ChecksumSHA256 != "" {
		expected, err := hex.DecodeString(b.ChecksumSHA256)
		actual := backupContentDigest(b)
		if err != nil || len(expected) != sha256.Size || !bytes.Equal(expected, actual[:]) {
			return fmt.Errorf("backup content checksum mismatch")
		}
	}
	return nil
}

func validateCompleteBackup(b *Backup) error {
	if err := validateRestoreBackup(b); err != nil {
		return err
	}
	if b.SettingsVersion < 10 {
		return fmt.Errorf("settings layout %d is older than firmware 2.0", b.SettingsVersion)
	}
	if len(b.Projects) != serialProjectCount {
		return fmt.Errorf("backup has %d projects, expected %d", len(b.Projects), serialProjectCount)
	}
	return nil
}

// The update path must have a complete file on disk before it can erase flash.
func writeBackupAtomic(file string, data []byte) error {
	tmp, err := os.CreateTemp(filepath.Dir(file), ".linnstrument-backup-*")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	n, err := tmp.Write(data)
	if err == nil && n != len(data) {
		err = io.ErrShortWrite
	}
	if err == nil {
		err = tmp.Sync()
	}
	if closeErr := tmp.Close(); err == nil {
		err = closeErr
	}
	if err != nil {
		return err
	}
	if err := os.Rename(tmp.Name(), file); err != nil {
		return err
	}
	written, err := os.ReadFile(file)
	if err != nil {
		return err
	}
	if !bytes.Equal(written, data) {
		return fmt.Errorf("backup readback does not match the saved data")
	}
	return nil
}

func backup(s backupSession, file string) (*Backup, error) {
	settings, err := s.ReadSettings()
	if err != nil {
		return nil, err
	}
	if len(settings) == 0 {
		return nil, fmt.Errorf("instrument returned empty settings")
	}
	b := &Backup{Created: time.Now(), SettingsVersion: int(settings[0]), Settings: settings}
	if b.SettingsVersion < 10 {
		return nil, fmt.Errorf("settings layout %d is older than firmware 2.0, which this tool does not support", b.SettingsVersion)
	}
	fmt.Printf("read settings: layout %d, %d bytes\n", b.SettingsVersion, len(settings))
	if b.Projects, err = s.ReadProjects(); err != nil {
		return nil, err
	}
	if b.Dreamsequence, err = s.ReadStockLibrary(); err != nil {
		return nil, err
	}
	digest := backupContentDigest(b)
	b.ChecksumSHA256 = hex.EncodeToString(digest[:])
	if err := validateCompleteBackup(b); err != nil {
		return nil, err
	}
	s.LightLed(0, 0, 0)
	if len(b.Projects) > 0 {
		fmt.Printf("read %d sequencer projects of %d bytes each\n", len(b.Projects), len(b.Projects[0]))
	}
	data, err := json.MarshalIndent(b, "", "  ")
	if err != nil {
		return nil, err
	}
	if err := writeBackupAtomic(file, data); err != nil {
		return nil, err
	}
	fmt.Printf("saved to %s\n", file)
	return b, nil
}

func loadBackup(file string) (*Backup, error) {
	data, err := os.ReadFile(file)
	if err != nil {
		return nil, err
	}
	var b Backup
	if err := json.Unmarshal(data, &b); err != nil {
		return nil, fmt.Errorf("%s is not a backup file: %w", file, err)
	}
	if err := validateRestoreBackup(&b); err != nil {
		return nil, fmt.Errorf("invalid backup %s: %w", file, err)
	}
	return &b, nil
}

type restoreSession interface {
	RestoreStockLibrary(library *StockLibraryBackup) error
	RestoreProject(version byte, index int, data []byte) error
	RestoreSettings(data []byte) error
}

// A project error does not establish that its layout was incompatible. Stop
// before settings so a disconnect or partial write is not reported as success.
func restore(s restoreSession, b *Backup) error {
	if err := validateRestoreBackup(b); err != nil {
		return fmt.Errorf("invalid backup: %w", err)
	}
	if b.Dreamsequence != nil {
		fmt.Println("restoring Dreamsequence library")
		if err := s.RestoreStockLibrary(b.Dreamsequence); err != nil {
			return fmt.Errorf("native restore incomplete: %w", err)
		}
	}
	for i, p := range b.Projects {
		fmt.Printf("restoring project %d of %d\n", i+1, len(b.Projects))
		if err := s.RestoreProject(byte(b.SettingsVersion), i, p); err != nil {
			return fmt.Errorf("project %d restore failed; remaining projects and settings were not sent: %w", i+1, err)
		}
	}
	fmt.Println("restoring settings")
	if err := s.RestoreSettings(b.Settings); err != nil {
		return err
	}
	fmt.Println("restored; the instrument is leaving serial mode and will show up as a MIDI device")
	return nil
}

func update(repo, port, firmware string) error {
	if err := validateFirmwareFile(firmware); err != nil {
		return err
	}
	s, err := openSession(port, sessionAttempts)
	if err != nil {
		return err
	}
	file := "linnstrument-backup-" + time.Now().Format("20060102-150405") + ".json"
	b, err := backup(s, file)
	s.Close()
	if err != nil {
		return err
	}
	if b.Dreamsequence != nil {
		if err := verifyStockLibraryFirmware(firmware); err != nil {
			return fmt.Errorf("update stopped before flashing; backup saved to %s: %w", file, err)
		}
	}
	if err := flash(repo, port, firmware); err != nil {
		return fmt.Errorf("flash failed, the backup remains at %s: %w", file, err)
	}
	// after a flash the firmware boots into serial mode and waits for exactly this
	s, err = openSession(port, 10)
	if err != nil {
		return fmt.Errorf("no contact after flashing, restore by hand with: go run ./tools/linnstrument restore %s (%w)", file, err)
	}
	defer s.Close()
	if err := restore(s, b); err != nil {
		return fmt.Errorf("restore incomplete; backup remains at %s: %w", file, err)
	}
	return nil
}

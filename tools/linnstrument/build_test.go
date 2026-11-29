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

package main

import (
	"debug/elf"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

func TestCheckImageCommandRejectsInvalidFirmware(t *testing.T) {
	file := filepath.Join(t.TempDir(), "firmware.bin")
	if err := os.WriteFile(file, nil, 0o600); err != nil {
		t.Fatal(err)
	}
	for _, tc := range []struct {
		name string
		size int64
		ok   bool
	}{
		{"empty", 0, false},
		{"first bank", dueFirstFlashBank, true},
		{"over first bank", dueFirstFlashBank + 1, false},
	} {
		t.Run(tc.name, func(t *testing.T) {
			if err := os.Truncate(file, tc.size); err != nil {
				t.Fatal(err)
			}
			err := dispatch("unused", "check-image", []string{file})
			if (err == nil) != tc.ok {
				t.Fatalf("size %d: %v", tc.size, err)
			}
		})
	}
	for _, args := range [][]string{nil, {file, file}, {filepath.Dir(file)}, {file + ".missing"}} {
		if err := dispatch("unused", "check-image", args); err == nil {
			t.Fatalf("accepted invalid arguments %v", args)
		}
	}
}

func TestStaticRAMIncludesRelocatedDataAndAlignment(t *testing.T) {
	sections := []elf.SectionHeader{
		{Name: ".text", Addr: 0x80000, Size: 159044, Flags: elf.SHF_ALLOC},
		{Name: ".relocate", Addr: dueRAMBase, Size: 5412, Flags: elf.SHF_ALLOC},
		{Name: ".bss", Addr: dueRAMBase + 5416, Size: 80896, Flags: elf.SHF_ALLOC},
		{Name: ".debug_info", Addr: dueRAMBase, Size: 200000},
	}
	got, err := staticRAMSections(sections)
	if err != nil || got != 86312 {
		t.Fatalf("RAM use = %d, %v; want 86312 including alignment", got, err)
	}
}

func TestStaticRAMRejectsMissingOrOutOfBoundsSections(t *testing.T) {
	if _, err := staticRAMSections(nil); err == nil {
		t.Error("missing SRAM sections accepted")
	}
	sections := []elf.SectionHeader{{Name: ".bss", Addr: dueRAMBase + dueSRAM - 2, Size: 4, Flags: elf.SHF_ALLOC}}
	if _, err := staticRAMSections(sections); err == nil {
		t.Error("section crossing SRAM end accepted")
	}
}

func TestNameFirmwareRejectsProtectedFlashOverlap(t *testing.T) {
	repo := t.TempDir()
	sketch := []byte("const char* OSVersion = \"240.\";\nconst char* OSVersionBuild = \".075\";\n")
	if err := os.WriteFile(filepath.Join(repo, sketchName+".ino"), sketch, 0o644); err != nil {
		t.Fatal(err)
	}
	dir := filepath.Join(repo, "build")
	if err := os.Mkdir(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	image := filepath.Join(dir, sketchName+".ino.bin")
	if err := os.WriteFile(image, make([]byte, dueFirstFlashBank+1), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := nameFirmware(repo); err == nil || !strings.Contains(err.Error(), "protected settings") {
		t.Fatalf("oversized image: got %v", err)
	}
	if matches, _ := filepath.Glob(filepath.Join(dir, sketchName+"-*.bin")); len(matches) != 0 {
		t.Fatalf("oversized image was named: %v", matches)
	}
	if err := os.WriteFile(image, make([]byte, dueFirstFlashBank), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := nameFirmware(repo); err != nil {
		t.Fatalf("first-bank boundary rejected: %v", err)
	}
	if matches, _ := filepath.Glob(filepath.Join(dir, sketchName+"-*.bin")); len(matches) != 1 {
		t.Fatalf("boundary image not named: %v", matches)
	}
}

func TestRejectedBuildPreservesPreviousNamedFirmware(t *testing.T) {
	repo := t.TempDir()
	if err := os.WriteFile(filepath.Join(repo, sketchName+".ino"), []byte("const char* OSVersion = \"240.\";\nconst char* OSVersionBuild = \".075\";\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	dir := filepath.Join(repo, "build")
	if err := os.Mkdir(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	previous := filepath.Join(dir, sketchName+"-previous.bin")
	if err := os.WriteFile(previous, []byte("previous"), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(dir, sketchName+".ino.bin"), make([]byte, dueFirstFlashBank+1), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := nameFirmware(repo); err == nil {
		t.Fatal("oversized image accepted")
	}
	got, err := os.ReadFile(previous)
	if err != nil || string(got) != "previous" {
		t.Fatalf("previous firmware lost or changed: %q, %v", got, err)
	}
}

func TestFirmwareVersionIsWhatTheScreenShows(t *testing.T) {
	for sketch, want := range map[string]string{
		"const char* OSVersion = \"240.\";\nconst char* OSVersionBuild = \".075\";\n": "240.075",
		"const char* OSVersion = \"234\";\nconst char* OSVersionBuild = \".074\";\n":  "234.074",
	} {
		if got, err := firmwareVersion(sketch); err != nil || got != want {
			t.Errorf("%q gives %q, %v; want %q", sketch, got, err, want)
		}
	}
	if _, err := firmwareVersion("no version here"); err == nil {
		t.Error("a sketch without a version gives no error")
	}
}

func TestFirmwareNameCarriesTheCommitAndLocalChanges(t *testing.T) {
	repo := t.TempDir()
	sketch := filepath.Join(repo, sketchName+".ino")
	os.WriteFile(sketch, []byte("const char* OSVersion = \"240.\";\nconst char* OSVersionBuild = \".075\";\n"), 0o644)
	git := func(args ...string) string {
		out, err := exec.Command("git", append([]string{"-C", repo, "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false"}, args...)...).Output()
		if err != nil {
			t.Fatalf("git %v: %v", args, err)
		}
		return strings.TrimSpace(string(out))
	}
	git("init", "-q")
	git("add", ".")
	git("commit", "-q", "-m", "sketch")
	commit := git("rev-parse", "--short=7", "HEAD")
	if got, _ := firmwareName(repo); got != "240.075-"+commit {
		t.Errorf("clean checkout is named %q", got)
	}
	untracked := filepath.Join(repo, "ls_new.ino")
	if err := os.WriteFile(untracked, []byte("void newFeature() {}\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if got, _ := firmwareName(repo); got != "240.075-"+commit+"-modified" {
		t.Errorf("untracked sketch file is named %q", got)
	}
	if err := os.Remove(untracked); err != nil {
		t.Fatal(err)
	}
	if err := os.MkdirAll(filepath.Join(repo, "libraries", "example"), 0o755); err != nil {
		t.Fatal(err)
	}
	library := filepath.Join(repo, "libraries", "example", "example.cpp")
	if err := os.WriteFile(library, []byte("void helper() {}\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if got, _ := firmwareName(repo); got != "240.075-"+commit+"-modified" {
		t.Errorf("untracked library file is named %q", got)
	}
	if err := os.Remove(library); err != nil {
		t.Fatal(err)
	}
	os.WriteFile(sketch, []byte("const char* OSVersion = \"240.\";\nconst char* OSVersionBuild = \".076\";\n"), 0o644)
	if got, _ := firmwareName(repo); got != "240.076-"+commit+"-modified" {
		t.Errorf("changed sketch is named %q", got)
	}
}

func TestFirmwareNameDoesNotInheritParentCheckout(t *testing.T) {
	parent := t.TempDir()
	git := func(args ...string) {
		out, err := exec.Command("git", append([]string{"-C", parent, "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false"}, args...)...).CombinedOutput()
		if err != nil {
			t.Fatalf("git %v: %v: %s", args, err, out)
		}
	}
	git("init", "-q")
	if err := os.WriteFile(filepath.Join(parent, ".gitignore"), []byte("build/\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	git("add", ".gitignore")
	git("commit", "-q", "-m", "parent")
	copyDir := filepath.Join(parent, "build", sketchName)
	if err := os.MkdirAll(copyDir, 0o755); err != nil {
		t.Fatal(err)
	}
	sketch := "const char* OSVersion = \"240.\";\nconst char* OSVersionBuild = \".075\";\nvoid localChange() {}\n"
	if err := os.WriteFile(filepath.Join(copyDir, sketchName+".ino"), []byte(sketch), 0o644); err != nil {
		t.Fatal(err)
	}
	if got, err := firmwareName(copyDir); err != nil || got != "240.075-unknown" {
		t.Fatalf("copied sketch should not claim the parent commit: %q, %v", got, err)
	}
}

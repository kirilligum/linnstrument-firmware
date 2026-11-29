// Copyright 2026 Roger Linn Design. Apache-2.0.
package main

import (
	"bytes"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"hash/crc32"
	"os"
	"path/filepath"
	"strconv"
)

const stockLibraryProtocol = "DSB-LDSQ-LIB\x01"
const stockLibraryVersion = 1
const stockSongSlots = 4
const stockGlobalsPreferencesBytes = 14
const stockGlobalsMaskBytes = 4 + 9*8*3
const stockObjectMaxBytes = 65535

var stockObjectIDs = [...]string{"slot-1", "slot-2", "slot-3", "slot-4", "template", "globals"}

type StockLibraryBackup struct {
	Version int                 `json:"version"`
	Objects []StockBackupObject `json:"objects"`
}

type StockBackupObject struct {
	ID     string `json:"id"`
	Length int    `json:"length"`
	CRC32  uint32 `json:"crc32"`
	Data   []byte `json:"data"`
}

func stockBackupLengthValid(index int, length int) bool {
	if index == len(stockObjectIDs)-1 {
		return length == stockGlobalsPreferencesBytes || length == stockGlobalsPreferencesBytes+stockGlobalsMaskBytes
	}
	return length >= 0 && length <= stockObjectMaxBytes
}

func validateStockLibraryBackup(library *StockLibraryBackup) error {
	if library.Version != stockLibraryVersion || len(library.Objects) != len(stockObjectIDs) {
		return fmt.Errorf("Dreamsequence library has an unsupported version or object count")
	}
	for index, object := range library.Objects {
		id := stockObjectIDs[index]
		if object.ID != id || !stockBackupLengthValid(index, object.Length) || object.Length != len(object.Data) {
			return fmt.Errorf("Dreamsequence library object %s has an invalid identity or length", id)
		}
		if crc32.ChecksumIEEE(object.Data) != object.CRC32 {
			return fmt.Errorf("Dreamsequence library object %s checksum mismatch", id)
		}
	}
	return nil
}

// Probing an ordinary firmware with an unknown command resets its parser.
// Both firmware versions then process the countdown and return to command mode.
func (s *Session) stockLibrarySupported() (bool, error) {
	if err := s.write(append([]byte{'d'}, countdownCode...)); err != nil {
		return false, err
	}
	lead, err := s.readExact(1)
	if err != nil {
		return false, fmt.Errorf("Dreamsequence library probe: %w", err)
	}
	if lead[0] == goCode[0] {
		return false, s.expect(goCode[1:], "ordinary firmware probe")
	}
	if lead[0] != stockLibraryProtocol[0] {
		return false, fmt.Errorf("invalid Dreamsequence library probe reply")
	}
	if err := s.expect([]byte(stockLibraryProtocol[1:]), "Dreamsequence library version"); err != nil {
		return false, err
	}
	return true, s.expect(goCode, "Dreamsequence library probe countdown")
}

func (s *Session) ReadStockLibrary() (*StockLibraryBackup, error) {
	supported, err := s.stockLibrarySupported()
	if err != nil || !supported {
		return nil, err
	}
	return s.readStockLibrary()
}

func (s *Session) readStockLibrary() (*StockLibraryBackup, error) {
	library := &StockLibraryBackup{Version: stockLibraryVersion}
	for index, id := range stockObjectIDs {
		data, err := s.readStockObject(index)
		if err != nil {
			return nil, fmt.Errorf("Dreamsequence library object %s: %w", id, err)
		}
		library.Objects = append(library.Objects, StockBackupObject{
			ID: id, Length: len(data), CRC32: crc32.ChecksumIEEE(data), Data: data,
		})
	}
	return library, nil
}

func (s *Session) RestoreStockLibrary(library *StockLibraryBackup) error {
	supported, err := s.stockLibrarySupported()
	if err != nil {
		return err
	}
	if !supported {
		return fmt.Errorf("this firmware does not support native Dreamsequence restore")
	}
	for index, object := range library.Objects {
		if err := s.restoreStockObject(index, object.Data); err != nil {
			return fmt.Errorf("Dreamsequence library object %s: %w", object.ID, err)
		}
		fmt.Printf("restored Dreamsequence %s\n", object.ID)
	}
	verified, err := s.readStockLibrary()
	if err != nil {
		return fmt.Errorf("verify native restore: %w", err)
	}
	for index, object := range library.Objects {
		if !bytes.Equal(verified.Objects[index].Data, object.Data) {
			return fmt.Errorf("Dreamsequence library object %s changed during restore", object.ID)
		}
	}
	return nil
}

func (s *Session) restoreStockObject(index int, data []byte) error {
	header := []byte{'U', byte(index), 0, 0, 0, 0}
	binary.LittleEndian.PutUint32(header[2:], uint32(len(data)))
	if err := s.write(header); err != nil {
		return err
	}
	if err := s.stockRestoreReply(); err != nil {
		return fmt.Errorf("start transfer: %w", err)
	}
	if err := s.sendBatches(data); err != nil {
		return err
	}
	return s.stockRestoreReply()
}

func (s *Session) stockRestoreReply() error {
	reply, err := s.readExact(len(ackCode))
	if err != nil {
		return err
	}
	switch string(reply) {
	case "ACK\n":
		return nil
	case "INV\n":
		return fmt.Errorf("instrument rejected the native object")
	case "VER\n":
		return fmt.Errorf("instrument rejected the native object version")
	case "ERR\n":
		return fmt.Errorf("instrument could not commit the native object")
	default:
		return fmt.Errorf("unexpected native restore reply %q", reply)
	}
}

func verifyStockLibraryFirmware(path string) error {
	image, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	if !bytes.Contains(image, []byte(stockLibraryProtocol)) {
		return fmt.Errorf("firmware image does not advertise native Dreamsequence restore")
	}
	return nil
}

func (s *Session) readStockObject(index int) ([]byte, error) {
	if err := s.write([]byte{'B', byte(index)}); err != nil {
		return nil, err
	}
	size, err := s.readInt32()
	if err != nil {
		return nil, err
	}
	if !stockBackupLengthValid(index, int(size)) {
		return nil, fmt.Errorf("unavailable or invalid size %d", size)
	}
	var data []byte
	if size != 0 {
		data, err = s.receiveBatches(int(size))
		if err != nil {
			return nil, err
		}
	}
	return data, s.expect(ackCode, "Dreamsequence object end")
}

// stageStockSongs writes a separate complete archive for the existing restore command.
func stageStockSongs(args []string) (string, error) {
	if len(args) < 3 || len(args) > 1+2*stockSongSlots || len(args)%2 != 1 {
		return "", fmt.Errorf("stage-songs requires BACKUP SLOT FILE [SLOT FILE ...]")
	}
	archive, err := loadBackup(args[0])
	if err != nil {
		return "", err
	}
	if err := validateCompleteBackup(archive); err != nil {
		return "", err
	}
	if archive.Dreamsequence == nil {
		return "", fmt.Errorf("the backup has no Dreamsequence library")
	}
	for i := 1; i < len(args); i += 2 {
		slot, err := strconv.Atoi(args[i])
		if err != nil || slot < 1 || slot > stockSongSlots {
			return "", fmt.Errorf("invalid song slot %q, expected 1 to %d", args[i], stockSongSlots)
		}
		object := &archive.Dreamsequence.Objects[slot-1]
		if object.Length != 0 {
			return "", fmt.Errorf("Dreamsequence slot %d is already occupied", slot)
		}
		data, err := os.ReadFile(args[i+1])
		if err != nil {
			return "", err
		}
		// The firmware checks song content. Here check only the LDSQ v1 envelope.
		if len(data) < 18 || len(data) > stockObjectMaxBytes || string(data[:4]) != "LDSQ" ||
			binary.LittleEndian.Uint16(data[4:6]) != 1 ||
			binary.LittleEndian.Uint32(data[10:14]) != uint32(len(data)) ||
			binary.LittleEndian.Uint32(data[len(data)-4:]) != crc32.ChecksumIEEE(data[:len(data)-4]) {
			return "", fmt.Errorf("%s has an invalid LDSQ song envelope", args[i+1])
		}
		object.Data, object.Length, object.CRC32 = data, len(data), crc32.ChecksumIEEE(data)
	}
	digest := backupContentDigest(archive)
	archive.ChecksumSHA256 = hex.EncodeToString(digest[:])
	data, err := json.MarshalIndent(archive, "", "  ")
	if err != nil {
		return "", err
	}
	file, err := os.CreateTemp(filepath.Dir(args[0]), "linnstrument-with-songs-*.json")
	if err != nil {
		return "", err
	}
	path := file.Name()
	if err = file.Close(); err == nil {
		err = writeBackupAtomic(path, data)
	}
	if err != nil {
		os.Remove(path)
		return "", err
	}
	return path, nil
}

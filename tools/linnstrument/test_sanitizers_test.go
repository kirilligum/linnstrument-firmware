// Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)
// Licensed under the Apache License, Version 2.0.

package main

import (
	"reflect"
	"testing"
)

func TestSanitizerOptionRequiresExplicitSelection(t *testing.T) {
	flags, err := testSanitizerFlags("")
	if err != nil || len(flags) != 0 {
		t.Fatalf("default sanitizer option: %v, %v", flags, err)
	}
	flags, err = testSanitizerFlags("1")
	want := []string{"-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-fno-omit-frame-pointer"}
	if err != nil || !reflect.DeepEqual(flags, want) {
		t.Fatalf("sanitizer option: %v, %v", flags, err)
	}
	if _, err := testSanitizerFlags("true"); err == nil {
		t.Fatal("unrecognized sanitizer option was accepted")
	}
}

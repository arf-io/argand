package main

import (
	"errors"
	"io"
	"os"
	"path/filepath"
	"testing"
)

func TestWriteAtomically(t *testing.T) {
	dir := t.TempDir()
	path := filepath.Join(dir, "frame.cells")
	left := func() []string {
		names, err := filepath.Glob(filepath.Join(dir, "*"))
		if err != nil {
			t.Fatal(err)
		}
		return names
	}

	if err := writeAtomically(path, func(out io.Writer) error {
		_, err := io.WriteString(out, "first\n")
		return err
	}); err != nil {
		t.Fatal(err)
	}
	if got, _ := os.ReadFile(path); string(got) != "first\n" {
		t.Fatalf("a finished dump reads %q", got)
	}
	if names := left(); len(names) != 1 {
		t.Fatalf("a finished dump leaves %v", names)
	}

	// A write that fails after some output keeps the dump that was there and leaves nothing beside it.
	broken := errors.New("composite failed")
	err := writeAtomically(path, func(out io.Writer) error {
		_, _ = io.WriteString(out, "second, cut sho")
		return broken
	})
	if !errors.Is(err, broken) {
		t.Fatalf("the failure is reported as %v", err)
	}
	if got, _ := os.ReadFile(path); string(got) != "first\n" {
		t.Fatalf("a failed dump replaced the previous one: %q", got)
	}
	if names := left(); len(names) != 1 {
		t.Fatalf("a failed dump leaves %v", names)
	}

	// A failed write to a name that did not exist makes no file at all.
	fresh := filepath.Join(dir, "fresh.cells")
	if err := writeAtomically(fresh, func(out io.Writer) error {
		_, _ = io.WriteString(out, "partial")
		return broken
	}); !errors.Is(err, broken) {
		t.Fatalf("the failure is reported as %v", err)
	}
	if _, err := os.Stat(fresh); !os.IsNotExist(err) {
		t.Fatalf("a failed dump made %s: %v", fresh, err)
	}

	// A rename that cannot happen (the name is a directory) is an error, and its temporary file is removed.
	folder := filepath.Join(dir, "folder")
	if err := os.Mkdir(folder, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := writeAtomically(folder, func(out io.Writer) error {
		_, err := io.WriteString(out, "x")
		return err
	}); err == nil {
		t.Fatal("a dump over a directory succeeded")
	}
	if _, err := os.Stat(folder + ".tmp"); !os.IsNotExist(err) {
		t.Fatalf("the temporary file stayed: %v", err)
	}
}

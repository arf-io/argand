package argand

import (
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"testing"
)

var (
	headerComment  = regexp.MustCompile(`(?s)/\*.*?\*/|//[^\n]*`)
	headerFunction = regexp.MustCompile(`\b(argand_[a-z0-9_]+)\s*\(`)
	headerMacro    = regexp.MustCompile(`(?m)^#define\s+(ARGAND_[A-Z0-9_]+)\s+\S`)
	headerEnum     = regexp.MustCompile(`(?s)\benum\b[^{;]*\{(.*?)\}`)
	headerConstant = regexp.MustCompile(`\b(ARGAND_[A-Z0-9_]+)\s*(?:=[^,]*)?(?:,|$)`)
	headerOpaque   = regexp.MustCompile(`typedef\s+struct\s+(Argand\w+)\s+(Argand\w+)\s*;`)
	headerCallback = regexp.MustCompile(`typedef[^;]*\(\s*\*\s*(Argand\w+)\s*\)`)
	headerBody     = regexp.MustCompile(`\}\s*(Argand\w+)\s*;`)
	headerAlias    = regexp.MustCompile(`typedef\s+(?:enum\s+|struct\s+|union\s+)?\w+\s+(Argand\w+)\s*;`)
)

// The installed include directory from the cgo flags the configuration
// command printed.
func installedIncludes(t *testing.T) string {
	t.Helper()
	for _, flag := range strings.Fields(os.Getenv("CGO_CFLAGS")) {
		flag = strings.Trim(flag, `'"`)
		if directory, ok := strings.CutPrefix(flag, "-I"); ok {
			if _, err := os.Stat(filepath.Join(directory, "argand", "abi.h")); err == nil {
				return directory
			}
		}
	}
	t.Fatal("CGO_CFLAGS names no installed Argand include directory")
	return ""
}

// Every function, complete type, enum constant and macro constant declared by
// the installed headers of the linked modules is reachable through NativeAPI.
func TestRawLayerCoversInstalledHeaders(t *testing.T) {
	api, err := NativeAPI()
	mustOK(t, err)
	include := installedIncludes(t)
	headers := api.Headers()
	if len(headers) < 50 {
		t.Fatalf("only %d headers in the raw schema", len(headers))
	}
	var functions, types, constants int
	for _, header := range headers {
		data, err := os.ReadFile(filepath.Join(include, "argand", header))
		mustOK(t, err)
		text := headerComment.ReplaceAllString(string(data), " ")
		for _, match := range headerFunction.FindAllStringSubmatch(text, -1) {
			functions++
			if _, ok := api.functions[match[1]]; !ok {
				t.Errorf("%s: function %s is not reachable", header, match[1])
			}
		}
		for _, match := range headerMacro.FindAllStringSubmatch(text, -1) {
			if strings.HasSuffix(match[1], "_H") {
				continue
			}
			constants++
			if _, ok := api.constants[match[1]]; !ok {
				t.Errorf("%s: macro %s is not reachable", header, match[1])
			}
		}
		for _, body := range headerEnum.FindAllStringSubmatch(text, -1) {
			for _, member := range strings.Split(body[1], ",") {
				match := headerConstant.FindStringSubmatch(strings.TrimSpace(member) + ",")
				if match == nil {
					continue
				}
				constants++
				if _, ok := api.constants[match[1]]; !ok {
					t.Errorf("%s: enum constant %s is not reachable", header, match[1])
				}
			}
		}
		opaque := map[string]bool{}
		for _, match := range headerOpaque.FindAllStringSubmatch(text, -1) {
			opaque[match[2]] = true
		}
		names := map[string]bool{}
		for _, pattern := range []*regexp.Regexp{headerBody, headerAlias} {
			for _, match := range pattern.FindAllStringSubmatch(text, -1) {
				names[match[1]] = true
			}
		}
		for _, match := range headerCallback.FindAllStringSubmatch(text, -1) {
			types++
			if _, ok := api.callbacks[match[1]]; !ok {
				t.Errorf("%s: callback %s has no native proxy", header, match[1])
			}
			delete(names, match[1])
		}
		for name := range names {
			if opaque[name] {
				continue
			}
			types++
			if _, ok := api.types[name]; !ok {
				t.Errorf("%s: type %s has no layout", header, name)
			}
		}
	}
	t.Logf("%d headers: %d functions, %d types, %d constants reachable", len(headers), functions, types, constants)
}

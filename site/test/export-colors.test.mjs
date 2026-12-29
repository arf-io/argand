// The colours an exported TypeScript program sends, by what the environment says: the rule of argand_posix_terminal_probe.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { stripTypeScriptTypes } from "node:module";
import test from "node:test";

const colorModeOf = file => {
  const source = readFileSync(new URL(`../../apps/studio/export/typescript/${file}`, import.meta.url), "utf8");
  const [text] = /^function colorMode\([\s\S]*?\n\}\n/m.exec(source);
  return new Function(`${stripTypeScriptTypes(text)}\nreturn colorMode;`)();
};

for (const file of ["argand_app.ts", "argand_project.ts"]) test(`${file} sends every colour unless something speaks against it`, () => {
  const colorMode = colorModeOf(file);
  const apple = version => ({ TERM: "xterm-256color", TERM_PROGRAM: "Apple_Terminal", TERM_PROGRAM_VERSION: version });
  for (const [env, wanted] of [
    [{ TERM: "xterm-256color" }, "truecolor"], [{ TERM: "xterm" }, "truecolor"], [{ TERM: "tmux-256color" }, "truecolor"],
    [{ TERM: "screen" }, "truecolor"], [{ TERM: "something-new" }, "truecolor"], [{ TERM: "xterm-direct" }, "truecolor"],
    [{}, "mono"], [{ TERM: "dumb", COLORTERM: "truecolor" }, "mono"], [{ TERM: "vt100" }, "mono"], [{ TERM: "xterm-mono" }, "mono"],
    [{ TERM: "linux" }, "sixteen"], [{ TERM: "ansi" }, "sixteen"], [{ TERM: "cygwin" }, "sixteen"], [{ TERM: "xterm-16color" }, "sixteen"],
    [{ TERM: "linux", COLORTERM: "truecolor" }, "truecolor"], [{ TERM: "vt220", COLORTERM: "24bit" }, "truecolor"],
    [apple("455.1"), "indexed"], [apple("466"), "indexed"], [apple("470"), "truecolor"], [apple(""), "truecolor"],
    [{ ...apple("455.1"), TERM: "tmux-256color" }, "truecolor"],
    [{ TERM: "xterm-256color", NO_COLOR: "1" }, "mono"], [{ TERM: "xterm-256color", NO_COLOR: "" }, "truecolor"],
    [{ TERM: "xterm-256color", COLORTERM: "truecolor", ARGAND_COLORS: "256" }, "indexed"],
    [{ TERM: "xterm", NO_COLOR: "1", ARGAND_COLORS: "truecolor" }, "truecolor"], [{ TERM: "xterm", ARGAND_COLORS: "16" }, "sixteen"],
    [{ TERM: "xterm", ARGAND_COLORS: "none" }, "mono"], [{ TERM: "xterm", ARGAND_COLORS: "auto" }, "truecolor"],
    [{ TERM: "xterm", ARGAND_COLORS: "toString" }, "truecolor"],
  ]) assert.equal(colorMode(env), wanted, JSON.stringify(env));
});

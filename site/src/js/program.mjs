// A screen as the code that draws it: the scene document, and a whole program around it in each language.
//
// The documentation's component pages show these and run the document itself (argand-play, as WebAssembly), so what is on
// the page is what the code draws. The site's tests run the programs and compare their cells with the page's.

// JSON a person can read: a value stays on one line where it fits, and otherwise its members stand under one another.
export function pretty(value, width = 96, indent = 0, lead = 0) {
    const flat = flatten(value);
    if (value === null || typeof value !== 'object' || indent + lead + flat.length <= width) return flat;
    const list = Array.isArray(value), pad = ' '.repeat(indent + 2);
    const entries = list ? value.map(v => ['', v]) : Object.entries(value).map(([k, v]) => [`${JSON.stringify(k)}: `, v]);
    if (!entries.length) return list ? '[]' : '{}';
    // Short members share a line; a long one has its own.
    const lines = [];
    let line = '';
    for (const [i, [key, v]] of entries.entries()) {
        const end = i < entries.length - 1 ? ',' : '', one = key + flatten(v) + end;
        if (indent + 2 + one.length > width && typeof v === 'object') {
            if (line) lines.push(line);
            lines.push(key + pretty(v, width, indent + 2, key.length + 1) + end);
            line = '';
        } else if (line && indent + 2 + line.length + 1 + one.length <= width) line += ` ${one}`;
        else { if (line) lines.push(line); line = one; }
    }
    if (line) lines.push(line);
    return `${list ? '[' : '{'}\n${lines.map(l => pad + l).join('\n')}\n${' '.repeat(indent)}${list ? ']' : '}'}`;
}
const flatten = value => (Array.isArray(value) ? `[${value.map(flatten).join(', ')}]`
    : value && typeof value === 'object' ? `{${Object.entries(value).map(([k, v]) => `${JSON.stringify(k)}: ${flatten(v)}`).join(', ')}}`
    : JSON.stringify(value));

// The commands, one after another, each begun on a line of its own.
const commands = (steps, width) => `[\n${steps.map(step => `  ${pretty(step, width, 2)}`).join(',\n')}\n]`;

export const document = ({title, columns, rows, steps}) =>
    `{\n  "title": ${JSON.stringify(title)},\n  "size": [${columns}, ${rows}],\n  "steps": ${commands(steps, 70).replaceAll('\n', '\n  ')}\n}\n`;

// The same commands with the look that a page shows them in, where one is chosen: one command more.
export const withLook = (steps, {glyphs = '', colors = '', made = ''} = {}) => (glyphs || colors
    ? [...steps, {op: 'look', ...(glyphs && {glyphs}), ...(colors && {colors, ...(made && {made})})}] : steps);

const cString = text => text.split('\n').map(line => `    "${line.replaceAll('\\', '\\\\').replaceAll('"', '\\"')}\\n"`).join('\n');
// The C runtime takes in the libraries a screen's commands need, when it is told which.
const LIBRARIES = {GRAPH: ['graph'], SPATIAL: ['model-view', 'backdrop', 'graph-scene', 'layer-view', 'mesh', 'image'], SIMULATION: ['simulation-view']};
const libraries = steps => {
    const ops = new Set(steps.map(s => s.op)), text = JSON.stringify(steps);
    return Object.entries(LIBRARIES).filter(([, names]) => names.some(n => ops.has(n) || text.includes(`"op":"${n}"`))).map(([name]) => `#define ARGAND_APP_${name}\n`).join('');
};
const words = title => title.replaceAll(/["\\]/g, '');

export const LANGUAGES = [
    {id: 'json', name: 'JSON', file: 'scene.json', colour: 'json', write: document},
    {id: 'c', name: 'C', file: 'main.c', colour: 'c', write: ({title, columns, rows, steps}) => `${libraries(steps)}#define ARGAND_APP_IMPLEMENTATION
#include "argand_app.h"

static const char scene[] =
${cString(commands(steps, 64))};

int main(int argc, char **argv)
{
    return argand_app_main(argc, argv, "${words(title)}", scene, NULL, ${columns}, ${rows}, NULL, NULL);
}
`},
    {id: 'rust', name: 'Rust', file: 'src/main.rs', colour: 'rust', write: ({title, columns, rows, steps}) => `mod argand_app;

use argand::Size;

const SCENE: &str = r##"${commands(steps, 72)}"##;

fn main() -> std::process::ExitCode {
    let size = Size { columns: ${columns}, rows: ${rows} };
    argand_app::App::new("${words(title)}", SCENE, "", size).run()
}
`},
    {id: 'go', name: 'Go', file: 'main.go', colour: 'go', write: ({title, columns, rows, steps}) => `package main

import (
	"os"

	argand "github.com/arf-io/argand/bindings/go"
)

const scene = \`${commands(steps, 72).replaceAll('`', '\\u0060')}\`

func main() {
	app := &App{Title: "${words(title)}", Steps: scene, Size: argand.Size{Columns: ${columns}, Rows: ${rows}}}
	os.Exit(app.Main(os.Args[1:]))
}
`},
    {id: 'python', name: 'Python', file: 'main.py', colour: 'python', write: ({title, columns, rows, steps}) => `import sys

from argand_app import App

SCENE = r"""${commands(steps, 72)}"""

if __name__ == "__main__":
    sys.exit(App("${words(title)}", SCENE, "", ${columns}, ${rows}).main(sys.argv[1:]))
`},
    {id: 'typescript', name: 'TypeScript', file: 'main.ts', colour: 'typescript', write: ({title, columns, rows, steps}) => `import { run } from "./argand_app.ts";

const scene = ${commands(steps, 72)};

process.exitCode = await run({
  title: "${words(title)}", steps: JSON.stringify(scene), live: "", columns: ${columns}, rows: ${rows},
});
`},
];

// A hand-written screen in TypeScript: template literals, + joins and a
// regular expression with quotes in it, read without running it.
import { Scene } from "@arf-io/nocturne-sdk";

const TITLE = "Harbour";
/* '{"op":"label"}' in a comment is not a command. */
const quoted = /"[^"]*'/g;

const scene: Scene = await Scene.create();
scene.command('{"op":"box","id":"page","kind":"column"}');
scene.command('{"op":"label","id":"caption",' +
  '"parent":"page","foreground":"#e8e0d0","text":"tide \u00b7 12 m"}');
scene.command(`{"op":"label","id":"title","parent":"page","foreground":"#e8e0d0","text":"${TITLE}"}`);
const level = process.argv.length;
scene.command(`{"op":"label","id":"level","parent":"page","foreground":"#e8e0d0","tabStop":${level},"text":"at ${`${level}`}%"}`);
scene.command('{"op":"label","id":"spliced","parent":"page","foreground":"#e8e0d0","text":"' + "one two" + '"}');
const ratio = level / 2 / 3;
void quoted;
void ratio;

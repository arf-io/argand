// Literals a reader can get wrong, in TypeScript.
const who: string = "first";
const re = /["'`]/;
const half = 7 / 2; const other = "{\"op\":\"label\",\"id\":\"after-division\"}";
const astral = '{"op":"label","id":"astral","text":"\uD83C\uDF19 \u{1F319} \x41"}';
const lines = `{"op":"label","id":"lines",
"text":"two"}`;
const nested = `{"op":"label","id":"nested","text":"${`a${who}b`}"}`;
const split = '{"op":"label","id":"split","text":"'
  + who + '"}';
const broken = "unterminated
const after = '{"op":"label","id":"after"}';
void re; void half; void other; void astral; void lines; void nested; void split; void broken; void after;

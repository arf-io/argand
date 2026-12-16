//! A hand-written screen in Rust: raw strings, concat!, format! with doubled
//! braces, lifetimes and character literals, all read without compiling it.
use nocturne::Scene;

/* A block comment /* nested */ holding "{\"op\":\"label\"}", which is not a command. */
const PAGE: &str = r##"{"op":"box","id":"page","kind":"column"}"##;
const CAPTION: &str = concat!(
    "{\"op\":\"label\",\"id\":\"caption\",",
    "\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"tide \u{b7} 12 m\"}",
);

struct Holder<'a> {
    name: &'a str,
}

fn send(scene: &mut Scene, json: &str) {
    let _ = scene.command(json);
}

fn main() {
    let mut scene = Scene::new().unwrap();
    let quote = '"';
    let marker = 'x';
    send(&mut scene, PAGE);
    send(&mut scene, CAPTION);
    let title = "Harbour";
    send(&mut scene, &format!("{{\"op\":\"label\",\"id\":\"title\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"{title}\"}}"));
    let level = std::env::args().count();
    send(&mut scene, &format!(r##"{{"op":"label","id":"level","parent":"page","foreground":"#e8e0d0","tabStop":{},"text":"at {level}%"}}"##, level));
    send(&mut scene, "{\"op\":\"label\",\"id\":\"spliced\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"one \
                      two\"}");
    let holder = Holder { name: "x" };
    let _ = (quote, marker, holder.name, b"bytes");
}

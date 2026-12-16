// Literals a reader can get wrong, in Rust.
macro_rules! cmd {
    ($($t:tt)*) => { format!($($t)*) };
}

fn label<'a>(scene: &'a mut Vec<String>, who: &'a str) -> &'a str {
    let byte = b'"';
    let bytes = br"\no escapes";
    scene.push(cmd!("{{\"op\":\"label\",\"id\":\"{}\",\"text\":\"{:?}\"}}", "macro", who));
    scene.push(format!("{{\"op\":\"label\",\"id\":\"{0}\",\"text\":\"{1}{0}\"}}", "indexed", 5));
    scene.push(String::from(r"{""op"":""label""}"));
    scene.push(String::from("{\"op\":\"label\",\"id\":\"esc\",\"text\":\"\x41\u{1F319}\'\"}"));
    let _ = (byte, bytes);
    'outer: loop { break 'outer; }
    who
}

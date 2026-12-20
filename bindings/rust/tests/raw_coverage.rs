//! Every public function, type and constant of the installed headers that
//! this build selected is declared in `raw`.

use argand::{abi_version, ABI_VERSION};
use std::collections::BTreeSet;
use std::fs;

const RAW: &str = concat!(env!("OUT_DIR"), "/raw.rs");

fn strip_comments(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    let mut rest = text;
    while let Some(start) = rest.find("/*") {
        out.push_str(&rest[..start]);
        rest = &rest[start + 2..];
        rest = rest.find("*/").map_or("", |end| &rest[end + 2..]);
    }
    out.push_str(rest);
    out.lines()
        .map(|line| line.split("//").next().unwrap_or(""))
        .collect::<Vec<_>>()
        .join("\n")
}

fn words(text: &str) -> impl Iterator<Item = &str> {
    text.split(|c: char| !(c.is_ascii_alphanumeric() || c == '_'))
        .filter(|word| !word.is_empty())
}

#[test]
fn the_abi_version_is_three() {
    assert_eq!(abi_version(), 3);
    assert_eq!(ABI_VERSION, 3);
    assert_eq!(argand::raw::ARGAND_ABI_VERSION, 3);
}

#[test]
fn raw_declares_every_installed_public_name() {
    let raw = fs::read_to_string(RAW).expect("read generated raw declarations");
    // `UINT32_C` hides ARGAND_ABI_VERSION from bindgen; the crate aliases it.
    let mut declared: BTreeSet<&str> = words(&raw).collect();
    declared.insert("ARGAND_ABI_VERSION");
    let mut missing = Vec::new();
    let mut checked = 0;
    for path in env!("ARGAND_RAW_HEADERS").split(';') {
        let header = strip_comments(&fs::read_to_string(path).expect("read installed header"));
        for word in words(&header) {
            // The kit's headers (feature `kit`) name theirs Ak, ARGAND_KIT_ and argand_kit_.
            // A header's own guard, such as ARGAND_ABI_H, is no name of the API.
            let public = !(word.starts_with("ARGAND_") && word.ends_with("_H"))
                && (word.starts_with("Argand")
                    || word.starts_with("ARGAND_")
                    || word.starts_with("argand_")
                    || word.starts_with("Ak")
                    || word.starts_with("ARGAND_KIT_")
                    || word.starts_with("argand_kit_"))
                && word.len() > 2;
            if public && !declared.contains(word) {
                missing.push(format!("{path}: {word}"));
            }
            checked += usize::from(public);
        }
    }
    assert!(checked > 5000, "only {checked} names examined");
    missing.sort();
    missing.dedup();
    assert!(
        missing.is_empty(),
        "missing from raw:\n{}",
        missing.join("\n")
    );
}

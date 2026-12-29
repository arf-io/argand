//! The text of a program in color, and Markdown, which may still be arriving.

use crate::{bytes, raw, CallError, MountOptions, NativeError, Node, Tree};
use std::ptr;

/// How much text has come, in how many blocks.
pub use raw::ArgandMarkdownView as MarkdownView;

/// A language as far as its colors go: lists of words and marks with spaces
/// between, and pairs of what opens and what closes.
#[derive(Clone, Copy, Debug, Default)]
pub struct CodeLanguage<'a> {
    /// What it is called, in any case: `"c h"`.
    pub names: &'a str,
    pub keywords: &'a str,
    pub types: &'a str,
    pub constants: &'a str,
    /// What begins a comment that ends with its line: `"//"`.
    pub comments: &'a str,
    pub comment_pairs: &'a str,
    /// Pairs around a string of one line, in which a backslash takes the next
    /// character with it.
    pub strings: &'a str,
    /// The same over many lines.
    pub long_strings: &'a str,
    /// Over many lines, and a backslash is only itself.
    pub raw_strings: &'a str,
    /// Marks around one character.
    pub characters: &'a str,
    /// A word right after one of these is a name: `"@"` or `"$"`.
    pub marks: &'a str,
    pub nested_comments: bool,
    pub capital_types: bool,
    /// A string before a colon is a name.
    pub keys: bool,
    pub any_case: bool,
}

impl CodeLanguage<'_> {
    fn native(&self) -> raw::ArgandCodeLanguage {
        raw::ArgandCodeLanguage {
            names: bytes(self.names),
            keywords: bytes(self.keywords),
            types: bytes(self.types),
            constants: bytes(self.constants),
            comments: bytes(self.comments),
            comment_pairs: bytes(self.comment_pairs),
            strings: bytes(self.strings),
            long_strings: bytes(self.long_strings),
            raw_strings: bytes(self.raw_strings),
            characters: bytes(self.characters),
            marks: bytes(self.marks),
            nested_comments: self.nested_comments,
            capital_types: self.capital_types,
            keys: self.keys,
            any_case: self.any_case,
        }
    }
}

/// The colors of code. A color of zeroes is the stock one.
#[derive(Clone, Copy, Debug, Default)]
pub struct CodeStyle {
    pub plain: raw::ArgandRgba,
    pub comment: raw::ArgandRgba,
    pub keyword: raw::ArgandRgba,
    /// Types.
    pub kind: raw::ArgandRgba,
    pub constant: raw::ArgandRgba,
    pub string: raw::ArgandRgba,
    pub number: raw::ArgandRgba,
    pub name: raw::ArgandRgba,
    pub function: raw::ArgandRgba,
    pub background: raw::ArgandRgba,
    pub numbers: raw::ArgandRgba,
    /// `None`: ambiguous characters are one cell wide, emoji two.
    pub width: Option<raw::ArgandWidthPolicy>,
}

impl CodeStyle {
    fn native(&self) -> raw::ArgandCodeStyle {
        raw::ArgandCodeStyle {
            foreground: [
                self.plain,
                self.comment,
                self.keyword,
                self.kind,
                self.constant,
                self.string,
                self.number,
                self.name,
                self.function,
            ],
            background: self.background,
            numbers: self.numbers,
            width: width(self.width),
        }
    }
}

fn width(given: Option<raw::ArgandWidthPolicy>) -> raw::ArgandWidthPolicy {
    given.unwrap_or(raw::ArgandWidthPolicy {
        ambiguous: raw::ARGAND_WIDTH_ONE,
        emoji: raw::ARGAND_WIDTH_TWO,
    })
}

#[derive(Clone, Copy, Debug, Default)]
pub struct CodeOptions<'a> {
    pub text: &'a str,
    /// Empty for plain text. A name that nobody has is refused.
    pub language: &'a str,
    /// Yours, asked before the stock ones.
    pub languages: &'a [CodeLanguage<'a>],
    pub style: Option<&'a CodeStyle>,
    /// A line that is too long goes on in the next row. Otherwise it ends in an
    /// ellipsis.
    pub wrap: bool,
    pub numbers: bool,
    /// Zero is 1.
    pub first_number: u32,
    /// Zero is 4.
    pub tab_stop: u32,
    /// Zero allows 1 MiB.
    pub max_bytes: usize,
}

/// The colors of Markdown. A color of zeroes is the stock one; without a
/// background, what is there stays.
#[derive(Clone, Copy, Debug, Default)]
pub struct MarkdownStyle<'a> {
    pub text: raw::ArgandRgba,
    pub marks: raw::ArgandRgba,
    /// From the largest down.
    pub heading: [raw::ArgandRgba; 6],
    pub strong: raw::ArgandRgba,
    pub emphasis: raw::ArgandRgba,
    pub strike: raw::ArgandRgba,
    pub link: raw::ArgandRgba,
    pub code: raw::ArgandRgba,
    pub code_background: raw::ArgandRgba,
    pub background: raw::ArgandRgba,
    pub blocks: Option<&'a CodeStyle>,
    pub width: Option<raw::ArgandWidthPolicy>,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct MarkdownOptions<'a> {
    pub text: &'a str,
    /// More of it is on its way: what is begun at its end is shown as if it
    /// were finished.
    pub open: bool,
    pub style: Option<&'a MarkdownStyle<'a>>,
    pub languages: &'a [CodeLanguage<'a>],
    /// `- + |` in place of bullets, lines and bars.
    pub ascii: bool,
    pub tab_stop: u32,
    pub max_bytes: usize,
    pub max_depth: u32,
    pub max_columns: u32,
    /// Emphasis as colors alone: nothing bold, slanted, underlined or struck.
    pub plain: bool,
}

fn list<T>(items: &[T]) -> *const T {
    if items.is_empty() {
        ptr::null()
    } else {
        items.as_ptr()
    }
}

fn with_code<R>(options: &CodeOptions<'_>, call: impl FnOnce(&raw::ArgandCodeOptions) -> R) -> R {
    let languages: Vec<_> = options.languages.iter().map(CodeLanguage::native).collect();
    let style = options.style.map(CodeStyle::native);
    call(&raw::ArgandCodeOptions {
        text: bytes(options.text),
        language: bytes(options.language),
        languages: list(&languages),
        language_count: languages.len(),
        style: style.as_ref().map_or(ptr::null(), ptr::from_ref),
        wrap: options.wrap,
        numbers: options.numbers,
        first_number: options.first_number,
        tab_stop: options.tab_stop,
        max_bytes: options.max_bytes,
    })
}

fn with_markdown<R>(
    options: &MarkdownOptions<'_>,
    call: impl FnOnce(&raw::ArgandMarkdownOptions) -> R,
) -> R {
    let languages: Vec<_> = options.languages.iter().map(CodeLanguage::native).collect();
    let blocks = options
        .style
        .and_then(|style| style.blocks)
        .map(CodeStyle::native);
    let style = options.style.map(|style| raw::ArgandMarkdownStyle {
        text: style.text,
        marks: style.marks,
        heading: style.heading,
        strong: style.strong,
        emphasis: style.emphasis,
        strike: style.strike,
        link: style.link,
        code: style.code,
        code_background: style.code_background,
        background: style.background,
        blocks: blocks.as_ref().map_or(ptr::null(), ptr::from_ref),
        width: width(style.width),
    });
    call(&raw::ArgandMarkdownOptions {
        text: bytes(options.text),
        open: options.open,
        style: style.as_ref().map_or(ptr::null(), ptr::from_ref),
        languages: list(&languages),
        language_count: languages.len(),
        ascii: options.ascii,
        tab_stop: options.tab_stop,
        max_bytes: options.max_bytes,
        max_depth: options.max_depth,
        max_columns: options.max_columns,
        plain: options.plain,
    })
}

impl Tree {
    /// Mount the text of a program, in color. Put it into a viewport to scroll it.
    pub fn mount_code(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &CodeOptions<'_>,
    ) -> Result<Node, CallError> {
        with_code(options, |options| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_code_mount(tree, parent, mount, options, out)
            })
        })
    }

    /// Replace the text and how it is shown.
    pub fn configure_code(
        &mut self,
        node: &Node,
        options: &CodeOptions<'_>,
    ) -> Result<(), CallError> {
        with_code(options, |options| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_code_configure(tree, id, options)
            })
        })
    }

    /// Mount Markdown, laid out for the width there is. Put it into a viewport
    /// to scroll it.
    pub fn mount_markdown(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &MarkdownOptions<'_>,
    ) -> Result<Node, CallError> {
        with_markdown(options, |options| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_markdown_mount(tree, parent, mount, options, out)
            })
        })
    }

    /// Replace everything.
    pub fn configure_markdown(
        &mut self,
        node: &Node,
        options: &MarkdownOptions<'_>,
    ) -> Result<(), CallError> {
        with_markdown(options, |options| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_markdown_configure(tree, id, options)
            })
        })
    }

    /// Replace the text. When it begins with the text that is there, only what
    /// is new is read.
    pub fn set_markdown(&mut self, node: &Node, text: &str, open: bool) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_markdown_set(tree, id, bytes(text), open)
        })
    }

    /// Add to the text as it arrives. While it is open it may end within a
    /// character.
    pub fn append_markdown(
        &mut self,
        node: &Node,
        more: &[u8],
        open: bool,
    ) -> Result<(), CallError> {
        let more = raw::ArgandByteView {
            data: more.as_ptr().cast(),
            count: more.len(),
        };
        self.call_with(node, |tree, id| unsafe {
            raw::argand_markdown_append(tree, id, more, open)
        })
    }

    /// How much text has come.
    pub fn markdown(&self, node: &Node) -> Result<MarkdownView, NativeError> {
        let mut out = MarkdownView::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_markdown_view(tree, id, &mut out)
        })?;
        Ok(out)
    }
}

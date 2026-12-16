//! Configurable stock boxes.

use crate::{raw, CallError, MountOptions, Node, Point, Tree};

pub use raw::{ArgandBoxInsets as BoxInsets, ArgandBoxItem as BoxItem};

/// A stock container layout. A zero layout is an intrinsic row aligned to
/// the upper left. The tree copies the layout and its item overrides.
#[derive(Clone, Copy, Debug)]
pub struct BoxLayout<'a> {
    /// `raw::ARGAND_BOX_LAYOUT_ROW`, `ARGAND_BOX_LAYOUT_COLUMN` or `ARGAND_BOX_LAYOUT_STACK`.
    pub kind: raw::ArgandBoxLayoutKind,
    pub padding: BoxInsets,
    /// Cells between adjacent row or column children.
    pub gap: u32,
    pub horizontal: raw::ArgandBoxAlign,
    pub vertical: raw::ArgandBoxAlign,
    /// Applies after the last override.
    pub fallback: BoxItem,
    /// Overrides by direct-child insertion index.
    pub items: &'a [BoxItem],
    /// Moves each placed child; children stay clipped to the content box.
    pub offset: Point,
}

impl Default for BoxLayout<'_> {
    fn default() -> Self {
        Self {
            kind: raw::ARGAND_BOX_LAYOUT_ROW,
            padding: BoxInsets::default(),
            gap: 0,
            horizontal: raw::ARGAND_BOX_START,
            vertical: raw::ARGAND_BOX_START,
            fallback: BoxItem::default(),
            items: &[],
            offset: Point::default(),
        }
    }
}

impl BoxLayout<'_> {
    pub(crate) fn native(&self) -> raw::ArgandBoxLayout {
        raw::ArgandBoxLayout {
            kind: self.kind,
            padding: self.padding,
            gap: self.gap,
            horizontal: self.horizontal,
            vertical: self.vertical,
            fallback: self.fallback,
            items: self.items.as_ptr(),
            item_count: self.items.len(),
            offset: self.offset,
        }
    }
}

impl Tree {
    /// Mount a box with a full layout configuration.
    pub fn mount_box_layout(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        layout: &BoxLayout<'_>,
    ) -> Result<Node, CallError> {
        let native = layout.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_box_layout_mount(tree, parent, mount, &native, out)
        })
    }

    /// Replace the layout of a mounted box.
    pub fn set_box_layout(&mut self, node: &Node, layout: &BoxLayout<'_>) -> Result<(), CallError> {
        let native = layout.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_box_layout_set(tree, id, &native)
        })
    }
}

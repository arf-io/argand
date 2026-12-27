//! Glass over what is on the screen: tinted, frosted, moved aside.

use crate::tree::Kept;
use crate::{raw, CallError, CompositeOptions, MountOptions, Node, PanelOptions, Rgba, Tree};

/// A pane of glass.
#[derive(Clone, Copy, Debug, Default)]
pub struct Glass {
    /// The color of the glass, with the alpha it has.
    pub tint: Rgba,
    /// How far what lies beneath is blurred, in columns, up to
    /// `raw::ARGAND_GLASS_FROST_MAX`. Letters in it are no longer to be read.
    pub frost: f64,
    /// How far what lies beneath is moved, `[columns, rows]`, in parts of a
    /// cell too.
    pub refraction: [f64; 2],
    /// `None` mixes the tint inside the cells, in OKLab, and brings colors into
    /// the gamut by their chroma. `raw::ARGAND_COMPOSITE_METHOD_CHANNELS` keeps
    /// each character as it is.
    pub composite: Option<CompositeOptions>,
}

impl Glass {
    pub(crate) fn native(&self) -> raw::ArgandGlass {
        raw::ArgandGlass {
            tint: self.tint,
            frost: self.frost,
            refraction: raw::ArgandPoint {
                x: self.refraction[0],
                y: self.refraction[1],
            },
            composite: self.composite.unwrap_or_default(),
            as_given: self.composite.is_some(),
        }
    }
}

impl Tree {
    /// Mount a panel of glass. A fill of the panel lies on the glass. It has
    /// at most one direct child.
    pub fn mount_glass_panel(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        panel: PanelOptions<'_>,
        glass: &Glass,
    ) -> Result<Node, CallError> {
        let (mut panel, state, mask) = panel.native(self.failures());
        if let Some(mask) = mask.as_ref() {
            panel.body_mask = mask;
        }
        let native = raw::ArgandGlassPanelOptions {
            panel,
            glass: glass.native(),
        };
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_glass_panel_mount(tree, parent, mount, &native, out)
        })?;
        match state {
            Some(state) => self.keep(&node, Kept::Background, Box::new(state)),
            None => self.unkeep(&node, Kept::Background),
        }
        Ok(node)
    }

    /// Change all of a glass panel, the panel and its glass.
    pub fn set_glass_panel(
        &mut self,
        node: &Node,
        panel: PanelOptions<'_>,
        glass: &Glass,
    ) -> Result<(), CallError> {
        let (mut panel, state, mask) = panel.native(self.failures());
        if let Some(mask) = mask.as_ref() {
            panel.body_mask = mask;
        }
        let native = raw::ArgandGlassPanelOptions {
            panel,
            glass: glass.native(),
        };
        self.call_with(node, |tree, id| unsafe {
            raw::argand_glass_panel_set(tree, id, &native)
        })?;
        match state {
            Some(state) => self.keep(node, Kept::Background, Box::new(state)),
            None => self.unkeep(node, Kept::Background),
        }
        Ok(())
    }
}

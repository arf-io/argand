//! Texts and other small components tied to points of a model view or a graph
//! scene. Available with the `spatial` feature.

use crate::{raw, CallError, MountOptions, NativeError, Node, Tree};

/// How the pins of a node keep out of each other's way: `gap` cells stay free
/// between two of them, and with `crowd` they may cover each other.
pub use raw::ArgandPinsOptions as PinsOptions;

/// What a pin is tied to and how it stands there. `point` is in the space of a
/// model's vertices, with `world` in the world, and of a graph scene in its
/// world; with `node` the pin stands beside that node's card. The highest `rank`
/// has the first choice of a place, `through` shows a pin also where something
/// is in front of its point, and `over` lays its middle on the point.
pub use raw::ArgandPin as Pin;

/// What became of a pin in the last publication: its `ARGAND_PIN_*` state, and
/// when it is shown its cells in the pins node and the side it stands on.
pub use raw::ArgandPinReport as PinReport;

impl Tree {
    /// Mount a node that holds a model view or a graph scene and, over it, pins
    /// that follow points of it.
    pub fn mount_pins(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: PinsOptions,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_pins_mount(tree, parent, mount, &options, out)
        })
    }

    pub fn set_pins(&mut self, node: &Node, options: PinsOptions) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_pins_set(tree, id, &options)
        })
    }

    /// Put a pin in a pins node. What it holds is mounted on the returned node.
    pub fn mount_pin(
        &mut self,
        pins: &Node,
        mount: MountOptions,
        pin: Pin,
    ) -> Result<Node, CallError> {
        self.mount_with(Some(pins), |tree, parent, out| unsafe {
            raw::argand_pin_mount(tree, parent, mount, &pin, out)
        })
    }

    pub fn set_pin(&mut self, node: &Node, pin: Pin) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_pin_set(tree, id, &pin)
        })
    }

    /// What became of a pin in the last publication.
    pub fn pin_report(&self, node: &Node) -> Result<PinReport, NativeError> {
        let mut out = PinReport::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_pin_report(tree, id, &mut out)
        })?;
        Ok(out)
    }
}

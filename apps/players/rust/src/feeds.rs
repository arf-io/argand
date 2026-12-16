//! The feeds this player can run: one module per exhibit, included by path
//! from the exhibit's own directory, and the registry that finds them by id.
use argand::{Scene, SceneError};

/// What an exhibit's feed does. The document is loaded by the player; a feed
/// only registers what the document names and sends more commands.
pub trait Feed {
    /// Runs before the document loads: register callbacks, allocate state.
    fn open(&mut self, _scene: &mut Scene) -> Result<(), SceneError> {
        Ok(())
    }
    /// Runs before every frame with the exhibit's own time, in microseconds.
    fn feed(&mut self, scene: &mut Scene, now_us: u64) -> Result<(), SceneError>;
    /// Runs when the exhibit is closed, before the scene is destroyed.
    fn close(&mut self) {}
}

/// `id => "path to the exhibit's feed.rs"`, one line per exhibit. The file
/// defines `pub fn feed() -> Box<dyn Feed>`.
macro_rules! registry {
    ($($id:ident => $path:literal),* $(,)?) => {
        $( #[path = $path] mod $id; )*

        /// The Rust feed of exhibit `id`, if it has one.
        pub fn find(id: &str) -> Option<Box<dyn Feed>> {
            match id {
                $( stringify!($id) => Some($id::feed()), )*
                _ => None,
            }
        }
    };
}

registry! {
    signal => "../../../exhibits/signal/feed.rs",
}

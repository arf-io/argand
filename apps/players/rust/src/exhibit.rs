//! One exhibit: its scene, its feed, and the per-frame order the Gallery
//! uses (apps/gallery/exhibit.c): feed, advance, render.
use crate::feeds::Feed;
use crate::stage::{Shared, Snapshot};
use argand::{raw, Scene, SceneOptions, Size};
use std::cell::{Cell, RefCell};
use std::rc::Rc;

pub struct Exhibit {
    id: String,
    pub shared: Rc<Shared>,
    feed: Option<Box<dyn Feed>>,
    born: u64,
    started: bool,
    motion: raw::ArgandMotionPolicy,
}

/// The array a document keeps under "steps", as a slice of its own text.
/// The same scan as the Gallery's, so the scene receives the same bytes.
pub fn document_steps(document: &str) -> Option<&str> {
    let bytes = document.as_bytes();
    let at = document.find("\"steps\"")?;
    let start = at + document[at..].find('[')?;
    let mut depth = 0;
    let mut string = false;
    let mut i = start;
    while i < bytes.len() {
        let c = bytes[i];
        if string {
            if c == b'\\' && i + 1 < bytes.len() {
                i += 1;
            } else if c == b'"' {
                string = false;
            }
        } else if c == b'"' {
            string = true;
        } else if c == b'[' || c == b'{' {
            depth += 1;
        } else if c == b']' || c == b'}' {
            depth -= 1;
            if depth == 0 {
                return Some(&document[start..=i]);
            }
        }
        i += 1;
    }
    None
}

impl Exhibit {
    /// Create the scene with every vocabulary, let the feed open, and load
    /// the document's steps as one command.
    pub fn open(
        id: &str,
        document: &str,
        mut feed: Option<Box<dyn Feed>>,
        motion: raw::ArgandMotionPolicy,
        trace: bool,
    ) -> Result<Self, String> {
        let mut scene = Scene::new(SceneOptions::default()).map_err(|e| format!("create: {e}"))?;
        let registered = scene
            .register_stock()
            .and_then(|()| scene.register_graph())
            .and_then(|()| scene.register_spatial())
            .and_then(|()| scene.register_simulation());
        registered.map_err(|e| format!("create: {e}"))?;
        if let Some(feed) = feed.as_mut() {
            if let Err(error) = feed.open(&mut scene) {
                return Err(format!("open: {error}"));
            }
        }
        let loaded = match document_steps(document) {
            Some(steps) => scene.command(steps).is_ok(),
            None => false,
        };
        if !loaded {
            return Err(format!("document: {}", scene.error()));
        }
        Ok(Self {
            id: id.to_owned(),
            shared: Rc::new(Shared {
                scene: RefCell::new(scene),
                snapshot: RefCell::new(Snapshot::default()),
                quit: Cell::new(false),
                failure: RefCell::new(None),
                trace,
            }),
            feed,
            born: 0,
            started: false,
            motion,
        })
    }

    pub fn failure(&self) -> Option<String> {
        self.shared.failure.borrow().clone()
    }

    fn fail(&self, what: &str, scene: &Scene) {
        let message = format!("{what}: {}", scene.error());
        if self.shared.trace {
            eprintln!("exhibit {}: {message}", self.id);
        }
        *self.shared.failure.borrow_mut() = Some(message);
    }

    /// Run the feed, advance the scene's clock and render it at `size`.
    pub fn advance(&mut self, now: u64, size: Size) {
        if self.shared.failure.borrow().is_some() {
            return;
        }
        if !self.started {
            self.born = now;
            self.started = true;
        }
        let local = now - self.born;
        let mut scene = self.shared.scene.borrow_mut();
        if let Some(feed) = self.feed.as_mut() {
            if let Err(error) = feed.feed(&mut scene, local) {
                if self.shared.trace {
                    eprintln!("exhibit {}: {}", self.id, error.message);
                }
            }
        }
        if scene.advance(local, self.motion).is_err() {
            self.fail("advance", &scene);
            return;
        }
        let size = Size {
            columns: size.columns.max(8),
            rows: size.rows.max(4),
        };
        match scene.render(size) {
            Ok(frame) => self.shared.snapshot.borrow_mut().update(&frame),
            Err(_) => self.fail("render", &scene),
        }
    }
}

impl Drop for Exhibit {
    fn drop(&mut self) {
        if let Some(feed) = self.feed.as_mut() {
            feed.close();
        }
    }
}

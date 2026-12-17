//! Signal Desk: the feed. A feed only ever sends scene commands, so it reads
//! the same in every language: build some JSON, hand it to the scene.
//! This is feed.c, line for line.
use crate::feeds::Feed;
use crate::kit::noise;
use argand::{math, Scene, SceneError};
use std::fmt::Write;

const COLORS: [&str; 6] = [
    "#f0434f", "#c465f5", "#ff8b3d", "#ff5c9e", "#8a5be8", "#f0434f",
];

struct Signal {
    last_feed: u64,
}

pub fn feed() -> Box<dyn Feed> {
    Box::new(Signal { last_feed: 0 })
}

impl Feed for Signal {
    fn feed(&mut self, scene: &mut Scene, now: u64) -> Result<(), SceneError> {
        if self.last_feed != 0 && now.wrapping_sub(self.last_feed) < 16666 { // a frame at 60 a second
            return Ok(());
        }
        self.last_feed = now;
        let t = now as f64 / 1e6;

        // A rolling window of throughput: 72 samples of layered noise.
        let mut wave = String::new();
        for i in 0..72 {
            let x = t * 0.9 + i as f64 * 0.11;
            let y = 6.0
                + 3.2 * noise(x, 0.0, 0.0)
                + 1.6 * noise(x * 3.1, 4.0, 0.0)
                + 0.5 * math::sin(x * 2.0);
            let comma = if i > 0 { "," } else { "" };
            let _ = write!(wave, "{comma}{{\"x\":{i},\"y\":{y:.3}}}");
        }

        let mut bars = String::new();
        for (i, color) in COLORS.iter().enumerate() {
            let y = 2.0 + 7.0 * noise(t * 0.35 + i as f64 * 1.7, i as f64 * 3.3, 0.0);
            let comma = if i > 0 { "," } else { "" };
            let _ = write!(bars, "{comma}{{\"y\":{y:.2},\"color\":\"{color}\"}}");
        }

        let latency = 96.0 + 60.0 * noise(t * 0.5, 9.0, 0.0);
        let load = (35.0 + 55.0 * noise(t * 0.2, 2.0, 0.0)) as i32;
        let digits = (latency * 10.0) as i32;
        scene.command(&format!(
            "[{{\"op\":\"plot\",\"id\":\"wave\",\"data\":[{wave}]}},\
             {{\"op\":\"plot\",\"id\":\"bars\",\"data\":[{bars}]}},\
             {{\"op\":\"digits\",\"id\":\"lat\",\"value\":{digits}}},\
             {{\"op\":\"progress\",\"id\":\"load\",\"value\":{load}}},\
             {{\"op\":\"label\",\"id\":\"hint\",\"text\":\"capacity {load}%   \\u00b7   p50 {latency:.1} ms\"}}]"
        ))
    }
}

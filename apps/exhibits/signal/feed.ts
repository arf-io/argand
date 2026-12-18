/* Signal Desk: the feed. A feed only ever sends scene commands, so it reads
 * the same in every language: build some JSON, hand it to the scene. */
import { fixed, noise, type FeedMath, type FeedScene } from "../../players/typescript/src/kit.js";

export const title = "SIGNAL DESK";
export const line = "A control desk for a network that does not exist. Its wave, bars and big digits all move sixty times a second.";

interface State {
  math: FeedMath;
  lastFeed: bigint;
}

const colors = ["#f0434f", "#c465f5", "#ff8b3d", "#ff5c9e", "#8a5be8", "#f0434f"];

export function open(_scene: FeedScene, math: FeedMath): State {
  return { math, lastFeed: 0n };
}

export function feed(scene: FeedScene, now: bigint, state: State): void {
  if (state.lastFeed && now - state.lastFeed < 16666n) return; // a frame at 60 a second
  state.lastFeed = now;
  const t = Number(now) / 1e6;

  /* A rolling window of throughput: 72 samples of layered noise. */
  let wave = "";
  for (let i = 0; i < 72; ++i) {
    const x = t * 0.9 + i * 0.11;
    const y = 6.0 + 3.2 * noise(x, 0.0, 0.0) + 1.6 * noise(x * 3.1, 4.0, 0.0) + 0.5 * state.math.sin(x * 2.0);
    wave += `${i ? "," : ""}{"x":${i},"y":${fixed(y, 3)}}`;
  }

  let bars = "";
  for (let i = 0; i < 6; ++i)
    bars += `${i ? "," : ""}{"y":${fixed(2.0 + 7.0 * noise(t * 0.35 + i * 1.7, i * 3.3, 0.0), 2)},"color":"${colors[i]}"}`;

  const latency = 96.0 + 60.0 * noise(t * 0.5, 9.0, 0.0);
  const load = Math.trunc(35.0 + 55.0 * noise(t * 0.2, 2.0, 0.0));
  scene.command(
    `[{"op":"plot","id":"wave","data":[${wave}]},` +
    `{"op":"plot","id":"bars","data":[${bars}]},` +
    `{"op":"digits","id":"lat","value":${Math.trunc(latency * 10.0)}},` +
    `{"op":"progress","id":"load","value":${load}},` +
    `{"op":"label","id":"hint","text":"capacity ${load}%   \\u00b7   p50 ${fixed(latency, 1)} ms"}]`);
}

// The animation clock. Each painted frame accrues the wall time since the
// last one, at most one frame budget (200 ms by default), and asks the
// scene to reach that time; wall time beyond the budget is not replayed
// later but counted as time behind. Nothing accrues while the page is
// hidden: the scene resumes where it stopped.
export class Clock {
    constructor({budgetUs = 200000, onTick = () => {}, onMetrics = () => {}} = {}) {
        this.budgetUs = budgetUs; this.onTick = onTick; this.onMetrics = onMetrics;
        this.timeUs = 0; this.playing = false; this.last = 0; this.raf = 0;
        this.window = {start: 0, frames: 0, simulatedUs: 0, behindUs: 0};
        this.hiddenUs = 0;
        this.step = this.step.bind(this);
        document.addEventListener('visibilitychange', () => {
            if (document.hidden) this.hiddenAt = performance.now();
            else if (this.hiddenAt !== undefined) {
                this.hiddenUs += (performance.now() - this.hiddenAt) * 1000;
                this.last = performance.now();
                this.hiddenAt = undefined;
            }
        });
    }
    play() {
        if (this.playing) return;
        this.playing = true;
        this.last = performance.now();
        this.window = {start: this.last, frames: 0, simulatedUs: 0, behindUs: 0};
        this.raf = requestAnimationFrame(this.step);
    }
    pause() { this.playing = false; cancelAnimationFrame(this.raf); }
    step(now) {
        if (!this.playing) return;
        let elapsed = Math.max(0, (now - this.last) * 1000);
        this.last = now;
        const w = this.window;
        if (elapsed > this.budgetUs) { w.behindUs += elapsed - this.budgetUs; elapsed = this.budgetUs; }
        this.timeUs += Math.round(elapsed);
        w.frames++; w.simulatedUs += elapsed;
        const reached = this.onTick(this.timeUs);
        if (typeof reached === 'number') this.timeUs = reached;
        if (now - w.start >= 1000) {
            const seconds = (now - w.start) / 1000;
            this.onMetrics({fps: w.frames / seconds, simulatedPerSecond: w.simulatedUs / 1e6 / seconds,
                            behindPerSecond: w.behindUs / 1e6 / seconds, hiddenSeconds: this.hiddenUs / 1e6});
            this.window = {start: now, frames: 0, simulatedUs: 0, behindUs: 0};
        }
        if (this.playing) this.raf = requestAnimationFrame(this.step);
    }
}

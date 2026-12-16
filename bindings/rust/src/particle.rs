//! Particle emitters with host programs, painted onto cell layers.
//!
//! A time-based emitter samples particles analytically at any time. A stepped
//! emitter runs a fixed-rate simulation whose particles are born, spawned,
//! integrated and settled by program closures, and whose settled particles go
//! into a [`Deposits`] store.

use crate::component::{callback, resolve, CallbackFailures, CallbackPhase};
use crate::shade::MixRules;
use crate::{
    ensure_abi, raw, status, CellLayer, Deposit, DepositShape, DepositTile, Deposits, NativeError,
    Paint, Rgba,
};
use std::cell::RefCell;
use std::ffi::c_void;
use std::ptr::{self, NonNull};
use std::rc::Rc;

pub use raw::{
    ArgandParticleClock as ParticleClock, ArgandParticlePrimitive as ParticlePrimitive,
    ArgandParticleSample as ParticleSample, ArgandParticleState as ParticleState,
    ArgandParticleTrailOptions as ParticleTrail,
};

/// The context of one program callback.
pub struct ParticleContext<'a> {
    native: &'a raw::ArgandParticleContext,
}

impl ParticleContext<'_> {
    pub fn now(&self) -> u64 {
        self.native.now
    }

    /// Stepped emitters: the current step.
    pub fn step(&self) -> u64 {
        self.native.step
    }

    /// Stepped emitters: the particle being emitted, when there is one.
    pub fn state(&self) -> Option<&ParticleState> {
        unsafe { self.native.state.as_ref() }
    }

    /// The options the emitter was made with.
    pub fn options(&self) -> &raw::ArgandParticleEmitterOptions {
        unsafe { &*self.native.options }
    }

    /// The emitter's random draw for a particle and a salt, in `[0, 1)`.
    pub fn random(&self, id: u64, salt: u64) -> Result<f64, NativeError> {
        let mut out = 0.;
        status(unsafe { raw::argand_particle_random(self.native, id, salt, &mut out) })?;
        Ok(out)
    }
}

/// Collects the primitives a program emits.
pub struct ParticleSink<'a> {
    native: *mut raw::ArgandParticleSink,
    lifetime: std::marker::PhantomData<&'a mut raw::ArgandParticleSink>,
}

impl ParticleSink<'_> {
    pub fn add(&mut self, primitive: &ParticlePrimitive) -> Result<(), NativeError> {
        status(unsafe { raw::argand_particle_sink_add(self.native, primitive) })
    }
}

type Ctx<'a, 'b> = &'a ParticleContext<'b>;
type EvaluateFn = dyn FnMut(Ctx<'_, '_>, &mut ParticleSample) -> Result<bool, NativeError>;
type SharedFn = dyn FnMut(Ctx<'_, '_>, &mut ParticleSink<'_>) -> Result<(), NativeError>;
type EmitFn =
    dyn FnMut(Ctx<'_, '_>, &ParticleSample, &mut ParticleSink<'_>) -> Result<(), NativeError>;
type PaintFn = dyn FnMut(
    Ctx<'_, '_>,
    u32,
    &mut CellLayer,
    &raw::ArgandParticleLayerPaint,
) -> Result<(), NativeError>;
type BirthFn = dyn FnMut(u64) -> Option<u64>;
type SpawnFn = dyn FnMut(Ctx<'_, '_>, &mut ParticleState) -> Result<(), NativeError>;
type IntegrateFn = dyn FnMut(Ctx<'_, '_>, &mut ParticleState) -> Result<bool, NativeError>;
type SettleFn = dyn FnMut(
    Ctx<'_, '_>,
    &ParticleState,
    &mut Deposit,
    &mut DepositShape,
) -> Result<bool, NativeError>;
type ReemitFn =
    dyn FnMut(Ctx<'_, '_>, &DepositTile, u64, &mut ParticleState) -> Result<(), NativeError>;
type RandomFn = dyn FnMut(u64, u64, u64) -> f64;

/// A particle program. Every member is optional; a missing one is the stock
/// behavior (a pass-zero point per live particle, with no shared primitives).
#[derive(Default)]
pub struct ParticleProgram {
    evaluate: Option<Box<EvaluateFn>>,
    emit_shared: Option<Box<SharedFn>>,
    emit: Option<Box<EmitFn>>,
    paint: Option<Box<PaintFn>>,
    birth: Option<Box<BirthFn>>,
    spawn: Option<Box<SpawnFn>>,
    integrate: Option<Box<IntegrateFn>>,
    settle: Option<Box<SettleFn>>,
    reemit: Option<Box<ReemitFn>>,
}

impl ParticleProgram {
    pub fn new() -> Self {
        Self::default()
    }

    /// Replace the stock sample of a scheduled, unexpired particle; return
    /// `false` to kill it.
    pub fn evaluate(
        mut self,
        evaluate: impl FnMut(Ctx<'_, '_>, &mut ParticleSample) -> Result<bool, NativeError> + 'static,
    ) -> Self {
        self.evaluate = Some(Box::new(evaluate));
        self
    }

    /// Primitives that belong to the emitter as a whole, before any particle's.
    pub fn emit_shared(
        mut self,
        emit: impl FnMut(Ctx<'_, '_>, &mut ParticleSink<'_>) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.emit_shared = Some(Box::new(emit));
        self
    }

    /// Primitives for one live particle.
    pub fn emit(
        mut self,
        emit: impl FnMut(Ctx<'_, '_>, &ParticleSample, &mut ParticleSink<'_>) -> Result<(), NativeError>
            + 'static,
    ) -> Self {
        self.emit = Some(Box::new(emit));
        self
    }

    /// Direct painting after each pass's primitives: glows, cores, rings.
    pub fn paint(
        mut self,
        paint: impl FnMut(
                Ctx<'_, '_>,
                u32,
                &mut CellLayer,
                &raw::ArgandParticleLayerPaint,
            ) -> Result<(), NativeError>
            + 'static,
    ) -> Self {
        self.paint = Some(Box::new(paint));
        self
    }

    /// Stepped emitters: the birth time of an ordinal, or `None` past the last.
    pub fn birth(mut self, birth: impl FnMut(u64) -> Option<u64> + 'static) -> Self {
        self.birth = Some(Box::new(birth));
        self
    }

    /// Stepped emitters: set up a newly born particle.
    pub fn spawn(
        mut self,
        spawn: impl FnMut(Ctx<'_, '_>, &mut ParticleState) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.spawn = Some(Box::new(spawn));
        self
    }

    /// Stepped emitters: advance a particle one step; return `false` to end it.
    /// Setting `state.settled` hands it to the deposit store.
    pub fn integrate(
        mut self,
        integrate: impl FnMut(Ctx<'_, '_>, &mut ParticleState) -> Result<bool, NativeError> + 'static,
    ) -> Self {
        self.integrate = Some(Box::new(integrate));
        self
    }

    /// Stepped emitters: describe the deposit a settling particle becomes and
    /// the tile it opens; return `false` to refuse it.
    pub fn settle(
        mut self,
        settle: impl FnMut(
                Ctx<'_, '_>,
                &ParticleState,
                &mut Deposit,
                &mut DepositShape,
            ) -> Result<bool, NativeError>
            + 'static,
    ) -> Self {
        self.settle = Some(Box::new(settle));
        self
    }

    /// Stepped emitters: the particle re-emitted from a held tile.
    pub fn reemit(
        mut self,
        reemit: impl FnMut(Ctx<'_, '_>, &DepositTile, u64, &mut ParticleState) -> Result<(), NativeError>
            + 'static,
    ) -> Self {
        self.reemit = Some(Box::new(reemit));
        self
    }
}

/// How a stepped emitter runs.
#[derive(Default)]
pub struct Stepping {
    /// Steps per second; zero is a time-based emitter.
    pub rate: u32,
    /// Positions and velocities snap to multiples of this; zero does not snap.
    pub quantum: f64,
    /// The largest coordinate magnitude a particle may reach.
    pub limit: f64,
    /// The store settled particles go into; the emitter owns it.
    pub deposits: Option<Deposits>,
}

struct State {
    program: ParticleProgram,
    random: Option<Box<RandomFn>>,
    failures: CallbackFailures,
    native_program: raw::ArgandParticleProgram,
}

unsafe fn state<'a>(context: *mut c_void) -> &'a mut State {
    unsafe { &mut *context.cast::<State>() }
}

unsafe extern "C" fn random_trampoline(context: *mut c_void, seed: u64, id: u64, salt: u64) -> f64 {
    let state = unsafe { state(context) };
    let draw = state.random.as_mut().map(|random| {
        std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| random(seed, id, salt)))
    });
    // The draw has no status to report a failure through: a panic yields a
    // value the emitter rejects, which fails the call.
    match draw {
        Some(Ok(value)) => value,
        _ => f64::NAN,
    }
}

/// Run a program closure with the context wrapped, recording failures.
fn run(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    body: impl FnOnce(&mut State, &ParticleContext<'_>) -> Result<(), NativeError>,
) -> raw::ArgandResult {
    let state = unsafe { state(context) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let context = ParticleContext {
            native: unsafe { &*at },
        };
        body(state, &context)
    })
}

unsafe extern "C" fn evaluate_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    sample: *mut raw::ArgandParticleSample,
    alive: *mut bool,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        if let Some(evaluate) = state.program.evaluate.as_mut() {
            unsafe { *alive = evaluate(context, &mut *sample)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn shared_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    sink: *mut raw::ArgandParticleSink,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        if let Some(emit) = state.program.emit_shared.as_mut() {
            emit(
                context,
                &mut ParticleSink {
                    native: sink,
                    lifetime: std::marker::PhantomData,
                },
            )?;
        }
        Ok(())
    })
}

unsafe extern "C" fn emit_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    sample: *const raw::ArgandParticleSample,
    sink: *mut raw::ArgandParticleSink,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        if let Some(emit) = state.program.emit.as_mut() {
            emit(
                context,
                unsafe { &*sample },
                &mut ParticleSink {
                    native: sink,
                    lifetime: std::marker::PhantomData,
                },
            )?;
        }
        Ok(())
    })
}

unsafe extern "C" fn paint_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    pass: u32,
    layer: *mut raw::ArgandCellLayer,
    options: *const raw::ArgandParticleLayerPaint,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        if let Some(paint) = state.program.paint.as_mut() {
            let mut layer = CellLayer::borrowed(layer);
            paint(context, pass, &mut layer, unsafe { &*options })?;
        }
        Ok(())
    })
}

unsafe extern "C" fn birth_trampoline(
    context: *mut c_void,
    ordinal: u64,
    time_us: *mut raw::ArgandTimeUs,
) -> bool {
    let state = unsafe { state(context) };
    let Some(birth) = state.program.birth.as_mut() else {
        return false;
    };
    let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| birth(ordinal)));
    match outcome {
        Ok(Some(time)) => {
            unsafe { *time_us = time };
            true
        }
        Ok(None) => false,
        // A boolean has no status: record the panic and end the births. It
        // resumes once native code has returned.
        Err(payload) => {
            state
                .failures
                .borrow_mut()
                .push(crate::component::CallbackFailure {
                    phase: CallbackPhase::Hook,
                    cause: crate::component::CallbackCause::Panic(
                        crate::component::CallbackPanic::new(payload),
                    ),
                });
            false
        }
    }
}

unsafe extern "C" fn spawn_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    particle: *mut raw::ArgandParticleState,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        match state.program.spawn.as_mut() {
            Some(spawn) => spawn(context, unsafe { &mut *particle }),
            None => Ok(()),
        }
    })
}

unsafe extern "C" fn integrate_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    particle: *mut raw::ArgandParticleState,
    alive: *mut bool,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        if let Some(integrate) = state.program.integrate.as_mut() {
            unsafe { *alive = integrate(context, &mut *particle)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn settle_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    particle: *const raw::ArgandParticleState,
    deposit: *mut raw::ArgandDeposit,
    shape: *mut raw::ArgandDepositShape,
    accept: *mut bool,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        if let Some(settle) = state.program.settle.as_mut() {
            unsafe { *accept = settle(context, &*particle, &mut *deposit, &mut *shape)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn reemit_trampoline(
    context: *mut c_void,
    at: *const raw::ArgandParticleContext,
    tile: *const raw::ArgandDepositTile,
    index: u64,
    particle: *mut raw::ArgandParticleState,
) -> raw::ArgandResult {
    run(context, at, |state, context| {
        match state.program.reemit.as_mut() {
            Some(reemit) => reemit(context, unsafe { &*tile }, index, unsafe { &mut *particle }),
            None => Ok(()),
        }
    })
}

/// Paint settings for a program drawn onto a cell layer. The projector and
/// shader callbacks of the native record stay at their stock.
#[derive(Clone, Debug)]
pub struct LayerPaint {
    /// The cell of local (0, 0).
    pub origin: (f64, f64),
    /// `palette[floor(tone + 0.5) mod count]`.
    pub palette: Vec<Rgba>,
    /// Multiplies every primitive's opacity.
    pub weight: f64,
    /// Passes 0 to `passes - 1` are painted.
    pub passes: u32,
    /// Zero selects 65536.
    pub primitive_limit: u32,
    pub rules: MixRules,
}

impl Default for LayerPaint {
    fn default() -> Self {
        let stock = unsafe { raw::argand_particle_layer_paint_default() };
        Self {
            origin: (stock.origin_x, stock.origin_y),
            palette: Vec::new(),
            weight: stock.weight,
            passes: stock.passes,
            primitive_limit: stock.primitive_limit,
            rules: stock.rules,
        }
    }
}

/// An owned emitter, time-based or stepped.
pub struct ParticleEmitter {
    native: NonNull<raw::ArgandParticleEmitter>,
    state: Box<State>,
    deposits: Option<Deposits>,
}

impl ParticleEmitter {
    /// A time-based emitter from native options (see
    /// `raw::argand_particle_emitter_options_default`). The `random`, `program`
    /// and `stepping` members are set from the typed arguments.
    pub fn new(
        options: raw::ArgandParticleEmitterOptions,
        program: ParticleProgram,
        random: Option<Box<RandomFn>>,
    ) -> Result<Self, NativeError> {
        Self::stepped(options, program, random, Stepping::default())
    }

    /// An emitter with a stepping rule. A nonzero rate runs the simulation
    /// the program's birth, spawn, integrate and settle closures describe.
    pub fn stepped(
        mut options: raw::ArgandParticleEmitterOptions,
        program: ParticleProgram,
        random: Option<Box<RandomFn>>,
        stepping: Stepping,
    ) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut state = Box::new(State {
            program,
            random,
            failures: Rc::new(RefCell::new(Vec::new())),
            native_program: raw::ArgandParticleProgram::default(),
        });
        let user: *mut c_void = ptr::from_mut(&mut *state).cast();
        let p = &state.program;
        state.native_program = raw::ArgandParticleProgram {
            context: user,
            evaluate: p.evaluate.is_some().then_some(evaluate_trampoline as _),
            emit_shared: p.emit_shared.is_some().then_some(shared_trampoline as _),
            emit: p.emit.is_some().then_some(emit_trampoline as _),
            paint: p.paint.is_some().then_some(paint_trampoline as _),
            birth: p.birth.is_some().then_some(birth_trampoline as _),
            spawn: p.spawn.is_some().then_some(spawn_trampoline as _),
            integrate: p.integrate.is_some().then_some(integrate_trampoline as _),
            settle: p.settle.is_some().then_some(settle_trampoline as _),
            reemit: p.reemit.is_some().then_some(reemit_trampoline as _),
        };
        options.program = &state.native_program;
        options.stepping = raw::ArgandParticleStepping {
            rate: stepping.rate,
            quantum: stepping.quantum,
            limit: stepping.limit,
            deposits: stepping
                .deposits
                .as_ref()
                .map_or(ptr::null_mut(), Deposits::raw),
        };
        options.random = raw::ArgandParticleRandom::default();
        if state.random.is_some() {
            options.random = raw::ArgandParticleRandom {
                unit: Some(random_trampoline),
                context: user,
            };
        }
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_particle_emitter_create(ptr::null(), &options, &mut handle) })?;
        Ok(Self {
            native: NonNull::new(handle).expect("successful emitter creation returned no handle"),
            state,
            deposits: stepping.deposits,
        })
    }

    fn raw(&self) -> *mut raw::ArgandParticleEmitter {
        self.native.as_ptr()
    }

    fn finish(&self, result: raw::ArgandResult) -> Result<(), NativeError> {
        resolve(&self.state.failures, result)
    }

    /// The deposit store a stepped emitter settles into.
    pub fn deposits(&self) -> Option<&Deposits> {
        self.deposits.as_ref()
    }

    pub fn deposits_mut(&mut self) -> Option<&mut Deposits> {
        self.deposits.as_mut()
    }

    /// Stepped emitters: run the simulation up to `now`. A panic in a program
    /// closure resumes unwinding here.
    pub fn advance(&mut self, now: u64) -> Result<(), NativeError> {
        let result = unsafe { raw::argand_particle_emitter_advance(self.raw(), now) };
        self.finish(result)
    }

    /// Stepped emitters: the live particles in slot order.
    pub fn states(&self) -> Result<Vec<ParticleState>, NativeError> {
        let mut count = 0;
        let result = unsafe {
            raw::argand_particle_emitter_states(self.raw(), ptr::null_mut(), 0, &mut count)
        };
        self.finish(result)?;
        let mut out = vec![ParticleState::default(); count];
        let result = unsafe {
            raw::argand_particle_emitter_states(self.raw(), out.as_mut_ptr(), count, &mut count)
        };
        self.finish(result)?;
        out.truncate(count);
        Ok(out)
    }

    /// Stepped emitters: where the simulation stands.
    pub fn clock(&self) -> Result<ParticleClock, NativeError> {
        let mut out = ParticleClock::default();
        status(unsafe { raw::argand_particle_emitter_clock(self.raw(), &mut out) })?;
        Ok(out)
    }

    /// Stepped emitters: restore a captured clock and particles.
    pub fn restore(
        &mut self,
        clock: &ParticleClock,
        states: &[ParticleState],
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_particle_emitter_restore(self.raw(), clock, states.as_ptr(), states.len())
        })
    }

    /// Stepped emitters: put a particle in the lowest free slot.
    pub fn insert(&mut self, particle: &ParticleState) -> Result<u32, NativeError> {
        let mut slot = 0;
        status(unsafe { raw::argand_particle_emitter_insert(self.raw(), particle, &mut slot) })?;
        Ok(slot)
    }

    /// Stepped emitters: remove the particle in a slot.
    pub fn remove(&mut self, slot: u32) -> Result<(), NativeError> {
        status(unsafe { raw::argand_particle_emitter_remove(self.raw(), slot) })
    }

    /// Stepped emitters: re-emit `count` particles from the tile in a slot,
    /// each with `velocity` added.
    pub fn reemit(&mut self, slot: u32, count: u32, velocity: [f64; 3]) -> Result<(), NativeError> {
        let result = unsafe {
            raw::argand_particle_emitter_reemit(self.raw(), slot, count, velocity.as_ptr())
        };
        self.finish(result)
    }

    /// The live particles at `now`, in ID order. A panic in a program closure
    /// resumes unwinding here.
    pub fn sample(&self, now: u64) -> Result<Vec<ParticleSample>, NativeError> {
        let mut count = 0;
        let result = unsafe {
            raw::argand_particle_emitter_sample(self.raw(), now, ptr::null_mut(), 0, &mut count)
        };
        self.finish(result)?;
        let mut samples = vec![ParticleSample::default(); count];
        let result = unsafe {
            raw::argand_particle_emitter_sample(
                self.raw(),
                now,
                samples.as_mut_ptr(),
                count,
                &mut count,
            )
        };
        self.finish(result)?;
        samples.truncate(count);
        Ok(samples)
    }

    /// One particle by ID at `now`, and whether it is alive.
    pub fn particle(&self, id: u64, now: u64) -> Result<(bool, ParticleSample), NativeError> {
        let mut alive = false;
        let mut sample = ParticleSample::default();
        let result = unsafe {
            raw::argand_particle_emitter_particle(self.raw(), id, now, &mut alive, &mut sample)
        };
        self.finish(result)?;
        Ok((alive, sample))
    }

    /// The next time the emitter needs painting, or `None` when it is done.
    pub fn deadline(
        &self,
        now: u64,
        motion: raw::ArgandMotionPolicy,
        frame_interval_us: u64,
    ) -> Result<Option<u64>, NativeError> {
        let mut out = raw::ArgandDeadline::default();
        let result = unsafe {
            raw::argand_particle_emitter_deadline(
                self.raw(),
                now,
                motion,
                frame_interval_us,
                &mut out,
            )
        };
        self.finish(result)?;
        Ok(out.scheduled.then_some(out.at))
    }

    /// Paint the emitter's program onto a cell layer, pass by pass.
    pub fn paint_layer(
        &self,
        now: u64,
        layer: &mut CellLayer,
        paint: &LayerPaint,
    ) -> Result<(), NativeError> {
        let mut native = unsafe { raw::argand_particle_layer_paint_default() };
        native.origin_x = paint.origin.0;
        native.origin_y = paint.origin.1;
        native.palette = raw::ArgandPaletteView {
            colors: paint.palette.as_ptr(),
            count: paint.palette.len(),
        };
        native.weight = paint.weight;
        native.passes = paint.passes;
        native.primitive_limit = paint.primitive_limit;
        native.rules = paint.rules;
        let result =
            unsafe { raw::argand_particle_emitter_paint(self.raw(), now, layer.raw(), &native) };
        self.finish(result)
    }

    /// Draw the emitter through a paint context with the stock glyph paint.
    pub fn draw(
        &self,
        paint: &mut Paint<'_>,
        now: u64,
        motion: raw::ArgandMotionPolicy,
    ) -> Result<(), NativeError> {
        let options = unsafe { raw::argand_particle_paint_options_default() };
        let result = unsafe {
            raw::argand_particle_emitter_draw(self.raw(), paint.native, now, motion, &options)
        };
        self.finish(result)
    }
}

impl Drop for ParticleEmitter {
    fn drop(&mut self) {
        // The emitter borrows the store, so it goes first.
        unsafe { raw::argand_particle_emitter_destroy(self.native.as_ptr()) };
    }
}

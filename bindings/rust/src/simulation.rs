//! The simulation view: one stock component holding a simulation scene (mesh,
//! surfaces, flows, sinks, floating bodies, weather emitters, the floor,
//! deposits and a camera) that steps on the tree's clock and draws through a
//! layer raster. Available with the `simulation` feature.

use crate::tree::Kept;
use crate::{native_error, raw, status, CallError, MountOptions, NativeError, Node, Size, Tree};
use std::ptr;

pub use raw::{
    ArgandSimBody as SimBody, ArgandSimCamera as SimCamera, ArgandSimFloor as SimFloor,
    ArgandSimParticle as SimParticle, ArgandSimRate as SimRate, ArgandSimSink as SimSink,
    ArgandSimTriangle as SimTriangle,
};

/// A surface with its angular waves.
#[derive(Clone, Default)]
pub struct SimSurface {
    pub surface: raw::ArgandSimSurface,
    pub waves: Vec<raw::ArgandAngularWave>,
}

/// A flow: stages through which a rate series moves.
#[derive(Clone, Default)]
pub struct SimFlow {
    pub flow: raw::ArgandSimFlow,
    pub stages: Vec<raw::ArgandFlowStage>,
    pub rates: Vec<SimRate>,
}

/// A weather emitter with the surface ids it collides with.
#[derive(Clone, Default)]
pub struct SimEmitter {
    pub emitter: raw::ArgandSimEmitter,
    pub colliders: Vec<u32>,
}

/// A thickness section of a surface and its timed changes.
#[derive(Clone, Default)]
pub struct SimThickness {
    pub thickness: raw::ArgandSimThickness,
    pub changes: Vec<raw::ArgandSimSectionChange>,
}

/// A simulation scene as owned data. The native pointer members of every
/// record are filled in from the typed vectors when the view is mounted,
/// whatever they hold, and the painters, random source, hulls, environment
/// layers and emitter callbacks stay at their stock.
#[derive(Clone, Default)]
pub struct SimulationScene {
    pub options: raw::ArgandSimulationOptions,
    pub triangles: Vec<SimTriangle>,
    pub surfaces: Vec<SimSurface>,
    pub thickness: Vec<SimThickness>,
    pub flows: Vec<SimFlow>,
    pub sinks: Vec<SimSink>,
    pub bodies: Vec<SimBody>,
    pub emitters: Vec<SimEmitter>,
}

/// A mounted simulation: a scene, the layer raster it draws through and the
/// cells it asks for.
#[derive(Clone, Default)]
pub struct SimulationView {
    pub scene: SimulationScene,
    pub raster: raw::ArgandLayerRasterOptions,
    pub preferred: Size,
}

/// Everything a mounted simulation's native options point at.
struct SimulationState {
    scene: SimulationScene,
    surfaces: Vec<raw::ArgandSimSurface>,
    bodies: Vec<raw::ArgandSimBody>,
    thickness: Vec<raw::ArgandSimThickness>,
    flows: Vec<raw::ArgandSimFlow>,
    emitters: Vec<raw::ArgandSimEmitter>,
}

impl SimulationState {
    fn new(scene: SimulationScene) -> Box<Self> {
        let mut state = Box::new(Self {
            scene,
            surfaces: Vec::new(),
            bodies: Vec::new(),
            thickness: Vec::new(),
            flows: Vec::new(),
            emitters: Vec::new(),
        });
        let scene = &state.scene;
        let surfaces = scene
            .surfaces
            .iter()
            .map(|s| raw::ArgandSimSurface {
                waves: s.waves.as_ptr(),
                wave_count: s.waves.len(),
                ..s.surface
            })
            .collect();
        // Hulls stay at their stock value (none), whatever a record holds.
        let bodies = scene
            .bodies
            .iter()
            .map(|b| raw::ArgandSimBody {
                hull: ptr::null(),
                ..*b
            })
            .collect();
        let thickness = scene
            .thickness
            .iter()
            .map(|t| raw::ArgandSimThickness {
                changes: t.changes.as_ptr(),
                change_count: t.changes.len(),
                ..t.thickness
            })
            .collect();
        let flows = scene
            .flows
            .iter()
            .map(|f| raw::ArgandSimFlow {
                stages: f.stages.as_ptr(),
                stage_count: f.stages.len(),
                rates: f.rates.as_ptr(),
                rate_count: f.rates.len(),
                ..f.flow
            })
            .collect();
        let emitters = scene
            .emitters
            .iter()
            .map(|e| raw::ArgandSimEmitter {
                colliders: e.colliders.as_ptr(),
                collider_count: e.colliders.len(),
                paint: None,
                paint_deposit: None,
                spawned: None,
                moved: None,
                contacted: None,
                user: ptr::null_mut(),
                ..e.emitter
            })
            .collect();
        state.surfaces = surfaces;
        state.bodies = bodies;
        state.thickness = thickness;
        state.flows = flows;
        state.emitters = emitters;
        state
    }

    fn native(&self, view: &SimulationView) -> raw::ArgandSimulationViewOptions {
        let mut options = view.scene.options;
        let scene = &self.scene;
        options.environment = ptr::null();
        options.environment_count = 0;
        options.triangles = scene.triangles.as_ptr();
        options.triangle_count = scene.triangles.len();
        options.surfaces = self.surfaces.as_ptr();
        options.surface_count = self.surfaces.len();
        options.thickness = self.thickness.as_ptr();
        options.thickness_count = self.thickness.len();
        options.flows = self.flows.as_ptr();
        options.flow_count = self.flows.len();
        options.sinks = scene.sinks.as_ptr();
        options.sink_count = scene.sinks.len();
        options.bodies = self.bodies.as_ptr();
        options.body_count = self.bodies.len();
        options.emitters = self.emitters.as_ptr();
        options.emitter_count = self.emitters.len();
        options.random = raw::ArgandParticleRandom::default();
        options.painters = raw::ArgandSimPainters::default();
        options.math = raw::ArgandMath {
            user: ptr::null_mut(),
            ..options.math
        };
        raw::ArgandSimulationViewOptions {
            simulation: options,
            raster: view.raster,
            resolve: None,
            resolve_user: ptr::null_mut(),
            preferred: view.preferred,
        }
    }
}

/// A read-only view of a mounted simulation, valid inside
/// [`Tree::with_simulation`].
pub struct SimulationRef<'a> {
    native: &'a raw::ArgandSimulation,
}

impl SimulationRef<'_> {
    fn raw(&self) -> *const raw::ArgandSimulation {
        self.native
    }

    /// The step count and time the simulation has reached.
    pub fn clock(&self) -> Result<(u64, u64), NativeError> {
        let (mut step, mut at) = (0, 0);
        status(unsafe { raw::argand_simulation_clock(self.raw(), &mut step, &mut at) })?;
        Ok((step, at))
    }

    /// The live particles.
    pub fn particles(&self) -> Result<Vec<SimParticle>, NativeError> {
        let mut count = 0;
        status(unsafe {
            raw::argand_simulation_particles(self.raw(), ptr::null_mut(), 0, &mut count)
        })?;
        let mut out = vec![SimParticle::default(); count];
        status(unsafe {
            raw::argand_simulation_particles(self.raw(), out.as_mut_ptr(), count, &mut count)
        })?;
        out.truncate(count);
        Ok(out)
    }

    /// A floating body by id; `ARGAND_RESULT_OUT_OF_RANGE` for an unknown id.
    pub fn body_state(&self, id: u32) -> Result<raw::ArgandFloatSphere, NativeError> {
        let mut out = raw::ArgandFloatSphere::default();
        status(unsafe { raw::argand_simulation_body_state(self.raw(), id, &mut out) })?;
        Ok(out)
    }

    /// The accumulated wetness of the floor.
    pub fn floor_wetness(&self) -> Result<f64, NativeError> {
        let mut out = 0.;
        status(unsafe { raw::argand_simulation_floor_wetness(self.raw(), &mut out) })?;
        Ok(out)
    }

    pub fn triangle_count(&self) -> Result<usize, NativeError> {
        let mut out = 0;
        status(unsafe { raw::argand_simulation_triangle_count(self.raw(), &mut out) })?;
        Ok(out)
    }

    /// Held individual deposits and tiles on one surface.
    pub fn deposit_count(&self, surface: u32) -> Result<(usize, usize), NativeError> {
        let deposits = unsafe { raw::argand_simulation_deposits(self.raw()) };
        if deposits.is_null() {
            return Err(native_error(raw::ARGAND_RESULT_WRONG_PHASE));
        }
        let (mut held, mut tiles) = (0, 0);
        status(unsafe { raw::argand_deposits_count(deposits, surface, &mut held, &mut tiles) })?;
        Ok((held, tiles))
    }

    /// The whole state as bytes, to restore into a simulation of the same scene.
    pub fn capture(&self) -> Result<Vec<u8>, NativeError> {
        let mut size = 0;
        status(unsafe {
            raw::argand_simulation_capture(self.raw(), ptr::null_mut(), 0, &mut size)
        })?;
        let mut bytes = vec![0u8; size];
        status(unsafe {
            raw::argand_simulation_capture(self.raw(), bytes.as_mut_ptr().cast(), size, &mut size)
        })?;
        bytes.truncate(size);
        Ok(bytes)
    }
}

impl Tree {
    /// Mount a simulation view. The tree keeps the scene data for the life of
    /// the node.
    pub fn mount_simulation_view(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        view: SimulationView,
    ) -> Result<Node, CallError> {
        let state = SimulationState::new(view.scene.clone());
        let native = state.native(&view);
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_simulation_view_mount(tree, parent, mount, &native, out)
        })?;
        self.keep(&node, Kept::Content, state);
        Ok(node)
    }

    /// Redefine the simulation now: what persists by id keeps its state.
    pub fn set_simulation_view(
        &mut self,
        node: &Node,
        view: SimulationView,
    ) -> Result<(), CallError> {
        let state = SimulationState::new(view.scene.clone());
        let native = state.native(&view);
        self.call_with(node, |tree, id| unsafe {
            raw::argand_simulation_view_set(tree, id, &native)
        })?;
        self.keep(node, Kept::Content, state);
        Ok(())
    }

    /// Redefine the simulation at a later time, ahead of the clock reaching it.
    pub fn set_simulation_view_at(
        &mut self,
        node: &Node,
        view: SimulationView,
        at_us: u64,
    ) -> Result<(), CallError> {
        let state = SimulationState::new(view.scene.clone());
        let native = state.native(&view);
        self.call_with(node, |tree, id| unsafe {
            raw::argand_simulation_view_set_at(tree, id, &native, at_us)
        })?;
        self.keep(node, Kept::Content, state);
        Ok(())
    }

    /// Run a closure over the mounted simulation's state.
    pub fn with_simulation<R>(
        &mut self,
        node: &Node,
        read: impl FnOnce(&SimulationRef<'_>) -> R,
    ) -> Result<R, NativeError> {
        let mut simulation = ptr::null_mut();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_simulation_view_get(tree.cast_mut(), id, &mut simulation)
        })?;
        let native = unsafe { simulation.as_ref() }
            .ok_or_else(|| native_error(raw::ARGAND_RESULT_STALE_REFERENCE))?;
        Ok(read(&SimulationRef { native }))
    }
}

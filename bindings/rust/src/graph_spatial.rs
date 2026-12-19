//! 3D graph layout: layered, force or radial placement of a graph's nodes in
//! space, deterministic for a seed, with an optional host placement formula.
//! Available with the `spatial` feature.

use crate::component::{callback, resolve, CallbackFailures, CallbackPhase};
use crate::{ensure_abi, native_error, raw, status, NativeError};
use std::cell::RefCell;
use std::ffi::c_void;
use std::ptr;
use std::rc::Rc;

pub use raw::{
    ArgandGraphSpatialEdge as GraphSpatialEdge, ArgandGraphSpatialNode as GraphSpatialNode,
    ArgandGraphSpatialPlacement as GraphSpatialPlacement,
    ArgandGraphSpatialSummary as GraphSpatialSummary,
};

/// A host placement formula, for `raw::ARGAND_GRAPH_SPATIAL_CALLBACK`: it fills
/// one placement per node, in node order, from the graph it is given.
pub type PlaceFn = dyn FnMut(
    &[GraphSpatialNode],
    &[GraphSpatialEdge],
    &mut [GraphSpatialPlacement],
) -> Result<(), NativeError>;

/// How to lay a graph out. `options.place` and `options.place_user` are set
/// from `place`, whatever they hold.
#[derive(Default)]
pub struct GraphSpatialLayout {
    /// `kind` (packed, grid or callback), `mode`, `axis`, `flat`, the
    /// packed and grid parameters, and `max_nodes` and `max_edges` (zero:
    /// 512 and 4096).
    pub options: raw::ArgandGraphSpatialLayoutOptions,
    pub place: Option<Box<PlaceFn>>,
}

struct State {
    place: Box<PlaceFn>,
    failures: CallbackFailures,
}

unsafe extern "C" fn place_trampoline(
    user: *mut c_void,
    data: *const raw::ArgandGraphSpatialData,
    out: *mut raw::ArgandGraphSpatialPlacement,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<State>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let data = unsafe { &*data };
        let nodes = if data.node_count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(data.nodes, data.node_count) }
        };
        let edges = if data.edge_count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(data.edges, data.edge_count) }
        };
        let placements = unsafe { std::slice::from_raw_parts_mut(out, nodes.len()) };
        (state.place)(nodes, edges, placements)
    })
}

/// Lay out a graph and return one placement per node, in node order, with the
/// rank, component and group counts. A panic in a placement formula resumes
/// unwinding here.
pub fn graph_spatial_layout(
    nodes: &[GraphSpatialNode],
    edges: &[GraphSpatialEdge],
    layout: GraphSpatialLayout,
) -> Result<(Vec<GraphSpatialPlacement>, GraphSpatialSummary), NativeError> {
    ensure_abi()?;
    let (set_nodes, set_edges) = (layout.options.max_nodes, layout.options.max_edges);
    let max_nodes = if set_nodes == 0 {
        raw::ARGAND_GRAPH_SPATIAL_MAX_NODES as u32
    } else {
        set_nodes
    };
    let max_edges = if set_edges == 0 {
        raw::ARGAND_GRAPH_SPATIAL_MAX_EDGES as u32
    } else {
        set_edges
    };
    if nodes.len() > max_nodes as usize || edges.len() > max_edges as usize {
        return Err(native_error(raw::ARGAND_RESULT_OUT_OF_RANGE));
    }
    let data = raw::ArgandGraphSpatialData {
        nodes: nodes.as_ptr(),
        node_count: nodes.len(),
        edges: edges.as_ptr(),
        edge_count: edges.len(),
    };
    let failures: CallbackFailures = Rc::new(RefCell::new(Vec::new()));
    let mut options = layout.options;
    let mut state = layout.place.map(|place| {
        Box::new(State {
            place,
            failures: failures.clone(),
        })
    });
    options.place = None;
    options.place_user = ptr::null_mut();
    if let Some(state) = state.as_mut() {
        options.place = Some(place_trampoline);
        options.place_user = ptr::from_mut(&mut **state).cast();
    }
    let mut placements = vec![GraphSpatialPlacement::default(); nodes.len()];
    let mut summary = GraphSpatialSummary::default();
    let result = unsafe {
        raw::argand_graph_spatial_layout(
            ptr::null(),
            &data,
            &options,
            placements.as_mut_ptr(),
            &mut summary,
        )
    };
    resolve(&failures, result)?;
    Ok((placements, summary))
}

/// The cells a card of rows will occupy.
pub fn graph_scene_card_size(
    card: &raw::ArgandGraphSceneCard,
) -> Result<raw::ArgandCellSize, NativeError> {
    let mut out = raw::ArgandCellSize::default();
    status(unsafe { raw::argand_graph_scene_card_size(card, &mut out) })?;
    Ok(out)
}

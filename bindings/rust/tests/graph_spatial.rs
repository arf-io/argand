#![cfg(feature = "spatial")]
//! 3D graph layout, after `tests/consumer/graph_spatial.c`.

use argand::raw;
use argand::{
    graph_spatial_layout, GraphSpatialEdge, GraphSpatialLayout, GraphSpatialNode, NativeError, Vec3,
};

fn node(id: u64) -> GraphSpatialNode {
    GraphSpatialNode {
        id,
        ..Default::default()
    }
}

fn edge(source: u64, target: u64, weight: f64) -> GraphSpatialEdge {
    GraphSpatialEdge {
        source,
        target,
        weight,
    }
}

fn at(placement: &argand::GraphSpatialPlacement) -> (f64, f64, f64) {
    let Vec3 { x, y, z } = placement.position;
    (x, y, z)
}

#[test]
fn a_packed_chain_has_ranks_a_gap_apart_and_flat_and_across_options() {
    let nodes = [node(2), node(1)];
    let edges = [edge(1, 2, 0.)];
    let (placed, summary) =
        graph_spatial_layout(&nodes, &edges, GraphSpatialLayout::default()).unwrap();
    assert_eq!((placed[0].id, placed[1].id), (2, 1));
    assert_eq!(at(&placed[1]), (0., 10., 2.));
    assert_eq!(at(&placed[0]), (0., -10., -2.));
    assert_eq!((placed[1].rank, placed[0].rank), (0, 1));
    assert_eq!(
        (
            summary.ranks,
            summary.components,
            summary.groups,
            summary.cycle_nodes
        ),
        (2, 1, 2, 0)
    );

    let mut across = GraphSpatialLayout::default();
    across.options.axis = raw::ARGAND_GRAPH_SPATIAL_ACROSS;
    let (placed, _) = graph_spatial_layout(&nodes, &edges, across).unwrap();
    assert_eq!(at(&placed[1]), (-10., 0., 2.));
    let mut flat = GraphSpatialLayout::default();
    flat.options.flat = true;
    let (placed, _) = graph_spatial_layout(&nodes, &edges, flat).unwrap();
    assert_eq!((placed[0].position.z, placed[1].position.z), (0., 0.));
}

#[test]
fn cycles_share_a_rank_and_the_force_layout_is_deterministic() {
    let nodes = [node(1), node(2), node(3), node(10)];
    let edges = [
        edge(1, 2, 0.),
        edge(2, 1, 0.),
        edge(2, 3, 0.),
        edge(10, 10, 0.),
    ];
    let (placed, summary) =
        graph_spatial_layout(&nodes, &edges, GraphSpatialLayout::default()).unwrap();
    assert_eq!((placed[0].rank, placed[1].rank, placed[2].rank), (0, 0, 1));
    assert!(placed[0].group == placed[1].group && placed[2].group != placed[0].group);
    assert_eq!((summary.cycle_nodes, summary.components), (3, 2));
    assert!(
        placed[3].component != placed[0].component && placed[3].position.x > placed[2].position.x
    );

    let nodes = [node(1), node(2), node(3), node(12)];
    let edges = [edge(1, 2, 0.), edge(1, 3, 2.), edge(3, 12, 0.)];
    let force = || {
        let mut layout = GraphSpatialLayout::default();
        layout.options.mode = raw::ARGAND_GRAPH_SPATIAL_FORCE;
        layout.options.packed.seed = 77;
        layout
    };
    let (first, _) = graph_spatial_layout(&nodes, &edges, force()).unwrap();
    let (second, _) = graph_spatial_layout(&nodes, &edges, force()).unwrap();
    assert_eq!(first, second);
}

#[test]
fn a_host_formula_places_the_nodes_and_failures_and_limits_are_reported() {
    let nodes = [node(5), node(6)];
    let mut layout = GraphSpatialLayout::default();
    layout.options.kind = raw::ARGAND_GRAPH_SPATIAL_CALLBACK;
    layout.place = Some(Box::new(|nodes, edges, out| {
        assert_eq!((nodes.len(), edges.len()), (2, 0));
        for (index, (node, slot)) in nodes.iter().zip(out.iter_mut()).enumerate() {
            slot.id = node.id;
            slot.position = Vec3 {
                x: index as f64 * 3.,
                y: 1.,
                z: 2.,
            };
        }
        Ok(())
    }));
    let (placed, _) = graph_spatial_layout(&nodes, &[], layout).unwrap();
    assert_eq!(
        (at(&placed[0]), at(&placed[1])),
        ((0., 1., 2.), (3., 1., 2.))
    );

    let mut failing = GraphSpatialLayout::default();
    failing.options.kind = raw::ARGAND_GRAPH_SPATIAL_CALLBACK;
    failing.place = Some(Box::new(|_, _, _| Err(NativeError::from_code(2).unwrap())));
    assert!(graph_spatial_layout(&nodes, &[], failing).is_err());
    let mut panicking = GraphSpatialLayout::default();
    panicking.options.kind = raw::ARGAND_GRAPH_SPATIAL_CALLBACK;
    panicking.place = Some(Box::new(|_, _, _| panic!("place")));
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = graph_spatial_layout(&nodes, &[], panicking);
    }));
    assert_eq!(unwound.unwrap_err().downcast_ref::<&str>(), Some(&"place"));
    let many: Vec<_> = (0..=raw::ARGAND_GRAPH_SPATIAL_MAX_NODES as u64)
        .map(node)
        .collect();
    assert_eq!(
        graph_spatial_layout(&many, &[], GraphSpatialLayout::default())
            .unwrap_err()
            .name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
}

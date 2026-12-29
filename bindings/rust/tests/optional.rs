#[cfg(feature = "graph")]
#[test]
fn graph_can_mount_in_the_safe_tree() {
    use argand::{raw, MountOptions, Size, Tree};
    let mut options = unsafe { raw::argand_graph_view_options_default() };
    assert_eq!(options.preferred.columns, 32);
    assert_eq!(options.width.emoji, raw::ARGAND_WIDTH_TWO);
    let graph_node = raw::ArgandGraphNode {
        id: 1,
        pinned: true,
        position: raw::ArgandPoint { x: 0.5, y: 0.5 },
    };
    options.data.nodes = &graph_node;
    options.data.node_count = 1;
    let mount = MountOptions {
        enabled: true,
        focusable: false,
        hit_testable: true,
    };
    let mut tree = Tree::new().unwrap();
    let graph = unsafe {
        tree.mount_native(None, |tree, parent, out| {
            raw::argand_graph_view_mount(tree, parent, mount, &options, out)
        })
    }
    .unwrap();
    let size = Size {
        columns: 10,
        rows: 4,
    };
    tree.publish(size).unwrap();
    assert!(tree.geometry(&graph).unwrap().placed);
    options.layout.kind = raw::ARGAND_GRAPH_RADIAL;
    unsafe {
        tree.call_native(&graph, |tree, id| {
            raw::argand_graph_view_set(tree, id, &options)
        })
    }
    .unwrap();
    tree.publish(size).unwrap();
    assert!(tree.geometry(&graph).unwrap().placed);

    let node = |id, x| raw::ArgandGraphNode {
        id,
        pinned: true,
        position: raw::ArgandPoint { x, y: 0.5 },
    };
    let nodes = [node(1, 0.0), node(2, 1.0)];
    let edge = raw::ArgandGraphEdge {
        id: 7,
        source: 1,
        target: 2,
        directed: false,
    };
    let name = "calls";
    let mut look = raw::ArgandGraphEdgeLook::default();
    look.edge = 7;
    look.weight = 2.0;
    look.label = raw::ArgandByteView {
        data: name.as_ptr().cast(),
        count: name.len(),
    };
    options.data.nodes = nodes.as_ptr();
    options.data.node_count = nodes.len();
    options.data.edges = &edge;
    options.data.edge_count = 1;
    options.edge_looks = &look;
    options.edge_look_count = 1;
    unsafe {
        tree.call_native(&graph, |tree, id| {
            raw::argand_graph_view_set(tree, id, &options)
        })
    }
    .unwrap();
    tree.publish(Size {
        columns: 21,
        rows: 1,
    })
    .unwrap();
    let frame = tree.frame().unwrap();
    let row: String = (0..21)
        .map(|x| frame.cell(argand::Point { x, y: 0 }).unwrap().glyph)
        .collect();
    assert_eq!(row, "@━━━━━━ calls ━━━━━━@");
    tree.remove(&graph).unwrap();
}

#[cfg(feature = "spatial")]
#[test]
fn spatial_vector_links() {
    use argand::raw;
    let a = raw::ArgandVec3 {
        x: 1.,
        y: 2.,
        z: 3.,
    };
    let b = raw::ArgandVec3 {
        x: 3.,
        y: 2.,
        z: 1.,
    };
    let mut result = 0.;
    assert_eq!(
        unsafe { raw::argand_spatial_vec_dot(a, b, &mut result) },
        raw::ARGAND_RESULT_OK
    );
    assert_eq!(result, 10.);
}

#[cfg(feature = "simulation")]
#[test]
fn simulation_links_with_spatial() {
    use argand::raw;
    let mut sample = std::mem::MaybeUninit::uninit();
    let status = unsafe {
        raw::argand_water_wave_sample(
            std::ptr::null(),
            0,
            raw::ArgandPoint { x: 0., y: 0. },
            0.,
            sample.as_mut_ptr(),
        )
    };
    assert_eq!(status, raw::ARGAND_RESULT_OK);
    let sample = unsafe { sample.assume_init() };
    assert_eq!(sample.height, 0.);
    assert_eq!(sample.normal.y, 1.);
}

#[cfg(feature = "posix-host")]
#[test]
fn posix_host_destroy_links() {
    unsafe { argand::raw::argand_posix_host_destroy(std::ptr::null_mut()) };
}

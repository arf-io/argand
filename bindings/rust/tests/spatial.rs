#![cfg(feature = "spatial")]
//! Mesh colors, translucent layers, 3D lines and points, light, fragment
//! shades, OBJ options and the mounted model view, after
//! `tests/consumer/model_view.c`.

mod common;

use argand::raw;
use argand::{
    rasterize, CompositeOptions, Lines, MeshData, MeshInstance, ModelView, NativeError, Point,
    Points, RasterOptions, Rgba, SpatialFace, SpatialLight, SpatialMesh, SpatialObjOptions,
    SpatialProjection, SpatialVertex, Texture, Tree, Vec3,
};
use argand::{Size, SpatialRaster};
use common::*;
use std::cell::Cell;
use std::rc::Rc;

const WHITE: Rgba = Rgba::opaque(255, 255, 255);

fn vec3(x: f64, y: f64, z: f64) -> Vec3 {
    Vec3 { x, y, z }
}

fn vertex(x: f64, y: f64, z: f64, u: f64, v: f64) -> SpatialVertex {
    SpatialVertex {
        position: vec3(x, y, z),
        uv: raw::ArgandPoint { x: u, y: v },
    }
}

/// A screen-filling quad at view depth `depth`, as two triangles.
fn wall(depth: f64, vertex_colors: Option<&[Rgba]>, face_colors: Option<&[Rgba]>) -> SpatialMesh {
    let vertices = [
        vertex(-9., -9., -depth, 0., 0.),
        vertex(9., -9., -depth, 1., 0.),
        vertex(9., 9., -depth, 1., 1.),
        vertex(-9., 9., -depth, 0., 1.),
    ];
    let faces = [
        SpatialFace {
            indices: [0, 1, 2],
            primitive_id: 10,
        },
        SpatialFace {
            indices: [0, 2, 3],
            primitive_id: 11,
        },
    ];
    SpatialMesh::new(MeshData {
        vertices: &vertices,
        faces: &faces,
        vertex_colors,
        face_colors,
    })
    .unwrap()
}

fn view<'a>(samples: u32) -> RasterOptions<'a> {
    RasterOptions {
        projection: SpatialProjection {
            kind: raw::ARGAND_SPATIAL_PERSPECTIVE,
            half_width: 1.,
            half_height: 1.,
            near_depth: 1.,
            far_depth: 100.,
        },
        samples: Size {
            columns: samples,
            rows: samples,
        },
        background: Rgba::opaque(0, 0, 0),
        ..Default::default()
    }
}

fn at(raster: &SpatialRaster, x: i32, y: i32) -> raw::ArgandSpatialRasterSample {
    raster.sample(Point { x, y }).unwrap()
}

fn instance(mesh: &SpatialMesh, id: u64, tint: Rgba) -> MeshInstance<'_> {
    MeshInstance {
        object_id: id,
        tint,
        ..MeshInstance::new(mesh)
    }
}

fn name(error: NativeError) -> &'static str {
    error.name().unwrap()
}

#[test]
fn mesh_colors_face_vertex_and_obj() {
    let faces = [Rgba::opaque(200, 0, 0), Rgba::opaque(0, 0, 200)];
    let mesh = wall(2., None, Some(&faces));
    assert_eq!(mesh.face_colors().unwrap()[1].blue, 200);
    assert!(mesh.vertex_colors().is_none());
    let raster = rasterize(view(4), &[instance(&mesh, 1, WHITE)]).unwrap();
    // Lower right, then upper left.
    assert_eq!(
        (at(&raster, 3, 3).color.red, at(&raster, 3, 3).primitive_id),
        (200, 10)
    );
    assert_eq!(
        (at(&raster, 0, 0).color.blue, at(&raster, 0, 0).primitive_id),
        (200, 11)
    );
    let half = rasterize(
        view(4),
        &[instance(&mesh, 1, Rgba::new(255, 255, 255, 128))],
    )
    .unwrap();
    let sample = at(&half, 3, 3);
    assert!(sample.covered && sample.color.red > 100 && sample.color.red < 200);

    // Vertex colors interpolate: red on the left edge, blue on the right.
    let corners = [
        Rgba::opaque(255, 0, 0),
        Rgba::opaque(0, 0, 255),
        Rgba::opaque(0, 0, 255),
        Rgba::opaque(255, 0, 0),
    ];
    let mesh = wall(9., Some(&corners), None);
    let raster = rasterize(view(4), &[instance(&mesh, 0, WHITE)]).unwrap();
    let (left, right) = (at(&raster, 0, 2).color, at(&raster, 3, 2).color);
    assert!(left.red > right.red && right.blue > left.blue);
    assert!(u32::from(left.red) + u32::from(left.blue) >= 254);

    let mesh =
        SpatialMesh::from_obj("v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0 0 0.5 1\nf 1 2 3\n", false).unwrap();
    let colors = mesh.vertex_colors().unwrap();
    assert_eq!((colors[0].red, colors[0].green), (255, 0));
    assert_eq!((colors[1].red, colors[1].blue), (255, 255));
    assert_eq!((colors[2].green, colors[2].blue), (128, 255));
    assert_eq!(mesh.vertices().len(), 3);
    assert_eq!(mesh.faces()[0].indices, [0, 1, 2]);
    assert_eq!(
        name(SpatialMesh::from_obj("v 0 0 0 1 0\n", false).err().unwrap()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    assert!(SpatialMesh::from_obj("v 0 0 0 -1 0 0\n", false).is_err());
    let plain = SpatialMesh::from_obj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", false).unwrap();
    assert!(plain.vertex_colors().is_none());
}

#[test]
fn obj_strict_polygons_reject_a_nonplanar_polygon() {
    // A skew quad: planar polygons triangulate, a bent one is cut or rejected.
    let bent = "v 0 0 0\nv 1 0 0\nv 1 1 1\nv 0 1 0\nf 1 2 3 4\n";
    let cut = SpatialMesh::from_obj(bent, false).unwrap();
    assert_eq!(cut.faces().len(), 2);
    assert_eq!(
        name(SpatialMesh::from_obj(bent, true).err().unwrap()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    let flat = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n";
    assert_eq!(SpatialMesh::from_obj(flat, true).unwrap().faces().len(), 2);
}

#[test]
fn obj_number_length_is_a_setting() {
    // 1.25 is four bytes: refused at three, read at four.
    let triangle = "v 1.25 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    assert_eq!(
        name(
            SpatialMesh::from_obj_with(
                triangle,
                SpatialObjOptions {
                    max_number_bytes: 3,
                    ..Default::default()
                }
            )
            .err()
            .unwrap()
        ),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    assert_eq!(
        SpatialMesh::from_obj_with(
            triangle,
            SpatialObjOptions {
                max_number_bytes: 4,
                ..Default::default()
            }
        )
        .unwrap()
        .faces()
        .len(),
        1
    );
}

#[test]
fn obj_face_corners_are_a_setting() {
    // A square of 300 corners along its edges: past the stock 256, read at 300 as 298 triangles.
    let mut text = String::new();
    for i in 0..300 {
        let (side, t) = (i / 75, (i % 75) as f64 / 75.0);
        let (x, y) = match side {
            0 => (t, 0.0),
            1 => (1.0, t),
            2 => (1.0 - t, 1.0),
            _ => (0.0, 1.0 - t),
        };
        text.push_str(&format!("v {x} {y} 0\n"));
    }
    text.push('f');
    for i in 1..=300 {
        text.push_str(&format!(" {i}"));
    }
    text.push('\n');
    assert_eq!(
        name(SpatialMesh::from_obj(&text, false).err().unwrap()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    let options = SpatialObjOptions {
        max_face_vertices: 300,
        ..Default::default()
    };
    assert_eq!(
        SpatialMesh::from_obj_with(&text, options)
            .unwrap()
            .faces()
            .len(),
        298
    );
}

#[test]
fn mesh_data_lengths_are_checked_before_the_native_call() {
    let vertices = [vertex(0., 0., 0., 0., 0.)];
    let short = [WHITE; 0];
    let error = SpatialMesh::new(MeshData {
        vertices: &vertices,
        faces: &[],
        vertex_colors: Some(&short),
        face_colors: None,
    })
    .err()
    .unwrap();
    assert_eq!(name(error), "ARGAND_RESULT_INVALID_ARGUMENT");
}

#[test]
fn translucent_layers_mix_back_to_front_over_the_nearest_opaque() {
    let back = wall(6., None, None);
    let glass = wall(3., None, None);
    let veil = wall(2., None, None);
    let draws = [
        MeshInstance {
            owner: 22,
            ..instance(&glass, 2, Rgba::new(0, 0, 255, 128))
        },
        MeshInstance {
            owner: 11,
            ..instance(&back, 1, Rgba::new(255, 0, 0, 255))
        },
        MeshInstance {
            owner: 33,
            ..instance(&veil, 3, Rgba::new(0, 255, 0, 64))
        },
    ];
    let mut options = view(4);
    options.composite = Some(CompositeOptions {
        space: raw::ARGAND_COLOR_SRGB,
        ..Default::default()
    });
    let raster = rasterize(options, &draws).unwrap();
    let sample = at(&raster, 1, 1);
    // Red wall, half blue over it, a quarter green over that; identity is the nearest.
    assert!(sample.covered && sample.object_id == 3 && sample.owner == 33 && sample.depth == 2.);
    let near = |a: u8, b: i32| (i32::from(a) - b).abs() <= 2;
    assert!(
        near(sample.color.red, 96) && near(sample.color.blue, 96) && near(sample.color.green, 64)
    );

    let mut options = view(4);
    options.composite = Some(CompositeOptions {
        space: raw::ARGAND_COLOR_SRGB,
        ..Default::default()
    });
    options.layers = 1; // Only the nearest translucent layer survives.
    let sample = at(&rasterize(options, &draws).unwrap(), 1, 1);
    assert!(sample.object_id == 3 && near(sample.color.red, 191) && sample.color.blue <= 2);

    let mut options = view(4);
    options.layers = 17;
    assert_eq!(
        name(rasterize(options, &draws).err().unwrap()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
}

#[test]
fn lines_and_points_are_depth_tested_and_biased() {
    let back = wall(6., None, None);
    let draw = instance(&back, 1, Rgba::opaque(40, 40, 40));
    let near_line = Lines {
        points: vec![
            vec3(-3., 2.25, -3.),
            vec3(3., 2.25, -3.),
            vec3(-8., -5.25, -7.),
            vec3(8., -5.25, -7.),
        ],
        colors: Some(vec![
            Rgba::opaque(255, 0, 0),
            Rgba::opaque(0, 0, 255),
            WHITE,
            WHITE,
        ]),
        object_id: 7,
        owner: 70,
        ..Default::default()
    };
    let spots = Points {
        points: vec![vec3(0., 0., -2.), vec3(0., 0., -9.)],
        color: Rgba::opaque(0, 255, 0),
        object_id: 8,
        owner: 80,
        ..Default::default()
    };
    let lit = |raster: &SpatialRaster| {
        (0..8)
            .flat_map(|y| (0..8).map(move |x| (x, y)))
            .filter(|&(x, y)| at(raster, x, y).object_id == 8)
            .count()
    };
    let mut options = view(8);
    options.lines = std::slice::from_ref(&near_line);
    options.points = std::slice::from_ref(&spots);
    let raster = rasterize(options, &[draw]).unwrap();
    let sample = at(&raster, 0, 1);
    assert!(
        sample.object_id == 7 && sample.owner == 70 && sample.depth == 3. && sample.color.red > 200
    );
    assert!(at(&raster, 7, 1).object_id == 7 && at(&raster, 7, 1).color.blue > 200);
    assert!(at(&raster, 3, 1).color.red > 60 && at(&raster, 3, 1).color.blue > 60);
    for x in 0..8 {
        assert_eq!(at(&raster, x, 7).object_id, 1, "the far line is hidden");
    }
    // The near point lands on the sample nearest the center; the far one is hidden.
    assert_eq!(lit(&raster), 1);
    assert!(at(&raster, 4, 4).object_id == 8 && at(&raster, 4, 4).depth == 2.);

    let disc = Points {
        radius: 2.,
        ..spots.clone()
    };
    let mut options = view(8);
    options.lines = std::slice::from_ref(&near_line);
    options.points = std::slice::from_ref(&disc);
    // The sample centers within two samples of (3.5, 3.5).
    assert_eq!(lit(&rasterize(options, &[draw]).unwrap()), 12);

    // A line on the wall itself needs a bias to win the tie.
    let mut on_wall = Lines {
        points: vec![vec3(-5., 0.75, -6.), vec3(5., 0.75, -6.)],
        color: WHITE,
        object_id: 9,
        ..Default::default()
    };
    let mut options = view(8);
    options.lines = std::slice::from_ref(&on_wall);
    assert_eq!(at(&rasterize(options, &[draw]).unwrap(), 4, 3).object_id, 1);
    on_wall.depth_bias = 0.01;
    let mut options = view(8);
    options.lines = std::slice::from_ref(&on_wall);
    assert_eq!(at(&rasterize(options, &[draw]).unwrap(), 4, 3).object_id, 9);

    let bad = Points {
        radius: -1.,
        ..spots.clone()
    };
    let mut options = view(8);
    options.points = std::slice::from_ref(&bad);
    assert_eq!(
        name(rasterize(options, &[draw]).err().unwrap()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    // Mismatched color arrays are refused before native code reads them.
    let ragged = Lines {
        colors: Some(vec![WHITE]),
        ..near_line.clone()
    };
    let mut options = view(8);
    options.lines = std::slice::from_ref(&ragged);
    assert!(rasterize(options, &[draw]).is_err());
}

#[test]
fn light_and_the_fragment_shade_decide_fragment_colors() {
    let mesh = wall(4., None, None);
    let draw = instance(&mesh, 1, Rgba::opaque(200, 200, 200));
    let mut options = view(4);
    options.light = SpatialLight {
        direction: vec3(0., 0., -1.),
        ambient: 0.,
        view_space: false,
    };
    assert_eq!(
        at(&rasterize(options, &[draw]).unwrap(), 1, 1).color.red,
        200
    );
    let mut options = view(4);
    options.light = SpatialLight {
        direction: vec3(1., 0., 0.),
        ambient: 0.25,
        view_space: false,
    };
    let dim = at(&rasterize(options, &[draw]).unwrap(), 1, 1).color.red;
    assert!(
        dim > 90 && dim < 120,
        "grazing light leaves ambient only: {dim}"
    );
    let mut options = view(4);
    options.light.ambient = 2.;
    assert!(rasterize(options, &[draw]).is_err());

    let calls = Cell::new(0);
    let mut checker = |fragment: &raw::ArgandSpatialFragment| -> Result<Rgba, NativeError> {
        calls.set(calls.get() + 1);
        assert_eq!(fragment.kind, raw::ARGAND_SPATIAL_TRIANGLE);
        assert!(fragment.normal.z > 0.99);
        Ok(if (fragment.sample.x + fragment.sample.y) % 2 != 0 {
            Rgba::new(0, 0, 0, 0)
        } else {
            Rgba::opaque(9, 8, 7)
        })
    };
    let mut options = view(4);
    options.shade = Some(&mut checker);
    let raster = rasterize(options, &[draw]).unwrap();
    // Discarded samples on the shared diagonal are offered the second triangle too.
    assert!(calls.get() >= 16);
    assert!(at(&raster, 0, 0).covered && at(&raster, 0, 0).color.red == 9);
    assert!(!at(&raster, 1, 0).covered && at(&raster, 1, 0).color.red == 0);

    // A failing shade fails the rasterization; a panic unwinds out of it.
    let mut failing = |_: &raw::ArgandSpatialFragment| Err(NativeError::from_code(2).unwrap());
    let mut options = view(4);
    options.shade = Some(&mut failing);
    assert_eq!(rasterize(options, &[draw]).err().unwrap().code(), 2);
    let mut panicking =
        |_: &raw::ArgandSpatialFragment| -> Result<Rgba, NativeError> { panic!("shade") };
    let mut options = view(4);
    options.shade = Some(&mut panicking);
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = rasterize(options, &[draw]);
    }));
    assert_eq!(unwound.unwrap_err().downcast_ref::<&str>(), Some(&"shade"));
}

#[test]
fn a_texture_colors_fragments_by_uv() {
    let mesh = wall(4., None, None);
    let texture = Texture {
        size: Size {
            columns: 2,
            rows: 1,
        },
        pixels: vec![Rgba::opaque(255, 0, 0), Rgba::opaque(0, 0, 255)],
    };
    let draw = MeshInstance {
        texture: Some(&texture),
        ..instance(&mesh, 1, WHITE)
    };
    let raster = rasterize(view(4), &[draw]).unwrap();
    assert!(at(&raster, 0, 2).color.red > at(&raster, 0, 2).color.blue);
    assert!(at(&raster, 3, 2).color.blue > at(&raster, 3, 2).color.red);
    let short = Texture {
        pixels: vec![WHITE],
        ..texture.clone()
    };
    let draw = MeshInstance {
        texture: Some(&short),
        ..instance(&mesh, 1, WHITE)
    };
    assert!(rasterize(view(4), &[draw]).is_err());
}

const CUBE: &str = "v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n\
    v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n\
    f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

fn ink(tree: &Tree, size: Size) -> usize {
    let frame = tree.frame().unwrap();
    (0..size.rows as i32)
        .flat_map(|y| (0..size.columns as i32).map(move |x| Point { x, y }))
        .filter(|&p| frame.cell(p).unwrap().glyph.len() > 1)
        .count()
}

#[test]
fn the_mounted_model_view_draws_modes_hits_and_turns() {
    let mesh = SpatialMesh::from_obj(CUBE, false).unwrap();
    let mut tree = Tree::new().unwrap();
    let size = Size {
        columns: 24,
        rows: 12,
    };
    let mount = argand::MountOptions {
        enabled: true,
        focusable: false,
        hit_testable: true,
    };
    let node = tree
        .mount_model_view(None, mount, ModelView::new(mesh.clone()))
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(size).unwrap();
    let faces = ink(&tree, size);
    assert!(faces > 40 && faces < 24 * 12);
    assert_eq!(tree.next_update(), None);
    let hit = tree
        .model_view_hit(&node, Point { x: 12, y: 6 })
        .unwrap()
        .unwrap();
    assert!(hit.sample.object_id == 1 && hit.sample.depth > 0.);
    assert!(tree
        .model_view_hit(&node, Point { x: 0, y: 0 })
        .unwrap()
        .is_none());
    assert!(tree
        .model_view_hit(&node, Point { x: 99, y: 0 })
        .unwrap()
        .is_none());

    // Wire and point modes draw less ink than faces, and a zero record still paints.
    let mut view = ModelView::new(mesh.clone());
    view.options.draw = raw::ARGAND_MODEL_WIRE;
    tree.set_model_view(&node, view).unwrap();
    tree.publish(size).unwrap();
    let wire = ink(&tree, size);
    assert!(wire > 10 && wire < faces);
    let mut view = ModelView::new(mesh.clone());
    view.options.draw = raw::ARGAND_MODEL_POINTS;
    tree.set_model_view(&node, view).unwrap();
    tree.publish(size).unwrap();
    let dots = ink(&tree, size);
    assert!(dots >= 4 && dots < wire);
    let mut view = ModelView::new(mesh.clone());
    view.options.draw = raw::ARGAND_MODEL_FACES_AND_WIRE;
    view.options.wire = WHITE;
    tree.set_model_view(&node, view).unwrap();
    tree.publish(size).unwrap();
    assert!(ink(&tree, size) >= faces);
    let zero = ModelView {
        options: Default::default(),
        ..ModelView::new(mesh.clone())
    };
    tree.set_model_view(&node, zero).unwrap();
    tree.publish(size).unwrap();
    let middle = tree
        .frame()
        .unwrap()
        .cell(Point { x: 12, y: 6 })
        .unwrap()
        .style;
    assert_eq!(middle.background.alpha, 255);

    // Turning schedules repaints under full motion only, and changes the frame.
    let mut view = ModelView::new(mesh.clone());
    view.options.turn_per_second = 1.;
    tree.set_model_view(&node, view).unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(size).unwrap();
    assert_eq!(tree.next_update(), Some(16_666));
    let before = tree
        .model_view_hit(&node, Point { x: 12, y: 6 })
        .unwrap()
        .unwrap()
        .sample
        .depth;
    tree.tick(700_000, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(size).unwrap();
    let after = tree
        .model_view_hit(&node, Point { x: 12, y: 6 })
        .unwrap()
        .unwrap()
        .sample
        .depth;
    assert!((after - before).abs() > 1e-6);
    tree.tick(800_000, raw::ARGAND_MOTION_REDUCED).unwrap();
    assert_eq!(tree.next_update(), None);

    let mut invalid = ModelView::new(mesh.clone());
    invalid.options.draw = 9;
    let error = tree.set_model_view(&node, invalid).unwrap_err();
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
    // The mesh outlives its owner handle: the node keeps its own share.
    drop(mesh);
    tree.publish(size).unwrap();
    tree.remove(&node).unwrap();
}

#[test]
fn a_model_view_takes_lines_points_light_layers_and_a_shade_closure() {
    let mesh = SpatialMesh::from_obj(CUBE, false).unwrap();
    let mut tree = Tree::new().unwrap();
    let size = Size {
        columns: 24,
        rows: 12,
    };
    let seen = Rc::new(Cell::new(0));
    let counter = seen.clone();
    let mut view = ModelView::new(mesh).shade(move |fragment| {
        counter.set(counter.get() + 1);
        // Tint everything toward green but keep the fragment's own alpha.
        Ok(Rgba::new(
            0,
            fragment.color.green.max(100),
            0,
            fragment.color.alpha,
        ))
    });
    view.lines.push(Lines {
        points: vec![vec3(-2., 0., 2.), vec3(2., 0., 2.)],
        color: WHITE,
        object_id: 5,
        ..Default::default()
    });
    view.points.push(Points {
        points: vec![vec3(0., 2., 0.)],
        color: WHITE,
        radius: 1.,
        object_id: 6,
        ..Default::default()
    });
    view.options.layers = 2;
    view.options.light = SpatialLight {
        direction: vec3(0., 0., -1.),
        ambient: 0.5,
        view_space: true,
    };
    let node = tree.mount_model_view(None, DISPLAY, view).unwrap();
    tree.publish(size).unwrap();
    assert!(seen.get() > 100);
    let frame = tree.frame().unwrap();
    let mut green_only = 0;
    for y in 0..12 {
        for x in 0..24 {
            let style = frame.cell(Point { x, y }).unwrap().style;
            if style.foreground.red == 0 && style.foreground.green > 0 {
                green_only += 1;
            }
        }
    }
    assert!(green_only > 20, "shaded cells: {green_only}");
    tree.remove(&node).unwrap();
}

struct RasterPaint(SpatialRaster);

impl argand::Component for RasterPaint {
    fn measure(
        &self,
        _context: &mut argand::Measure<'_>,
        _constraints: argand::Constraints,
    ) -> Result<Size, NativeError> {
        Ok(Size {
            columns: 2,
            rows: 1,
        })
    }

    fn paint(&self, context: &mut argand::Paint<'_>, _assigned: Size) -> Result<(), NativeError> {
        context.paint_raster(
            &self.0,
            Point { x: 0, y: 0 },
            argand::SampleOptions {
                mode: raw::ARGAND_GLYPHS_BRAILLE,
                average: raw::ARGAND_AVERAGE_LINEAR,
            },
        )
    }
}

#[test]
fn a_component_paints_a_raster_snapshot_and_the_snapshot_reduces_to_a_frame() {
    let mesh = wall(2., None, None);
    let raster = rasterize(view(4), &[instance(&mesh, 1, Rgba::opaque(200, 0, 0))]).unwrap();
    let frame = raster
        .frame(argand::SampleOptions {
            mode: raw::ARGAND_GLYPHS_BRAILLE,
            average: raw::ARGAND_AVERAGE_LINEAR,
        })
        .unwrap();
    assert_eq!(
        frame.frame().size(),
        Size {
            columns: 2,
            rows: 1
        }
    );
    let expected = frame.frame().cell(Point { x: 0, y: 0 }).unwrap().style;
    assert!(raster.cell_hit(Point { x: 0, y: 0 }).unwrap().is_some());
    assert!(
        raster.cell_hit(Point { x: 9, y: 9 }).is_err()
            || raster.cell_hit(Point { x: 9, y: 9 }).unwrap().is_none()
    );
    let mut tree = Tree::new().unwrap();
    tree.mount(None, INTERACTIVE, RasterPaint(raster)).unwrap();
    publish(&mut tree, 2, 1);
    assert_eq!(
        style(&tree, 0, 0),
        expected,
        "the paint context draws what the snapshot reduces to"
    );
    assert_eq!(
        style(&tree, 1, 0)
            .background
            .red
            .max(style(&tree, 1, 0).foreground.red),
        200
    );
}

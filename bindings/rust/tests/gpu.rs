//! The graphics processor and a scene that draws with it, after
//! `tests/gpu_shader.c` and `tests/scene_shader.c`.
#![cfg(feature = "gpu")]

use argand::raw;
use argand::{Gpu, Point, Rgba, Scene, SceneOptions, Size};

const PAGE: &str = r##"[{"op":"panel","id":"base","fill":"#010203"},{"op":"box","id":"page","parent":"base","kind":"stack","item":{"growColumns":true,"growRows":true}},{"op":"shade","id":"s","parent":"page","shader":{"source":"void mainImage(out vec4 c, in vec2 at) { c = vec4(1.0, 0.0, 0.2, 1.0); }"},"recolor":{"pairs":[{"from":"#010203","to":"#405060"}]}}]"##;

fn rgba(red: u8, green: u8, blue: u8) -> Rgba {
    Rgba {
        red,
        green,
        blue,
        alpha: 255,
    }
}

fn ground(scene: &mut Scene) -> Rgba {
    let size = Size {
        columns: 12,
        rows: 4,
    };
    let frame = scene.render(size).unwrap();
    frame.cell(Point { x: 5, y: 2 }).unwrap().style.background
}

fn scene() -> Scene {
    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene.command(PAGE).unwrap();
    scene
}

#[test]
fn without_one_a_shader_shows_what_is_beside_it() {
    let mut scene = scene();
    assert_eq!(ground(&mut scene), rgba(0x40, 0x50, 0x60));
    scene.set_shader_painter(None).unwrap();
    assert_eq!(ground(&mut scene), rgba(0x40, 0x50, 0x60));
    assert_eq!(scene.glyph_style(), raw::ARGAND_GLYPHS_AS_DRAWN);
    scene.set_glyph_style(raw::ARGAND_GLYPHS_SHAPES).unwrap();
    assert_eq!(scene.glyph_style(), raw::ARGAND_GLYPHS_SHAPES);
    assert!(scene
        .set_glyph_style(raw::ARGAND_GLYPHS_SHAPES_SEXTANTS + 1)
        .is_err());
}

#[test]
fn a_scene_draws_with_it_and_keeps_it_open() {
    let gpu = match Gpu::open(false) {
        Ok(gpu) => gpu,
        Err(refused) => {
            assert_eq!(
                refused.code(),
                raw::ARGAND_RESULT_UNSUPPORTED_CAPABILITY as u32
            );
            eprintln!("no graphics processor here");
            return;
        }
    };
    assert!(!gpu.renderer().is_empty() && !gpu.version().is_empty());
    assert!(!gpu.software() || Gpu::open(true).is_err());
    let mut scene = scene();
    scene.set_shader_painter(Some(&gpu)).unwrap();
    assert_eq!(ground(&mut scene), rgba(255, 0, 51));
    drop(gpu);
    let refused = scene
        .command(r#"{"op":"shade","id":"t","parent":"page","shader":{"source":"void mainImage(out vec4 c, in vec2 at) { c = nothing; }"}}"#)
        .unwrap_err();
    assert!(refused.to_string().contains("nothing"), "{refused}");
    assert_eq!(ground(&mut scene), rgba(255, 0, 51));
    scene.set_shader_painter(None).unwrap();
    assert_eq!(ground(&mut scene), rgba(0x40, 0x50, 0x60));
}

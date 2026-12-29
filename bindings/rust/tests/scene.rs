//! The JSON scene layer from Rust: commands, rollback, ops and named
//! callbacks implemented in Rust, dispatch, snapshots and help, after
//! `tests/consumer/scene.c`.

mod common;

use argand::raw;
use argand::{
    CallbackCause, DispatchPolicy, Input, LabelStyle, NativeError, PaintHook, Rgba, Scene,
    PackLimits, SceneCallback, SceneField, SceneOp, SceneOptions, Size,
};
use std::cell::Cell;
use std::rc::Rc;

const SIZE: Size = Size {
    columns: 40,
    rows: 8,
};

const BUILD: &str = r##"[
  {"op":"define","path":"/n","value":3},
  {"op":"define","path":"/name","value":"lamp"},
  {"op":"panel","id":"root","fill":"#101319"},
  {"op":"box","id":"col","parent":"root","kind":"column"},
  {"op":"label","id":"title","parent":"col","text":{"expression":{"concat":["name=",{"path":"/name"}]}},"foreground":"#71c2bc"},
  {"op":"progress","id":"bar","parent":"col","value":{"expression":{"multiply":[{"path":"/n"},10]}},"maximum":100,"filled":{"foreground":"#ffffff"}},
  {"op":"checkbox","id":"check","parent":"col","label":"go","checked":false},
  {"op":"define","path":"/clicks"},
  {"op":"trigger","id":1,"source":"/n","threshold":0,"event":"/element/check/checkbox-changed","target":"/clicks","action":"increment","value":1}
]"##;

fn fresh() -> Scene {
    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene
}

fn built() -> Scene {
    let mut scene = fresh();
    scene.command(BUILD).unwrap();
    scene
}

fn rows(scene: &mut Scene) -> Vec<String> {
    scene.render(SIZE).unwrap().rows()
}

fn row_has(scene: &mut Scene, y: usize, text: &str) -> bool {
    rows(scene)[y].contains(text)
}

fn any_row(scene: &mut Scene, text: &str) -> bool {
    rows(scene).iter().any(|row| row.contains(text))
}

/// The whole observable state: info, snapshot and every frame cell.
fn observe(scene: &mut Scene) -> String {
    let mut out = scene.info().unwrap();
    out.push_str(&scene.snapshot().unwrap());
    if let Ok(frame) = scene.render(SIZE) {
        for y in 0..SIZE.rows as i32 {
            for x in 0..SIZE.columns as i32 {
                let cell = frame.cell(argand::Point { x, y }).unwrap();
                let (f, b) = (cell.style.foreground, cell.style.background);
                out.push_str(&format!(
                    "|{}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}",
                    cell.glyph, f.red, f.green, f.blue, b.red, b.green, b.blue
                ));
            }
        }
    }
    out
}

/// One number of the info document's `values` object, such as `/n`.
fn value_of(scene: &mut Scene, pointer: &str) -> f64 {
    let info = scene.info().unwrap();
    let values = &info[info.find("\"values\":").expect("values in info")..];
    let needle = format!("\"{pointer}\":");
    let rest = &values[values.find(&needle).expect("value in info") + needle.len()..];
    let end = rest
        .find(|c: char| !(c.is_ascii_digit() || matches!(c, '-' | '.' | 'e' | 'E' | '+')))
        .unwrap_or(rest.len());
    rest[..end].parse().expect("a numeric value")
}

const FLAKY_ID: &str = "flaky";

fn flaky_op(calls: Rc<Cell<u32>>) -> SceneOp {
    SceneOp::new(
        FLAKY_ID,
        raw::ARGAND_SCENE_OP_ELEMENT,
        vec![
            SceneField::new("fail", raw::ARGAND_SCENE_BOOLEAN).help("Reject this realization."),
            SceneField::new("text", raw::ARGAND_SCENE_STRING),
        ],
        move |context, args| {
            calls.set(calls.get() + 1);
            if args.get("fail").boolean() {
                return Err(context.fail(Some("fail"), "Asked to fail"));
            }
            let style = LabelStyle {
                width: raw::ArgandWidthPolicy {
                    ambiguous: raw::ARGAND_WIDTH_ONE,
                    emoji: raw::ARGAND_WIDTH_TWO,
                },
                wrap: raw::ARGAND_WRAP_NONE,
                align: raw::ARGAND_ALIGN_START,
                direction: raw::ARGAND_DIRECTION_AUTO,
                tab_stop: 4,
                ellipsis: false,
                color: argand::CellStyle {
                    foreground: Rgba::opaque(200, 200, 200),
                    background: Rgba::opaque(0, 0, 0),
                },
            };
            context.realize_label(args.get("text").text(), style)
        },
    )
    .help("A label that can refuse.")
}

fn bump_op() -> SceneOp {
    SceneOp::new(
        "bump",
        raw::ARGAND_SCENE_OP_COMMAND,
        vec![
            SceneField::new("path", raw::ARGAND_SCENE_PATH).required(),
            SceneField::new("by", raw::ARGAND_SCENE_NUMBER).dynamic().fallback("1"),
        ],
        |context, args| {
            let path = args.get("path").text().to_owned();
            let by = args.get("by").number();
            context.command(&format!(
                r#"{{"op":"set","path":"{path}","expression":{{"add":[{{"path":"{path}"}},{by}]}}}}"#
            ))
        },
    )
    .help("Add to a value.")
}

#[test]
fn commands_render_and_fail_atomically() {
    let mut scene = built();
    assert!(row_has(&mut scene, 0, "name=lamp"));
    scene
        .command(r#"{"op":"set","path":"/name","value":"moth"}"#)
        .unwrap();
    assert!(row_has(&mut scene, 0, "name=moth"));

    // A failing batch changes nothing, and the error names the failing member.
    let before = observe(&mut scene);
    let error = scene
        .command(
            r#"[{"op":"label","id":"title","text":"replaced"},{"op":"remove","id":"bar"},
                {"op":"label","id":"extra","parent":"col","text":"new"},
                {"op":"set","path":"/missing","value":1}]"#,
        )
        .unwrap_err();
    assert!(error.message.starts_with("$[3].path"), "{}", error.message);
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
    assert_eq!(scene.error(), error.message);
    assert_eq!(observe(&mut scene), before);

    // A Rust element op realizes a label, then rejects late: everything rolls back.
    let calls = Rc::new(Cell::new(0));
    scene.register_op(flaky_op(calls.clone())).unwrap();
    assert!(scene.has_op("flaky"));
    scene
        .command(r#"{"op":"flaky","id":"f","parent":"col","text":"steady"}"#)
        .unwrap();
    assert!(row_has(&mut scene, 3, "steady"));
    let before = observe(&mut scene);
    let error = scene
        .command(
            r#"[{"op":"set","path":"/n","value":9},{"op":"label","id":"title","text":"gone"},
                {"op":"label","id":"late","parent":"col","text":"late"},
                {"op":"flaky","id":"f","fail":true}]"#,
        )
        .unwrap_err();
    assert!(
        error.message.starts_with("element f.fail"),
        "{}",
        error.message
    );
    assert!(calls.get() >= 3);
    assert_eq!(observe(&mut scene), before);
    assert!(row_has(&mut scene, 0, "name=moth") && row_has(&mut scene, 3, "steady"));
}

#[test]
fn hostile_input_is_refused_and_located() {
    let mut scene = built();
    let before = observe(&mut scene);
    for hostile in [
        "",
        "[",
        r#"{"op":"set","op":"set"}"#,
        r#"{"op":"nope"}"#,
        r#"{"id":"x"}"#,
        "[1]",
        r#"{"op":"label","id":"x","parent":"col","text":3}"#,
        r#"{"op":"label","id":"x","parent":"nowhere"}"#,
        r#"{"op":"label","id":"x","parent":"col","bogus":1}"#,
        r##"{"op":"label","id":"x","parent":"col","foreground":"#12345"}"##,
        r#"{"op":"plot","id":"x","parent":"col","kind":"radar"}"#,
        r#"{"op":"define","path":"/big","value":1e400}"#,
        r#"{"op":"label","id":"x","parent":"col","paintHook":"unregistered"}"#,
        "[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]",
        "{\"op\":\"set\",\"path\":\"/n\",\"value\":1}\0",
    ] {
        let error = scene.command(hostile).unwrap_err();
        assert!(!error.message.is_empty(), "unlocated: {hostile:?}");
    }
    assert_eq!(observe(&mut scene), before);
}

#[test]
fn rust_ops_unregister_override_and_validate_maps() {
    let mut scene = built();
    scene.register_op(flaky_op(Rc::default())).unwrap();
    scene
        .command(r#"{"op":"flaky","id":"f","parent":"col","text":"steady"}"#)
        .unwrap();
    assert_eq!(
        scene.unregister_op("flaky").unwrap_err().name(),
        Some("ARGAND_RESULT_WRONG_PHASE")
    );
    scene.command(r#"{"op":"remove","id":"f"}"#).unwrap();
    scene.unregister_op("flaky").unwrap();
    assert!(!scene.has_op("flaky"));
    assert!(scene.command(r#"{"op":"flaky","id":"g"}"#).is_err());

    // Reserved names are refused.
    let reserved = SceneOp::new(
        "x",
        raw::ARGAND_SCENE_OP_ELEMENT,
        vec![SceneField::new("id", raw::ARGAND_SCENE_STRING)],
        |_, _| Ok(()),
    );
    assert!(scene.register_op(reserved).is_err());

    scene.register_op(bump_op()).unwrap();
    scene.command(r#"{"op":"bump","path":"/n"}"#).unwrap();
    assert_eq!(value_of(&mut scene, "/n"), 4.);
    scene
        .command(r#"{"op":"bump","path":"/n","by":{"expression":{"subtract":[{"path":"/n"},1]}}}"#)
        .unwrap();
    assert_eq!(value_of(&mut scene, "/n"), 7.);
    // The bar would exceed its maximum: the whole command is refused.
    let error = scene
        .command(r#"{"op":"bump","path":"/n","by":5}"#)
        .unwrap_err();
    assert!(
        error.message.starts_with("element bar"),
        "{}",
        error.message
    );
    assert_eq!(value_of(&mut scene, "/n"), 7.);

    // An open-keyed map validates every member against one field.
    let mapped = SceneOp::new(
        "levels",
        raw::ARGAND_SCENE_OP_COMMAND,
        vec![SceneField {
            max_items: 4,
            ..SceneField::new("styles", raw::ARGAND_SCENE_MAP)
                .required()
                .fields(vec![
                    SceneField::new("level", raw::ARGAND_SCENE_NUMBER).range(0., 1.)
                ])
        }],
        |_, _| Ok(()),
    );
    scene.register_op(mapped).unwrap();
    scene
        .command(r#"{"op":"levels","styles":{"a":0.5}}"#)
        .unwrap();
    for (json, at) in [
        (r#"{"op":"levels","styles":{"a":0.5,"b":2}}"#, "$.styles.b"),
        (r#"{"op":"levels","styles":[0.5]}"#, "$.styles"),
        (
            r#"{"op":"levels","styles":{"a":0,"b":0,"c":0,"d":0,"e":0}}"#,
            "$.styles",
        ),
    ] {
        let error = scene.command(json).unwrap_err();
        assert!(error.message.starts_with(at), "{json}: {}", error.message);
    }

    // Replacing a stock op changes what later commands do.
    let replacement = SceneOp::new(
        "set",
        raw::ARGAND_SCENE_OP_COMMAND,
        vec![
            SceneField::new("path", raw::ARGAND_SCENE_PATH).required(),
            SceneField::new("by", raw::ARGAND_SCENE_NUMBER)
                .dynamic()
                .fallback("1"),
        ],
        |context, args| {
            let path = args.get("path").text().to_owned();
            context.command(&format!(
                r#"{{"op":"remove-value","path":"{path}-unused"}}"#
            ))
        },
    );
    scene.register_op(replacement).unwrap();
    assert!(scene.has_op("set"));
}

#[test]
fn a_panicking_op_is_reported_and_leaves_the_scene_intact() {
    let mut scene = built();
    let before = observe(&mut scene);
    scene
        .register_op(SceneOp::new(
            "explode",
            raw::ARGAND_SCENE_OP_COMMAND,
            vec![],
            |_, _| panic!("op blew up"),
        ))
        .unwrap();
    let error = scene.command(r#"{"op":"explode"}"#).unwrap_err();
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_CALLBACK_FAILED")
    );
    match &error.callbacks[0].cause {
        CallbackCause::Panic(panic) => assert_eq!(panic.message(), Some("op blew up")),
        other => panic!("unexpected {other:?}"),
    }
    assert_eq!(observe(&mut scene), before);
    // An op error code passes through as the command's status.
    scene
        .register_op(SceneOp::new(
            "refuse",
            raw::ARGAND_SCENE_OP_COMMAND,
            vec![],
            |_, _| Err(NativeError::from_code(2).unwrap()),
        ))
        .unwrap();
    assert_eq!(
        scene
            .command(r#"{"op":"refuse"}"#)
            .unwrap_err()
            .native
            .unwrap()
            .code(),
        2
    );
}

#[test]
fn named_callbacks_supply_paint_hooks_and_digits_ink() {
    let mut scene = fresh();
    scene
        .command(r#"{"op":"box","id":"col","kind":"column"}"#)
        .unwrap();
    scene
        .register_callback(
            SceneCallback::paint_hook(
                "tint",
                PaintHook::new().glyph(|cell| {
                    cell.style.foreground = Rgba::opaque(200, 10, 20);
                    Ok(())
                }),
            )
            .help("Foreground from a fixed color."),
        )
        .unwrap();
    assert!(scene.has_callback("tint"));
    scene
        .command(
            r##"{"op":"label","id":"l","parent":"col","text":"x","foreground":"#ffffff","paintHook":"tint"}"##,
        )
        .unwrap();
    let frame = scene.render(SIZE).unwrap();
    let cell = frame.cell(argand::Point { x: 0, y: 0 }).unwrap();
    assert_eq!(
        (cell.glyph, cell.style.foreground),
        ("x", Rgba::opaque(200, 10, 20))
    );

    let slots = Rc::new(Cell::new(0));
    let counter = slots.clone();
    scene
        .register_callback(SceneCallback::digits_ink("hue", 0, move |segment, _| {
            counter.set(counter.get() + 1);
            Ok(if segment.slot == 0 {
                Rgba::opaque(255, 0, 0)
            } else {
                Rgba::opaque(0, 0, 255)
            })
        }))
        .unwrap();
    scene
        .command(
            r##"{"op":"digits","id":"d","parent":"col","value":7,"face":"segments","minimumDigits":2,
                 "sampling":"braille","foreground":"#ffffff","background":"#000000","ink":"hue"}"##,
        )
        .unwrap();
    let frame = scene
        .render(Size {
            columns: 8,
            rows: 3,
        })
        .unwrap();
    assert!(slots.get() >= 9);
    let reds = (0..8)
        .map(|x| {
            frame
                .cell(argand::Point { x, y: 0 })
                .unwrap()
                .style
                .foreground
        })
        .filter(|color| *color == Rgba::opaque(255, 0, 0))
        .count();
    assert!(reds > 0);

    assert!(scene
        .command(r#"{"op":"label","id":"m","parent":"col","text":"y","paintHook":"missing"}"#)
        .is_err());
    scene.unregister_callback("tint").unwrap_err(); // an element still uses it
    scene.command(r#"{"op":"remove","id":"l"}"#).unwrap();
    scene.unregister_callback("tint").unwrap();
    assert!(!scene.has_callback("tint"));
}

#[test]
fn bindings_triggers_and_styles_rewrite_elements() {
    let mut scene = built();
    scene
        .command(
            r#"[{"op":"define","path":"/caption","value":"bound","binding":{"element":"title","field":"text"}},
                {"op":"define","path":"/level","value":20,"binding":{"element":"bar","field":"value"}}]"#,
        )
        .unwrap();
    assert!(any_row(&mut scene, "bound"));
    scene
        .command(r#"{"op":"set","path":"/caption","value":"rebound"}"#)
        .unwrap();
    assert!(any_row(&mut scene, "rebound"));
    assert!(scene
        .command(r#"{"op":"set","path":"/caption","value":4}"#)
        .is_err());
    scene
        .command(r#"{"op":"bind","path":"/caption","binding":null}"#)
        .unwrap();
    scene
        .command(r#"{"op":"set","path":"/caption","value":"free"}"#)
        .unwrap();
    assert!(any_row(&mut scene, "rebound") && !any_row(&mut scene, "free"));
    scene
        .command(
            r#"{"op":"trigger","id":3,"source":"/n","comparison":"above","threshold":5,
                "commands":[{"op":"label","id":"title","text":"fired"},{"op":"set","path":"/level","value":90}]}"#,
        )
        .unwrap();
    assert!(!any_row(&mut scene, "fired"));
    scene
        .command(r#"{"op":"set","path":"/n","value":6}"#)
        .unwrap();
    assert!(any_row(&mut scene, "fired"));
    assert_eq!(value_of(&mut scene, "/level"), 90.);
    assert!(scene
        .command(r#"{"op":"remove-value","path":"/level"}"#)
        .is_err());

    let mut scene = built();
    scene
        .command(
            r#"[{"op":"label","id":"title","role":"heading"},
                {"op":"style-rule","id":1,"selector":{"op":"label","role":"heading"},"style":{"text":"loud"},
                 "when":{"path":"/n","comparison":"above","value":5}},
                {"op":"style-rule","id":4,"selector":{"op":"checkbox","states":{"checked":true}},"style":{"label":"on"}}]"#,
        )
        .unwrap();
    assert!(any_row(&mut scene, "name=lamp") && !any_row(&mut scene, "loud"));
    scene
        .command(r#"{"op":"set","path":"/n","value":6}"#)
        .unwrap();
    assert!(any_row(&mut scene, "loud"));
    scene
        .command(r#"{"op":"checkbox","id":"check","checked":true}"#)
        .unwrap();
    assert!(any_row(&mut scene, "[x] on"));
    let error = scene
        .command(r#"{"op":"style-rule","id":5,"selector":{"op":"label"},"style":{"nope":1}}"#)
        .unwrap_err();
    assert!(
        error.message.starts_with("$.style.nope"),
        "{}",
        error.message
    );
}

#[test]
fn a_click_becomes_an_element_event_and_snapshots_resume_and_seek() {
    let mut scene = built();
    scene.advance(1000, raw::ARGAND_MOTION_FULL).unwrap();
    scene.render(SIZE).unwrap();
    let pointer = |pressed| raw::ArgandPointerInput {
        id: 1,
        position: argand::Point { x: 1, y: 2 },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed,
        has_position: true,
        ..Default::default()
    };
    scene
        .dispatch(
            2000,
            Input::PointerDown(pointer(raw::ARGAND_BUTTON_PRIMARY)),
            DispatchPolicy::default(),
        )
        .unwrap();
    let routed = scene
        .dispatch(
            2100,
            Input::PointerUp(pointer(0)),
            DispatchPolicy::default(),
        )
        .unwrap();
    assert!(routed.consumed || !routed.reserved);
    assert_eq!(value_of(&mut scene, "/clicks"), 1.);
    assert!(any_row(&mut scene, "[x] go"));

    // Snapshot mid-run, then restore into a fresh scene and continue: both
    // runs end in the same info, snapshot and frame.
    scene
        .command(
            r##"[{"op":"define","path":"/t"},
                {"op":"trigger","id":2,"source":"/t","comparison":"below","threshold":100,"edge":"level","cooldownMs":50,"target":"/t","action":"increment","value":7},
                {"op":"schedule","id":5,"atUs":300000,"command":{"op":"set","path":"/name","value":"late"}},
                {"op":"label","id":"clock","parent":"col","text":{"expression":{"concat":["t",{"if":{"condition":{"greaterThan":[{"time":"ms"},250]},"then":"+","else":"-"}}]}},"foreground":"#ffffff"}]"##,
        )
        .unwrap();
    scene.advance(120_000, raw::ARGAND_MOTION_FULL).unwrap();
    let snapshot = scene.snapshot().unwrap();
    scene.advance(400_000, raw::ARGAND_MOTION_FULL).unwrap();
    let uninterrupted = observe(&mut scene);
    assert!(any_row(&mut scene, "name=late") && any_row(&mut scene, "t+"));
    assert!(value_of(&mut scene, "/t") > 7.);

    let mut resumed = fresh();
    resumed.restore(&snapshot).unwrap();
    resumed.advance(400_000, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(observe(&mut resumed), uninterrupted);

    // A restore that fails leaves the scene as it was.
    let before = observe(&mut resumed);
    for broken in [
        "{}",
        "[]",
        r#"{"format":"argand-scene-snapshot","version":2}"#,
    ] {
        assert!(resumed.restore(broken).is_err());
    }
    assert_eq!(observe(&mut resumed), before);

    // Time is monotonic; a snapshot seeks back.
    let error = resumed.advance(1000, raw::ARGAND_MOTION_FULL).unwrap_err();
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
    resumed.restore(&snapshot).unwrap();
    assert_eq!(resumed.time(), 120_000);

    // The help document describes every op and the callbacks.
    let help = resumed.help().unwrap();
    assert!(help.contains("\"operations\"") && help.contains("\"label\""));
    let info = resumed.info().unwrap();
    assert!(info.contains("\"elements\"") && info.contains("\"values\""));
}

#[test]
fn custom_limits_and_options_are_honored() {
    let mut scene = Scene::new(SceneOptions {
        values: 2,
        ..Default::default()
    })
    .unwrap();
    scene.register_stock().unwrap();
    scene
        .command(r#"{"op":"define","path":"/a","value":1}"#)
        .unwrap();
    scene
        .command(r#"{"op":"define","path":"/b","value":1}"#)
        .unwrap();
    assert!(scene
        .command(r#"{"op":"define","path":"/c","value":1}"#)
        .is_err());
    assert_eq!(scene.time(), 0);
}

struct DropCount(Rc<Cell<usize>>);

impl Drop for DropCount {
    fn drop(&mut self) {
        self.0.set(self.0.get() + 1);
    }
}

#[test]
fn digits_factories_receive_parameters_and_release_each_realization() {
    use argand::{Factory, FactoryShape, Instance};

    let mut scene = fresh();
    let releases = Rc::new(Cell::new(0));
    let released = releases.clone();
    let called = Rc::new(Cell::new(0));
    let calls = called.clone();
    scene
        .register_callback(SceneCallback::factory(
            "segments",
            Factory::new(FactoryShape::DigitsInk { repaint_us: 0 }, move |params| {
                assert_eq!(params, Some(r#"{"red":17}"#));
                let lifetime = DropCount(released.clone());
                let calls = calls.clone();
                Ok(Instance::DigitsInk(Box::new(move |_, _| {
                    let _keep_alive = &lifetime;
                    calls.set(calls.get() + 1);
                    Ok(Rgba::opaque(17, 0, 0))
                })))
            }),
        ))
        .unwrap();
    scene
        .command(
            r##"{"op":"digits","id":"d","value":7,"face":"segments","sampling":"braille",
                "foreground":"#ffffff","ink":{"callback":"segments","params":{"red":17}}}"##,
        )
        .unwrap();
    scene.render(SIZE).unwrap();
    assert!(called.get() > 0);
    assert_eq!(releases.get(), 0);
    scene.unregister_callback("segments").unwrap();
    assert_eq!(releases.get(), 0);
    scene.command(r#"{"op":"remove","id":"d"}"#).unwrap();
    assert_eq!(releases.get(), 1);
}

#[test]
fn factory_errors_abort_plot_and_view_realization() {
    use argand::{Factory, FactoryShape, FunctionKind};

    let mut scene = fresh();
    for (name, kind, command, location) in [
        (
            "turn",
            FunctionKind::PlotTurn,
            r#"{"op":"plot","id":"p","kind":"pie","turn":"turn"}"#,
            "element p.turn",
        ),
        (
            "ink",
            FunctionKind::PromptInk,
            r#"{"op":"prompt","id":"p","text":"hello","ink":"ink"}"#,
            "element p.ink",
        ),
    ] {
        scene
            .register_callback(SceneCallback::factory(
                name,
                Factory::new(FactoryShape::Function(kind), |params| {
                    assert_eq!(params, None);
                    Err(NativeError::from_code(raw::ARGAND_RESULT_OUT_OF_RANGE as u32).unwrap())
                }),
            ))
            .unwrap();
        let before = observe(&mut scene);
        let error = scene.command(command).unwrap_err();
        assert!(error.message.contains(location), "{}", error.message);
        assert_eq!(error.callbacks.len(), 1);
        match &error.callbacks[0].cause {
            CallbackCause::Status(status) => {
                assert_eq!(status.name(), Some("ARGAND_RESULT_OUT_OF_RANGE"))
            }
            other => panic!("unexpected factory failure: {other:?}"),
        }
        assert_eq!(observe(&mut scene), before);
    }
}

#[test]
fn mounted_scene_functions_survive_registration_replacement() {
    use argand::SceneFunction;

    let mut scene = fresh();
    let calls = Rc::new(Cell::new(0));
    let old = calls.clone();
    scene
        .register_callback(SceneCallback::function(
            "shade",
            SceneFunction::CellShade(Box::new(move |_, cell| {
                old.set(old.get() + 1);
                cell.glyph = "x".to_owned();
                cell.columns = 1;
                Ok(true)
            })),
        ))
        .unwrap();
    scene
        .command(r#"{"op":"shade","id":"s","shade":"shade"}"#)
        .unwrap();
    let frame = scene.render(SIZE).unwrap();
    assert!(frame.rows()[0].contains('x'));
    let before = calls.get();
    scene
        .register_callback(SceneCallback::function(
            "shade",
            SceneFunction::CellShade(Box::new(|_, _| Ok(false))),
        ))
        .unwrap();
    let frame = scene
        .render(Size {
            columns: 35,
            ..SIZE
        })
        .unwrap();
    assert!(frame.rows()[0].contains('x'));
    assert!(calls.get() > before);
}

#[test]
fn cached_prompt_modal_keeps_its_factory_context_across_prompt_updates() {
    use argand::{Factory, FactoryShape, FunctionKind, Instance, SceneFunction};

    let mut scene = fresh();
    let releases = Rc::new(Cell::new(0));
    let released = releases.clone();
    let called = Rc::new(Cell::new(0));
    let calls = called.clone();
    scene
        .register_callback(SceneCallback::factory(
            "caret",
            Factory::new(
                FactoryShape::Function(FunctionKind::CaretStyle),
                move |_| {
                    let lifetime = DropCount(released.clone());
                    let calls = calls.clone();
                    Ok(Instance::Function(SceneFunction::CaretStyle(Box::new(
                        move |_| {
                            let _keep_alive = &lifetime;
                            calls.set(calls.get() + 1);
                            Ok(())
                        },
                    ))))
                },
            ),
        ))
        .unwrap();
    scene
        .command(
            r#"[{"op":"prompt","id":"p","text":"ready","modal":{"modes":[
                {"label":"Insert","inserts":true,"ownCaret":true,"caret":{"shape":"tint","style":"caret"}}
            ]}},{"op":"focus","id":"p"}]"#,
        )
        .unwrap();
    scene.render(SIZE).unwrap();
    let before = called.get();
    assert!(before > 0);
    scene
        .command(r#"{"op":"prompt","id":"p","repaintUs":50000}"#)
        .unwrap();
    assert_eq!(releases.get(), 0);
    scene.render(SIZE).unwrap();
    assert!(called.get() > before);
    scene.command(r#"{"op":"remove","id":"p"}"#).unwrap();
    assert_eq!(releases.get(), 1);
}

const PACK: &str = r##"{"format": "argand.pack.v1", "name": "binding-test", "title": "Binding test", "version": "1",
 "description": "One label.", "components": [
  {"name": "word", "title": "Word", "description": "A word.", "size": [10, 1],
   "params": {"text": {"default": "night"}},
   "commands": [{"op": "label", "id": "$id", "text": "$(text)", "foreground": "$bright"}]}]}"##;

/// A component made from another (pack format 2), placed with a change, and the scene's pack limits.
#[test]
fn packs_made_from_another_and_limits() {
    let mut scene = fresh();
    scene.register_pack(PACK).unwrap();
    scene.register_pack(r#"{"format": "argand.pack.v2", "name": "binding-made", "title": "Made", "version": "1", "description": "From the word.", "components": [{"name": "loud", "title": "Loud", "description": "The word, in capitals.", "base": {"pack": "binding-test", "component": "word"}, "params": {"text": {"default": "NIGHT"}}}]}"#).unwrap();
    scene
        .command(r#"{"op": "place", "pack": "binding-made", "component": "loud", "id": "w", "parts": {"$id": {"text": "DAWN"}}}"#)
        .unwrap();
    let frame = scene.render(SIZE).unwrap();
    let cell = frame.cell(argand::Point { x: 0, y: 0 }).unwrap();
    assert_eq!(cell.glyph, "D");
    let mut small = Scene::new(SceneOptions {
        packs: PackLimits {
            size: 5,
            ..Default::default()
        },
        ..Default::default()
    })
    .unwrap();
    let mut short = Scene::new(SceneOptions {
        store: raw::ArgandStoreOptions { path_bytes: 5 },
        ..Default::default()
    })
    .unwrap();
    short.register_stock().unwrap();
    short.command(r#"{"op": "define", "path": "/abc", "value": 1}"#).unwrap();
    assert!(short.command(r#"{"op": "define", "path": "/abcd", "value": 1}"#).is_err());
    let mut ids = Scene::new(SceneOptions {
        id_bytes: 4,
        ..Default::default()
    })
    .unwrap();
    ids.register_stock().unwrap();
    ids.command(r#"{"op": "label", "id": "abc", "text": "x"}"#).unwrap();
    assert!(ids.command(r#"{"op": "label", "id": "abcd", "text": "x"}"#).is_err());
    let refused = small.register_pack(PACK).unwrap_err();
    assert!(refused.message.contains("from 1 to 5"), "{}", refused.message);
    scene.pack_put("mine", r#"{"name": "quiet", "title": "Quiet", "description": "The word, low.", "base": {"pack": "binding-test", "component": "word"}, "params": {"text": {"default": "hush"}}}"#).unwrap();
    assert!(scene.pack_write("mine").unwrap().contains(r#""name": "quiet""#));
    scene
        .command(r#"[{"op": "reset"}, {"op": "place", "pack": "mine", "component": "quiet", "id": "q"}]"#)
        .unwrap();
    scene.render(SIZE).unwrap();
    assert!(scene
        .make_component(r#"{"element": "q", "name": "copy"}"#)
        .unwrap()
        .contains(r#""text":"hush""#));
    scene.pack_remove("mine", "quiet").unwrap();
    assert!(scene.pack_write("mine").is_err());
}

/// Component packs (docs/PACKS.md): register, expand, place in two palettes, unregister.
#[test]
fn packs_register_expand_and_place() {
    let mut scene = fresh();
    let refused = scene
        .register_pack(r#"{"format": "argand.pack.v0"}"#)
        .unwrap_err();
    assert!(
        refused.message.starts_with("$.format"),
        "{}",
        refused.message
    );
    scene.register_pack(PACK).unwrap();
    assert!(scene
        .help()
        .unwrap()
        .contains(r#""packs":[{"name":"binding-test""#));
    let expanded = scene
        .expand(r#"{"pack": "binding-test", "component": "word", "id": "w", "palette": "ember"}"#)
        .unwrap();
    assert!(
        expanded.contains(r#""root":"w""#) && expanded.contains(r#""text":"night""#),
        "{expanded}"
    );
    let mut inks = Vec::new();
    for palette in ["ember", "frost"] {
        scene
            .command(&format!(
                r#"[{{"op": "reset"}}, {{"op": "place", "pack": "binding-test", "component": "word", "id": "w", "palette": "{palette}", "params": {{"text": "dawn"}}}}]"#
            ))
            .unwrap();
        assert!(row_has(&mut scene, 0, "dawn"));
        let frame = scene.render(SIZE).unwrap();
        let ink = frame
            .cell(argand::Point { x: 0, y: 0 })
            .unwrap()
            .style
            .foreground;
        inks.push((ink.red, ink.green, ink.blue));
    }
    assert_ne!(inks[0], inks[1]);
    scene.unregister_pack("binding-test").unwrap();
    assert!(scene.unregister_pack("binding-test").is_err());
    let gone = scene
        .command(r#"{"op": "place", "pack": "binding-test", "component": "word", "id": "v"}"#)
        .unwrap_err();
    assert!(gone.message.starts_with("$.pack"), "{}", gone.message);
}

/// Import reads a program's scene commands without running it, and refuses what it cannot read.
#[test]
fn import_reads_a_program_and_refuses_other_files() {
    let mut scene = fresh();
    let source = "title = \"Harbour\"\nscene.command('{\"op\":\"label\",\"id\":\"t\",\"text\":\"%s\",\"value\":%d}' % (title, n))\n";
    let read = scene.import("main.py", source.as_bytes()).unwrap();
    for want in [
        r#""language":"python""#,
        r#""line":2,"command":{"op":"label","id":"t","text":"Harbour"}"#,
        "is set once, on line 1",
        "is computed (from",
    ] {
        assert!(read.contains(want), "{read} lacks {want}");
    }
    let refused = scene.import("notes.txt", source.as_bytes()).unwrap_err();
    assert!(
        refused
            .message
            .contains("not a C, Rust, Go, Python or TypeScript source"),
        "{}",
        refused.message
    );
    let binary = scene.import("data.rs", b"fn main() {}\n\0").unwrap_err();
    assert!(
        binary.message.contains("not text: a NUL byte at line 2"),
        "{}",
        binary.message
    );
}

#[test]
fn live_data_runs_on_a_pinned_clock_and_refuses_bad_lists() {
    use argand::{SceneFeedOptions, SceneFeeds};
    let mut scene = built();
    let list = r#"[{"op":"label","id":"title","field":"text","source":"clock","format":"%H:%M:%S"},
                  {"op":"progress","id":"bar","field":"value","source":"counter","min":10,"max":30,"step":10,"intervalUs":100000}]"#;
    let pinned = SceneFeedOptions {
        wall_seconds: 3600,
        utc_offset_seconds: 0,
    };
    let mut feeds = SceneFeeds::new(list, pinned).unwrap();
    assert_eq!(feeds.len(), 2);
    feeds.run(&mut scene, 0).unwrap();
    assert!(any_row(&mut scene, "01:00:00"));
    assert!(scene.info().unwrap().contains("\"value\":10"));
    feeds.run(&mut scene, 1_000_000).unwrap();
    assert!(any_row(&mut scene, "01:00:01"));
    assert!(scene.info().unwrap().contains("\"value\":20"));
    assert_eq!(feeds.error(), "");
    // A write the element refuses names it; the scene says why.
    let mut wrong = SceneFeeds::new(
        r#"[{"op":"label","id":"title","field":"text","source":"counter"}]"#,
        SceneFeedOptions::default(),
    )
    .unwrap();
    assert!(wrong.run(&mut scene, 2_000_000).is_err());
    assert!(wrong.error().starts_with("title.text: "));
    for bad in [
        "",
        "{}",
        r#"[{"op":"label","id":"title","field":"text","source":"weather"}]"#,
        r#"[{"op":"label","id":"title","source":"walk"}]"#,
    ] {
        let refused = SceneFeeds::new(bad, SceneFeedOptions::default());
        assert!(
            matches!(refused, Err(e) if e.code() == raw::ARGAND_RESULT_INVALID_ARGUMENT as u32),
            "{bad} was not refused"
        );
    }
}

#[test]
fn a_part_that_nobody_sees_is_named() {
    let mut scene = fresh();
    scene.command(r##"[{"op":"box","id":"page","kind":"column"},{"op":"label","id":"ghost","parent":"page","text":"boo","foreground":"#00000000"},{"op":"label","id":"seen","parent":"page","text":"here","foreground":"#ffffff"}]"##).unwrap();
    scene.render(SIZE).unwrap();
    assert_eq!(
        scene.blank().unwrap(),
        r#"[{"id":"ghost","op":"label","why":"nothing-drawn","bounds":[0,0,3,1]}]"#
    );
    scene.command(r##"{"op":"label","id":"ghost","foreground":"#ffffff"}"##).unwrap();
    scene.render(SIZE).unwrap();
    assert_eq!(scene.blank().unwrap(), "[]");
}

#[test]
fn a_host_may_sleep_between_two_changes() {
    let mut scene = built();
    let motion = raw::ARGAND_MOTION_FULL;
    scene.advance(1_000, motion).unwrap();
    assert!(scene.frame().is_none());
    assert_ne!(scene.pending(), raw::ARGAND_INVALIDATE_NONE);
    scene.render(SIZE).unwrap();
    assert_eq!(scene.pending(), raw::ARGAND_INVALIDATE_NONE);
    assert_eq!(scene.damage().unwrap().generation, 1);
    assert!(scene.frame().unwrap().rows()[0].starts_with("name=lamp"));
    assert_eq!(scene.next_update(), None);
    scene
        .command(r#"{"op":"schedule","id":7,"atUs":500000,"command":{"op":"set","path":"/name","value":"late"}}"#)
        .unwrap();
    assert_eq!(scene.next_update(), Some(500_000));
    scene.advance(500_000, motion).unwrap();
    scene.render(SIZE).unwrap();
    assert_eq!(scene.damage().unwrap().generation, 2);
    assert!(scene.frame().unwrap().rows()[0].starts_with("name=late"));
    assert_eq!(scene.next_update(), None);
}

#[test]
fn tab_comes_into_a_scene_and_goes_out_of_it() {
    let mut scene = built();
    scene.advance(1_000, raw::ARGAND_MOTION_FULL).unwrap();
    let leaves = argand::FocusOptions {
        leaves: true,
        ..scene.focus_options()
    };
    scene.set_focus_options(&leaves).unwrap();
    assert!(scene.focus_options().leaves);
    scene.render(SIZE).unwrap();
    scene.focus_outside().unwrap();
    let tab = |scene: &mut Scene| {
        let key = raw::ArgandKeyInput {
            key: raw::ARGAND_KEY_TAB,
            modifiers: 0,
            state: raw::ARGAND_KEY_PRESS,
            place: 0,
        };
        let policy = DispatchPolicy {
            traverse_focus: true,
            ..Default::default()
        };
        let done = scene
            .dispatch(1_000, Input::Key { key, text: "" }, policy)
            .unwrap();
        done.consumed
    };
    assert!(tab(&mut scene));
    assert!(scene.focus_by_key());
    assert!(!scene.takes_text().unwrap());
    assert!(scene.tab_leaves(false).unwrap());
    assert!(!tab(&mut scene));
}

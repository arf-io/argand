//! A program of several screens from Rust, after
//! `tests/consumer/scene_project.c`.

use argand::raw;
use argand::{DispatchPolicy, Input, SceneProject, Size};

const DOCUMENT: &str = r##"{"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 3},
 "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
            {"id": "boat", "kind": "text", "longest": 20, "first": "none", "by": "program"}],
 "connections": [{"id": "weather", "reads": "json", "take": [{"from": "/wind", "to": "wind"}]}],
 "screens": [
   {"id": "menu", "commands": [
     {"op": "box", "id": "col", "kind": "column"},
     {"op": "label", "id": "wind", "parent": "col", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}},
     {"op": "label", "id": "state", "parent": "col", "text": {"expression": {"path": "/source/weather/state"}}},
     {"op": "trigger", "id": 1, "event": "/key/m", "whenExpression": true,
      "commands": [{"op": "emit-intent", "event": "/project/go", "payload": "to-map"}]}]},
   {"id": "map", "commands": [
     {"op": "label", "id": "here", "text": {"expression": {"concat": ["Boat ", {"path": "/shared/boat"}]}}}]}],
 "rules": [{"op": "trigger", "id": 1, "event": "/host/call", "whenExpression": true,
            "commands": [{"op": "emit-intent", "event": "/out/called", "value": 3, "payload": "Tern"}]}],
 "moves": [{"id": "to-map", "from": "menu", "to": "map"}]}"##;

fn row(project: &mut SceneProject, y: i32) -> String {
    let columns = project.size().columns as i32;
    let (frame, _) = project.render().unwrap();
    let frame = frame.frame();
    let mut line = String::new();
    for x in 0..columns {
        let cell = frame.cell(argand::Point { x, y }).unwrap();
        line.push_str(if cell.glyph.is_empty() {
            " "
        } else {
            cell.glyph
        });
    }
    line.trim_end().to_owned()
}

#[test]
fn two_screens_share_data_and_a_source() {
    let mut project = SceneProject::new(DOCUMENT).unwrap();
    let full = raw::ARGAND_MOTION_FULL;
    assert_eq!(project.screens(), ["menu", "map"]);
    assert_eq!(project.screen(), "menu");
    assert_eq!(
        project.size(),
        Size {
            columns: 30,
            rows: 3
        }
    );
    project.advance(16_667, full).unwrap();
    assert_eq!(row(&mut project, 0), "Wind 12");
    assert_eq!(row(&mut project, 1), "waiting");
    let first = project.generation().unwrap();
    project.advance(33_333, full).unwrap();
    assert_eq!(project.generation().unwrap(), first);
    project.deliver("weather", br#"{"wind":7}"#).unwrap();
    project.set("boat", r#""Tern""#).unwrap();
    project.advance(50_000, full).unwrap();
    assert_eq!(row(&mut project, 0), "Wind 7");
    assert_eq!(row(&mut project, 1), "live");
    assert_ne!(project.generation().unwrap(), first);
    project.fault("weather", "no answer").unwrap();
    project.advance(66_667, full).unwrap();
    assert_eq!(row(&mut project, 1), "failed");
    let key = raw::ArgandKeyInput {
        key: u32::from('m'),
        state: raw::ARGAND_KEY_PRESS,
        ..Default::default()
    };
    project
        .dispatch(
            66_667,
            Input::Key { key, text: "m" },
            DispatchPolicy::default(),
        )
        .unwrap();
    project.advance(83_333, full).unwrap();
    assert_eq!(
        (project.screen(), project.moving(), project.time()),
        ("map", false, 83_333)
    );
    assert_eq!(row(&mut project, 0), "Boat Tern");
    project.raise("/host/call", 0.0, "").unwrap();
    project.go("back").unwrap();
    project.advance(100_000, full).unwrap();
    assert_eq!(project.screen(), "menu");
    let mut events = Vec::new();
    while let Some(event) = project.next_event().unwrap() {
        events.push(event);
    }
    let names: Vec<_> = events.iter().map(|event| event.name.as_str()).collect();
    assert_eq!(
        names,
        ["/key/m", "/project/moved", "/out/called", "/project/moved"]
    );
    assert_eq!(
        (
            events[2].value,
            events[2].payload.as_str(),
            events[2].screen.as_str()
        ),
        (3.0, r#""Tern""#, "")
    );
    assert_eq!((events[1].at, events[1].dropped), (83_333, 0));
}

const LIVE: &str = r##"{"schema":"argand.screens.v1","size":{"columns":30,"rows":3},"screens":[{"id":"one","commands":[
    {"op":"box","id":"col","kind":"column"},{"op":"label","id":"time","parent":"col"},{"op":"prompt","id":"name","parent":"col"},
    {"op":"focus","id":"name"}],"live":[{"op":"label","id":"time","field":"text","source":"clock"}]}]}"##;

#[test]
fn a_clock_what_is_copied_and_the_size_of_a_cell() {
    let mut project = SceneProject::new(LIVE).unwrap();
    project.advance(0, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(row(&mut project, 0), "00:00:00");
    project.set_clock(36_000, -3_600).unwrap();
    let cell = |columns, rows| Size { columns, rows };
    project.set_cell_pixels(cell(9, 20)).unwrap();
    project.advance(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(row(&mut project, 0), "09:00:01");
    assert_eq!(project.copied(), "");
    let mut copied = false;
    for (key, modifiers, text) in [
        ('x', 0, "x"),
        ('a', raw::ARGAND_MOD_CONTROL, ""),
        ('c', raw::ARGAND_MOD_CONTROL, ""),
    ] {
        let key = raw::ArgandKeyInput {
            key: u32::from(key),
            modifiers: modifiers as u32,
            state: raw::ARGAND_KEY_PRESS,
            place: 0,
        };
        let policy = DispatchPolicy {
            clipboard: true,
            ..Default::default()
        };
        copied = project
            .dispatch(1_000_000, Input::Key { key, text }, policy)
            .unwrap()
            .copied;
    }
    assert!(copied);
    assert_eq!(project.copied(), "x");
    assert!(project.set_clock(0, 100_000).is_err());
    assert!(project.set_cell_pixels(cell(9, 0)).is_err());
}

#[test]
fn a_script_plays_and_says_when_to_dump() {
    let mut project = SceneProject::new(LIVE).unwrap();
    let lines = "# Hello.\nat 0 text ahoy\nat 100 dump then.cells\nat 100 key x\n";
    project.script(lines).unwrap();
    project.advance(0, raw::ARGAND_MOTION_FULL).unwrap();
    project.advance(100_000, raw::ARGAND_MOTION_FULL).unwrap();
    let typed = row(&mut project, 1);
    assert!(
        typed.contains("ahoy") && !typed.contains("ahoyx"),
        "{typed}"
    );
    assert_eq!(
        project.script_dump().unwrap().as_deref(),
        Some("then.cells")
    );
    assert_eq!(project.script_dump().unwrap(), None);
    assert_eq!(project.script_left(), 1);
    project.advance(200_000, raw::ARGAND_MOTION_FULL).unwrap();
    assert!(row(&mut project, 1).contains("ahoyx"));
    let refused = project.script("at 0 key b\nat 0 go nowhere").unwrap_err();
    assert!(refused.to_string().contains("line 2: "), "{refused}");
}

#[test]
fn the_vocabularies_of_the_features_are_there() {
    let linked: &[&str] = &[
        #[cfg(feature = "graph")]
        "graph",
        #[cfg(feature = "spatial")]
        "model-view",
        #[cfg(feature = "simulation")]
        "simulation-view",
    ];
    for op in linked {
        let document = format!(
            r#"{{"schema":"argand.screens.v1","size":{{"columns":9,"rows":3}},"screens":[{{"id":"one","commands":[{{"op":"{op}","id":"part","nowhere":1}}]}}]}}"#
        );
        let refused = SceneProject::new(&document).unwrap_err();
        assert!(
            refused.message.contains("nowhere"),
            "{op}: {}",
            refused.message
        );
    }
}

#[test]
fn refusals_say_where_and_why() {
    let wrong = DOCUMENT.replace(r#""to": "map"}]"#, r#""to": "moon"}]"#);
    let refused = SceneProject::new(&wrong).unwrap_err();
    assert!(
        refused.message.starts_with("$.moves[0].to: "),
        "{}",
        refused.message
    );
    for bad in ["", "{}", "[]"] {
        let refused = SceneProject::new(bad).unwrap_err();
        assert_eq!(
            refused.native.unwrap().code(),
            raw::ARGAND_RESULT_INVALID_ARGUMENT as u32,
            "{bad}"
        );
    }
    let mut project = SceneProject::new(DOCUMENT).unwrap();
    let refused = project.set("wind", "7").unwrap_err();
    assert_eq!(refused.message, project.error());
    assert!(!refused.message.is_empty());
    assert!(project.set("moon", "1").is_err());
    assert!(project.deliver("moon", b"").is_err());
    assert!(project.fault("moon", "no").is_err());
    assert!(project.go("moon").is_err());
    assert!(project.go("mo\0on").is_err());
    assert!(project.raise("moon", 0.0, "").is_err());
}

#[test]
fn mock_data_is_the_same_in_every_language() {
    let mut project = SceneProject::new(
        r##"{"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 2},
 "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
            {"id": "note", "kind": "text", "by": "connection"},
            {"id": "state", "kind": "one-of", "choices": ["in", "out", "under way"], "by": "connection"},
            {"id": "tides", "kind": "numbers", "low": 0, "high": 5, "longest": 6, "by": "connection"},
            {"id": "swell", "kind": "number", "low": 0, "high": 100, "decimals": 2, "by": "connection"}],
 "connections": [{"id": "weather"}],
 "screens": [{"id": "sea", "commands": [
   {"op": "label", "id": "wind", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}}]}],
 "mock": {"fields": {"swell": {"how": "waves", "wild": 1}}}}"##,
    )
    .unwrap();
    let full = raw::ARGAND_MOTION_FULL;
    assert_eq!(project.mocking(), None);
    project.mock(Some(""), 0).unwrap();
    for (at, wind, note, state, tides, swell) in [
        (
            10,
            "6",
            r#""Two came in and one went out""#,
            r#""under way""#,
            "[0.4,0.2,0,0.2,0.4,0.6]",
            "41.79",
        ),
        (
            3600,
            "8",
            r#""One more is on its way""#,
            r#""out""#,
            "[0.2,0.2,0.2,0.2,0.2,0.2]",
            "2.88",
        ),
    ] {
        project.advance(at * 1_000_000, full).unwrap();
        for (id, want) in [
            ("wind", wind),
            ("note", note),
            ("state", state),
            ("tides", tides),
            ("swell", swell),
        ] {
            assert_eq!(project.value(&format!("/shared/{id}")), Some(want));
        }
        assert_eq!(row(&mut project, 0), format!("Wind {wind}"));
    }
    assert_eq!(project.value("/known/wind"), Some("true"));
    assert_eq!(project.value("/source/weather/state"), Some(r#""mock""#));
    assert_eq!(project.value("/shared/none"), None);
    assert_eq!(project.mocking(), Some("everyday"));
    assert!(project.deliver("weather", b"{}").is_err());
    assert!(project.mock(Some("sunny"), 0).is_err());
    project.mock(Some("error"), 7).unwrap();
    project.advance(3_601_000_000, full).unwrap();
    assert_eq!(
        project.value("/source/weather/why"),
        Some(r#""the server answered 503""#)
    );
    project.mock(None, 0).unwrap();
    project.advance(3_602_000_000, full).unwrap();
    assert_eq!(project.mocking(), None);
    assert_eq!(project.value("/shared/wind"), Some("12"));
    assert_eq!(project.value("/known/wind"), Some("false"));
}

const HINT: &str = r##"{"schema":"argand.screens.v1","size":{"columns":20,"rows":3},"rules":[{"op":"trigger","id":1,"event":"/key/n","whenExpression":true,"commands":[{"op":"emit-intent","event":"/project/go","payload":"b"}]}],"screens":[{"id":"a","commands":[{"op":"label","id":"keys","text":"n next","keys":true}]},{"id":"b","commands":[]}]}"##;

#[test]
fn a_hint_on_a_screen_presses_its_key() {
    let mut project = SceneProject::new(HINT).unwrap();
    project.advance(0, raw::ARGAND_MOTION_FULL).unwrap();
    project.render().unwrap();
    let press = |project: &mut SceneProject, y| {
        let down = raw::ArgandPointerInput {
            id: 1,
            position: raw::ArgandCellPoint { x: 1, y },
            button: raw::ARGAND_BUTTON_PRIMARY,
            pressed: raw::ARGAND_BUTTON_PRIMARY,
            has_position: true,
            ..Default::default()
        };
        let up = raw::ArgandPointerInput { pressed: 0, ..down };
        for input in [Input::PointerDown(down), Input::PointerUp(up)] {
            project
                .dispatch(0, input, DispatchPolicy::default())
                .unwrap();
        }
        project.take_pressed_key()
    };
    let finger = Size {
        columns: 4,
        rows: 3,
    };
    assert!(press(&mut project, 1).is_none());
    project.set_finger_size(finger).unwrap();
    assert!(press(&mut project, 1).is_some());
    project
        .set_finger_size(Size {
            columns: 0,
            rows: 0,
        })
        .unwrap();
    let (key, text) = press(&mut project, 0).unwrap();
    assert_eq!((key.key, text.as_str()), (u32::from('n'), "n"));
    assert!(project.take_pressed_key().is_none());
    let input = Input::Key { key, text: &text };
    project
        .dispatch(0, input, DispatchPolicy::default())
        .unwrap();
    project.advance(20_000, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(project.screen(), "b");
}

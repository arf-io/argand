//! What the screen says, after `tests/consumer/reading.c`.

mod common;

use argand::{raw, role_name, Scene, SceneOptions, Size, Tree};
use common::*;

#[test]
fn a_reading_tells_the_screen() {
    let mut tree = Tree::new().unwrap();
    assert_eq!(tree.read(false).unwrap_err().code(), raw::ARGAND_RESULT_WRONG_PHASE);
    let button = tree.mount_button(None, INTERACTIVE, "Save", None).unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 12, 1);
    tree.set_focus(Some(&button)).unwrap();

    let reading = tree.read(true).unwrap();
    assert_eq!(reading.text, "button \"Save\", focused\n");
    assert_eq!(reading.items.len(), 1);
    let item = &reading.items[0];
    assert_eq!(item.node.as_ref(), Some(&button));
    assert_eq!(item.role, raw::ARGAND_ROLE_BUTTON);
    assert_eq!(item.state, raw::ARGAND_READING_FOCUSED);
    assert_eq!((item.name.as_str(), item.value.as_str()), ("Save", ""));
    assert_eq!((item.level, item.bounds.size.rows, item.places), (0, 1, 0));

    tree.set_name(&button, "Save the draft").unwrap();
    assert_eq!(tree.name(&button).unwrap(), "Save the draft");
    assert_eq!(tree.read(false).unwrap().items[0].name, "Save the draft");
    // The first reading is a copy.
    assert_eq!(item.name, "Save");
    tree.set_name(&button, "").unwrap();
    assert_eq!(tree.name(&button).unwrap(), "");
}

#[test]
fn a_name_belongs_to_a_node_of_its_tree() {
    let mut tree = Tree::new().unwrap();
    let mut other = Tree::new().unwrap();
    let button = other.mount_button(None, INTERACTIVE, "Save", None).unwrap();
    assert!(tree.set_name(&button, "Save").is_err());
    assert_eq!(tree.name(&button).unwrap_err().code(), raw::ARGAND_RESULT_INVALID_ARGUMENT);
}

#[test]
fn roles_have_names() {
    assert_eq!(role_name(raw::ARGAND_ROLE_LIST_ITEM), Some("list item"));
    assert_eq!(role_name(9999), None);
}

#[test]
fn a_scene_is_read_with_the_names_it_gives() {
    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene.command(r#"[{"op":"label","id":"l","text":"12 %","says":"Load"}]"#).unwrap();
    assert_eq!(scene.read(false).unwrap_err().code(), raw::ARGAND_RESULT_WRONG_PHASE);
    scene.render(Size { columns: 12, rows: 1 }).unwrap();
    let reading = scene.read(false).unwrap();
    assert_eq!((reading.items.len(), reading.items[0].name.as_str()), (1, "Load"));
    assert!(reading.items[0].node.is_none());
}

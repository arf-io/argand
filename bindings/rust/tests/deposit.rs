//! The deposit store, after `tests/consumer/deposits.c`.

use argand::raw;
use argand::{
    deposit_fade, Deposit, DepositRules, DepositShape, Deposits, Expired, NativeError, Rgba, Vec3,
};
use std::cell::RefCell;
use std::rc::Rc;

fn triangle() -> DepositShape {
    let mut vertices = [Vec3::default(); 4];
    vertices[1].x = 1.;
    vertices[2].z = 1.;
    DepositShape {
        vertices,
        vertex_count: 3,
        color: Rgba::opaque(1, 2, 3),
        user: 0,
    }
}

fn name(error: NativeError) -> &'static str {
    error.name().unwrap()
}

#[test]
fn caps_merge_into_tiles_and_retention_runs_from_each_entrys_clock() {
    let mut d = Deposits::new(4, 2).unwrap();
    let rules = DepositRules {
        max_individual: 1,
        max_tiles: 1,
        overflow: raw::ARGAND_DEPOSIT_MERGE_TO_TILE,
        retention_us: 1000,
        fade_us: 400,
        ..Default::default()
    };
    d.set_rules(1, &rules).unwrap();
    assert_eq!(d.rules(1).unwrap(), rules);
    let mut leaf = Deposit {
        id: 1,
        surface: 1,
        group: 7,
        kind: 9,
        normal: Vec3 {
            x: 0.,
            y: 1.,
            z: 0.,
        },
        ..Default::default()
    };
    let shape = triangle();
    assert_eq!(
        d.add(&leaf, Some(&shape), 10).unwrap(),
        (raw::ARGAND_DEPOSIT_STORED, 0)
    );
    leaf.id = 2;
    assert_eq!(
        d.add(&leaf, Some(&shape), 20).unwrap(),
        (raw::ARGAND_DEPOSIT_TILED, 0)
    );
    assert_eq!(
        d.add(&leaf, Some(&shape), 30).unwrap(),
        (raw::ARGAND_DEPOSIT_MERGED, 0)
    );
    // Another kind, a normal that disagrees and another key each need another tile, over the cap.
    let mut other_kind = leaf;
    other_kind.kind = 3;
    assert_eq!(
        d.add(&other_kind, Some(&shape), 40).unwrap().0,
        raw::ARGAND_DEPOSIT_REJECTED
    );
    let mut other_normal = leaf;
    other_normal.normal = Vec3 {
        x: 0.,
        y: 0.,
        z: 1.,
    };
    assert_eq!(
        d.add(&other_normal, Some(&shape), 40).unwrap().0,
        raw::ARGAND_DEPOSIT_REJECTED
    );
    let mut other_key = leaf;
    other_key.key[0] = 5;
    assert_eq!(
        d.add(&other_key, Some(&shape), 40).unwrap().0,
        raw::ARGAND_DEPOSIT_REJECTED
    );

    let tile = d.tile(0).unwrap().unwrap();
    assert_eq!(
        (
            tile.count,
            tile.mass,
            tile.at_us,
            tile.opened_us,
            tile.group
        ),
        (2, 2., 30, 20, 7)
    );
    assert!(tile.shape.vertex_count == 3 && tile.shape.color.blue == 3);
    assert!(tile.first.id == 2 && tile.first.at_us == 20);
    assert_eq!(d.count(1).unwrap(), (1, 1));
    assert_eq!(d.capacity().unwrap(), (4, 2));
    assert!((deposit_fade(&rules, 10, 710).unwrap() - 0.75).abs() < 1e-15);
    assert_eq!(deposit_fade(&rules, 10, 1010).unwrap(), 0.);
    let holding = DepositRules {
        retention_us: 1000,
        ..Default::default()
    };
    assert_eq!(deposit_fade(&holding, 10, 1009).unwrap(), 1.);

    d.advance(1010).unwrap();
    assert!(d.get(0).unwrap().is_none());
    assert!(d.tile(0).unwrap().is_some());
    d.advance(1030).unwrap();
    assert!(d.tile(0).unwrap().is_none());

    // Zero rules keep nothing; refusals.
    leaf.surface = 2;
    assert_eq!(
        d.add(&leaf, Some(&shape), 40).unwrap().0,
        raw::ARGAND_DEPOSIT_REJECTED
    );
    assert_eq!(
        name(
            d.set_rules(raw::ARGAND_DEPOSIT_SURFACES, &rules)
                .unwrap_err()
        ),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    let bad_overflow = DepositRules {
        overflow: 7,
        ..Default::default()
    };
    assert!(d.set_rules(1, &bad_overflow).is_err());
    leaf.position.x = f64::NAN;
    assert!(d.add(&leaf, Some(&shape), 40).is_err());
    leaf.position.x = 0.;
    let two_vertices = DepositShape {
        vertex_count: 2,
        ..Default::default()
    };
    assert!(d.add(&leaf, Some(&two_vertices), 40).is_err());
    assert_eq!(name(d.get(4).unwrap_err()), "ARGAND_RESULT_OUT_OF_RANGE");
    assert_eq!(
        name(Deposits::new(raw::ARGAND_DEPOSIT_MAX + 1, 0).err().unwrap()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
}

#[test]
fn the_lowest_free_slot_is_reused_and_caps_count_per_surface() {
    let mut d = Deposits::new(4, 2).unwrap();
    d.set_rules(
        0,
        &DepositRules {
            max_individual: 3,
            ..Default::default()
        },
    )
    .unwrap();
    d.set_rules(
        1,
        &DepositRules {
            max_individual: 1,
            ..Default::default()
        },
    )
    .unwrap();
    for i in 0..3 {
        let deposit = Deposit {
            id: i,
            surface: 0,
            ..Default::default()
        };
        assert_eq!(
            d.add(&deposit, None, 0).unwrap(),
            (raw::ARGAND_DEPOSIT_STORED, i as usize)
        );
    }
    let on_one = Deposit {
        id: 9,
        surface: 1,
        ..Default::default()
    };
    assert_eq!(
        d.add(&on_one, None, 0).unwrap(),
        (raw::ARGAND_DEPOSIT_STORED, 3)
    );
    d.remove(1).unwrap();
    assert_eq!(name(d.remove(1).unwrap_err()), "ARGAND_RESULT_OUT_OF_RANGE");
    assert_eq!(
        d.add(
            &Deposit {
                id: 10,
                surface: 1,
                ..Default::default()
            },
            None,
            0
        )
        .unwrap()
        .0,
        raw::ARGAND_DEPOSIT_REJECTED
    );
    assert_eq!(
        d.add(
            &Deposit {
                id: 11,
                surface: 0,
                ..Default::default()
            },
            None,
            0
        )
        .unwrap(),
        (raw::ARGAND_DEPOSIT_STORED, 1)
    );
}

#[test]
fn piles_average_by_mass_take_from_tiles_and_report_expiry_to_the_hook() {
    let log: Rc<RefCell<Vec<(usize, bool)>>> = Rc::default();
    let fail = Rc::new(RefCell::new(None));
    let (seen, failing) = (log.clone(), fail.clone());
    let hook: Box<argand::ExpiredFn> = Box::new(move |slot, entry| {
        seen.borrow_mut()
            .push((slot, matches!(entry, Expired::Tile(_))));
        match *failing.borrow() {
            Some(code) => Err(NativeError::from_code(code).unwrap()),
            None => Ok(()),
        }
    });
    let mut d = Deposits::with_hook(2, 2, Some(hook)).unwrap();
    d.set_rules(
        0,
        &DepositRules {
            max_tiles: 2,
            overflow: raw::ARGAND_DEPOSIT_MERGE_TO_TILE,
            retention_us: 100,
            normal_agreement: -2.,
            tile_color: raw::ARGAND_DEPOSIT_TILE_MASS_MEAN,
            ..Default::default()
        },
    )
    .unwrap();
    let first = Deposit {
        key: [18, 3, 0, 0],
        mass: 1.,
        color: Rgba::opaque(10, 0, 100),
        ..Default::default()
    };
    assert_eq!(
        d.add(&first, None, 50).unwrap(),
        (raw::ARGAND_DEPOSIT_TILED, 0)
    );
    let second = Deposit {
        key: [18, 3, 0, 0],
        mass: 3.,
        color: Rgba::opaque(20, 255, 0),
        normal: Vec3 {
            x: 0.,
            y: 0.,
            z: 1.,
        },
        ..Default::default()
    };
    assert_eq!(
        d.add(&second, None, 60).unwrap(),
        (raw::ARGAND_DEPOSIT_MERGED, 0)
    );
    let tile = d.tile(0).unwrap().unwrap();
    // (10 + 60) / 4 = 17.5 -> 18, 765 / 4 = 191.25 -> 191, 100 / 4 = 25.
    assert_eq!((tile.mass, tile.count), (4., 2));
    assert_eq!(tile.shape.color, Rgba::opaque(18, 191, 25));
    d.take(0, 1).unwrap();
    let tile = d.tile(0).unwrap().unwrap();
    assert_eq!((tile.mass, tile.count, tile.released), (2., 1, 1));
    assert_eq!(
        name(d.take(0, 2).unwrap_err()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    d.advance(159).unwrap();
    assert!(log.borrow().is_empty());
    *fail.borrow_mut() = Some(9);
    assert_eq!(
        name(d.advance(160).unwrap_err()),
        "ARGAND_RESULT_CALLBACK_FAILED"
    );
    assert!(
        d.tile(0).unwrap().is_some(),
        "a failing hook keeps the entry"
    );
    *fail.borrow_mut() = None;
    d.advance(160).unwrap();
    assert!(d.tile(0).unwrap().is_none());
    assert_eq!(log.borrow().as_slice(), [(0, true), (0, true)]);
}

#[test]
fn captures_copy_and_restore_slot_by_slot() {
    let rules = DepositRules {
        max_individual: 1,
        max_tiles: 2,
        overflow: raw::ARGAND_DEPOSIT_MERGE_TO_TILE,
        tile_color: raw::ARGAND_DEPOSIT_TILE_MASS_MEAN,
        ..Default::default()
    };
    let mut a = Deposits::new(4, 2).unwrap();
    let mut b = Deposits::new(4, 2).unwrap();
    let mut c = Deposits::new(0, 0).unwrap();
    a.set_rules(3, &rules).unwrap();
    a.add(
        &Deposit {
            id: 1,
            surface: 3,
            size: 0.5,
            ..Default::default()
        },
        None,
        5,
    )
    .unwrap();
    let up = Vec3 {
        x: 0.,
        y: 1.,
        z: 0.,
    };
    a.add(
        &Deposit {
            id: 2,
            surface: 3,
            normal: up,
            color: Rgba::opaque(100, 0, 0),
            ..Default::default()
        },
        Some(&triangle()),
        6,
    )
    .unwrap();
    assert_eq!(
        name(a.copy_to(&mut c).unwrap_err()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    a.copy_to(&mut b).unwrap();
    assert_eq!(b.rules(3).unwrap(), rules);
    let deposit = a.get(0).unwrap().unwrap();
    let tile = a.tile(0).unwrap().unwrap();
    let mut restored = Deposits::new(4, 2).unwrap();
    restored.set_rules(3, &rules).unwrap();
    restored.put(0, Some(&deposit)).unwrap();
    restored.put_tile(1, Some(&tile)).unwrap();
    assert!(restored.get(0).unwrap().is_some());
    restored.put(0, None).unwrap();
    assert!(restored.get(0).unwrap().is_none());
    restored.put(0, Some(&deposit)).unwrap();
    for store in [&mut b, &mut restored] {
        let (outcome, slot) = store
            .add(
                &Deposit {
                    id: 3,
                    surface: 3,
                    normal: up,
                    color: Rgba::opaque(0, 0, 0),
                    ..Default::default()
                },
                None,
                7,
            )
            .unwrap();
        assert_eq!(outcome, raw::ARGAND_DEPOSIT_MERGED);
        let tile = store.tile(slot).unwrap().unwrap();
        assert!(tile.count == 2 && tile.shape.color.red == 50 && tile.at_us == 7);
    }
}

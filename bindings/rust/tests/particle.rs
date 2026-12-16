//! Particle programs drawn onto cell layers, after
//! `tests/consumer/particle_program.c`.

use argand::raw;
use argand::{
    CellLayer, DepositRules, Deposits, LayerCell, LayerPaint, NativeError, ParticleEmitter,
    ParticlePrimitive, ParticleProgram, ParticleState, Point, Rgba, Size, Stepping,
};
use std::cell::Cell;
use std::rc::Rc;

fn rgb(value: u32) -> Rgba {
    Rgba::opaque((value >> 16) as u8, (value >> 8) as u8, value as u8)
}

fn packed(color: Rgba) -> u32 {
    u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
}

fn emitter_options() -> raw::ArgandParticleEmitterOptions {
    let mut options = unsafe { raw::argand_particle_emitter_options_default() };
    options.period_us = 0;
    options.births_per_tick = 6;
    options.capacity = 6;
    options.lifetime_min_us = 1000;
    options.lifetime_max_us = 1000;
    options
}

/// Odd particles are dead; even ones sit on a row at x = id.
fn program(shared: Rc<Cell<u32>>, salts: Rc<Cell<u64>>) -> ParticleProgram {
    ParticleProgram::new()
        .evaluate(move |context, sample| {
            let draw = context.random(sample.id, 5)?;
            salts.set(5);
            sample.position = raw::ArgandPoint {
                x: sample.id as f64,
                y: draw * 64. - sample.id as f64 - 5.,
            };
            sample.opacity = 1.;
            sample.tone = sample.id as f64;
            sample.scalar = 'o' as u32;
            Ok(sample.id % 2 == 0)
        })
        .emit_shared(move |_, sink| {
            shared.set(shared.get() + 1);
            sink.add(&ParticlePrimitive {
                kind: raw::ARGAND_PARTICLE_PRIMITIVE_SEGMENT,
                pass: 0,
                from: [0., 1., 0.],
                to: [7.5, 1., 0.],
                opacity: 1.,
                tone: 1.,
                scalar: 0,
            })
        })
}

#[test]
fn a_program_samples_and_paints_a_layer_pass_by_pass() {
    let shared = Rc::new(Cell::new(0));
    let salts = Rc::new(Cell::new(0));
    // A visible random source: the draw is (id + salt) / 64.
    let random: Box<dyn FnMut(u64, u64, u64) -> f64> =
        Box::new(|_, id, salt| ((id + salt) % 64) as f64 / 64.);
    let emitter = ParticleEmitter::new(
        emitter_options(),
        program(shared.clone(), salts.clone()),
        Some(random),
    )
    .unwrap();

    let samples = emitter.sample(10).unwrap();
    assert_eq!(samples.iter().map(|s| s.id).collect::<Vec<_>>(), [0, 2, 4]);
    assert_eq!(samples[2].scalar, 'o' as u32);
    assert_eq!(samples[1].position.y, 0.);
    assert_eq!(salts.get(), 5);
    let (alive, _) = emitter.particle(3, 10).unwrap();
    assert!(!alive);
    assert!(emitter.sample(1000).unwrap().is_empty());

    let mut layer = CellLayer::new(Size {
        columns: 8,
        rows: 3,
    })
    .unwrap();
    let palette = [rgb(0xff0000), rgb(0x00ff00), rgb(0x0000ff)];
    let mut paint = LayerPaint {
        palette: palette.to_vec(),
        passes: 2,
        origin: (0., 1.),
        ..Default::default()
    };
    emitter.paint_layer(10, &mut layer, &paint).unwrap();
    assert_eq!(shared.get(), 1);
    for x in 0..8 {
        let cell: LayerCell = layer.get(Point { x, y: 1 }).unwrap();
        let live = x % 2 == 0 && x < 6;
        assert_eq!(
            cell.scalar,
            if live { 'o' as u32 } else { 32 },
            "column {x}"
        );
        if live {
            assert_eq!(packed(cell.foreground), packed(palette[x as usize % 3]));
        }
        let cell = layer.get(Point { x, y: 2 }).unwrap();
        assert_eq!(cell.scalar, 0x2809);
        assert_eq!(packed(cell.foreground), 0x00ff00);
    }

    // A limit refuses before painting; zero passes is invalid.
    paint.primitive_limit = 2;
    assert_eq!(
        emitter
            .paint_layer(10, &mut layer, &paint)
            .unwrap_err()
            .name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
    paint.primitive_limit = 0;
    paint.passes = 0;
    assert_eq!(
        emitter
            .paint_layer(10, &mut layer, &paint)
            .unwrap_err()
            .name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
}

#[test]
fn a_broken_random_source_fails_the_call_and_a_panicking_program_unwinds() {
    let program = ParticleProgram::new().evaluate(|context, sample| {
        context.random(sample.id, 1)?;
        Ok(true)
    });
    let emitter =
        ParticleEmitter::new(emitter_options(), program, Some(Box::new(|_, _, _| 1.5))).unwrap();
    assert_eq!(
        emitter.sample(10).unwrap_err().name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
    let panicking = ParticleProgram::new().evaluate(|_, _| panic!("program"));
    let emitter = ParticleEmitter::new(emitter_options(), panicking, None).unwrap();
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = emitter.sample(10);
    }));
    assert_eq!(
        unwound.unwrap_err().downcast_ref::<&str>(),
        Some(&"program")
    );
}

#[test]
fn stepping_is_off_and_a_missing_program_is_the_stock_emitter() {
    let emitter = ParticleEmitter::new(emitter_options(), ParticleProgram::new(), None).unwrap();
    let samples = emitter.sample(10).unwrap();
    assert!(!samples.is_empty());
    assert!(emitter
        .deadline(10, raw::ARGAND_MOTION_FULL, 16_000)
        .is_ok());
}

fn stepped_options(capacity: u32) -> raw::ArgandParticleEmitterOptions {
    let mut options = unsafe { raw::argand_particle_emitter_options_default() };
    options.capacity = capacity;
    options
}

/// Ordinal k is born at 10 ms * k, five in all. Each lives three steps and
/// falls a third of a unit per step; odd ordinals die on their first step.
#[test]
fn a_stepped_emitter_runs_birth_spawn_and_integrate_closures_into_a_deposit_store() {
    let integrated = Rc::new(Cell::new(0));
    let counter = integrated.clone();
    let program = ParticleProgram::new()
        .birth(|ordinal| (ordinal < 5).then_some(ordinal * 10_000))
        .spawn(|context, particle| {
            assert_eq!(context.step(), u64::from(particle.born_step));
            assert_eq!(particle.life_steps, 1);
            particle.position[0] = particle.ordinal as f64 - 0.3;
            particle.velocity[1] = -100. / 3.;
            particle.life_steps = 3;
            Ok(())
        })
        .integrate(move |_, particle| {
            counter.set(counter.get() + 1);
            particle.position[1] += particle.velocity[1] / 100.;
            particle.settled = particle.ordinal == 1;
            if particle.settled {
                particle.position[1] = 0.02;
            }
            Ok(particle.ordinal % 2 == 0)
        });
    let mut store = Deposits::new(0, 0).unwrap();
    store
        .set_rules(
            0,
            &DepositRules {
                max_individual: 1,
                ..Default::default()
            },
        )
        .unwrap();
    let mut emitter = ParticleEmitter::stepped(
        stepped_options(2),
        program,
        None,
        Stepping {
            rate: 100,
            quantum: 4.,
            limit: 1000.,
            deposits: Some(store),
        },
    )
    .unwrap();
    // Step 1 (10 ms) bears ordinals 0 and 1; ordinal 1 dies when integrated.
    emitter.advance(10_999).unwrap();
    let states = emitter.states().unwrap();
    assert_eq!((states.len(), integrated.get()), (1, 2));
    assert_eq!(
        (states[0].ordinal, states[0].slot, states[0].born_step),
        (0, 0, 1)
    );
    // Quarter units, half away from zero.
    assert_eq!(
        (
            states[0].position[0],
            states[0].velocity[1],
            states[0].position[1]
        ),
        (-0.25, -33.25, -0.25)
    );
    // Step 2 reuses the freed slot 1.
    emitter.advance(20_000).unwrap();
    let states = emitter.states().unwrap();
    assert_eq!((states[1].ordinal, states[1].slot), (2, 1));
    // Steps 3 and 4 find both slots taken at birth time and reject ordinals 3
    // and 4; ordinal 0 expires at age three.
    emitter.advance(40_000).unwrap();
    let states = emitter.states().unwrap();
    assert_eq!(
        (states.len(), states[0].ordinal, states[0].born_step),
        (1, 2, 2)
    );
    emitter.advance(0).unwrap();
    // The analytic queries have no answer for a simulation.
    for result in [
        emitter.sample(40_000).err(),
        emitter.particle(2, 40_000).err(),
        emitter.deadline(40_000, raw::ARGAND_MOTION_FULL, 0).err(),
    ] {
        assert_eq!(result.unwrap().name(), Some("ARGAND_RESULT_WRONG_PHASE"));
    }
    emitter.advance(50_000).unwrap();
    assert!(emitter.states().unwrap().is_empty());
    // Ordinal 1 settled unquantized; ordinal 3 died without settling.
    let store = emitter.deposits().unwrap();
    assert_eq!(store.count(0).unwrap(), (1, 0));
    let deposit = store.get(0).unwrap().unwrap();
    assert_eq!(
        (
            deposit.particle.ordinal,
            deposit.particle.position[1],
            deposit.particle.settled
        ),
        (1, 0.02, true)
    );
    assert_eq!(
        (deposit.position.y, deposit.id, deposit.at_us),
        (0.02, 2, 10_000)
    );
    let clock = emitter.clock().unwrap();
    assert!(clock.step >= 5);
    // A rate of zero is a time-based emitter, which cannot advance.
    let mut analytic = ParticleEmitter::new(
        stepped_options(2),
        ParticleProgram::new().birth(|_| None).spawn(|_, _| Ok(())),
        None,
    )
    .unwrap();
    assert_eq!(
        analytic.advance(10).unwrap_err().name(),
        Some("ARGAND_RESULT_WRONG_PHASE")
    );
}

#[test]
fn settle_decides_deposits_and_tiles_and_reemit_returns_particles() {
    let keys = [10., 11., 1., 2., 1.5, 3., -1., 4.];
    let birth_at = [0u64, 0, 0, 0, 0, 0, 0, 50_000];
    let settles = Rc::new(Cell::new(0));
    let counter = settles.clone();
    let fail = Rc::new(Cell::new(false));
    let failing = fail.clone();
    let program = ParticleProgram::new()
        .birth(move |ordinal| (ordinal < 8).then(|| birth_at[ordinal as usize]))
        .spawn(move |_, particle| {
            particle.position[0] = keys[particle.ordinal as usize];
            particle.life_steps = 100;
            Ok(())
        })
        .integrate(|context, particle| {
            let mut alive = true;
            if context.step() - u64::from(particle.born_step) >= 1 && particle.ordinal != 99 {
                particle.settled = true;
                alive = false;
            }
            Ok(alive)
        })
        .settle(move |context, particle, deposit, shape| {
            counter.set(counter.get() + 1);
            assert!(particle.settled && deposit.id == particle.serial + 1 && deposit.mass == 1.);
            assert!(shape.vertex_count == 0 && context.state().is_none());
            deposit.key[0] = particle.position[0].floor() as i64;
            deposit.key[1] = 7;
            shape.color = Rgba::opaque(particle.ordinal as u8, 0, 0);
            Ok(particle.position[0] >= 0.)
        })
        .reemit(move |context, tile, index, particle| {
            if failing.get() && index == 1 {
                return Err(NativeError::from_code(9).unwrap());
            }
            assert!(context.state().is_some() && index >= tile.released);
            particle.position[1] = index as f64 + 0.5;
            particle.user = 100 + index;
            Ok(())
        });
    let mut store = Deposits::new(8, 4).unwrap();
    store
        .set_rules(
            0,
            &DepositRules {
                max_individual: 2,
                max_tiles: 2,
                overflow: raw::ARGAND_DEPOSIT_MERGE_TO_TILE,
                ..Default::default()
            },
        )
        .unwrap();
    let mut emitter = ParticleEmitter::stepped(
        stepped_options(8),
        program,
        None,
        Stepping {
            rate: 100,
            quantum: 4.,
            limit: 0.,
            deposits: Some(store),
        },
    )
    .unwrap();
    // Step 2: all seven settle in slot order. 0 and 1 are kept; 2 opens tile
    // 0 (cell 1), 3 tile 1 (cell 2), 4 counts in tile 0, 5 finds no free tile
    // and 6 is refused.
    emitter.advance(20_000).unwrap();
    assert!(emitter.states().unwrap().is_empty());
    assert_eq!(settles.get(), 7);
    let store = emitter.deposits().unwrap();
    assert_eq!(store.count(0).unwrap(), (2, 2));
    assert_eq!(store.get(0).unwrap().unwrap().particle.ordinal, 0);
    let tile = store.tile(0).unwrap().unwrap();
    assert_eq!(
        (tile.key[0], tile.key[1], tile.count, tile.mass),
        (1, 7, 2, 2.)
    );
    assert_eq!((tile.first.particle.ordinal, tile.shape.color.red), (2, 2));
    assert_eq!(store.tile(1).unwrap().unwrap().first.particle.ordinal, 3);

    // Refusals change nothing.
    let up = [0., 5.1, 0.];
    assert!(emitter.reemit(0, 0, up).is_err());
    assert!(emitter.reemit(0, 1, [0., f64::NAN, 0.]).is_err());
    assert_eq!(
        emitter.reemit(2, 1, up).unwrap_err().name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
    assert_eq!(
        emitter.reemit(0, 3, up).unwrap_err().name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
    // A callback error on the second particle undoes the first.
    fail.set(true);
    assert_eq!(
        emitter.reemit(0, 2, up).unwrap_err().name(),
        Some("ARGAND_RESULT_CALLBACK_FAILED")
    );
    fail.set(false);
    assert!(emitter.states().unwrap().is_empty());
    assert_eq!(
        emitter.deposits().unwrap().tile(0).unwrap().unwrap().count,
        2
    );

    // One leaves tile 0: a copy of its first particle with the next serial,
    // born at the current step, at the given velocity, quantized.
    emitter.reemit(0, 1, up).unwrap();
    let states = emitter.states().unwrap();
    assert_eq!(states.len(), 1);
    let one = &states[0];
    assert_eq!(
        (one.slot, one.serial, one.ordinal, one.born_step),
        (0, 7, 2, 2)
    );
    assert!(!one.settled && one.velocity[1] == 5. && one.position[1] == 0.5 && one.user == 100);
    let tile = emitter.deposits().unwrap().tile(0).unwrap().unwrap();
    assert_eq!((tile.count, tile.released, tile.mass), (1, 1, 1.));
    // Step 3: its first integrate is at age one; it settles back into tile 0.
    emitter.advance(30_000).unwrap();
    let tile = emitter.deposits().unwrap().tile(0).unwrap().unwrap();
    assert_eq!(
        (tile.count, tile.at_us, tile.opened_us),
        (2, 30_000, 20_000)
    );
    // Particles can be inserted, removed and restored by hand.
    let slot = emitter
        .insert(&ParticleState {
            life_steps: 5,
            ..Default::default()
        })
        .unwrap();
    assert_eq!(emitter.states().unwrap().len(), 1);
    emitter.remove(slot).unwrap();
    assert!(emitter.states().unwrap().is_empty());
    let clock = emitter.clock().unwrap();
    emitter.restore(&clock, &[]).unwrap();
}

#[test]
fn a_program_paints_its_own_layer_cells_and_a_panicking_birth_unwinds() {
    let layer_cells = Rc::new(Cell::new(0));
    let counter = layer_cells.clone();
    let program = ParticleProgram::new()
        .evaluate(|_, sample| {
            sample.position = raw::ArgandPoint { x: 1., y: 0. };
            sample.opacity = 1.;
            sample.scalar = 'o' as u32;
            Ok(sample.id == 0)
        })
        .paint(move |_, pass, layer, paint| {
            counter.set(counter.get() + 1);
            assert_eq!(pass, 0);
            assert_eq!(paint.passes, 1);
            layer.tint(
                Point { x: 3, y: 0 },
                Rgba::opaque(9, 9, 9),
                1.,
                false,
                paint.rules,
            )
        });
    let mut options = raw_options();
    options.births_per_tick = 2;
    options.capacity = 2;
    let emitter = ParticleEmitter::new(options, program, None).unwrap();
    let mut layer = CellLayer::new(Size {
        columns: 4,
        rows: 1,
    })
    .unwrap();
    emitter
        .paint_layer(10, &mut layer, &LayerPaint::default())
        .unwrap();
    assert_eq!(
        layer.get(Point { x: 3, y: 0 }).unwrap().background,
        Rgba::opaque(9, 9, 9)
    );
    assert_eq!(layer_cells.get(), 1);

    let mut options = stepped_options(1);
    options.capacity = 1;
    let mut panicking = ParticleEmitter::stepped(
        options,
        ParticleProgram::new()
            .birth(|_| panic!("birth"))
            .spawn(|_, _| Ok(())),
        None,
        Stepping {
            rate: 100,
            quantum: 0.,
            limit: 0.,
            deposits: None,
        },
    )
    .unwrap();
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = panicking.advance(50_000);
    }));
    assert_eq!(unwound.unwrap_err().downcast_ref::<&str>(), Some(&"birth"));
}

fn raw_options() -> raw::ArgandParticleEmitterOptions {
    let mut options = emitter_options();
    options.period_us = 0;
    options
}

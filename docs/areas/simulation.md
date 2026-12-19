# Simulation

Water is a pleasure to watch, even when it is made of characters. The simulation
library (`Argand::simulation`, which needs `Argand::spatial`) is a set of models
for water and the things on it: analytic water waves, channel flow with stages and a rate
history, flow sections and their volumes, spray, surface wetness, heat
and foam, water and heat transport between cells, convex hulls with
immersion and buoyancy, floating bodies, and swept contact of particles
with fixed or wave-lifted triangles. Nothing runs on its own: a model
advances only when the caller passes it an explicit time or step.
[Simulation view](simulation-view.md) puts them together as one mounted
component.

<!-- live: look water -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/simulation.h>`](../../include/argand/simulation.h) | Waves (`argand_water_wave_sample`, `argand_water_facets_sample`, `argand_angular_wave_sample`); flow (`argand_flow_sample`, `argand_flow_section_sample`, `argand_flow_prism`, `argand_flow_prism_place`); spray (`argand_spray_sample`, `argand_spray_emit`); water cells (`argand_water_cell_sample`, `argand_water_cell_receive`); surface response (`argand_surface_response_wet`, `_heat`, `_step`, `_shade`); foam (`argand_foam_impact`, `argand_foam_step`, `argand_foam_transport`); transport (`argand_surface_transport_step`, `argand_thermal_exchange`); hulls (`argand_hull_create`, `argand_hull_immerse_water`, `argand_hull_buoyancy`); bodies (`argand_floating_body_step`, `argand_float_sphere_step`); contact (`argand_surface_sweep`, `argand_particle_sweep`) |
| [`<argand/spatial_ribbon.h>`](../../include/argand/spatial_ribbon.h) | `argand_ribbon_triangles`: a channel ribbon from a path, linear or Catmull-Rom, with subdivisions |
| [`<argand/deposit.h>`](../../include/argand/deposit.h) | The deposit store particles settle into |

Contracts: [water waves, channel flow and spray](../CONTRACTS.md#water-waves-channel-flow-and-spray),
[surface water, foam and heat transport](../CONTRACTS.md#surface-water-foam-and-heat-transport).
Configure the SDK with `-DARGAND_BUILD_SIMULATION=OFF` to leave the
library out.

## Options

- **Flow.** `ArgandFlow.method` chooses a uniformized series or a stepped
  exponential solution; `ArgandFlowSection.arithmetic` chooses exact or binary64
  arithmetic for section volumes.
- **Contact.** `ArgandParticleSweepOptions` sets the contacts per step (4 by default, at most 64) and
  a response callback that stops the particle or reflects it with the
  surface's restitution and friction.
- **Numerics.** Wave sweeps, facets and ribbons take an `ArgandMath` record, so
  a caller can choose library, table or series trigonometry and the square
  root.

## The example

[`examples/surface-flow-float`](../../examples/surface-flow-float/README.md)
builds each scene as an options record of the simulation view, with its
weather painters and colours as callbacks.

```sh
cmake -S examples/surface-flow-float -B build-float -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-float
./build-float/surface_flow_float float --time 3000000
./build-float/surface_flow_float waterfall --time 1200000 --dump waterfall.tsv
./build-float/surface_flow_float surface --time 3000000 --state surface.state --particles surface.particles
```

The scenes are `float`, `surface`, `flow`, `waterfall`, `channel`,
`thickness` and `foam`, and seven studies: `retention`, `relift`, `floor`,
`rate`, `endings`, `ellipsoid` and `late`. `--state` writes bodies,
surfaces, foam, water cells, flow ports, thickness and sinks; `--particles`
the live particles and deposits; `--bare` drops the chrome.

## Tests

| Test | What it checks |
|---|---|
| `surface_flow` ([`tests/consumer/surface_flow.c`](../../tests/consumer/surface_flow.c)) | Waves, flow, sections and spray, and the floating-point environment |
| `surface_transport` ([`tests/consumer/surface_transport.c`](../../tests/consumer/surface_transport.c)) | Exchange and transport balances, small transfers, routed midpoints, failures and a stress run |
| `hull_immersion` ([`tests/consumer/hull_immersion.c`](../../tests/consumer/hull_immersion.c)) | Planes, tetrahedra, water patches, narrow immersion, rounding and symmetry, ownership and the largest hull |
| `fluid_coupling` ([`tests/consumer/fluid_coupling.c`](../../tests/consumer/fluid_coupling.c)) | Linear, angular and thermal exchange invariants and coupled body poses |
| `surface_response` ([`tests/consumer/surface_response.c`](../../tests/consumer/surface_response.c)) | Facets, the floating sphere, response, foam, shading and water |
| `surface_contact` ([`tests/consumer/surface_contact.c`](../../tests/consumer/surface_contact.c)) | Flow stage responses and volumes, prism faces, sweeps and contacts, foam transport and facet normals against recorded reference values |
| `spatial_ribbon` ([`tests/consumer/spatial_ribbon.c`](../../tests/consumer/spatial_ribbon.c)) | Linear and Catmull-Rom ribbons against reference vertices |

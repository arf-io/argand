# Surface, flow and float

This is the one to open when you need a minute by the water. There are a float on
waves, a waterfall, rain that collects on leaves and a channel that fills a pool,
with smaller scenes for one thing each, such as foam in a current or snow that
settles. Each scene is one set of options for
the SDK's simulation view (`<argand/simulation_view.h>`), placed on a screen
like any other part.

```sh
cmake -S examples/surface-flow-float -B build-float -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-float
./build-float/surface_flow_float waterfall --time 1200000 --dump waterfall.tsv
./build-float/surface_flow_float surface --time 3000000 --state surface.state --particles surface.particles
./build-float/surface_flow_float float --element float-element.json
```

| Scene | What runs |
|---|---|
| `float` | an 8 × 8 water grid lifted by three waves, curvature and rain foam, three floating spheres, rain splashing on the waves, the travelling node card |
| `surface` | two collectors under leaves, rain and cinders; wetness and heat tint the visible one; leaves settle and merge into tiles; status line |
| `flow` | spray rain from a flow collecting on a cell and evaporating; floor grid |
| `waterfall` | channel ribbon and falling sheet as flow volumes, basin with water cells and a sink, spray from the flow |
| `channel` | a Catmull-Rom channel whose alpha follows its stage, two rate changes, a pool filling and evaporating |
| `thickness` | a water volume over a ribbon whose depth follows the flow and two section changes |
| `foam` | wave foam carried across the ocean grid by a current |
| `retention` | leaves kept 1.5 s on a collector and snow 2 s on the floor, fading out |
| `relift` | leaves settling on the floor and lifted again by the wind |
| `floor` | rain splashing, cinders bouncing, snow settling into floor tiles |
| `rate` | births by rate and three seeded-jitter cycles |
| `endings` | settle, dissolve, gust, quench and disperse, and a stop at 1.5 s |
| `ellipsoid` | the uniform ellipsoid beside the sphere, disc and line |
| `late` | a sink made at 1 s and a spray started at 1.5 s |

Options:
- `--time US`: the view steps at 120 Hz on the tree's clock.
- `--size WxH`: the default is 160x52.
- `--dump PATH`: `x y scalar fg bg` per cell.
- `--state PATH`: bodies, surfaces, foam, water cells, flow ports,
  thickness and its faces, sinks, and the floor's wetness for the studies.
- `--particles PATH`: live particles, deposits and tiles.
- `--bare`: no chrome.
- `--element PATH`: writes the scene as a `simulation-view` element of a
  scene document instead (see `examples/scene-json`).

The example's art lives here; the simulation, the collisions, the
deposits and the drawing order are the SDK's:
- the defaults as data (`stock_surface`, `stock_emitter`, the floor);
- the weather painters (`weather.c`: leaf blades and veins, rain streaks,
  snow stars, cooling cinders);
- the Taylor wave trigonometry, the degree table and the per-particle draw
  (`surfaces.c`);
- the OKLab conversion with its sRGB table (`color.c`);
- the chrome (`chrome.c`).

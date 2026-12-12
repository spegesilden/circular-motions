# Plan: the sphere and the viewer

Two threads. **The sphere:** curves that spiral down a sphere from the north pole, with p
pole-to-pole passes and q windings around the axis. **The viewer:** `tools/cm_view`, an epicycle
or a sphere curve in a window, edited live, flat or in 3D. The viewer copies koch-sierpinski's `tools/ks_view`
(SDL3, OpenGL 3.3 core, Dear ImGui), so nothing in it is new to the sibling projects. Each stage
keeps the structural rule (`CLAUDE.md`): `core/` stays free of windowing, graphics and file I/O,
and the library still builds with no dependencies.

## Stage 1 — the model (done, `cad46aa`)

`cm::core` (`Position`, `Trace`, `SymmetryOrder`, `Reach`, `Parse`), `tools/cm_svg`, `test_epicycle`.

## Stage 2 — vendored ImGui, optional build (done)

| new | from | notes |
|---|---|---|
| `third_party/imgui/`, `imgui_gl3_epoxy.cpp`, `README.md` | koch-sierpinski `third_party/` | byte for byte, same release (v1.92.9b) |
| `third_party/CMakeLists.txt` | the same | target renamed `cm_imgui`, links `PkgConfig::CM_SDL3` / `CM_EPOXY` |
| `tools/CMakeLists.txt` | koch-sierpinski `tools/` | `cm_view` only when pkg-config finds sdl3 and epoxy; otherwise a status line and the rest builds |

- Committed rather than fetched, as in both siblings: no Arch package, and the build stays offline.
- Parent projects never see it: `third_party/` is added from `tools/`, and tools build only at top
  level.

Gating: a clean configure **with** and **without** SDL3 visible (`PKG_CONFIG_PATH=/nonexistent`),
and `ctest` unchanged.

## Stage 3 — `cm_view`, the still figure (done)

One file, `tools/cm_view.cpp`, shaped like `ks_view.cpp`:

- **Kept from ks_view:** the SDL/GL setup with the multisample fallback, the `Compile`/`Program`
  line shader, `Mesh`, `Fit`, pan by drag, zoom about the cursor, the wheel-on-slider helpers
  (`SliderDouble`, `SliderInt`), idle waiting with `SDL_WaitEventTimeout`, no `imgui.ini`.
- **Dropped:** sequences, cells and fills, the slow-build deferral (`kLiveBuildSeconds`,
  `kWheelRestSeconds`). A trace is a few thousand `cos`/`sin` calls, fast enough to redo on every
  slider movement.
- **Controls:** a table of arms, one row each with radius, frequency (integer), phase, and a
  remove button; "add arm"; the samples count; a text field that shows and accepts the
  `R:F[:P]` spec (`cm::Parse`), so a figure can be copied between the viewer and `cm_svg`.
  The window shows the symmetry order and the reach as read-only values.
- **Keys:** `f` fit, `q` quit.

Gating: manual. It opens, sliders redraw live, the spec round-trips with `cm_svg`, resizing
re-fits until the user pans.

## Stage 4 — the sphere curve, in `core/` (done)

A curve on a sphere of radius R, with whole numbers p and q, over t in [0, 1):

    θ = 2π p t   (polar angle, down from the north pole)
    φ = 2π q t   (longitude, around the axis)
    P = R (sin θ cos φ, sin θ sin φ, cos θ)

p is how many times it crosses from pole to pole and back, q how many times it winds around the
axis. p = 1 with a large q is one spiral, north to south and back up the far side. These are Clelia
curves, and they close at t = 1 for every whole p, q.

| new | notes |
|---|---|
| `core/include/cm/sphere.hpp`, `core/src/sphere.cpp` | `Vec3`, `SphereCurve {p, q, radius}`, `Position`, `Trace` |
| `cm::Shadow(curve)` | the curve seen from above the pole, as an `Epicycle`: two arms of radius R/2, frequencies q+p (phase −¼) and q−p (phase +¼). This is the link to the flat figures: every flat rose is the shadow of a sphere curve |
| `tests/test_sphere.cpp` | every point is R from the centre; t = 0 is the north pole; p = 1 reaches the south pole at t = ½; closes at t = 1; `Shadow` matches the x, y of `Position` everywhere |

`Vec3` is plain data. The projection, camera and depth all stay out of `core/`.

## Stage 5 — `tools/cm_sphere`, seeing it without a viewer (done)

As koch-sierpinski's `ks_torus`: an SVG preview (orthographic, the pole tilted toward the viewer,
the back half dimmed) and an OBJ of the curve as a polyline for f3d or Blender.

    cm_sphere --p 3 --q 7 [--tilt DEG] [--samples N] [-o out.svg | --obj out.obj]

Gating: the SVG for p/q = 3/7 seen from the top (`--tilt 90`) has the same shape as
`cm_svg` drawing its `Shadow`.

## Stage 6 — the sphere in `cm_view`, in 3D (done)

The sphere is the mode `cm_view` opens in (`--p`/`--q`, default 3/7); a SPEC on the command line
opens flat instead. Tab switches; "open the shadow flat" carries the shadow across as arms.

- A mode switch in the control window: **flat** (stage 3) or **sphere**.
- Sphere mode: an orbit camera (drag to rotate around the centre, wheel to zoom), a perspective
  view, and a depth test. The sphere is drawn as a faint latitude/longitude grid, and the half of
  the curve behind it is dimmed, as in the preview.
- Controls: p, q (integer sliders), samples, "show grid", "show shadow" (the flat rose under the
  sphere, so the link is visible).
- The line shader grows from 2D to 3D. Flat mode uses the same shader with z = 0 and a fixed
  camera, so the code has one drawing path, not two.
- Keys: `f` resets the camera in sphere mode and fits in flat mode.

## Stage 7 — the motion itself

Epicycles are best shown moving: the arms turning, the pen leaving its line behind.

| new | notes |
|---|---|
| `cm::Joints(e, t)` in `core/` | the centre and every arm's tip at `t`, for drawing the arms. The last joint is `Position(e, t)` |
| `cm::Trace(e, samples, t_end)` in `core/` | the curve from 0 up to `t_end`, for the partial line |
| tests in `test_epicycle` | `Joints().back() == Position()`, consecutive joints are `radius` apart, the partial trace is a prefix of the full one |

- The viewer draws each arm's circle faintly, the rods between joints, and the trace so far.
- Sphere mode: the pen moves down the sphere with the line so far behind it. It uses the same
  partial trace, added to `sphere.hpp` alongside the epicycle one.
- Space plays and pauses, there is a speed slider, and playback loops at `t = 1`. A checkbox
  "show arms" turns off the machinery to show only the figure.

## Stage 8 — saving

- The SVG writing moves from `tools/cm_svg.cpp` into a small `io/` library (`cm_io`), as
  torus-viewer has. `core/` still does no I/O. `cm_svg` and `cm_view` both link it, so a saved
  file is identical to `cm_svg`'s for the same spec.
- `cm_view` gets "save SVG" (to a filename typed in the window). A native file dialog comes later,
  if at all.
- `cm_sphere`'s SVG and OBJ writers move there too, and the viewer saves either one in sphere mode.
- A test renders a fixed spec through `cm_io` and checks the output.

## Stage 9 — decoration

Kept open until stages 3–8 are in use. Candidates: presets (rosettes, stars, near-circles), colour
along the curve (hue by `t`, like ks_view's by-age colouring), line width, light/dark background
matching `cm_svg --light`.

## Open questions

- **App vs viewer.** This plan treats them as one program, `cm_view`. If "the app" means something
  bigger (a gallery, batch export, several figures on one canvas), it is a stage after 6.
- **Any epicycle on the sphere.** For now only p/q curves go on the sphere. Lifting a general
  many-arm epicycle needs a choice of how the plane maps onto the sphere (straight up from below,
  or distance from the centre becoming distance from the pole). Each choice gives a different
  look. Decide after stage 6, with the viewer available to compare them.
- **Integration.** Whether torus-viewer should draw these on the torus, as it does koch-sierpinski's
  figures, needs only `cm::core`. Nothing here is in its way.

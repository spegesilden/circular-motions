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
  view, and a depth test. The sphere itself is not drawn: its latitude/longitude grid was taken
  out after stage 7 (the user's call). The half of the curve behind it is dimmed, as in the
  preview.
- Controls: p, q (integer sliders), samples. The shadow is not drawn under the sphere (the user's
  call); its spec is shown in the panel and opens in flat mode instead.
- The line shader grows from 2D to 3D. Flat mode uses the same shader with z = 0 and a fixed
  camera, so the code has one drawing path, not two.
- Keys: `f` resets the camera in sphere mode and fits in flat mode.

## Stage 6a — colour (done)

Asked for out of order, before the motion: "I also want colors". The palette is
koch-sierpinski's, hsl(200 + 47 k, 75%, 62%), so the figures sit beside its figures, and torus-viewer
can colour a cm figure with the same calls cm_view makes.

| new | notes |
|---|---|
| `core/include/cm/colour.hpp`, `core/src/colour.cpp` | `Rgb`, `Hsl` (CSS Color 4, torus-viewer's `Hsl` restated), `Colouring {kSingle, kAlongT, kPerPart}`, `Parts`, `HueAt`, `ColourAt`. Pure arithmetic on t, so it is allowed in `core/` |
| `tests/test_colour.cpp` | Hsl's reference points and wrap; ks's hue(0); along t is 200 + 360 t and seamless at t = 1; per part steps at k/n; the sphere changes part at the south pole |
| `tools/colour_runs.hpp` | header-only, for the SVG tools: the trace cut into runs of one colour, a path each |

- **Three choices**, the user's: one colour; the hue once round the wheel along t (the nearest
  thing to ks's colour by age, and it shows which way the pen went); a ks hue per part. A part is
  one lobe of the flat figure (its symmetry order, so the lobes repeat) or one pole-to-pole pass on
  the sphere (2p of them).
- `cm_svg` and `cm_sphere` take `--colour single|t|part`, default single, and without it write
  the same bytes as before. `cm_view` has a "colour" choice in both modes, on by default (along t)
  as ks_view's "colour by step" is.

## Stage 7 — the motion itself (done)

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
- As built: the partial trace ends with the pen's own point, `Position(t_end)`, so the line meets
  the pen between samples; at `t_end = 1` that is the closing point and the line is drawn as an
  open strip. `cm_view` opens still on the whole figure (`t = 1`); play starts from 0. A `t` slider
  scrubs (and pauses), "whole" goes back to the still figure, speed is in figures per minute.
  Fitting uses the whole figure, so the view holds still while the pen moves. In sphere mode the
  checkbox is "show pen": there are no arms there.

## Stage 8 — saving (done)

- The SVG writing moves from `tools/cm_svg.cpp` into a small `io/` library (`cm_io`), as
  torus-viewer has. `core/` still does no I/O. `cm_svg` and `cm_view` both link it, so a saved
  file is identical to `cm_svg`'s for the same spec.
- `cm_view` gets "save SVG" (to a filename typed in the window). A native file dialog comes later,
  if at all.
- `cm_sphere`'s SVG and OBJ writers move there too, and the viewer saves either one in sphere mode.
- A test renders a fixed spec through `cm_io` and checks the output.
- As built: `io/` is `cm_io` / `cm::io` (`cm/io.hpp`), added only when tools or tests are built,
  so a parent still gets `cm::core` alone. The writers return text (`Svg(Epicycle, FlatSvg)`,
  `Svg(SphereCurve, SphereSvg)`, `Obj`) and `WriteFile` is the one `fopen`, with torus-viewer's
  `Overwrite {kRefuse, kAllow}` (refusal via `"wbx"`, so there is no check-then-write race).
  `colour_runs.hpp` moved in as a private header; `ParseColouring` is public. `cm_svg` and
  `cm_sphere` keep `-o`'s replacing and write the same bytes as before (checked against saved
  outputs for every option); `cm_sphere` gained `--azimuth` (default -90, its old camera on -y).
- `cm_view`'s "save" section: one file name, "save SVG" in both modes, "save OBJ" on the sphere,
  each setting the extension. It writes the whole figure at the window's samples and colouring;
  the sphere's SVG is cm_sphere's orthographic preview from the camera's tilt and azimuth (the
  window is perspective, so it is close, not identical). An existing file is refused, and a
  second click replaces it. The tooltips give the matching cm_svg / cm_sphere command.
- `test_io`: the flat SVG exactly for a four-sample circle; light colours; runs per part close
  the figure; 360 runs along t; the sphere from above the pole draws its Shadow's points; the
  azimuth wraps; the OBJ's header, vertices on the sphere and closing line; WriteFile refuses,
  replaces, and reports a missing directory.

## Stage 9 — decoration

Kept open until stages 3–8 are in use. Candidates: presets (rosettes, stars, near-circles), line
width, light/dark background matching `cm_svg --light` (with a darker palette for it; stage 6a's is
for a dark ground). Colour is stage 6a.

## Stage 10 — on the song, in torus-viewer (started: torus-viewer stage 90)

**Where it stands.** Built in torus-viewer as its stage 90, which has the detail: the build link,
the figure (an epicycle, or a sphere curve through its `Shadow`) on the torus by koch-sierpinski's
conformal map, the pen as its growth, the four song toggles through torus-viewer's own figure
functions, `cm::ColourAt` for colour, and a `circular_motions` configuration section. It is a
window of its own (Shift+C) rather than a kind inside the ks figure's panel, which the plan below
first said: the ks panel's model, keyframes and walks are ks-specific throughout. Since torus-viewer's
stage 91 a sphere curve is no longer its Shadow on the torus: a sphere replaces the torus and the
curve is fitted to it in the vertex shader (GLSL there, not this repo's CUDA gpu/, which a parent
never builds), so the pen and the song's copies are uniforms. Since its stage 92 the epicycle on
the torus is fitted there on the GPU as well, beside the ks figure: the flat trace is uploaded once
and each copy is an instance the vertex shader maps by koch-sierpinski's conformal arithmetic, so the
song's copies and a radius sweep move no geometry. Since its stage 93 the pen moves none either:
the whole closed curve is uploaded once, each vertex with its t, and the pen draws a prefix of it,
the shader clamping every vertex past the pen onto `cm::Position(e, tau)` -- so the drawn curve
ends at the pen as `Trace(e, samples, t_end)` does, differing only inside the pen's own sample
segment (along the chord to the next sample, in that segment's whole colour). Still to come,
as stages of torus-viewer's: a keyframe holding a cm figure, and the walks drawing one.

Asked for: "I want to fit musically, as in koch-sierpinski". koch-sierpinski has no music of its
own: its figures follow a song **inside torus-viewer** (its stages 79–88), and the user chose the same
for these. So the work is torus-viewer's, done there as one of its own stages, and this repo only
supplies `cm::core` -- nothing audio comes here, and `core/` keeps the structural rule.

- **Linking.** torus-viewer adds `../circular-motions` with `add_subdirectory` beside
  koch-sierpinski (a `CM_SOURCE_DIR` cache path, as `KS_SOURCE_DIR`) and links `cm::core`. Our tests
  and tools stay out, since it is not the top level.
- **The figure.** A cm figure is a kind beside the ks build in torus-viewer's figure panel: an
  epicycle spec, or a sphere curve drawn through its `Shadow`. It goes onto the torus by the same
  conformal chart the ks figure uses (torus-viewer's "never the plain (u, v) chart" rule applies),
  scaled so `Reach` fits where a ks polygon would.
- **On the song**, `FigureMusic`'s four toggles, unchanged in meaning:
  - *a figure per partial*, *loudness* and *pulse* act on copies (place, brightness, size), so a cm
    figure gets them for nothing once it is a figure;
  - *growth* needs a build-up. For ks it is the steps; here it is the pen: `tau` is how far round
    the curve it has drawn, through stage 7's partial `Trace(e, samples, t_end)`. **So stage 7
    comes first.**
- **Colour.** `FigureLook::by_age` reads as stage 6a's `Colouring` for a cm figure, coloured with
  `cm::ColourAt`, so it matches cm_view.
- **The file.** A cm figure writes its spec (`cm::Format`) and its colouring, and every
  configuration from before it reads back to its own bytes, as torus-viewer's figure stages do.

Gating is torus-viewer's: its tests for the figure on the song, extended to a cm figure. Here, only
that `cm::core` builds as a subproject with no warnings under torus-viewer's flags.

## Open questions

- **App vs viewer.** This plan treats them as one program, `cm_view`. If "the app" means something
  bigger (a gallery, batch export, several figures on one canvas), it is a stage after 6.
- **Any epicycle on the sphere.** For now only p/q curves go on the sphere. Lifting a general
  many-arm epicycle needs a choice of how the plane maps onto the sphere (straight up from below,
  or distance from the centre becoming distance from the pole). Each choice gives a different
  look. Decide after stage 6, with the viewer available to compare them.
- **Integration.** Whether torus-viewer should draw these on the torus, as it does koch-sierpinski's
  figures, needs only `cm::core`. Nothing here is in its way.

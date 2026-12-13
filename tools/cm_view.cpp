// cm_view: a sphere curve in 3D, or an epicycle flat, in a window, edited live.
//
//     cm_view [--p P --q Q] [SPEC]
//
// It opens on the sphere (cm/sphere.hpp), at cm_sphere's --p/--q. Given a SPEC it opens flat on
// that epicycle instead. SPEC is cm_svg's: "R:F[:P] ...", so a figure moves between the two by
// copying the text field.
// Shaped like koch-sierpinski's tools/ks_view (SDL3, OpenGL 3.3, Dear ImGui), so nothing here is
// new to the sibling projects. Every point is cm::Trace's: this file only draws what the library
// gives it and holds the controls. A trace is a few thousand cos/sin calls, so it is redone on
// every slider movement, without ks_view's slow-build deferral.
//
// Both modes draw through one line shader with a 4x4 matrix: perspective around the sphere, and
// for the flat figure an orthographic one with z = 0. The half of the sphere curve
// facing away from the camera is dimmed in the shader, as cm_sphere's preview does.
//
// The pen moves: t runs from 0 to 1 and the line is drawn up to it (cm::Trace's partial form),
// with the arms (cm::Joints) turning flat and the pen moving down the sphere. It opens still, on
// the whole figure; space plays from the start and loops at t = 1.
//
// Mouse, sphere: drag to orbit, wheel to move closer. Flat: drag to pan, wheel to zoom about the
// cursor. The wheel over a slider steps its value instead, a tenth as far with shift held.
// Keys: space plays and pauses, f resets the camera (sphere) or fits (flat), tab switches mode,
// q quits.
//
// "save" writes the whole figure through cm_io (cm/io.hpp), the same bytes cm_svg or cm_sphere
// writes for the same settings: flat as an SVG, the sphere as cm_sphere's orthographic preview from
// the camera's direction, or as an OBJ. An existing file is replaced only on a second click.
// "on the GPU" makes the saved file's points on the graphics card (cm/gpu.hpp, CUDA), as the
// tools' --gpu; the picture on screen is always the CPU's trace. It is off by default: the CPU
// saves. CUDA starts on a thread of its own at launch (cm::gpu::Warm), so the first save on the GPU
// doesn't wait the ~100 ms that costs; the box is greyed out until it has.

#include <SDL3/SDL.h>
#include <epoxy/gl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "cm/colour.hpp"
#include "cm/gpu.hpp"
#include "cm/epicycle.hpp"
#include "cm/io.hpp"
#include "cm/sphere.hpp"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

namespace {

constexpr const char* kStartSpec = "1:1 0.5:-7 0.25:17";
constexpr double kPi = 3.14159265358979323846;

struct Vertex {
  float x, y, z, r, g, b;
};

/// Column-major 4x4, as torus-viewer's camera.hpp, so it goes to glUniformMatrix4fv untransposed.
struct Mat4 {
  float m[16] = {};
};

Mat4 Multiply(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int col = 0; col < 4; col++)
    for (int row = 0; row < 4; row++) {
      float sum = 0;
      for (int k = 0; k < 4; k++) sum += a.m[k * 4 + row] * b.m[col * 4 + k];
      r.m[col * 4 + row] = sum;
    }
  return r;
}

/// An orbit camera looking at the centre of the sphere, +z (the pole) up. torus-viewer's, cut down.
struct Camera {
  double azimuth = -1.1;    ///< radians about +z
  double elevation = 0.45;  ///< radians above the equator, clamped short of the poles
  double distance = 5.2;    ///< in sphere radii
  double fov_y = 0.7;       ///< radians

  cm::Vec3 Eye(double radius) const {
    const double h = distance * radius * std::cos(elevation);
    return {h * std::cos(azimuth), h * std::sin(azimuth), distance * radius * std::sin(elevation)};
  }
  void Orbit(double d_azimuth, double d_elevation) {
    azimuth = std::remainder(azimuth + d_azimuth, 2 * kPi);
    // At the pole the view direction is parallel to up and the view basis degenerates.
    const double limit = kPi / 2 - 0.01;
    elevation = std::clamp(elevation + d_elevation, -limit, limit);
  }
  void Zoom(double notches) { distance = std::clamp(distance * std::pow(1.12, -notches), 1.6, 40.0); }

  Mat4 Matrix(double radius, double aspect) const {
    const cm::Vec3 e = Eye(radius);
    const double len = std::sqrt(e.x * e.x + e.y * e.y + e.z * e.z);
    const cm::Vec3 f{-e.x / len, -e.y / len, -e.z / len};
    cm::Vec3 s{f.y, -f.x, 0};  // f x (0, 0, 1)
    const double sl = std::hypot(s.x, s.y);
    s = {s.x / sl, s.y / sl, 0};
    const cm::Vec3 u{s.y * f.z - s.z * f.y, s.z * f.x - s.x * f.z, s.x * f.y - s.y * f.x};
    Mat4 view;
    view.m[0] = float(s.x), view.m[4] = float(s.y), view.m[8] = float(s.z);
    view.m[1] = float(u.x), view.m[5] = float(u.y), view.m[9] = float(u.z);
    view.m[2] = float(-f.x), view.m[6] = float(-f.y), view.m[10] = float(-f.z);
    view.m[12] = float(-(s.x * e.x + s.y * e.y + s.z * e.z));
    view.m[13] = float(-(u.x * e.x + u.y * e.y + u.z * e.z));
    view.m[14] = float(f.x * e.x + f.y * e.y + f.z * e.z);
    view.m[15] = 1;
    // Near and far bracket the sphere, with room to spare.
    const double n = std::max(0.01 * len, len - 2 * radius), fa = len + 2 * radius;
    const double t = 1 / std::tan(fov_y / 2);
    Mat4 proj;
    proj.m[0] = float(t / aspect);
    proj.m[5] = float(t);
    proj.m[10] = float((fa + n) / (n - fa));
    proj.m[11] = -1;
    proj.m[14] = float(2 * fa * n / (n - fa));
    return Multiply(proj, view);
  }
};

enum class Mode { kSphere, kFlat };

struct App {
  Mode mode = Mode::kSphere;

  cm::SphereCurve curve{3, 7, 1};
  Camera camera;

  cm::Epicycle figure;
  int samples = 4000;

  /// The pen's time: the line is drawn from 0 up to t. 1 is the still, whole figure.
  double t = 1;
  bool playing = false;
  double speed = 6;  ///< figures per minute
  /// Flat: each arm's circle, the rods between joints, the pen. Sphere: the pen.
  bool show_arms = true;

  /// The spec field's text. It follows the arms while the field is not being edited; while it is,
  /// each edit that parses replaces the arms, and one that does not leaves them and sets `error`.
  char spec[1024] = "";
  bool spec_editing = false;
  std::string error;

  bool auto_fit = true;
  /// The view: the model point at the window's centre, and pixels (points) per model unit.
  double cx = 0, cy = 0, zoom = 300;
  /// Nobody has panned or zoomed since the last fit, so a resize may fit again. A window manager
  /// that tiles resizes the window after it opens, and the first fit was to the size asked for.
  bool fitted = false;
  /// Fit once after this change, whatever `auto_fit` says: a figure arriving from the sphere.
  bool fit_next = false;

  /// cm/colour.hpp's: one colour, the hue along t, or a hue per lobe (flat) or pass (sphere). On
  /// by default, as ks_view's "colour by step" is.
  cm::Colouring colouring = cm::Colouring::kAlongT;

  bool redraw = true;  ///< the vertex buffer is stale

  /// The file "save" writes, its extension set by the button (.svg or .obj).
  char save_path[512] = "circular-motions.svg";
  /// The path just refused because something is there: saving it again replaces it.
  std::string replace;
  std::string saved;  ///< what the last save did, shown under the buttons
  bool save_failed = false;
  /// Save's points from the graphics card, off by default. `gpu` is the card's name, or why
  /// there is none; both are known once `gpu_starting` is done (PollGpu).
  bool save_on_gpu = false;
  bool have_gpu = false;
  std::string gpu = "starting CUDA...";
  /// cm::gpu::Warm, run at launch off the main thread: the card's name or why not, and whether.
  std::future<std::pair<bool, std::string>> gpu_starting = std::async(std::launch::async, [] {
    std::string about;
    const bool ok = cm::gpu::Warm(&about);
    return std::make_pair(ok, about);
  });
};

/// Takes Warm's answer once it is in, without waiting for it.
void PollGpu(App& app) {
  if (!app.gpu_starting.valid() ||
      app.gpu_starting.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  std::tie(app.have_gpu, app.gpu) = app.gpu_starting.get();
}

void SyncSpec(App& app) {
  std::snprintf(app.spec, sizeof app.spec, "%s", cm::Format(app.figure).c_str());
}

/// The figure changed: the spec field follows it, and the picture is stale.
void Changed(App& app) {
  if (!app.spec_editing) SyncSpec(app);
  app.redraw = true;
}

/// Fits the whole figure, not the part drawn so far, so the view holds still while the pen moves.
void Fit(App& app, int width, int height) {
  double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
  for (const cm::Vec2& p : cm::Trace(app.figure, static_cast<std::size_t>(app.samples))) {
    x0 = std::min(x0, p.x), y0 = std::min(y0, p.y);
    x1 = std::max(x1, p.x), y1 = std::max(y1, p.y);
  }
  if (!(x1 > x0) || !(y1 > y0)) return;
  app.cx = (x0 + x1) / 2, app.cy = (y0 + y1) / 2;
  app.zoom = 0.9 * std::min(width / (x1 - x0), height / (y1 - y0));
  app.fitted = true;
}

/// The flat orthographic view: the model point (cx, cy) at the centre, `zoom` points per unit.
Mat4 FlatMatrix(const App& app, int w, int h) {
  const double sx = 2 * app.zoom / std::max(w, 1), sy = 2 * app.zoom / std::max(h, 1);
  Mat4 r;
  r.m[0] = float(sx), r.m[5] = float(sy), r.m[10] = 1, r.m[15] = 1;
  r.m[12] = float(-app.cx * sx), r.m[13] = float(-app.cy * sy);
  return r;
}

/// The colour at time t: cm_svg's #f2f2f2 for a single colour, otherwise cm::ColourAt. GL
/// interpolates between vertices, so along t is smooth and a part's edge blends over one segment.
cm::Rgb ColourAtT(const App& app, double t, int parts) {
  if (app.colouring == cm::Colouring::kSingle) return {0.95, 0.95, 0.95};
  return cm::ColourAt(app.colouring, t, parts);
}

Vertex At(cm::Vec3 p, cm::Rgb c) {
  return {float(p.x), float(p.y), float(p.z), float(c.r), float(c.g), float(c.b)};
}
Vertex At(cm::Vec2 p, cm::Rgb c) { return At(cm::Vec3{p.x, p.y, 0}, c); }

/// What is drawn for the current figure and time.
struct Picture {
  std::vector<Vertex> line;     ///< the curve so far, an open strip (GL_LINE_STRIP)
  std::vector<Vertex> machine;  ///< arm circles and rods, segment pairs (GL_LINES)
  std::vector<Vertex> pen;      ///< the pen, one point (GL_POINTS)
};

/// The line up to the pen, from cm::Trace's partial form: point i at t = i / n, the last at app.t.
template <typename Point>
void Line(const App& app, const std::vector<Point>& trace, int parts, std::vector<Vertex>& out) {
  const auto n = static_cast<double>(app.samples);
  out.reserve(trace.size());
  for (std::size_t i = 0; i < trace.size(); i++) {
    const double t = i + 1 == trace.size() ? app.t : double(i) / n;
    out.push_back(At(trace[i], ColourAtT(app, t, parts)));
  }
}

void Draw(const App& app, Picture& pic) {
  pic.line.clear(), pic.machine.clear(), pic.pen.clear();
  const auto n = static_cast<std::size_t>(app.samples);
  if (app.mode == Mode::kSphere) {
    const int parts = cm::Parts(app.curve);
    const auto trace = cm::Trace(app.curve, n, app.t);
    Line(app, trace, parts, pic.line);
    if (app.show_arms) pic.pen.push_back(At(trace.back(), {1, 1, 1}));
    return;
  }
  const int parts = cm::Parts(app.figure);
  const auto trace = cm::Trace(app.figure, n, app.t);
  Line(app, trace, parts, pic.line);
  if (!app.show_arms) return;
  // Each arm's circle (where its tip can be, about its own base), faint, then the rods over them.
  const auto joints = cm::Joints(app.figure, app.t);
  constexpr int kSteps = 96;
  const cm::Rgb faint{0.2, 0.2, 0.23}, rod{0.7, 0.7, 0.72};
  for (std::size_t k = 0; k < app.figure.arms.size(); k++) {
    const double r = std::abs(app.figure.arms[k].radius);
    if (r == 0) continue;
    const cm::Vec2 c = joints[k];
    for (int i = 0; i < kSteps; i++) {
      const double a0 = 2 * kPi * i / kSteps, a1 = 2 * kPi * (i + 1) / kSteps;
      pic.machine.push_back(At(cm::Vec2{c.x + r * std::cos(a0), c.y + r * std::sin(a0)}, faint));
      pic.machine.push_back(At(cm::Vec2{c.x + r * std::cos(a1), c.y + r * std::sin(a1)}, faint));
    }
  }
  for (std::size_t k = 0; k + 1 < joints.size(); k++) {
    pic.machine.push_back(At(joints[k], rod));
    pic.machine.push_back(At(joints[k + 1], rod));
  }
  pic.pen.push_back(At(joints.back(), {1, 1, 1}));
}

/// The colour choice, in both modes' "view" section. Redraws without retracing.
void ColourChoice(App& app, const char* part_name) {
  int c = static_cast<int>(app.colouring);
  const char* names[] = {"single", "along t", part_name};
  ImGui::SetNextItemWidth(160);
  if (ImGui::Combo("colour", &c, names, 3)) {
    app.colouring = static_cast<cm::Colouring>(c);
    app.redraw = true;
  }
  ImGui::SetItemTooltip("koch-sierpinski's palette: hsl(200 + 47 k, 75%%, 62%%) for part k");
}

GLuint Compile(GLenum type, const char* source) {
  const GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &source, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    std::fprintf(stderr, "shader: %s\n", log);
  }
  return s;
}

GLuint Program() {
  const GLuint vs = Compile(GL_VERTEX_SHADER, R"(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 colour;
uniform mat4 transform;  // model to clip space
uniform vec3 eye;        // the camera, in model space
uniform float radius_sq;
uniform float back;      // brightness on the sphere's far side; 1 leaves everything as given
out vec3 v_colour;
void main() {
  gl_Position = transform * vec4(position, 1.0);
  // A point P on a sphere about the origin faces the eye E when P . (E - P) > 0, i.e.
  // P . E > R^2. Eased over a narrow band so the change does not step along the line.
  float facing = smoothstep(-0.03, 0.03, (dot(position, eye) - radius_sq) / radius_sq);
  v_colour = colour * mix(back, 1.0, facing);
})");
  const GLuint fs = Compile(GL_FRAGMENT_SHADER, R"(#version 330 core
in vec3 v_colour;
out vec4 frag;
void main() { frag = vec4(v_colour, 1.0); })");
  const GLuint p = glCreateProgram();
  glAttachShader(p, vs);
  glAttachShader(p, fs);
  glLinkProgram(p);
  glDeleteShader(vs);
  glDeleteShader(fs);
  return p;
}

/// One vertex array and its buffer, holding Vertex records.
struct Mesh {
  GLuint vao = 0, vbo = 0;
  GLsizei count = 0;

  void Create() {
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(3 * sizeof(float)));
  }
  void Upload(const std::vector<Vertex>& v) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(Vertex)), v.data(),
                 GL_DYNAMIC_DRAW);
    count = static_cast<GLsizei>(v.size());
  }
  void Draw(GLenum mode) const {
    if (count == 0) return;
    glBindVertexArray(vao);
    glDrawArrays(mode, 0, count);
  }
};

/// The wheel over the item just drawn, in notches (+ away from the user), or 0 when it is not
/// hovered. Taking the wheel's ownership stops the same turn also scrolling the control window.
float WheelOnItem() {
  if (!ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY)) return 0;
  return ImGui::GetIO().MouseWheel;
}

/// A slider that the wheel also moves, `step` per notch, or a tenth of it with shift held.
/// Returns true when the value changed, by either.
bool SliderDouble(const char* label, double* v, double lo, double hi, const char* format,
                  double step, ImGuiSliderFlags flags = 0) {
  bool changed = ImGui::SliderScalar(label, ImGuiDataType_Double, v, &lo, &hi, format, flags);
  if (const float notches = WheelOnItem(); notches != 0) {
    const double fine = ImGui::GetIO().KeyShift ? 0.1 : 1;
    const double next = std::clamp(*v + notches * step * fine, lo, hi);
    if (next != *v) *v = next, changed = true;
  }
  return changed;
}

/// An integer slider that the wheel also moves, one per notch. A touchpad scrolls in fractions
/// of a notch, so they are summed per slider (in ImGui's storage, under the slider's id) until
/// they make a whole one.
bool SliderInt(const char* label, int* v, int lo, int hi) {
  bool changed = ImGui::SliderInt(label, v, lo, hi);
  if (const float notches = WheelOnItem(); notches != 0) {
    float& rest = *ImGui::GetStateStorage()->GetFloatRef(ImGui::GetItemID(), 0);
    rest += notches;
    const int whole = static_cast<int>(rest);  // toward zero, so a part notch either way waits
    rest -= static_cast<float>(whole);
    const int next = std::clamp(*v + whole, lo, hi);
    if (next != *v) *v = next, changed = true;
  }
  return changed;
}

/// `path` with its extension (if any, after the last '/') replaced by `ext`, e.g. ".obj".
std::string WithExtension(const std::string& path, const char* ext) {
  const std::size_t slash = path.find_last_of('/');
  const std::size_t dot = path.find_last_of('.');
  const bool has = dot != std::string::npos && (slash == std::string::npos || dot > slash + 1);
  return (has ? path.substr(0, dot) : path) + ext;
}

/// --colour's name for a colouring, for the tooltips that give the matching command.
const char* ColourName(cm::Colouring c) {
  return c == cm::Colouring::kAlongT ? "t" : c == cm::Colouring::kPerPart ? "part" : "single";
}

/// Writes the whole figure (not the part drawn so far) to `path`, refusing to replace a file
/// unless it is the one refused last time.
void Save(App& app, const std::string& path, bool obj) {
  std::string text, error;
  const auto n = static_cast<std::size_t>(app.samples);
  const bool gpu = app.save_on_gpu && app.have_gpu;
  const auto failed = [&] {
    app.saved = error;
    app.save_failed = true;
    app.replace.clear();
  };
  if (app.mode == Mode::kFlat) {
    std::vector<cm::Vec2> points;
    if (!gpu) points = cm::Trace(app.figure, n);
    else if (!cm::gpu::Trace(app.figure, n, &points, &error)) return failed();
    cm::io::FlatSvg s;
    s.samples = n;
    s.colouring = app.colouring;
    text = cm::io::Svg(app.figure, points, s);
  } else {
    std::vector<cm::Vec3> points;
    if (!gpu) points = cm::Trace(app.curve, n);
    else if (!cm::gpu::Trace(app.curve, n, &points, &error)) return failed();
    if (obj) {
      text = cm::io::Obj(app.curve, points);
    } else {
      cm::io::SphereSvg s;
      s.samples = n;
      s.colouring = app.colouring;
      s.tilt = app.camera.elevation * 180 / kPi;
      s.azimuth = app.camera.azimuth * 180 / kPi;
      text = cm::io::Svg(app.curve, points, s);
    }
  }
  const auto overwrite = path == app.replace ? cm::io::Overwrite::kAllow : cm::io::Overwrite::kRefuse;
  switch (cm::io::WriteFile(path, text, overwrite, &error)) {
    case cm::io::Written::kOk:
      app.saved = (overwrite == cm::io::Overwrite::kAllow ? "replaced " : "saved ") + path;
      app.save_failed = false;
      app.replace.clear();
      break;
    case cm::io::Written::kExists:
      app.saved = path + " exists: save again to replace it";
      app.save_failed = true;
      app.replace = path;
      break;
    case cm::io::Written::kFailed:
      failed();
      break;
  }
}

/// The "save" section: a file name and a button per format the mode has.
void SaveSection(App& app) {
  ImGui::SeparatorText("save");
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::InputText("##save_path", app.save_path, sizeof app.save_path)) app.replace.clear();
  ImGui::SetItemTooltip("relative to the directory cm_view was started in");
  const std::string path = app.save_path;
  const bool flat = app.mode == Mode::kFlat;
  ImGui::BeginDisabled(path.empty() || (flat && !(cm::Reach(app.figure) > 0)));
  if (ImGui::Button("save SVG")) Save(app, WithExtension(path, ".svg"), false);
  if (flat) {
    ImGui::SetItemTooltip("the whole figure, as cm_svg --samples %d --colour %s \"%s\"",
                          app.samples, ColourName(app.colouring), cm::Format(app.figure).c_str());
  } else {
    ImGui::SetItemTooltip("cm_sphere's preview from the camera's direction (orthographic):\n"
                          "cm_sphere --p %d --q %d --tilt %.1f --azimuth %.1f --samples %d --colour %s",
                          app.curve.p, app.curve.q, app.camera.elevation * 180 / kPi,
                          app.camera.azimuth * 180 / kPi, app.samples, ColourName(app.colouring));
    ImGui::SameLine();
    if (ImGui::Button("save OBJ")) Save(app, WithExtension(path, ".obj"), true);
    ImGui::SetItemTooltip("the curve as a polyline, for f3d or Blender; no colour");
  }
  ImGui::EndDisabled();
  PollGpu(app);
  ImGui::BeginDisabled(!app.have_gpu);
  ImGui::Checkbox("on the GPU", &app.save_on_gpu);
  ImGui::EndDisabled();
  if (app.have_gpu)
    ImGui::SetItemTooltip("the saved file's points made on %s (CUDA), as the tools' --gpu",
                          app.gpu.c_str());
  else
    ImGui::SetItemTooltip("%s", app.gpu.c_str());
  if (!app.saved.empty()) {
    const ImVec4 colour = app.save_failed ? ImVec4(1, 0.5f, 0.4f, 1) : ImVec4(0.6f, 0.9f, 0.6f, 1);
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(colour, "%s", app.saved.c_str());
    ImGui::PopTextWrapPos();
  }
}

/// Space and the play button: from the still figure (t = 1) playing starts at the beginning.
void PlayPause(App& app) {
  app.playing = !app.playing;
  if (app.playing && app.t >= 1) app.t = 0;
  app.redraw = true;
}

/// The "motion" section, the same in both modes.
void Motion(App& app, const char* arms_label) {
  ImGui::SeparatorText("motion");
  if (ImGui::Button(app.playing ? "pause" : "play", ImVec2(60, 0))) PlayPause(app);
  ImGui::SameLine();
  if (ImGui::Button("whole")) {  // back to the still figure
    app.playing = false;
    app.t = 1;
    app.redraw = true;
  }
  ImGui::SameLine();
  if (ImGui::Checkbox(arms_label, &app.show_arms)) app.redraw = true;
  // Taking hold of t stops the playback, so the pen stays where it is put.
  if (SliderDouble("t", &app.t, 0, 1, "%.4f", 0.01)) {
    app.playing = false;
    app.redraw = true;
  }
  ImGui::SetItemTooltip("how far round the figure the pen has gone; 1 is the whole figure");
  SliderDouble("speed", &app.speed, 0.5, 60, "%.1f figures/min", 1, ImGuiSliderFlags_Logarithmic);
}

/// The control window. Returns true when the figure changed, so the trace is stale.
bool Controls(App& app) {
  bool changed = false;
  ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(380, 0), ImGuiCond_FirstUseEver);
  ImGui::Begin("Circular motions");

  int mode = static_cast<int>(app.mode);
  ImGui::RadioButton("sphere (3D)", &mode, static_cast<int>(Mode::kSphere));
  ImGui::SameLine();
  ImGui::RadioButton("flat", &mode, static_cast<int>(Mode::kFlat));
  if (mode != static_cast<int>(app.mode)) {
    app.mode = static_cast<Mode>(mode);
    changed = true;
  }

  if (app.mode == Mode::kSphere) {
    ImGui::SeparatorText("sphere curve");
    changed |= SliderInt("p", &app.curve.p, 1, 20);
    ImGui::SetItemTooltip("pole-to-pole passes: north to south and back, p times");
    changed |= SliderInt("q", &app.curve.q, -40, 40);
    ImGui::SetItemTooltip("windings around the axis");
    ImGui::SeparatorText("view");
    changed |= SliderInt("samples", &app.samples, 100, 20000);
    ColourChoice(app, "per pass");
    Motion(app, "show pen");
    ImGui::Separator();
    ImGui::TextWrapped("shadow (from above the pole): %s", cm::Format(cm::Shadow(app.curve)).c_str());
    if (ImGui::Button("open the shadow flat")) {
      app.figure = cm::Shadow(app.curve);
      app.mode = Mode::kFlat;
      app.fit_next = true;
      changed = true;
    }
    SaveSection(app);
    ImGui::Separator();
    ImGui::TextDisabled("drag to orbit, wheel to zoom, f reset view");
    ImGui::TextDisabled("space play/pause, tab flat/sphere, q quit");
    ImGui::TextDisabled("wheel over a slider steps it");
    ImGui::End();
    return changed;
  }

  ImGui::SeparatorText("arms");
  std::size_t remove = app.figure.arms.size();
  if (ImGui::BeginTable("arms", 4, ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("radius", ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn("frequency", ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn("phase", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    for (std::size_t i = 0; i < app.figure.arms.size(); i++) {
      cm::Arm& a = app.figure.arms[i];
      ImGui::PushID(static_cast<int>(i));
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::SetNextItemWidth(-FLT_MIN);
      changed |= SliderDouble("##radius", &a.radius, 0, 2, "%.3f", 0.01);
      ImGui::TableNextColumn();
      ImGui::SetNextItemWidth(-FLT_MIN);
      changed |= SliderInt("##frequency", &a.frequency, -30, 30);
      ImGui::TableNextColumn();
      ImGui::SetNextItemWidth(-FLT_MIN);
      changed |= SliderDouble("##phase", &a.phase, 0, 1, "%.3f", 0.01);
      ImGui::TableNextColumn();
      ImGui::BeginDisabled(app.figure.arms.size() == 1);  // a figure needs an arm (cm::Parse)
      if (ImGui::SmallButton("x")) remove = i;
      ImGui::EndDisabled();
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (remove < app.figure.arms.size()) {
    app.figure.arms.erase(app.figure.arms.begin() + static_cast<std::ptrdiff_t>(remove));
    changed = true;
  }
  if (ImGui::Button("add arm")) {
    app.figure.arms.push_back({0.25, 5, 0});
    changed = true;
  }
  ImGui::TextDisabled("ctrl+click a slider to type a value past its range");

  ImGui::SeparatorText("spec");
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::InputText("##spec", app.spec, sizeof app.spec)) {
    if (const auto e = cm::Parse(app.spec)) {
      app.figure = *e;
      app.error.clear();
      changed = true;
    } else {
      app.error = "not a spec: R:F[:P] R:F[:P] ...";
    }
  }
  app.spec_editing = ImGui::IsItemActive();
  if (ImGui::IsItemDeactivated()) {  // what was typed is now the arms, or was not a spec: show them
    app.error.clear();
    SyncSpec(app);
  }
  ImGui::SetItemTooltip("cm_svg's spec: radius, whole frequency, optional phase in turns");
  if (!app.error.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", app.error.c_str());

  ImGui::SeparatorText("view");
  changed |= SliderInt("samples", &app.samples, 100, 20000);
  ImGui::Checkbox("fit on change", &app.auto_fit);
  ColourChoice(app, "per lobe");
  Motion(app, "show arms");

  ImGui::Separator();
  const int order = cm::SymmetryOrder(app.figure);
  if (order == 0)
    ImGui::Text("symmetry: a circle");
  else
    ImGui::Text("symmetry: %d-fold", order);
  ImGui::Text("reach: %.4g", cm::Reach(app.figure));
  SaveSection(app);
  ImGui::Separator();
  ImGui::TextDisabled("drag to pan, wheel to zoom, f fit");
  ImGui::TextDisabled("space play/pause, tab flat/sphere, q quit");
  ImGui::TextDisabled("wheel over a slider steps it, shift for finer");
  ImGui::End();
  return changed;
}

}  // namespace

int main(int argc, char** argv) {
  App app;
  std::string spec;
  bool bad = false;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    if ((a == "--p" || a == "--q") && i + 1 < argc) {
      char* end = nullptr;
      const long v = std::strtol(argv[++i], &end, 10);
      if (*end != '\0' || (a == "--p" && v == 0)) bad = true;
      (a == "--p" ? app.curve.p : app.curve.q) = static_cast<int>(v);
    } else {
      spec += (spec.empty() ? "" : " ") + a;
    }
  }
  const auto start = cm::Parse(spec.empty() ? kStartSpec : spec);
  if (bad || !start) {
    std::fprintf(stderr,
                 "usage: cm_view [--p P --q Q] [SPEC]\n"
                 "opens on the sphere curve P/Q (default 3/7); with SPEC, flat on that epicycle\n"
                 "SPEC: \"R:F[:P] ...\" as cm_svg's, default \"%s\"\n",
                 kStartSpec);
    return 2;
  }
  app.figure = *start;
  if (!spec.empty()) app.mode = Mode::kFlat;

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);  // the sphere mode's depth test
  const SDL_WindowFlags flags =
      SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  // Multisampling smooths the lines; a machine that will not give it still gets a window.
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
  SDL_Window* window = SDL_CreateWindow("cm_view", 1280, 860, flags);
  if (!window) {
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    window = SDL_CreateWindow("cm_view", 1280, 860, flags);
  }
  if (!window) {
    std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GLContext context = SDL_GL_CreateContext(window);
  if (!context) {
    std::fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GL_SetSwapInterval(1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;  // no imgui.ini dropped in whatever directory this ran in
  ImGui::StyleColorsDark();
  if (!ImGui_ImplSDL3_InitForOpenGL(window, context) ||
      !ImGui_ImplOpenGL3_Init("#version 330 core")) {
    std::fprintf(stderr, "ImGui backend initialisation failed\n");
    return 1;
  }

  const GLuint program = Program();
  const GLint transform_at = glGetUniformLocation(program, "transform");
  const GLint eye_at = glGetUniformLocation(program, "eye");
  const GLint radius_sq_at = glGetUniformLocation(program, "radius_sq");
  const GLint back_at = glGetUniformLocation(program, "back");
  Mesh curve, machine, pen;
  curve.Create();
  machine.Create();
  pen.Create();
  Picture picture;

  Changed(app);
  int w = 0, h = 0;
  SDL_GetWindowSize(window, &w, &h);
  Fit(app, w, h);

  bool running = true;
  Uint64 last = SDL_GetTicksNS();
  while (running) {
    // Paused, nothing moves on its own: wait for something to happen rather than redraw the same
    // picture at 60 Hz. Playing, the swap's vsync paces the loop.
    if (!app.playing) SDL_WaitEventTimeout(nullptr, 250);
    const Uint64 now = SDL_GetTicksNS();
    // A stall (a window drag, a slow frame) moves the pen a tenth of a second at most.
    const double dt = std::min(double(now - last) * 1e-9, 0.1);
    last = now;
    if (app.playing) {
      app.t += dt * app.speed / 60;
      app.t -= std::floor(app.t);  // loops at t = 1
      app.redraw = true;
    }
    const ImGuiIO& io = ImGui::GetIO();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL3_ProcessEvent(&e);
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_MOUSE_MOTION:
          if (io.WantCaptureMouse || !(e.motion.state & SDL_BUTTON_LMASK)) break;
          if (app.mode == Mode::kSphere) {
            app.camera.Orbit(-e.motion.xrel * 0.008, e.motion.yrel * 0.008);
          } else {
            app.fitted = false;
            app.cx -= e.motion.xrel / app.zoom;
            app.cy += e.motion.yrel / app.zoom;  // y is up in the model, down on screen
          }
          break;
        case SDL_EVENT_MOUSE_WHEEL:
          if (io.WantCaptureMouse) break;
          if (app.mode == Mode::kSphere) {
            app.camera.Zoom(e.wheel.y);
          } else {
            // Zoom about the cursor: the model point under it stays under it.
            float mx = 0, my = 0;
            SDL_GetMouseState(&mx, &my);
            const double px = app.cx + (mx - w / 2.0) / app.zoom;
            const double py = app.cy - (my - h / 2.0) / app.zoom;
            app.fitted = false;
            app.zoom *= std::pow(1.15, e.wheel.y);
            app.cx = px - (mx - w / 2.0) / app.zoom;
            app.cy = py + (my - h / 2.0) / app.zoom;
          }
          break;
        case SDL_EVENT_KEY_DOWN:
          if (io.WantCaptureKeyboard) break;
          if (e.key.key == SDLK_F) {
            if (app.mode == Mode::kSphere)
              app.camera = Camera{};
            else
              Fit(app, w, h);
          }
          if (e.key.key == SDLK_SPACE) PlayPause(app);
          if (e.key.key == SDLK_TAB) {
            app.mode = app.mode == Mode::kSphere ? Mode::kFlat : Mode::kSphere;
            app.redraw = true;
          }
          if (e.key.key == SDLK_Q || e.key.key == SDLK_ESCAPE) running = false;
          break;
        case SDL_EVENT_WINDOW_RESIZED:
          if (app.fitted) {
            SDL_GetWindowSize(window, &w, &h);
            Fit(app, w, h);
          }
          break;
        default: break;
      }
    }
    SDL_GetWindowSize(window, &w, &h);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (Controls(app)) {
      Changed(app);
      if (app.mode == Mode::kFlat && (app.auto_fit || app.fit_next)) Fit(app, w, h);
      app.fit_next = false;
    }
    ImGui::Render();

    if (app.redraw) {
      Draw(app, picture);
      curve.Upload(picture.line);
      machine.Upload(picture.machine);
      pen.Upload(picture.pen);
      app.redraw = false;
    }

    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window, &pw, &ph);
    glViewport(0, 0, pw, ph);
    glPointSize(7.0f * float(pw) / float(std::max(w, 1)));  // in pixels, so scaled on a dense display
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    if (app.mode == Mode::kSphere) {
      const double r = app.curve.radius;
      const cm::Vec3 eye = app.camera.Eye(r);
      const Mat4 m = app.camera.Matrix(r, double(std::max(w, 1)) / std::max(h, 1));
      glEnable(GL_DEPTH_TEST);
      glDepthFunc(GL_LEQUAL);
      glUniformMatrix4fv(transform_at, 1, GL_FALSE, m.m);
      glUniform3f(eye_at, float(eye.x), float(eye.y), float(eye.z));
      glUniform1f(radius_sq_at, float(r * r));
      glUniform1f(back_at, 0.3f);
      curve.Draw(GL_LINE_STRIP);
      pen.Draw(GL_POINTS);
      glDisable(GL_DEPTH_TEST);
    } else {
      const Mat4 m = FlatMatrix(app, w, h);
      glUniformMatrix4fv(transform_at, 1, GL_FALSE, m.m);
      glUniform1f(back_at, 1.0f);
      machine.Draw(GL_LINES);  // under the line, so the figure reads over the machinery
      curve.Draw(GL_LINE_STRIP);
      pen.Draw(GL_POINTS);
    }
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window);
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}

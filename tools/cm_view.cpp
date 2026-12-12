// cm_view: an epicycle in a window, edited live.
//
//     cm_view [SPEC]
//
// SPEC is cm_svg's: "R:F[:P] ...", so a figure moves between the two by copying the text field.
// Shaped like koch-sierpinski's tools/ks_view (SDL3, OpenGL 3.3, Dear ImGui), so nothing here is
// new to the sibling projects. Every point is cm::Trace's: this file only draws what the library
// gives it and holds the controls. A trace is a few thousand cos/sin calls, so it is redone on
// every slider movement, without ks_view's slow-build deferral.
//
// Mouse: drag to pan, wheel to zoom about the cursor. The wheel over a slider steps its value
// instead, a tenth as far with shift held. Keys: f fit, q quit.

#include <SDL3/SDL.h>
#include <epoxy/gl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "cm/epicycle.hpp"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

namespace {

constexpr const char* kStartSpec = "1:1 0.5:-7 0.25:17";

struct Vertex {
  float x, y, r, g, b;
};

struct App {
  cm::Epicycle figure;
  int samples = 4000;
  std::vector<cm::Vec2> trace;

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

  bool redraw = true;  ///< the vertex buffer is stale
};

void SyncSpec(App& app) {
  std::snprintf(app.spec, sizeof app.spec, "%s", cm::Format(app.figure).c_str());
}

void Retrace(App& app) {
  app.trace = cm::Trace(app.figure, static_cast<std::size_t>(app.samples));
  if (!app.spec_editing) SyncSpec(app);
  app.redraw = true;
}

void Fit(App& app, int width, int height) {
  double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
  for (const cm::Vec2& p : app.trace) {
    x0 = std::min(x0, p.x), y0 = std::min(y0, p.y);
    x1 = std::max(x1, p.x), y1 = std::max(y1, p.y);
  }
  if (!(x1 > x0) || !(y1 > y0)) return;
  app.cx = (x0 + x1) / 2, app.cy = (y0 + y1) / 2;
  app.zoom = 0.9 * std::min(width / (x1 - x0), height / (y1 - y0));
  app.fitted = true;
}

/// The trace as one closed line, cm_svg's colour on black.
void Geometry(const App& app, std::vector<Vertex>& lines) {
  lines.clear();
  lines.reserve(app.trace.size());
  for (const cm::Vec2& p : app.trace) lines.push_back({float(p.x), float(p.y), 0.95f, 0.95f, 0.95f});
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
layout(location = 0) in vec2 position;
layout(location = 1) in vec3 colour;
uniform vec2 centre;
uniform vec2 scale;  // model units to clip space
out vec3 v_colour;
void main() {
  gl_Position = vec4((position - centre) * scale, 0.0, 1.0);
  v_colour = colour;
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
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(2 * sizeof(float)));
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
                  double step) {
  bool changed = ImGui::SliderScalar(label, ImGuiDataType_Double, v, &lo, &hi, format);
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

/// The control window. Returns true when the figure changed, so the trace is stale.
bool Controls(App& app) {
  bool changed = false;
  ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(380, 0), ImGuiCond_FirstUseEver);
  ImGui::Begin("Circular motions");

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

  ImGui::Separator();
  const int order = cm::SymmetryOrder(app.figure);
  if (order == 0)
    ImGui::Text("symmetry: a circle");
  else
    ImGui::Text("symmetry: %d-fold", order);
  ImGui::Text("reach: %.4g", cm::Reach(app.figure));
  ImGui::TextDisabled("drag to pan, wheel to zoom, f fit, q quit");
  ImGui::TextDisabled("wheel over a slider steps it, shift for finer");
  ImGui::End();
  return changed;
}

}  // namespace

int main(int argc, char** argv) {
  std::string spec = kStartSpec;
  if (argc > 1) {
    spec.clear();
    for (int i = 1; i < argc; i++) spec += std::string(i > 1 ? " " : "") + argv[i];
  }
  const auto start = cm::Parse(spec);
  if (!start) {
    std::fprintf(stderr,
                 "usage: cm_view [SPEC]\nSPEC: \"R:F[:P] ...\" as cm_svg's, default \"%s\"\n",
                 kStartSpec);
    return 2;
  }

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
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
  const GLint centre_at = glGetUniformLocation(program, "centre");
  const GLint scale_at = glGetUniformLocation(program, "scale");
  Mesh lines;
  lines.Create();
  std::vector<Vertex> line_vertices;

  App app;
  app.figure = *start;
  Retrace(app);
  int w = 0, h = 0;
  SDL_GetWindowSize(window, &w, &h);
  Fit(app, w, h);

  bool running = true;
  while (running) {
    // Nothing moves on its own: wait for something to happen rather than redraw the same picture
    // at 60 Hz.
    SDL_WaitEventTimeout(nullptr, 250);
    const ImGuiIO& io = ImGui::GetIO();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL3_ProcessEvent(&e);
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_MOUSE_MOTION:
          if (!io.WantCaptureMouse && (e.motion.state & SDL_BUTTON_LMASK)) {
            app.fitted = false;
            app.cx -= e.motion.xrel / app.zoom;
            app.cy += e.motion.yrel / app.zoom;  // y is up in the model, down on screen
          }
          break;
        case SDL_EVENT_MOUSE_WHEEL:
          if (!io.WantCaptureMouse) {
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
          if (e.key.key == SDLK_F) Fit(app, w, h);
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
      Retrace(app);
      if (app.auto_fit) Fit(app, w, h);
    }
    ImGui::Render();

    if (app.redraw) {
      Geometry(app, line_vertices);
      lines.Upload(line_vertices);
      app.redraw = false;
    }

    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window, &pw, &ph);
    glViewport(0, 0, pw, ph);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(program);
    glUniform2f(centre_at, float(app.cx), float(app.cy));
    // Window points per model unit, to clip space's 2 across the window.
    glUniform2f(scale_at, float(2 * app.zoom / std::max(w, 1)),
                float(2 * app.zoom / std::max(h, 1)));
    lines.Draw(GL_LINE_LOOP);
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

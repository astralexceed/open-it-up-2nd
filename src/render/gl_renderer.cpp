// Shaders, sprite batches, the 3D dancer with its stage and the flight inherited from the 1st.

#include "render/gl_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace piu {
namespace {

const char* const kVertexShader = R"(
attribute vec2 a_position;
attribute vec2 a_uv;
attribute vec4 a_color;
varying vec2 v_uv;
varying vec4 v_color;
void main() {
  v_uv = a_uv;
  v_color = a_color;
  gl_Position = vec4(a_position.x / 320.0 - 1.0, 1.0 - a_position.y / 240.0, 0.0, 1.0);
}
)";

const char* const kFragmentShader = R"(
#ifdef GL_ES
precision mediump float;
#endif
uniform sampler2D u_texture;
varying vec2 v_uv;
varying vec4 v_color;
void main() {
  gl_FragColor = texture2D(u_texture, v_uv) * v_color;
}
)";

const char* const kSceneVertexShader = R"(
attribute vec3 a_position;
attribute vec2 a_uv;
uniform mat4 u_matrix;
varying vec2 v_uv;
varying float v_depth;
void main() {
  v_uv = a_uv;
  gl_Position = u_matrix * vec4(a_position, 1.0);
  v_depth = gl_Position.w;
}
)";

const char* const kSceneFragmentShader = R"(
#ifdef GL_ES
precision mediump float;
#endif
uniform sampler2D u_texture;
uniform float u_opacity;
varying vec2 v_uv;
varying float v_depth;
void main() {
  vec4 color = texture2D(u_texture, v_uv);
  // Black fog: a straight line in depth that reaches black at 4/5 of the far plane.
  float fog = clamp(1.0 - v_depth / 12.8, 0.0, 1.0);
  // A choice of the port: 90% keeps the flight from competing with the arrows. The player can
  // dim it further from the launcher (u_opacity, 1 by default). Over the black screen, scaling
  // the color is the same as drawing the whole flight at that opacity.
  gl_FragColor = vec4(color.rgb * 0.90 * u_opacity * fog, color.a);
}
)";

// 2nd: the dancer and its stage. No fog and no dimming: textured, unlit, white.
// Only the opacity the player chooses in the launcher dims it (u_opacity, 1 by default).
const char* const kMeshVertexShader = R"(
attribute vec3 a_position;
attribute vec2 a_uv;
uniform mat4 u_matrix;
varying vec2 v_uv;
void main() {
  v_uv = a_uv;
  gl_Position = u_matrix * vec4(a_position, 1.0);
}
)";

const char* const kMeshFragmentShader = R"(
#ifdef GL_ES
precision mediump float;
#endif
uniform sampler2D u_texture;
uniform float u_opacity;
varying vec2 v_uv;
void main() {
  vec4 color = texture2D(u_texture, v_uv);
  gl_FragColor = vec4(color.rgb * u_opacity, color.a);
}
)";

// CRT mode (port option). The picture, already drawn at the size it takes on screen, is
// redrawn through this shader: soft beams on the 480 lines of the original picture, the fine
// grid of a shadow mask and a little glow, on flat glass; the bezel rounds the corners.
// Written for this port.
const char* const kCrtVertexShader = R"(
attribute vec2 a_position;
varying vec2 v_uv;
void main() {
  v_uv = a_position * 0.5 + 0.5;
  gl_Position = vec4(a_position, 0.0, 1.0);
}
)";

const char* const kCrtFragmentShader = R"(
#ifdef GL_ES
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
#endif
uniform sampler2D u_texture;
uniform vec2 u_size;
varying vec2 v_uv;

// Brightness across one line: brighter lines grow wider, like a real beam.
float beam(float line, float luma) {
  float d = fract(line) - 0.5;
  float width = mix(0.32, 0.45, luma);
  return exp(-0.5 * d * d / (width * width));
}

void main() {
  vec2 uv = v_uv;
  vec3 color = texture2D(u_texture, uv).rgb;
  vec2 texel = vec2(2.0 / 640.0, 2.0 / 480.0);
  vec3 glow = (texture2D(u_texture, uv + vec2(texel.x, 0.0)).rgb + texture2D(u_texture, uv - vec2(texel.x, 0.0)).rgb +
               texture2D(u_texture, uv + vec2(0.0, texel.y)).rgb + texture2D(u_texture, uv - vec2(0.0, texel.y)).rgb) * 0.25;
  float luma = dot(color, vec3(0.299, 0.587, 0.114));

  // The 480 lines, counted from the top. Four samples across each screen pixel keep the
  // lines even when a line is not a whole number of pixels tall.
  float line = (1.0 - uv.y) * 480.0;
  float spread = 0.25 * 480.0 / u_size.y;
  float scan = 0.25 * (beam(line - 1.5 * spread, luma) + beam(line - 0.5 * spread, luma) +
                       beam(line + 0.5 * spread, luma) + beam(line + 1.5 * spread, luma));
  // Light bleeding around bright things, before the lines so whites still show them.
  color = min(color + glow * glow * 0.10, 1.0);
  // Subtle lines; with less than one and a half screen pixels per line they fade out.
  float lines = 0.42 * clamp((u_size.y / 480.0 - 1.0) * 2.0, 0.0, 1.0);
  color *= mix(1.0, scan, lines);

  // Shadow mask texture, without color: every third screen column is out of step with the
  // other two, one row on and one row off, which gives the fine staggered grid of a tube.
  float column = mod(floor(gl_FragCoord.x), 3.0);
  float row = mod(floor(gl_FragCoord.y), 2.0);
  bool shaded = (column > 1.5) == (row < 0.5);
  float mask = clamp(u_size.x / 640.0 - 0.5, 0.0, 1.0) * 0.10;
  color *= shaded ? 1.0 - mask : 1.0;
  // Edges a touch darker than the middle.
  float edge = 16.0 * uv.x * uv.y * (1.0 - uv.x) * (1.0 - uv.y);
  color *= mix(0.90, 1.0, pow(edge, 0.25));
  // Gives back a little of the light the lines take away.
  color /= mix(1.0, 0.95, lines / 0.42);
  gl_FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
)";

GLuint compile(GLenum type, const char* source) {
  const GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint ok = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (ok != GL_TRUE) {
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

const void* offset_of(std::size_t offset) { return reinterpret_cast<const void*>(offset); }

GLuint link(const char* vertex_source, const char* fragment_source) {
  const GLuint vertex = compile(GL_VERTEX_SHADER, vertex_source);
  const GLuint fragment = compile(GL_FRAGMENT_SHADER, fragment_source);
  if (vertex == 0 || fragment == 0) return 0;
  const GLuint program = glCreateProgram();
  glAttachShader(program, vertex);
  glAttachShader(program, fragment);
  glLinkProgram(program);
  glDeleteShader(vertex);
  glDeleteShader(fragment);
  GLint linked = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  return linked == GL_TRUE ? program : 0;
}

}  // namespace

bool GlRenderer::init() {
  const GLuint vertex = compile(GL_VERTEX_SHADER, kVertexShader);
  const GLuint fragment = compile(GL_FRAGMENT_SHADER, kFragmentShader);
  if (vertex == 0 || fragment == 0) {
    return false;
  }

  program_ = glCreateProgram();
  glAttachShader(program_, vertex);
  glAttachShader(program_, fragment);
  glLinkProgram(program_);
  glDeleteShader(vertex);
  glDeleteShader(fragment);

  GLint linked = GL_FALSE;
  glGetProgramiv(program_, GL_LINK_STATUS, &linked);
  if (linked != GL_TRUE) {
    return false;
  }

  position_ = glGetAttribLocation(program_, "a_position");
  uv_ = glGetAttribLocation(program_, "a_uv");
  color_ = glGetAttribLocation(program_, "a_color");
  glGenBuffers(1, &buffer_);

  scene_program_ = link(kSceneVertexShader, kSceneFragmentShader);
  if (scene_program_ == 0) return false;
  scene_position_ = glGetAttribLocation(scene_program_, "a_position");
  scene_uv_ = glGetAttribLocation(scene_program_, "a_uv");
  scene_matrix_ = glGetUniformLocation(scene_program_, "u_matrix");
  scene_opacity_uniform_ = glGetUniformLocation(scene_program_, "u_opacity");

  mesh_program_ = link(kMeshVertexShader, kMeshFragmentShader);
  if (mesh_program_ == 0) return false;
  mesh_position_ = glGetAttribLocation(mesh_program_, "a_position");
  mesh_uv_ = glGetAttribLocation(mesh_program_, "a_uv");
  mesh_matrix_ = glGetUniformLocation(mesh_program_, "u_matrix");
  mesh_opacity_ = glGetUniformLocation(mesh_program_, "u_opacity");
  glGenBuffers(1, &mesh_buffer_);

  // The CRT mode is optional: without framebuffers, or if its shader fails, it draws as 4:3.
  framebuffers_ = gl_framebuffers_available();
  if (framebuffers_) {
    crt_program_ = link(kCrtVertexShader, kCrtFragmentShader);
    crt_position_ = crt_program_ != 0 ? glGetAttribLocation(crt_program_, "a_position") : -1;
    crt_size_ = crt_program_ != 0 ? glGetUniformLocation(crt_program_, "u_size") : -1;
    static constexpr float kQuad[12] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f, 1.0f};
    glGenBuffers(1, &quad_buffer_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_buffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
  }

  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  return true;
}

void GlRenderer::set_bezel(const RgbaImage& image, const BezelHole& hole) {
  if (bezel_texture_ == 0) glGenTextures(1, &bezel_texture_);
  glBindTexture(GL_TEXTURE_2D, bezel_texture_);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image.width, image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data());
  bezel_hole_ = hole;

  // The whole bezel over the whole 16:9 box: position x, y, texture u, v and white.
  const float quad[6][8] = {{0, 0, 0, 0, 1, 1, 1, 1},           {kScreenWidth, 0, 1, 0, 1, 1, 1, 1},
                            {0, kScreenHeight, 0, 1, 1, 1, 1, 1}, {0, kScreenHeight, 0, 1, 1, 1, 1, 1},
                            {kScreenWidth, 0, 1, 0, 1, 1, 1, 1},  {kScreenWidth, kScreenHeight, 1, 1, 1, 1, 1, 1}};
  if (bezel_buffer_ == 0) glGenBuffers(1, &bezel_buffer_);
  glBindBuffer(GL_ARRAY_BUFFER, bezel_buffer_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
}

void GlRenderer::set_scene_opacity(float opacity) { scene_opacity_ = std::clamp(opacity, 0.0f, 1.0f); }

GLuint GlRenderer::begin_texture() {
  GLuint texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  return texture;
}

bool GlRenderer::crt_active() const { return crt_filter_ != 0 && framebuffers_ && crt_program_ != 0 && !target_failed_; }

bool GlRenderer::uses_bezel() const { return crt_filter_ == 2 && aspect_ == 1 && crt_active() && bezel_texture_ != 0; }

// The 16:9 box the bezel fills, as large as fits, centered.
GlRenderer::Rect GlRenderer::bezel_rect(int width, int height) const {
  const float box_width = std::min(static_cast<float>(width), height * 16.0f / 9.0f);
  Rect box;
  box.width = static_cast<int>(std::lround(box_width));
  box.height = static_cast<int>(std::lround(box_width * 9.0f / 16.0f));
  box.x = (width - box.width) / 2;
  box.y = (height - box.height) / 2;
  return box;
}

// The 640x480 picture is drawn into the largest box of the chosen shape. With the bezel it
// fills the bezel's window instead.
GlRenderer::Rect GlRenderer::screen_rect(int width, int height) const {
  if (uses_bezel()) {
    const Rect box = bezel_rect(width, height);
    Rect screen;
    screen.x = box.x + static_cast<int>(std::lround(bezel_hole_.left * static_cast<float>(box.width)));
    screen.y = box.y + static_cast<int>(std::lround(bezel_hole_.top * static_cast<float>(box.height)));
    screen.width = std::max(1, static_cast<int>(std::lround((bezel_hole_.right - bezel_hole_.left) * static_cast<float>(box.width))));
    screen.height = std::max(1, static_cast<int>(std::lround((bezel_hole_.bottom - bezel_hole_.top) * static_cast<float>(box.height))));
    return screen;
  }
  if (aspect_ == 2) return Rect{0, 0, width, height};
  const float aspect = aspect_ == 1 ? 16.0f / 9.0f : static_cast<float>(kScreenWidth) / kScreenHeight;
  const float box_width = std::min(static_cast<float>(width), height * aspect);
  Rect screen;
  screen.width = static_cast<int>(std::lround(box_width));
  screen.height = static_cast<int>(std::lround(box_width / aspect));
  screen.x = (width - screen.width) / 2;
  screen.y = (height - screen.height) / 2;
  return screen;
}

void GlRenderer::to_screen(float px, float py, int width, int height, float& x, float& y) const {
  const Rect screen = screen_rect(width, height);
  x = (px - static_cast<float>(screen.x)) / static_cast<float>(screen.width) * kScreenWidth;
  y = (py - static_cast<float>(screen.y)) / static_cast<float>(screen.height) * kScreenHeight;
}

// The texture the CRT mode draws into, remade when the window changes size.
bool GlRenderer::prepare_target(int width, int height) {
  if (target_framebuffer_ != 0 && width == target_width_ && height == target_height_) return true;
  if (target_framebuffer_ == 0) {
    glGenFramebuffers(1, &target_framebuffer_);
    glGenRenderbuffers(1, &target_depth_);
    target_texture_ = begin_texture();
  }
  glBindTexture(GL_TEXTURE_2D, target_texture_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glBindRenderbuffer(GL_RENDERBUFFER, target_depth_);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, width, height);
  glBindFramebuffer(GL_FRAMEBUFFER, target_framebuffer_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target_texture_, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, target_depth_);
  const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!complete) {
    target_failed_ = true;  // Draws as 4:3 from now on.
    return false;
  }
  target_width_ = width;
  target_height_ = height;
  return true;
}

void GlRenderer::render(const DrawList& list, int width, int height) {
  glViewport(0, 0, width, height);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  const Rect screen = screen_rect(width, height);
  if (crt_active() && prepare_target(screen.width, screen.height)) {
    glBindFramebuffer(GL_FRAMEBUFFER, target_framebuffer_);
    glViewport(0, 0, screen.width, screen.height);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_content(list);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    draw_crt(screen, height);
    if (uses_bezel()) draw_bezel(bezel_rect(width, height), height);
    return;
  }

  // OpenGL counts rows from the bottom.
  glViewport(screen.x, height - screen.y - screen.height, screen.width, screen.height);
  draw_content(list);
}

void GlRenderer::draw_content(const DrawList& list) {
  const auto& vertices = list.vertices();
  if (list.scene() != nullptr) {
    draw_scene(list);
  }
  if (!list.mesh_vertices().empty()) {
    draw_meshes(list);
  }
  if (vertices.empty()) {
    return;
  }

  glUseProgram(program_);
  glBindBuffer(GL_ARRAY_BUFFER, buffer_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
               vertices.data(), GL_STREAM_DRAW);
  glEnableVertexAttribArray(static_cast<GLuint>(position_));
  glEnableVertexAttribArray(static_cast<GLuint>(uv_));
  glEnableVertexAttribArray(static_cast<GLuint>(color_));
  const auto stride = static_cast<GLsizei>(sizeof(Vertex));
  glVertexAttribPointer(static_cast<GLuint>(position_), 2, GL_FLOAT, GL_FALSE, stride, offset_of(offsetof(Vertex, x)));
  glVertexAttribPointer(static_cast<GLuint>(uv_), 2, GL_FLOAT, GL_FALSE, stride, offset_of(offsetof(Vertex, u)));
  glVertexAttribPointer(static_cast<GLuint>(color_), 4, GL_FLOAT, GL_FALSE, stride, offset_of(offsetof(Vertex, color)));

  for (const Batch& batch : list.batches()) {
    glBindTexture(GL_TEXTURE_2D, batch.texture);
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(batch.first), static_cast<GLsizei>(batch.count));
  }
}

void GlRenderer::draw_meshes(const DrawList& list) {
  // Depth test on, back faces culled (front faces counter-clockwise),
  // blending as for the rest of the screen.
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);
  glFrontFace(GL_CCW);
  glUseProgram(mesh_program_);
  glUniformMatrix4fv(mesh_matrix_, 1, GL_FALSE, list.mesh_matrix().data());
  glUniform1f(mesh_opacity_, scene_opacity_);
  glBindBuffer(GL_ARRAY_BUFFER, mesh_buffer_);
  const auto& vertices = list.mesh_vertices();
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(MeshVertex)), vertices.data(), GL_STREAM_DRAW);
  glEnableVertexAttribArray(static_cast<GLuint>(mesh_position_));
  glEnableVertexAttribArray(static_cast<GLuint>(mesh_uv_));
  const auto stride = static_cast<GLsizei>(sizeof(MeshVertex));
  glVertexAttribPointer(static_cast<GLuint>(mesh_position_), 3, GL_FLOAT, GL_FALSE, stride, offset_of(offsetof(MeshVertex, x)));
  glVertexAttribPointer(static_cast<GLuint>(mesh_uv_), 2, GL_FLOAT, GL_FALSE, stride, offset_of(offsetof(MeshVertex, u)));
  for (const MeshBatch& batch : list.mesh_batches()) {
    glBindTexture(GL_TEXTURE_2D, batch.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(batch.first), static_cast<GLsizei>(batch.count));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glDisableVertexAttribArray(static_cast<GLuint>(mesh_position_));
  glDisableVertexAttribArray(static_cast<GLuint>(mesh_uv_));
  glDisable(GL_CULL_FACE);
  glDisable(GL_DEPTH_TEST);
}

void GlRenderer::draw_crt(const Rect& screen, int height) {
  glViewport(screen.x, height - screen.y - screen.height, screen.width, screen.height);
  glDisable(GL_BLEND);
  glUseProgram(crt_program_);
  glUniform2f(crt_size_, static_cast<float>(screen.width), static_cast<float>(screen.height));
  glBindBuffer(GL_ARRAY_BUFFER, quad_buffer_);
  glEnableVertexAttribArray(static_cast<GLuint>(crt_position_));
  glVertexAttribPointer(static_cast<GLuint>(crt_position_), 2, GL_FLOAT, GL_FALSE, 0, offset_of(0));
  glBindTexture(GL_TEXTURE_2D, target_texture_);
  glDrawArrays(GL_TRIANGLES, 0, 6);
  glDisableVertexAttribArray(static_cast<GLuint>(crt_position_));
  glEnable(GL_BLEND);
}

// The bezel goes on top: its soft inner shadow falls on the edges of the picture.
void GlRenderer::draw_bezel(const Rect& box, int height) {
  glViewport(box.x, height - box.y - box.height, box.width, box.height);
  glUseProgram(program_);
  glBindBuffer(GL_ARRAY_BUFFER, bezel_buffer_);
  glEnableVertexAttribArray(static_cast<GLuint>(position_));
  glEnableVertexAttribArray(static_cast<GLuint>(uv_));
  glEnableVertexAttribArray(static_cast<GLuint>(color_));
  const auto stride = static_cast<GLsizei>(8 * sizeof(float));
  glVertexAttribPointer(static_cast<GLuint>(position_), 2, GL_FLOAT, GL_FALSE, stride, offset_of(0));
  glVertexAttribPointer(static_cast<GLuint>(uv_), 2, GL_FLOAT, GL_FALSE, stride, offset_of(2 * sizeof(float)));
  glVertexAttribPointer(static_cast<GLuint>(color_), 4, GL_FLOAT, GL_FALSE, stride, offset_of(4 * sizeof(float)));
  glBindTexture(GL_TEXTURE_2D, bezel_texture_);
  glDrawArrays(GL_TRIANGLES, 0, 6);
}

void GlRenderer::draw_scene(const DrawList& list) {
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  // Blending stays on: the flight is mixed by its texture alpha, with no alpha test.
  glUseProgram(scene_program_);
  glUniformMatrix4fv(scene_matrix_, 1, GL_FALSE, list.scene_matrix().data());
  glUniform1f(scene_opacity_uniform_, scene_opacity_);
  glEnableVertexAttribArray(static_cast<GLuint>(scene_position_));
  glEnableVertexAttribArray(static_cast<GLuint>(scene_uv_));

  const Scene& scene = *list.scene();
  const int count = static_cast<int>(scene.models.size());
  for (int n = 0; n < 3; ++n) {
    const SceneModel& model = scene.models[static_cast<std::size_t>((list.scene_base_model() + n) % count)];
    for (const ScenePart& part : model.parts) {
      if (part.texture_id == 0 || part.vertices.empty()) continue;

      auto found = scene_buffers_.find(&part);
      if (found == scene_buffers_.end()) {
        GLuint buffer = 0;
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(part.vertices.size() * sizeof(float)),
                     part.vertices.data(), GL_STATIC_DRAW);
        found = scene_buffers_.emplace(&part, buffer).first;
      }

      glBindBuffer(GL_ARRAY_BUFFER, found->second);
      const auto stride = static_cast<GLsizei>(5 * sizeof(float));
      glVertexAttribPointer(static_cast<GLuint>(scene_position_), 3, GL_FLOAT, GL_FALSE, stride, offset_of(0));
      glVertexAttribPointer(static_cast<GLuint>(scene_uv_), 2, GL_FLOAT, GL_FALSE, stride, offset_of(3 * sizeof(float)));
      glBindTexture(GL_TEXTURE_2D, part.texture_id);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
      glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(part.vertices.size() / 5));
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
  }

  glDisableVertexAttribArray(static_cast<GLuint>(scene_position_));
  glDisableVertexAttribArray(static_cast<GLuint>(scene_uv_));
  glDisable(GL_DEPTH_TEST);
}

}  // namespace piu

// Loads the dancer's files, poses its skeleton, moves its camera and draws it with its stage.

#include "core/dancer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <sstream>

namespace piu {
namespace {

using Mat = std::array<float, 16>;
using Vec3 = std::array<float, 3>;

constexpr float kPi = 3.14159265358979f;
constexpr float kModelHeight = 8.5f;     // The model stands 8.5 up, the camera keys too
constexpr float kRootScaleX = 0.5f;
constexpr float kRootScaleZ = 0.2f;
constexpr float kFovY = 30.0f;
constexpr float kNear = 1.0f;
constexpr float kFar = 100.0f;
constexpr float kCeiling = 25.0f;
constexpr float kSpotStep = 0.5f;
constexpr float kRowStep = 3.218f;
constexpr float kFloorScale = 0.6f;

// The 30 camera plans of NONSTOP.CAM (only the first key of each is used).
constexpr std::array<int, 30> kPlanStart = {0,    301,  601,  901,  1201, 1501, 1801, 2101, 2401, 2701,
                                            3001, 3301, 3601, 3901, 4201, 4501, 5001, 5301, 5601, 5901,
                                            6201, 6501, 6801, 7101, 7401, 8001, 8301, 8601, 8901, 9201};

// Three clips per set.
constexpr std::array<std::array<const char*, 3>, 7> kSets = {{{"b17", "b11", "b21"},
                                                             {"b17", "b06", "b07"},
                                                             {"b18", "b19", "b20"},
                                                             {"b16", "b14", "b15"},
                                                             {"b22", "b25", "b31"},
                                                             {"b17", "b21", "b25"},
                                                             {"b22", "b23", "b33"}}};

// The counter values (before it moves on) at which each clip cuts the camera.
const std::vector<int>& scheduled_cuts(int set, int clip) {
  static const std::array<std::array<std::vector<int>, 3>, 7> kCuts = {{
      {{{1123}, {314, 646, 1015, 1381}, {2076}}},
      {{{1123}, {952}, {254, 520, 773, 1044}}},
      {{{2499}, {2118}, {1285}}},
      {{{1639}, {817}, {1200}}},
      {{{1474}, {947}, {1047}}},
      {{{1123}, {2076}, {947}}},
      {{{1474}, {672}, {946}}},
  }};
  return kCuts[static_cast<std::size_t>(std::clamp(set, 0, 6))][static_cast<std::size_t>(std::clamp(clip, 0, 2))];
}

// Stage light positions.
using Pairs = std::vector<std::array<float, 2>>;
const Pairs kCeilingRing = {{-1.946f, 8.665f}, {2.51f, 8.71f},    {6.348f, 5.694f},  {8.699f, 1.981f},
                            {7.709f, -2.599f}, {5.357f, -6.989f}, {1.768f, -8.665f}, {-2.812f, -7.922f},
                            {-6.402f, -5.57f}, {-8.878f, -1.981f}, {-8.011f, 2.971f}, {5.659f, 6.684f}};
const Pairs kCeilingSpots = {{-12.096f, 12.007f}, {11.794f, 12.007f}, {11.794f, -11.883f}, {-12.096f, -11.883f}};
const Pairs kCeilingCorners = {{-14.2f, 14.359f}, {14.27f, 14.359f}, {14.393f, -14.482f}, {-14.448f, -14.235f}};
const Pairs kSideSmall = {{12.838f, 10.672f}, {10.042f, 7.441f}, {15.634f, 7.441f}, {6.624f, 4.335f}, {12.216f, 4.335f},
                          {17.808f, 4.335f},  {3.393f, 1.104f},  {8.985f, 1.104f},  {14.577f, 1.104f}, {20.169f, 1.104f}};
const Pairs kSideOther = {{12.838f, 7.441f}, {15.012f, 4.335f}, {9.42f, 4.335f},
                          {6.189f, 1.104f},  {11.781f, 1.104f}, {17.373f, 1.104f}};
const Pairs kSideBig = {{12.526f, -9.143f}, {19.84f, -12.068f}, {21.668f, 12.434f}};
const Pairs kFront = [] {
  // Eight columns of four.
  const float xs[8] = {-18.108f, -14.103f, -8.062f, -4.057f, 1.984f, 5.786f, 11.963f, 15.837f};
  const float ys[4] = {12.945f, 10.637f, 8.329f, 6.021f};
  Pairs out;
  for (float x : xs)
    for (float y : ys) out.push_back({x, y});
  return out;
}();
const Pairs kFrontBig = {{0.968f, 8.737f}, {17.529f, 12.877f}};
const Pairs kBack = [] {
  // Eight columns of four, the last four higher up.
  const float xs[8] = {-18.044f, -14.06f, 1.955f, 5.93f, -8.067f, -4.049f, 11.978f, 15.953f};
  const float low[4] = {12.904f, 10.595f, 8.286f, 5.977f};
  const float high[4] = {22.875f, 20.566f, 18.257f, 15.948f};
  Pairs out;
  for (int c = 0; c < 8; ++c)
    for (int r = 0; r < 4; ++r) out.push_back({xs[c], c < 4 ? low[r] : high[r]});
  return out;
}();
const Pairs kBackBig = {{-8.533f, 22.494f}, {16.626f, 16.725f}};

Mat identity() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }

Mat mul(const Mat& a, const Mat& b) {
  Mat r{};
  for (int c = 0; c < 4; ++c)
    for (int row = 0; row < 4; ++row) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a[static_cast<std::size_t>(k * 4 + row)] * b[static_cast<std::size_t>(c * 4 + k)];
      r[static_cast<std::size_t>(c * 4 + row)] = sum;
    }
  return r;
}

Mat translation(float x, float y, float z) {
  Mat m = identity();
  m[12] = x;
  m[13] = y;
  m[14] = z;
  return m;
}

// glRotatef about a unit axis.
Mat rotation(float degrees, float x, float y, float z) {
  const float a = degrees * kPi / 180.0f;
  const float c = std::cos(a);
  const float s = std::sin(a);
  const float t = 1.0f - c;
  Mat m = identity();
  m[0] = x * x * t + c;
  m[1] = y * x * t + z * s;
  m[2] = x * z * t - y * s;
  m[4] = x * y * t - z * s;
  m[5] = y * y * t + c;
  m[6] = y * z * t + x * s;
  m[8] = x * z * t + y * s;
  m[9] = y * z * t - x * s;
  m[10] = z * z * t + c;
  return m;
}

Vec3 apply(const Mat& m, const Vec3& v) {
  return {m[0] * v[0] + m[4] * v[1] + m[8] * v[2] + m[12], m[1] * v[0] + m[5] * v[1] + m[9] * v[2] + m[13],
          m[2] * v[0] + m[6] * v[1] + m[10] * v[2] + m[14]};
}

Vec3 cross(const Vec3& p, const Vec3& q) {
  return {p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0]};
}

Vec3 unit(const Vec3& p) {
  float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
  if (length == 0.0f) length = 1.0f;
  return {p[0] / length, p[1] / length, p[2] / length};
}

// gluPerspective and gluLookAt.
Mat perspective(float fovy, float aspect, float near, float far) {
  const float f = 1.0f / std::tan(fovy * kPi / 360.0f);
  Mat m{};
  m[0] = f / aspect;
  m[5] = f;
  m[10] = (far + near) / (near - far);
  m[11] = -1.0f;
  m[14] = 2.0f * far * near / (near - far);
  return m;
}

Mat look_at(const Vec3& eye, const Vec3& center, const Vec3& up) {
  const Vec3 f = unit({center[0] - eye[0], center[1] - eye[1], center[2] - eye[2]});
  const Vec3 s = unit(cross(f, up));
  const Vec3 u = cross(s, f);
  Mat m = identity();
  m[0] = s[0];
  m[4] = s[1];
  m[8] = s[2];
  m[1] = u[0];
  m[5] = u[1];
  m[9] = u[2];
  m[2] = -f[0];
  m[6] = -f[1];
  m[10] = -f[2];
  return mul(m, translation(-eye[0], -eye[1], -eye[2]));
}

std::uint32_t u32(const std::string& d, std::size_t at) {
  if (at + 4 > d.size()) return 0;
  std::uint32_t v = 0;
  std::memcpy(&v, d.data() + at, 4);
  return v;
}

float f32(const std::string& d, std::size_t at) {
  if (at + 4 > d.size()) return 0.0f;
  float v = 0.0f;
  std::memcpy(&v, d.data() + at, 4);
  return v;
}

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

std::string fixed_name(const std::string& d, std::size_t at, std::size_t size) {
  if (at >= d.size()) return {};
  size = std::min(size, d.size() - at);
  const char* begin = d.data() + at;
  return std::string(begin, strnlen(begin, size));
}

// PIU.MTL: a count, then "TEXTURE.tga NAME" lines; the first line of a name wins.
std::map<std::string, std::string> parse_materials(const std::string& text) {
  std::map<std::string, std::string> out;
  std::istringstream lines(text);
  std::string line;
  std::getline(lines, line);
  while (std::getline(lines, line)) {
    std::istringstream fields(line);
    std::string texture, name;
    if (!(fields >> texture >> name)) continue;
    const std::size_t dot = texture.rfind('.');
    if (dot != std::string::npos) texture.erase(dot);
    out.emplace(lower(name), lower(texture));
  }
  return out;
}

}  // namespace

void DancerLights::trigger(int timer) {
  Timer& t = timers[static_cast<std::size_t>(std::clamp(timer, 0, 6))];
  t.active = true;
  t.count = t.duration;
}

void DancerLights::tick() {
  for (int i : {3, 4, 5, 6, 2, 0, 1}) {
    Timer& t = timers[static_cast<std::size_t>(i)];
    if (!t.active) continue;
    if (--t.count <= 0) {
      t.count = 0;
      t.active = false;
    }
  }
}

float DancerLights::size(int timer) const {
  const Timer& t = timers[static_cast<std::size_t>(std::clamp(timer, 0, 6))];
  if (t.duration == 0) return 0.0f;
  return static_cast<float>(static_cast<double>(t.count) / static_cast<double>(t.duration) * t.scale);
}

std::optional<Dancer> Dancer::load(const DancerFiles& files) {
  Dancer dancer;
  // RAGE.3DM, the .3DM of the 1st.
  const std::string& m = files.model;
  if (m.size() < 60) return std::nullopt;
  const std::uint32_t vertices = u32(m, 0), texcoords = u32(m, 4), normals = u32(m, 8), groups = u32(m, 12),
                      polygons = u32(m, 16), elements = u32(m, 20);
  std::size_t offset = 60;
  const std::size_t v_start = offset;
  offset += std::size_t{vertices} * 12;
  const std::size_t t_start = offset;
  offset += std::size_t{texcoords} * 12 + std::size_t{normals} * 12 + std::size_t{groups} * 40;
  const std::size_t f_start = offset;
  offset += std::size_t{polygons} * 36;
  if (offset > m.size()) return std::nullopt;
  for (std::uint32_t i = 0; i < vertices; ++i) {
    const std::size_t at = v_start + std::size_t{i} * 12;
    dancer.positions_.push_back({f32(m, at), f32(m, at + 4), f32(m, at + 8)});
  }
  for (std::uint32_t i = 0; i < texcoords; ++i) {
    const std::size_t at = t_start + std::size_t{i} * 12;
    dancer.uvs_.push_back({f32(m, at), f32(m, at + 4)});
  }
  const std::map<std::string, std::string> materials = parse_materials(files.materials);
  for (std::uint32_t e = 0; e < elements; ++e) {
    if (offset + 88 > m.size()) return std::nullopt;
    const std::uint32_t n = u32(m, offset);
    const std::string material = lower(fixed_name(m, offset + 4 + 0x14, 84 - 0x14));
    offset += 88;
    Part part;
    const auto found = materials.find(material);
    part.texture = found != materials.end() ? found->second : material;
    for (std::uint32_t i = 0; i < n; ++i) {
      if (offset + 72 > m.size()) return std::nullopt;
      const std::uint32_t first = u32(m, offset + 64);
      const std::uint32_t count = u32(m, offset + 68);
      offset += 72;
      if (std::size_t{first} + count > polygons) return std::nullopt;
      for (std::uint32_t f = first; f < first + count; ++f) {
        std::array<std::uint32_t, 6> tri{};
        for (std::size_t v = 0; v < 6; ++v) tri[v] = u32(m, f_start + std::size_t{f} * 36 + v * 4);
        if (tri[0] >= vertices || tri[1] >= vertices || tri[2] >= vertices || tri[3] >= texcoords ||
            tri[4] >= texcoords || tri[5] >= texcoords) {
          return std::nullopt;
        }
        part.triangles.push_back(tri);
      }
    }
    dancer.parts_.push_back(std::move(part));
  }

  // RAGE.CON: per bone n, n vertex indices, a matrix and a point that the pose
  // overwrites every frame, then the matrix and the point the bending uses; at the end
  // the vertices that two bones share.
  const std::string& c = files.links;
  std::size_t at = 0;
  for (int bone = 0; bone < 20; ++bone) {
    Link link;
    const std::uint32_t n = u32(c, at);
    at += 4;
    if (n > 200 || at + std::size_t{n} * 4 + 2 * (64 + 12) > c.size()) return std::nullopt;
    for (std::uint32_t i = 0; i < n; ++i, at += 4) {
      const std::uint32_t vertex = u32(c, at);
      if (vertex >= vertices) return std::nullopt;
      link.vertices.push_back(vertex);
    }
    at += 64 + 12;
    for (std::size_t i = 0; i < 16; ++i) link.matrix[i] = f32(c, at + i * 4);
    at += 64;
    for (std::size_t i = 0; i < 3; ++i) link.point[i] = f32(c, at + i * 4);
    at += 12;
    dancer.links_.push_back(std::move(link));
  }
  const std::uint32_t shared = u32(c, at);
  if (shared > 200 || at + 4 + std::size_t{shared} * 4 > c.size()) return std::nullopt;
  for (std::uint32_t i = 0; i < shared; ++i) {
    const std::uint32_t vertex = u32(c, at + 4 + std::size_t{i} * 4);
    if (vertex >= vertices) return std::nullopt;
    dancer.shared_.push_back(vertex);
  }

  // NONSTOP.CAM: u16 count, then count keys of six floats.
  const std::string& cam = files.camera;
  if (cam.size() < 2) return std::nullopt;
  const int keys = static_cast<unsigned char>(cam[0]) | static_cast<unsigned char>(cam[1]) << 8;
  if (cam.size() < 2 + static_cast<std::size_t>(keys) * 24 || keys == 0) return std::nullopt;
  dancer.camera_count_ = keys;
  for (int k = 0; k < keys; ++k) {
    std::array<float, 6> key{};
    for (std::size_t v = 0; v < 6; ++v) key[v] = f32(cam, 2 + static_cast<std::size_t>(k) * 24 + v * 4);
    dancer.camera_keys_.push_back(key);
  }

  // The clips with the .SKI over their base positions.
  for (const auto& set : kSets) {
    for (const char* name : set) {
      if (dancer.clips_.count(name) != 0) continue;
      const auto mcf = files.motions.find(std::string(name) + ".mcf");
      const auto ski = files.motions.find(std::string(name) + ".ski");
      if (mcf == files.motions.end()) return std::nullopt;
      const std::string& d = mcf->second;
      const std::uint32_t bones = u32(d, 0), frames = u32(d, 4), names = u32(d, 8);
      if (bones == 0 || bones > 20 || names != bones) return std::nullopt;
      const std::size_t names_at = 12;
      const std::size_t parents_at = names_at + std::size_t{names} * 32;
      const std::size_t base_at = parents_at + std::size_t{names} * 32;
      const std::size_t frames_at = base_at + std::size_t{bones} * 64;
      if (frames_at + std::size_t{frames} * bones * 24 > d.size()) return std::nullopt;
      Clip clip;
      std::vector<std::string> bone_names;
      for (std::uint32_t b = 0; b < names; ++b) bone_names.push_back(fixed_name(d, names_at + std::size_t{b} * 32, 32));
      for (std::uint32_t b = 0; b < bones; ++b) {
        Bone bone;
        const std::string parent = fixed_name(d, parents_at + std::size_t{b} * 32, 32);
        for (std::size_t p = 0; p < bone_names.size(); ++p) {
          if (bone_names[p] == parent && p != b) bone.parent = static_cast<int>(p);
        }
        const std::size_t record = base_at + std::size_t{b} * 64 + 0x24;
        for (std::size_t v = 0; v < 6; ++v) bone.base[v] = f32(d, record + v * 4);
        clip.bones.push_back(bone);
      }
      if (ski != files.motions.end()) {
        for (std::uint32_t b = 0; b < bones; ++b) {
          const std::size_t record = std::size_t{b} * 64 + 0x24;
          if (record + 24 > ski->second.size()) break;
          for (std::size_t v = 0; v < 6; ++v) clip.bones[b].base[v] = f32(ski->second, record + v * 4);
        }
      }
      // Only the even frames of the file are kept.
      clip.stored = static_cast<int>(frames / 2);
      for (int k = 0; k < clip.stored; ++k) {
        for (std::uint32_t b = 0; b < bones; ++b) {
          const std::size_t record = frames_at + (static_cast<std::size_t>(k) * 2 * bones + b) * 24;
          std::array<float, 6> value{};
          for (std::size_t v = 0; v < 6; ++v) value[v] = f32(d, record + v * 4);
          clip.frames.push_back(value);
        }
      }
      dancer.clips_.emplace(name, std::move(clip));
    }
  }
  dancer.begin_song(0);
  dancer.posed_ = dancer.positions_;
  return dancer;
}

void Dancer::request_assets(Assets& assets) const {
  for (const Part& part : parts_) assets.request_texture(part.texture);
  assets.request_texture("nonspot");
  assets.request_texture("nonlight");
}

void Dancer::resolve(const Assets& assets) {
  for (Part& part : parts_) {
    const Texture* texture = assets.texture(part.texture);
    part.texture_id = texture != nullptr ? texture->id : 0;
  }
  const Texture* spot = assets.texture("nonspot");
  const Texture* light = assets.texture("nonlight");
  spot_texture_ = spot != nullptr ? spot->id : 0;
  light_texture_ = light != nullptr ? light->id : 0;
}

int Dancer::set_for_chart(std::string_view chart_name) {
  // The 4th letter, '1' to '7'; anything else is set 0.
  if (chart_name.size() < 4) return 0;
  const char c = chart_name[3];
  return c >= '1' && c <= '7' ? c - '1' : 0;
}

void Dancer::begin_song(int set) {
  set_ = std::clamp(set, 0, 6);
  for (std::size_t i = 0; i < 3; ++i) {
    const auto found = clips_.find(kSets[static_cast<std::size_t>(set_)][i]);
    set_clips_[i] = found != clips_.end() ? &found->second : nullptr;
  }
  clip_ = 0;
}

void Dancer::power_on() {
  counter_ = 0;
  frame_ = 0;
  plan_ = 0;
  camera_ = 0;
  clip_ = 0;
  spot_angle_ = 0.0f;
}

int Dancer::clip_frames(int clip) const {
  const Clip* c = set_clips_[static_cast<std::size_t>(std::clamp(clip, 0, 2))];
  return c != nullptr ? c->stored : 0;
}

int Dancer::random() {
  // rand() of the C library: a linear congruential generator.
  random_ = random_ * 1103515245u + 12345u;
  return static_cast<int>((random_ >> 16) & 0x7fff);
}

void Dancer::cut_camera() {
  plan_ = random() % 30;
  camera_ = kPlanStart[static_cast<std::size_t>(plan_)];
}

const Dancer::Clip* Dancer::current_clip() const { return set_clips_[static_cast<std::size_t>(clip_)]; }

void Dancer::frame() {
  // Before the counter moves.
  for (int value : scheduled_cuts(set_, clip_)) {
    if (counter_ == value) cut_camera();
  }
  ++counter_;
  frame_ = counter_ / 2;
  const Clip* clip = current_clip();
  const int last = clip != nullptr ? clip->stored - 1 : 0;
  if (frame_ > last) {
    counter_ = 1;
    frame_ = 1;
    clip_ = clip_ + 1 > 2 ? 0 : clip_ + 1;
    cut_camera();
  }
  pose_and_bend();
  if (++camera_ > camera_count_) camera_ = 0;
  spot_angle_ += kSpotStep;
  if (spot_angle_ > 360.0f) spot_angle_ = 0.0f;
}

void Dancer::pose_and_bend() {
  const Clip* clip = current_clip();
  if (clip == nullptr || clip->stored == 0 || links_.empty()) return;
  const std::size_t bones = clip->bones.size();
  const auto frame = static_cast<std::size_t>(std::clamp(frame_, 0, clip->stored - 1));
  // From the root, T(base + (x 0.5, y, z 0.2)) Rz Ry Rx for each bone.
  std::vector<Mat> joint(bones);
  std::vector<bool> done(bones, false);
  const auto solve = [&](auto&& self, std::size_t b, int depth) -> const Mat& {
    if (done[b] || depth > 32) return joint[b];
    const Bone& bone = clip->bones[b];
    const std::array<float, 6>& f = clip->frames[frame * bones + b];
    Mat local = translation(bone.base[0] + f[0] * kRootScaleX, bone.base[1] + f[1], bone.base[2] + f[2] * kRootScaleZ);
    local = mul(local, rotation(bone.base[5] + f[5], 0, 0, 1));
    local = mul(local, rotation(bone.base[4] + f[4], 0, 1, 0));
    local = mul(local, rotation(bone.base[3] + f[3], 1, 0, 0));
    joint[b] = bone.parent >= 0 ? mul(self(self, static_cast<std::size_t>(bone.parent), depth + 1), local) : local;
    done[b] = true;
    return joint[b];
  };
  for (std::size_t b = 0; b < bones; ++b) solve(solve, b, 0);

  // v' = A (B3x3 rows applied to v - p), shared vertices at the mean of their two bones.
  posed_ = positions_;
  std::vector<Vec3> sum(positions_.size(), Vec3{0, 0, 0});
  for (std::size_t b = 0; b < links_.size() && b < bones; ++b) {
    const Link& link = links_[b];
    const Mat& a = joint[b];
    const auto& m = link.matrix;
    for (std::uint32_t index : link.vertices) {
      const Vec3& v = positions_[index];
      const float dx = v[0] - link.point[0];
      const float dy = v[1] - link.point[1];
      const float dz = v[2] - link.point[2];
      const Vec3 w = {m[0] * dx + m[1] * dy + m[2] * dz, m[4] * dx + m[5] * dy + m[6] * dz,
                      m[8] * dx + m[9] * dy + m[10] * dz};
      const Vec3 r = apply(a, w);
      posed_[index] = r;
      for (std::size_t i = 0; i < 3; ++i) sum[index][i] += r[i];
    }
  }
  for (std::uint32_t index : shared_) {
    for (std::size_t i = 0; i < 3; ++i) posed_[index][i] = sum[index][i] * 0.5f;
  }
}

void Dancer::draw(DrawList& out, const DancerLights& lights) const {
  if (camera_keys_.empty()) return;
  // The camera key past the last one (index == count) reads outside the original's
  // table; the port keeps the last key there.
  const auto& k = camera_keys_[static_cast<std::size_t>(std::clamp(camera_, 0, static_cast<int>(camera_keys_.size()) - 1))];
  const Mat view = look_at({k[0], kModelHeight - k[1], k[2]}, {k[3], kModelHeight - k[4], k[5]}, {0, 1, 0});
  out.set_mesh_matrix(mul(perspective(kFovY, kScreenWidth / kScreenHeight, kNear, kFar), view));

  // The model, raised 8.5 (textured triangles, no lighting).
  for (const Part& part : parts_) {
    if (part.texture_id == 0) continue;
    for (const auto& t : part.triangles) {
      MeshVertex v[3];
      for (std::size_t i = 0; i < 3; ++i) {
        const Vec3& p = posed_[t[i]];
        const auto& uv = uvs_[t[i + 3]];
        v[i] = {p[0], p[1] + kModelHeight, p[2], uv[0], uv[1]};
      }
      out.mesh_triangle(part.texture_id, v[0], v[1], v[2]);
    }
  }

  // The stage: quads in the original drawing order, as two triangles each.
  struct Quad {
    std::array<Vec3, 4> corners;
    std::array<std::array<float, 2>, 4> uvs;
  };
  const auto put = [&](TextureId texture, const Quad& q, const Vec3& at, float scale, float angle = 0.0f) {
    if (texture == 0 || scale == 0.0f) return;
    const Mat m = mul(mul(translation(at[0], at[1], at[2]), rotation(angle, 0, 1, 0)), Mat{scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, 1});
    MeshVertex v[4];
    for (std::size_t i = 0; i < 4; ++i) {
      const Vec3 p = apply(m, q.corners[i]);
      v[i] = {p[0], p[1], p[2], q.uvs[i][0], q.uvs[i][1]};
    }
    out.mesh_triangle(texture, v[0], v[1], v[2]);
    out.mesh_triangle(texture, v[0], v[2], v[3]);
  };
  using UV = std::array<std::array<float, 2>, 4>;
  const UV top_left = {{{0, 0}, {0.5f, 0}, {0.5f, 0.5f}, {0, 0.5f}}};
  const UV top_right = {{{0.5f, 0}, {1, 0}, {1, 0.5f}, {0.5f, 0.5f}}};
  const UV bottom_left = {{{0, 0.5f}, {0.5f, 0.5f}, {0.5f, 1}, {0, 1}}};
  const UV bottom_right = {{{0.5f, 0.5f}, {1, 0.5f}, {1, 1}, {0.5f, 1}}};
  const auto flat = [](float h) { return std::array<Vec3, 4>{{{-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}}}; };

  // Ceiling: the big turning spot, always on.
  put(spot_texture_, {flat(8), bottom_left}, {0, kCeiling, 0}, 1.0f, spot_angle_);
  // Ceiling ring (timer 3).
  for (const auto& p : kCeilingRing) put(light_texture_, {flat(1.5f), top_right}, {p[0], kCeiling, p[1]}, lights.size(3));
  // Ceiling rows (timer 4): four rows of five, 3.218 apart.
  {
    const float s = lights.size(4);
    float x = -5.535f;
    for (int i = 0; i < 5; ++i, x += kRowStep) put(light_texture_, {flat(1.5f), top_left}, {x, kCeiling, 13.987f}, s);
    float z = -6.437f;
    for (int i = 0; i < 5; ++i, z += kRowStep) put(light_texture_, {flat(1.5f), top_left}, {14.022f, kCeiling, z}, s);
    z = -6.437f;
    for (int i = 0; i < 5; ++i, z += kRowStep) put(light_texture_, {flat(1.5f), top_left}, {-14.324f, kCeiling, z}, s);
    x = -5.535f;
    for (int i = 0; i < 5; ++i, x += kRowStep) put(light_texture_, {flat(1.5f), top_left}, {x, kCeiling, -13.987f}, s);
  }
  // Ceiling spots (timer 5) and corners (timer 6).
  for (const auto& p : kCeilingSpots) put(spot_texture_, {flat(1.5f), bottom_right}, {p[0], kCeiling, p[1]}, lights.size(5));
  for (const auto& p : kCeilingCorners) put(light_texture_, {flat(2), bottom_left}, {p[0], kCeiling, p[1]}, lights.size(6));
  // Floor grid, facing up (timer 6 at 0.6).
  {
    const float s = lights.size(6) * kFloorScale;
    const Quad q = {{{{-3, 0, 3}, {3, 0, 3}, {3, 0, -3}, {-3, 0, -3}}}, bottom_right};
    for (int i = 0; i < 30; i += 6)
      for (int j = 0; j < 30; j += 6) put(light_texture_, q, {static_cast<float>(j) - 15.0f, 0, 15.0f - static_cast<float>(i)}, s);
  }
  // Side walls, x = 25 and x = -25 (timer 2).
  {
    const float s = lights.size(2);
    const auto side = [](float h, float sign) {
      return std::array<Vec3, 4>{{{0, -h, sign * h}, {0, h, sign * h}, {0, h, -sign * h}, {0, -h, -sign * h}}};
    };
    for (float wall : {25.0f, -25.0f}) {
      const float sign = wall > 0 ? 1.0f : -1.0f;
      for (const auto& p : kSideSmall) put(light_texture_, {side(1.5f, sign), top_left}, {wall, p[0], p[1]}, s);
      for (const auto& p : kSideOther) put(light_texture_, {side(1.5f, sign), bottom_right}, {wall, p[0], p[1]}, s);
      for (const auto& p : kSideBig) put(spot_texture_, {side(5.5f, sign), top_right}, {wall, p[0], p[1]}, s);
    }
  }
  // Front wall, z = 25 (timer 0).
  {
    const float s = lights.size(0);
    const auto front = [](float h) { return std::array<Vec3, 4>{{{-h, h, 0}, {h, h, 0}, {h, -h, 0}, {-h, -h, 0}}}; };
    for (const auto& p : kFront) put(light_texture_, {front(1.5f), top_right}, {p[0], p[1], kCeiling}, s);
    for (const auto& p : kFrontBig) put(spot_texture_, {front(5.5f), top_right}, {p[0], p[1], kCeiling}, s);
  }
  // Back wall, z = -25 (timer 1).
  {
    const float s = lights.size(1);
    const auto back = [](float h) { return std::array<Vec3, 4>{{{-h, -h, 0}, {h, -h, 0}, {h, h, 0}, {-h, h, 0}}}; };
    for (std::size_t i = 0; i < 16; ++i) put(light_texture_, {back(1.5f), bottom_right}, {kBack[i][0], kBack[i][1], -kCeiling}, s);
    for (std::size_t i = 16; i < 32; ++i) put(light_texture_, {back(1.5f), top_left}, {kBack[i][0], kBack[i][1], -kCeiling}, s);
    for (const auto& p : kBackBig) put(spot_texture_, {back(5.5f), top_left}, {p[0], p[1], -kCeiling}, s);
  }
}

}  // namespace piu

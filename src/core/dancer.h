// The 3D dancer of the remixes: model, skeleton, clips, camera and stage lights.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/assets.h"
#include "core/draw_list.h"

namespace piu {

// 2nd: the seven stage-light timers of the dancer's stage. Each lights up for
// `duration` frames of the dancer and shrinks from `scale` to nothing. Every song resets them: off, 10 frames, 3.0.
struct DancerLights {
  // 0 and 1: the front and back walls; 2 the side walls;
  // 3 to 6 the ceiling and the floor grid.
  struct Timer {
    bool active = false;
    int count = 0;
    int duration = 10;
    float scale = 3.0f;
  };
  std::array<Timer, 7> timers{};

  void trigger(int timer);
  // Once per dancer frame, in the order 3, 4, 5, 6, 2, 0, 1.
  void tick();
  float size(int timer) const;
};

// The files of the dancer, as the extractor copies them (lowercase names).
struct DancerFiles {
  std::string model;      // MODEL/RAGE.3DM
  std::string links;      // MOTION/RAGE.CON
  std::string camera;     // MODEL/NONSTOP.CAM
  std::string materials;  // PIU.MTL
  std::map<std::string, std::string> motions;  // b06.mcf, b06.ski, ...
};

// The dancer of REMIX and REMIXDB: RAGE.3DM bent by an HTR skeleton, filmed by
// NONSTOP.CAM, on a stage of lights. Its place in the clips and the camera carry over
// from one song to the next, as the machine keeps them while it is on.
class Dancer {
 public:
  static std::optional<Dancer> load(const DancerFiles& files);

  void request_assets(Assets& assets) const;
  void resolve(const Assets& assets);

  // The 4th letter of the chart picks the set (mix1 -> 0 ... mix7 -> 6);
  // the set starts on its first clip, the counter and the camera go on.
  void begin_song(int set);
  // A random camera plan.
  void cut_camera();
  // Once per frame of the game loop.
  void frame();
  void draw(DrawList& out, const DancerLights& lights) const;

  // The machine was turned off.
  void power_on();
  void seed(unsigned value) { random_ = value; }

  // For tests.
  int counter() const { return counter_; }
  int clip() const { return clip_; }
  int camera_key() const { return camera_; }
  int clip_frames(int clip) const;
  const std::vector<std::array<float, 3>>& posed() const { return posed_; }

  static int set_for_chart(std::string_view chart_name);

 private:
  struct Part {
    std::string texture;
    TextureId texture_id = 0;
    // Vertex and texture-coordinate indices, three per triangle.
    std::vector<std::array<std::uint32_t, 6>> triangles;
  };
  struct Bone {
    std::array<float, 6> base{};  // Tx Ty Tz Rx Ry Rz, from the .SKI
    int parent = -1;
  };
  struct Clip {
    std::vector<Bone> bones;
    // Stored frames (the even ones of the file), bones x Tx Ty Tz Rx Ry Rz.
    std::vector<std::array<float, 6>> frames;
    int stored = 0;
  };
  struct Link {
    std::vector<std::uint32_t> vertices;
    std::array<float, 16> matrix{};  // the second matrix of the record
    std::array<float, 3> point{};    // and its point
  };

  int random();
  void pose_and_bend();
  const Clip* current_clip() const;

  std::vector<std::array<float, 3>> positions_;
  std::vector<std::array<float, 2>> uvs_;
  std::vector<Part> parts_;
  std::vector<Link> links_;
  std::vector<std::uint32_t> shared_;
  std::vector<std::array<float, 6>> camera_keys_;
  int camera_count_ = 0;  // The u16 at the start of NONSTOP.CAM
  std::map<std::string, Clip> clips_;
  TextureId spot_texture_ = 0;   // NONSPOT (texture 0x20)
  TextureId light_texture_ = 0;  // NONLIGHT (texture 0x21)

  int set_ = 0;
  std::array<const Clip*, 3> set_clips_{};
  int clip_ = 0;
  int counter_ = 0;
  int frame_ = 0;
  int plan_ = 0;
  int camera_ = 0;
  float spot_angle_ = 0.0f;
  unsigned random_ = 1;
  std::vector<std::array<float, 3>> posed_;
};

}  // namespace piu

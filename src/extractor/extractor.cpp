// The list of extraction tasks, run one file at a time.

#include "extractor/extractor.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace piu::extract {
namespace {

constexpr double kAudioWeightPerFrame = 1.0 / 150.0;
constexpr double kIntroWeight = 30.0;

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

std::string stem_of(const std::string& name) {
  const std::size_t dot = name.rfind('.');
  return lower(dot == std::string::npos ? name : name.substr(0, dot));
}

bool has_suffix(const std::string& name, const char* suffix) {
  const std::string lowered = lower(name);
  const std::string wanted = suffix;
  return lowered.size() >= wanted.size() && lowered.compare(lowered.size() - wanted.size(), wanted.size(), wanted) == 0;
}

bool is_ptx(const std::uint8_t* data, std::size_t size) { return size >= 16 && std::memcmp(data, "PTX\0", 4) == 0; }

Bytes to_bytes(const std::string& text) { return Bytes(text.begin(), text.end()); }

}  // namespace

bool Extractor::fail(const std::string& message) {
  error_ = message;
  return false;
}

void Extractor::add_task(double weight, std::function<bool(OutputFile&)> run) {
  total_weight_ += weight;
  tasks_.push_back({weight, std::move(run)});
}

bool Extractor::open(std::unique_ptr<ByteSource> source) {
  if (!cd_.open(std::move(source), error_)) return false;
  return prepare();
}

// Library layout (2nd):
//   stage.cfg, piu.bin, piu.mtl
//   png/<stem>.png            PIU.DAT: textures shared by every screen
//   png/<res>/<stem>.png      textures inside DATAS/RES/<res>.RES
//   png/title/<stem>.png      DATAS/TITLE
//   png/intro.png             INTRO.ANI as one sheet
//   spr/gamescr.spr           DATAS/GAMESCR.SPR
//   spr/<res>/<stem>.spr      sprites inside each .RES
//   bga/<res>.json            the BGA inside each .RES
//   charts/<stem>.json        DATAS/STEP
//   dancer/...                RAGE.3DM, NONSTOP.CAM, RAGE.CON, Bnn.MCF, Bnn.SKI as they are
//   wav/trackNN.wav           every audio track, numbered as on the disc
bool Extractor::prepare() {
  const auto copy_file = [this](const std::string& path, const std::string& name, double weight) {
    add_task(weight, [this, path, name](OutputFile& out) {
      auto file = cd_.read_file(path);
      if (!file) return fail("wrong-disc");
      out = {name, std::move(*file)};
      return true;
    });
  };
  copy_file("Piu/STAGE.CFG", "stage.cfg", 1.0);
  copy_file("Piu/PIU.BIN", "piu.bin", 1.0);
  copy_file("Piu/DATAS/PIU.MTL", "piu.mtl", 1.0);
  copy_file("Piu/DATAS/GAMESCR.SPR", "spr/gamescr.spr", 1.0);

  std::optional<Bytes> textures = cd_.read_file("Piu/DATAS/PIU.DAT");
  if (!textures) return fail("wrong-disc");
  textures_ = std::make_shared<Bytes>(std::move(*textures));
  const auto texture_entries = parse_res(*textures_);
  if (!texture_entries) return fail("damaged");
  for (const ResEntry& entry : *texture_entries) {
    add_task(1.0, [this, entry](OutputFile& out) {
      const auto image = decode_ptx(textures_->data() + entry.offset, entry.size);
      if (!image) return fail("damaged");
      out = {"png/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
      return true;
    });
  }

  const std::vector<IsoEntry> containers = cd_.list("Piu/DATAS/RES");
  if (containers.empty()) return fail("wrong-disc");
  for (const IsoEntry& container : containers) {
    if (!has_suffix(container.name, ".res")) continue;
    auto data = cd_.read_file("Piu/DATAS/RES/" + container.name);
    if (!data) return fail("read-failed");
    auto shared = std::make_shared<Bytes>(std::move(*data));
    const auto entries = parse_res(*shared);
    if (!entries) return fail("damaged");
    containers_.push_back(shared);
    const std::string res = stem_of(container.name);
    for (const ResEntry& entry : *entries) {
      const std::uint8_t* bytes = shared->data() + entry.offset;
      if (has_suffix(entry.name, ".bga")) {
        add_task(0.3, [this, shared, entry, res](OutputFile& out) {
          const Bytes file(shared->begin() + static_cast<std::ptrdiff_t>(entry.offset),
                           shared->begin() + static_cast<std::ptrdiff_t>(entry.offset + entry.size));
          const std::string json = bga_to_json(file, entry.name);
          if (json.empty()) return fail("damaged");
          out = {"bga/" + res + ".json", to_bytes(json)};
          return true;
        });
      } else if (has_suffix(entry.name, ".spr")) {
        add_task(0.1, [shared, entry, res](OutputFile& out) {
          const auto begin = shared->begin() + static_cast<std::ptrdiff_t>(entry.offset);
          out = {"spr/" + res + "/" + lower(entry.name), Bytes(begin, begin + static_cast<std::ptrdiff_t>(entry.size))};
          return true;
        });
      } else if (has_suffix(entry.name, ".ptx") && is_ptx(bytes, entry.size)) {
        // TEMP.PTX in TELLME.RES is 3 bytes with no signature: the game never uses it.
        add_task(1.0, [this, shared, entry, res](OutputFile& out) {
          const auto image = decode_ptx(shared->data() + entry.offset, entry.size);
          if (!image) return fail("damaged");
          out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
          return true;
        });
      }
    }
  }

  for (const IsoEntry& entry : cd_.list("Piu/DATAS/TITLE")) {
    if (!has_suffix(entry.name, ".ptx")) continue;
    add_task(1.0, [this, entry](OutputFile& out) {
      auto file = cd_.read_file("Piu/DATAS/TITLE/" + entry.name);
      if (!file) return fail("read-failed");
      const auto image = decode_ptx(file->data(), file->size());
      if (!image) return fail("damaged");
      out = {"png/title/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
      return true;
    });
  }

  add_task(kIntroWeight, [this](OutputFile& out) {
    auto file = cd_.read_file("Piu/INTRO.ANI");
    if (!file) return fail("wrong-disc");
    const auto sheet = intro_sheet(*file);
    if (!sheet) return fail("damaged");
    out = {"png/intro.png", encode_png(sheet->width, sheet->height, sheet->channels, sheet->pixels)};
    return true;
  });

  for (const IsoEntry& entry : cd_.list("Piu/DATAS/STEP")) {
    if (!has_suffix(entry.name, ".stf")) continue;
    add_task(0.3, [this, entry](OutputFile& out) {
      auto file = cd_.read_file("Piu/DATAS/STEP/" + entry.name);
      if (!file) return fail("read-failed");
      const std::string json = stf_to_json(*file, entry.name);
      if (json.empty()) return fail("damaged");
      out = {"charts/" + stem_of(entry.name) + ".json", to_bytes(json)};
      return true;
    });
  }

  copy_file("Piu/DATAS/MODEL/RAGE.3DM", "dancer/rage.3dm", 1.0);
  copy_file("Piu/DATAS/MODEL/NONSTOP.CAM", "dancer/nonstop.cam", 1.0);
  copy_file("Piu/DATAS/MOTION/RAGE.CON", "dancer/rage.con", 1.0);
  for (const IsoEntry& entry : cd_.list("Piu/DATAS/MOTION")) {
    if (!has_suffix(entry.name, ".mcf") && !has_suffix(entry.name, ".ski")) continue;
    copy_file("Piu/DATAS/MOTION/" + entry.name, "dancer/" + lower(entry.name), 0.5);
  }

  for (const CdTrack& track : cd_.tracks()) {
    if (!track.audio) continue;
    add_task(track.frames * kAudioWeightPerFrame, [this, track](OutputFile& out) {
      auto wav = cd_.read_audio_wav(track);
      if (!wav) return fail("read-failed");
      char name[32];
      std::snprintf(name, sizeof(name), "wav/track%02d.wav", track.number);
      out = {name, std::move(*wav)};
      return true;
    });
  }
  return true;
}

bool Extractor::next(OutputFile& out) {
  if (!error_.empty() || index_ >= tasks_.size()) return false;
  Task& task = tasks_[index_];
  if (!task.run(out)) return false;
  done_weight_ += task.weight;
  ++index_;
  return true;
}

}  // namespace piu::extract

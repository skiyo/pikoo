// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace pikoo::camera {
constexpr size_t MaxJpegBytes = 256 * 1024;
// The OV5640 driver changes its cached status before writing the registers.
// Read back both timing bits so a failed SCCB write cannot pass as success.
template <class Sensor>
bool set_ov5640_hmirror(Sensor &sensor, bool enabled) {
  constexpr int TimingControl21 = 0x3821;
  constexpr int MirrorBits = 0x06;
  return sensor.set_hmirror && sensor.get_reg &&
         sensor.set_hmirror(&sensor, enabled ? 1 : 0) == 0 &&
         sensor.get_reg(&sensor, TimingControl21, MirrorBits) ==
             (enabled ? MirrorBits : 0);
}

struct Image {
  std::shared_ptr<uint16_t> pixels;
  std::shared_ptr<uint8_t> jpeg;
  size_t bytes = 0;
  uint16_t width = 0, height = 0; // Decoded display size.
  uint16_t jpeg_width = 0, jpeg_height = 0;
  uint64_t at = 0;
};

// Owned by the camera worker. Only failures count toward the per-preview
// retry limit. Mark success before moving the decoded image to the UI.
class PreviewSchedule {
  uint64_t next_ = 0;
  unsigned failures_ = 0, corrupt_ = 0;
public:
  static constexpr uint32_t IntervalMs = 67; // At most ~15 starts/s.
  // Sleep until the next start, interruptible by capture or cancel.
  uint32_t wait_ms(uint64_t at) const {
    if (failures_ || !next_) return 25;
    return at < next_ ? uint32_t(next_ - at) : 1;
  }
  bool due(uint64_t at) const { return failures_ < 3 && at >= next_; }
  // Bad JPEGs can be isolated. Keep the running sensor and last fresh
  // viewfinder frame for two drops. A driver timeout already cost 4 s.
  bool restart_after_drop(uint64_t at, bool timed_out) {
    if (timed_out || ++corrupt_ >= 3) {
      failed(at);
      return true;
    }
    next_ = at + IntervalMs;
    return false;
  }
  bool retrying() const { return failures_ > 0 && failures_ < 3; }
  void failed(uint64_t at) {
    corrupt_ = 0;
    if (failures_ < 3) next_ = at + (400u << failures_++);
  }
  void decoded(uint64_t at) {
    corrupt_ = failures_ = 0;
    next_ = at + IntervalMs;
  }
  void idle() { corrupt_ = failures_ = 0; next_ = 0; }
};

struct Capture {
  uint32_t id = 0;
  std::shared_ptr<const Image> image;
};

std::shared_ptr<const Image> thumbnail(std::string &, unsigned, unsigned);
std::shared_ptr<const Image> album_image(std::string &, unsigned, unsigned);
bool progressing(uint64_t at);
bool start();
void preview(bool enabled);
std::shared_ptr<const Image> latest(uint64_t now);
void snap(uint32_t id);
void cancel();
Capture take();
bool detected();
bool preview_retrying();
uint32_t preview_drops();
uint32_t preview_resets();
const char *last_preview_drop();
uint32_t preview_frames();
uint32_t preview_decode_us();
uint32_t captured_frames();
const char *error();
} // namespace pikoo::camera

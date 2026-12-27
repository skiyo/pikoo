// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace pikoo::camera {
#if PIKOO_LIVE_VIDEO
void ease_preview(bool enabled);
void retain_preview(bool enabled);
#endif
constexpr size_t MaxJpegBytes = 256 * 1024;
constexpr size_t PreviewWidth = 224, PreviewHeight = 168;
constexpr size_t PreviewPixels = PreviewWidth * PreviewHeight;
constexpr size_t PreviewJpegBytes = 64 * 1024;
constexpr size_t PreviewBytes = PreviewPixels * sizeof(uint16_t);

inline bool valid_jpeg(const uint8_t *data, size_t size, size_t limit) {
  return data && size >= 4 && size <= limit && data[0] == 0xff && data[1] == 0xd8 &&
         data[size - 2] == 0xff && data[size - 1] == 0xd9;
}

// Retain HQVGA timing and its sensor crop but let the OV5640 scaler produce
// exactly the viewfinder rectangle. Read both dimensions back before use.
template <class Sensor>
bool set_ov5640_preview_size(Sensor &sensor) {
  constexpr int Width = 0x3808, Height = 0x380a, Word = 0xffff;
  return sensor.set_reg && sensor.get_reg &&
         sensor.set_reg(&sensor, Width, Word, PreviewWidth) == 0 &&
         sensor.set_reg(&sensor, Height, Word, PreviewHeight) == 0 &&
         sensor.get_reg(&sensor, Width, Word) == int(PreviewWidth) &&
         sensor.get_reg(&sensor, Height, Word) == int(PreviewHeight);
}

constexpr bool native_preview(size_t preset_width, size_t preset_height) {
  return preset_width == 240 && preset_height == 176;
}

// The decoder writes an unscaled frame. The display already knows how to
// sample a QVGA source directly into its small DMA strips.
struct PreviewLayout {
  uint16_t width, height;
  constexpr size_t bytes() const { return size_t(width) * height * sizeof(uint16_t); }
  constexpr bool accepts(size_t w, size_t h, size_t length) const {
    return width && height && width == w && height == h && bytes() == length;
  }
};
constexpr PreviewLayout preview_layout(size_t preset_width, size_t preset_height) {
  if (native_preview(preset_width, preset_height)) return {PreviewWidth, PreviewHeight};
  if (preset_width == 320 && preset_height == 240) return {320, 240};
  return {0, 0};
}

// esp_camera_fb_get reports the configured preset even after a register
// change. Require a matching JPEG SOF before passing bytes to the decoder.
// A queued pre-change HQVGA frame is the wrong size for an unscaled decode.
inline bool preview_source(const uint8_t *data, size_t size, size_t preset_width,
                           size_t preset_height) {
  const auto layout = preview_layout(preset_width, preset_height);
  if (!layout.width || !valid_jpeg(data, size, PreviewJpegBytes)) return false;
  auto word = [&](size_t offset) { return size_t(data[offset]) * 256 + data[offset + 1]; };
  size_t pos = 2;
  while (size - pos >= 4 && data[pos] == 0xff) {
    const auto marker = data[pos + 1];
    if (marker == 0xff) { ++pos; continue; }
    if (marker == 0xda || marker == 0xd8 || marker == 0xd9) return false;
    pos += 2;
    const auto length = word(pos);
    if (length < 2 || length > size - pos) return false;
    if (marker == 0xc0)
      return length >= 8 && data[pos + 2] == 8 && word(pos + 3) == layout.height &&
             word(pos + 5) == layout.width;
    pos += length;
  }
  return false;
}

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
  std::shared_ptr<const uint8_t> jpeg;
  size_t bytes = 0;
  uint16_t width = 0, height = 0; // Decoded display size.
  uint16_t jpeg_width = 0, jpeg_height = 0;
  uint64_t at = 0;
  uint64_t sensor_start_us = 0; // First DMA buffer timestamp, before conversion.
  bool wire_order = false;
  uint8_t burst_limit = 1; // determined by the current preview allocation
};

// A single producer takes a slot only when the pool is its sole owner.
// Published frames are immutable and can survive a lens restart or a slow SD.
class JpegPool {
 public:
  // Never let slow SD writes take the displayed, queued and decoding
  // buffers. Keep the original one-shot path with a smaller PSRAM budget.
  static constexpr size_t PreviewSlots = 3, Base = 4, Burst = 12;
  static constexpr size_t Slots = PreviewSlots + Base;
  template<class Allocate> void open(bool photos, Allocate allocate, size_t budget=Slots) {
    clear();
    for (size_t i=0; i<Slots && (i==0 || (photos && i<budget)); ++i) {
      slots_[i] = allocate(PreviewJpegBytes);
      if (!slots_[i]) break;
      if (i>=PreviewSlots) ++limit_;
    }
    if (!retaining()) for (size_t i=1; i<Slots; ++i) slots_[i].reset();
  }
  // Only the camera worker resizes, after returning the sensor frame.
  // Add at most one slot per preview when SD is falling behind. A failed
  // admission suspends expansion until the backlog clears.
  template<class Allocate> void rebalance(Allocate allocate) {
    if (limit_<Base) return;
    size_t busy=0;
    for (size_t i=0; i<PreviewSlots+limit_; ++i)
      busy+=slots_[i].use_count()>1;
    if (busy<=PreviewSlots) {
      blocked_=false;
      while (limit_>Base && slots_[PreviewSlots+limit_-1].use_count()==1) {
        --limit_;
        slots_[PreviewSlots+limit_].reset();
      }
    } else if (!blocked_ && busy>=limit_ && limit_<Burst) {
      auto &next=slots_[PreviewSlots+limit_];
      next=allocate(PreviewJpegBytes);
      if (next) ++limit_;
      else blocked_=true;
    }
  }
  bool retaining() const { return limit_!=0; }
  uint8_t burst_limit() const { return limit_; }
  std::shared_ptr<uint8_t> acquire() const {
    for (const auto &slot : slots_) if (slot.use_count()==1) return slot;
    return {};
  }
  void clear() { slots_ = {}; limit_ = 0; blocked_=false; }
 private:
  std::array<std::shared_ptr<uint8_t>, PreviewSlots+Burst> slots_{};
  bool blocked_ = false;
  uint8_t limit_ = 0;
};

constexpr unsigned album_divisor(unsigned w, unsigned h, bool small) {
  if (small) return w>=864 && h>=648 ? 8 : w>=432 && h>=324 ? 4 :
                    w>=216 && h>=162 ? 2 : 1;
  return w>=448 && h>=336 ? 2 : 1;
}

// Owned by the camera worker. Only failures count toward the per-preview
// retry limit. Mark success before moving the decoded image to the UI.
class PreviewSchedule {
  uint64_t next_ = 0;
  unsigned failures_ = 0, corrupt_ = 0;
  bool recovery_ = false;
public:
  static constexpr uint32_t IntervalMs = 67;
  // Native frames arrive every ~66 ms. Enter the blocking driver wait
  // slightly early so scheduler jitter does not accumulate at each VSYNC.
  static constexpr uint32_t NativeWaitMs = IntervalMs - 15;
  // Sleep until the next start, interruptible by capture or cancel.
  uint32_t wait_ms(uint64_t at) const {
    if (failures_ || !next_) return 25;
    return at < next_ ? uint32_t(next_ - at) : 1;
  }
  bool due(uint64_t at) const { return failures_ < 3 && at >= next_; }
  bool recovery() const { return recovery_; }
  // One failed control transaction says nothing about the sensor's
  // supported image sizes. Retry the same preset before changing it.
  void open_failed(uint64_t at) {
    if (failures_) recovery_ = true;
    failed(at);
  }
  // Bad JPEGs can be isolated. Keep the running sensor and last fresh
  // viewfinder frame for two drops. A driver timeout already cost 4 s.
  bool restart_after_drop(uint64_t at, bool timed_out) {
    if (timed_out || ++corrupt_ >= 3) {
      recovery_ = true;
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
  void decoded(uint64_t at, bool sensor_paced = false) {
    corrupt_ = failures_ = 0;
    next_ = at + (sensor_paced ? NativeWaitMs : IntervalMs);
  }
  void idle() { *this = {}; }
};

std::shared_ptr<const Image> thumbnail(std::string &, unsigned, unsigned);
std::shared_ptr<const Image> album_image(std::string &, unsigned, unsigned);
bool progressing(uint64_t at);
bool start();
void preview(bool enabled);
std::shared_ptr<const Image> latest(uint64_t now);
bool detected();
bool preview_retrying();
uint32_t preview_drops();
uint32_t preview_resets();
// Exclusive reasons for a frame that failed before publication. A slow
// consumer skipping over a valid older image is not a decoder failure.
enum class Reject : uint8_t {
  Timeout, Source, Pixels, Decoder, Header, Layout, ShortInput, Decode, Output, None
};
inline constexpr const char *RejectNames[] = {
    "frame_timeout", "jpeg_invalid", "pixel_memory", "decoder_init", "jpeg_header",
    "jpeg_layout", "jpeg_short_input", "jpeg_decode", "jpeg_output"};
static_assert(sizeof(RejectNames) / sizeof(*RejectNames) == size_t(Reject::None));
uint32_t preview_rejected(Reject reason);
struct PreviewStats {
  uint32_t open_errors, native_retries, fallback_opens, width, ring_bytes;
  uint32_t dma_waits, direct_opens, direct_drops;
  const char *open_error;
  const char *fallback_reason;
};
PreviewStats preview_stats();
const char *last_preview_drop();
uint32_t preview_frames();
uint32_t preview_decode_us();
uint32_t preview_wait_us();
const char *error();
} // namespace pikoo::camera

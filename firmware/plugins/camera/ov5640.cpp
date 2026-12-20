// SPDX-License-Identifier: Apache-2.0
#include "ov5640.hpp"
#include "hardware_io.hpp"
#include "power_manager.hpp"
#include "hardware_profile.hpp"
#include "esp_camera.h"
#if PIKOO_PREVIEW_RING
#include "preview_dma.h"
#endif
#include "esp_jpeg_dec.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "img_converters.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include <atomic>
#include <cstring>
#include <mutex>

namespace pikoo::camera {
#if PIKOO_LIVE_VIDEO
static std::atomic<bool> ease{};
void ease_preview(bool enabled) { ease=enabled; }
#endif
namespace {
using namespace pikoo::hardware;
enum class Mode { Off, Preview, Photo };
Mode mode = Mode::Off; // Only the worker owns the sensor and driver buffers.
int64_t orientation_ready_us = 0; // Camera worker only, same clock as frame start.
TaskHandle_t worker = nullptr;
std::atomic<bool> parked{true};
std::atomic<bool> preview_requested{false}, sensor_ok{false};
std::atomic<uint32_t> heartbeat{0};
std::atomic<uint32_t> shot{0}, previews{0}, photos{0};
std::atomic<const char *> last_error{"not_probed"};
std::mutex frames;
std::shared_ptr<const Image> preview_image;
TaskHandle_t viewer = nullptr; // Same lifetime as the graphics task. Guarded by frames.
std::atomic<uint32_t> decode_us{0}, drops{0}, resets{0};
std::atomic<uint32_t> wait_us{0};
std::atomic<uint32_t> preview_ring_bytes{0}, dma_waits{0}, direct_opens{0}, direct_drops{0};
std::atomic<uint32_t> rejected[size_t(Reject::None)]{};
std::atomic<bool> retrying{false};
std::atomic<const char *> last_drop{"none"};
// Keep the cause after a successful reopen clears last_error.
std::atomic<uint32_t> open_errors{0}, native_retries{0}, fallback_opens{0}, decoded_width{0};
std::atomic<const char *> last_open_error{"none"}, fallback_reason{"none"};
// The JPEG converter has a single static working buffer. Album jobs
// can overlap a camera transition even after cancellation.
std::mutex jpeg_decoder;
Capture completed;

uint64_t now() { return esp_timer_get_time() / 1000; }

template<class T> std::shared_ptr<T> allocate(size_t count) {
  auto *p = static_cast<T *>(heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  return p ? std::shared_ptr<T>(p, heap_caps_free) : nullptr;
}

// Owned exclusively by the camera worker, never shared with album decodes.
jpeg_dec_handle_t stream_decoder = nullptr;
// A single compressed frame, owned only during preview by the camera task.
std::shared_ptr<uint8_t> preview_input;
void release_decoder() {
  if (stream_decoder) jpeg_dec_close(stream_decoder);
  stream_decoder = nullptr;
}

void close() {
  release_decoder();
  preview_input.reset();
  if (mode != Mode::Off)
    esp_camera_deinit();
  mode = Mode::Off;
  write(Camera.power_down, true);
}

constexpr int buffers_for(Mode selected) { return selected == Mode::Preview ? 2 : 1; }

bool open(Mode requested, framesize_t size, bool fallback = false) {
  if (mode != Mode::Off)
    close();
  i2c_master_bus_handle_t bus = nullptr;
  if (i2c_bus(Camera.control, bus) != ESP_OK ||
      write(Camera.power_down, true) != ESP_OK ||
      write(Camera.select, true) != ESP_OK) {
    last_error = "control_bus";
    sensor_ok = false;
    return false;
  }
  vTaskDelay(pdMS_TO_TICKS(10));
  if (write(Camera.power_down, false) != ESP_OK) {
    last_error = "power_control";
    sensor_ok = false;
    return false;
  }
  vTaskDelay(pdMS_TO_TICKS(10));
  camera_config_t config{};
  config.pin_pwdn = config.pin_reset = -1;
  config.pin_sccb_sda = config.pin_sccb_scl = -1;
  config.sccb_i2c_port = Camera.control.port;
  config.pin_xclk = Camera.xclk;
  config.pin_pclk = Camera.pclk;
  config.pin_vsync = Camera.vsync;
  config.pin_href = Camera.href;
  config.pin_d0 = Camera.data[0];
  config.pin_d1 = Camera.data[1];
  config.pin_d2 = Camera.data[2];
  config.pin_d3 = Camera.data[3];
  config.pin_d4 = Camera.data[4];
  config.pin_d5 = Camera.data[5];
  config.pin_d6 = Camera.data[6];
  config.pin_d7 = Camera.data[7];
  config.xclk_freq_hz = Camera.xclk_hz;
  config.ledc_timer = LEDC_TIMER_1;
  config.ledc_channel = LEDC_CHANNEL_1;
  const bool fast_preview = requested == Mode::Preview && !fallback && Camera.xclk_hz == 12000000;
  // Keep the DVP bus in JPEG mode across retakes. A shifted RGB565 stream
  // could still have the expected byte count and paint whole bands in false colors.
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = fast_preview ? FRAMESIZE_HQVGA : size;
  config.jpeg_quality = 12;
  config.jpeg_buffer_size = requested == Mode::Photo ? MaxJpegBytes : PreviewJpegBytes;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.fb_count = buffers_for(requested);
  config.grab_mode = requested == Mode::Preview ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY;
#if PIKOO_PREVIEW_RING
  const auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
  bool staged = false;
  if (requested == Mode::Preview) {
    // A transient audio/network allocation at open must not force direct
    // DMA for the entire preview. Sleep in the camera worker only, with
    // no I2C lock held. Stop immediately on cancellation.
    for (unsigned i = 0; ; ++i) {
      if (!preview_requested || shot) {
        close();
        return false;
      }
      staged = preview_ring_fits(heap_caps_get_free_size(caps), heap_caps_get_largest_free_block(caps));
      if (staged || i == 8) break;
      if (!i) ++dma_waits;
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(40));
    }
  }
  pikoo_camera_dma(staged);
  if (requested == Mode::Preview)
    preview_ring_bytes = staged ? PIKOO_PREVIEW_RING_BYTES : 0;
#endif
  const auto result = esp_camera_init(&config);
  auto *sensor = result == ESP_OK ? esp_camera_sensor_get() : nullptr;
  if (!sensor || sensor->id.PID != 0x5640 || sensor->slv_addr != Camera.address) {
    last_error = result == ESP_OK ? "unexpected_sensor" : esp_err_to_name(result);
    if (result == ESP_OK)
      esp_camera_deinit();
    close();
    sensor_ok = false;
    return false;
  }
  mode = requested;
  // Keep the fast HQVGA sensor timing separate from stills and QVGA recovery.
  if (fast_preview &&
      (!sensor->set_pll || sensor->set_pll(sensor, 0, 100, 2, 0, 2, 1, 1, 8) != 0)) {
    last_error = "preview_timing";
    sensor_ok = false;
    close();
    return false;
  }
  // Preview and still capture each reopen the sensor. Correct orientation at
  // the source so review, local files and confirmed vision see the same image.
  const bool oriented = set_ov5640_hmirror(*sensor, Camera.hmirror);
  if (!oriented) {
    last_error = "sensor_orientation";
    sensor_ok = false;
    close();
    return false;
  }
  if (fast_preview) {
    if (!set_ov5640_preview_size(*sensor)) {
      last_error = "preview_size";
      sensor_ok = false;
      close();
      return false;
    }
    // Let the new size latch across VSYNC. Frame::next discards older
    // buffers, and the JPEG header is still verified on every frame.
    constexpr uint32_t SensorSettleMs = 94; // One 15 fps frame plus latch margin.
    vTaskDelay(pdMS_TO_TICKS(SensorSettleMs));
  }
  if (fast_preview)
    preview_input = allocate<uint8_t>(PreviewJpegBytes);
  if (requested == Mode::Preview && !preview_ring_bytes) ++direct_opens;
  orientation_ready_us = esp_timer_get_time();
  sensor_ok = true;
  return true;
}

class Frame {
public:
  Frame() : value(next()) {
    // Give the driver's two receive slots back before decoding. Otherwise
    // a single preemption across VSYNC can cost the next sensor period.
    // Without scratch space retain the original, slower ownership path.
    if (preview_input && value && value->buf && value->len && value->len <= PreviewJpegBytes) {
      copy_ = *value;
      copy_.buf = preview_input.get();
      std::memcpy(copy_.buf, value->buf, copy_.len);
      esp_camera_fb_return(value);
      value = &copy_;
    }
  }
  ~Frame() { if (value && value != &copy_) esp_camera_fb_return(value); }
  Frame(const Frame &) = delete;
  Frame &operator=(const Frame &) = delete;
  camera_fb_t *value;

private:
  camera_fb_t copy_{};
  static camera_fb_t *next() {
    // esp_camera_init starts DMA before the sensor can be configured.
    // Only the first acquisition can contain up to fb_count older frames.
    const int buffers = buffers_for(mode);
    for (int attempt = 0; attempt <= buffers; ++attempt) {
      auto *fb = esp_camera_fb_get();
      if (!fb || !orientation_ready_us)
        return fb;
      const auto started = int64_t(fb->timestamp.tv_sec) * 1000000 + fb->timestamp.tv_usec;
      if (started >= orientation_ready_us) {
        orientation_ready_us = 0;
        return fb;
      }
      esp_camera_fb_return(fb);
    }
    return nullptr;
  }
};

Reject decode_preview(const camera_fb_t &raw, Image &image) {
  if (!preview_source(raw.buf, raw.len, raw.width, raw.height)) return Reject::Source;
  if (!stream_decoder) {
    jpeg_dec_config_t config{};
    config.output_type = JPEG_PIXEL_FORMAT_RGB565_BE;
    // Scaling here requests a 21 KiB internal workspace on every QVGA
    // header. Let the LCD sample only frames it can actually display.
    config.rotate = JPEG_ROTATE_0D;
    if (jpeg_dec_open(&config, &stream_decoder) != JPEG_ERR_OK)
      return Reject::Decoder;
  }
  jpeg_dec_io_t io{};
  io.inbuf = raw.buf;
  io.inbuf_len = int(raw.len);
  io.outbuf = reinterpret_cast<uint8_t *>(image.pixels.get());
  jpeg_dec_header_info_t header{};
  int bytes = 0;
  Reject failure;
  if (jpeg_dec_parse_header(stream_decoder, &io, &header) != JPEG_ERR_OK)
    failure = Reject::Header;
  else if (jpeg_dec_get_outbuf_len(stream_decoder, &bytes) != JPEG_ERR_OK ||
           !PreviewLayout{image.width, image.height}.accepts(header.width, header.height, bytes))
    failure = Reject::Layout;
  else {
    const auto rc = jpeg_dec_process(stream_decoder, &io);
    if (rc == JPEG_ERR_OK && io.out_size == bytes) return Reject::None;
    failure = rc == JPEG_ERR_NO_MORE_DATA ? Reject::ShortInput :
              rc != JPEG_ERR_OK ? Reject::Decode : Reject::Output;
  }
  release_decoder(); // Never carry decoder state over a malformed frame.
  return failure;
}

std::shared_ptr<Image> decode(const camera_fb_t *raw, bool retain,
                              std::shared_ptr<const Image> spare = {},
                              Reject *failure = nullptr, bool small = false) {
  const bool preview = !retain && !small;
  if (failure) *failure = raw ? Reject::Source : Reject::Timeout;
  if (!raw || raw->format != PIXFORMAT_JPEG || !raw->width || !raw->height ||
      raw->width > 1024 || raw->height > 768 ||
      (!preview && !valid_jpeg(raw->buf, raw->len, MaxJpegBytes)))
    return nullptr;
  if (preview) {
    const auto layout = preview_layout(raw->width, raw->height);
    if (!layout.width) return nullptr;
    auto image = std::make_shared<Image>();
    image->width = layout.width;
    image->height = layout.height;
    image->wire_order = true;
    if (spare.use_count() == 1 && spare->pixels.use_count() == 1 &&
        spare->wire_order && spare->width == layout.width && spare->height == layout.height)
      image->pixels = spare->pixels;
    else {
      auto *buffer = static_cast<uint16_t *>(heap_caps_aligned_alloc(
          64, layout.bytes(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (buffer) image->pixels = std::shared_ptr<uint16_t>(buffer, heap_caps_free);
    }
    if (!image->pixels) {
      if (failure) *failure = Reject::Pixels;
      return nullptr;
    }
    if (const auto why = decode_preview(*raw, *image); why != Reject::None) {
      if (failure) *failure = why;
      return nullptr;
    }
    image->at = now();
    return image;
  }
  auto image = std::make_shared<Image>();
  const int divisor = small ? (raw->width >= 864 && raw->height >= 648 ? 8 :
                               raw->width >= 432 && raw->height >= 324 ? 4 : 2)
                            : retain ? 2 : 1;
  const auto scale = divisor==8 ? JPG_SCALE_8X : divisor==4 ? JPG_SCALE_4X :
                     divisor==2 ? JPG_SCALE_2X : JPG_SCALE_NONE;
  image->width = raw->width / divisor;
  image->height = raw->height / divisor;
  const auto count = size_t(image->width) * image->height;
  image->pixels = allocate<uint16_t>(count);
  if (!image->pixels) {
    if (failure) *failure = Reject::Pixels;
    return nullptr;
  }
  {
    std::lock_guard<std::mutex> lock(jpeg_decoder);
    if (!jpg2rgb565_bounded(raw->buf, raw->len,
                            reinterpret_cast<uint8_t *>(image->pixels.get()),
                            count * sizeof(uint16_t), scale)) {
      if (failure) *failure = Reject::Decode;
      return nullptr;
    }
  }
  if (retain) {
    image->jpeg = allocate<uint8_t>(raw->len);
    if (!image->jpeg)
      return nullptr;
    std::memcpy(image->jpeg.get(), raw->buf, raw->len);
    image->bytes = raw->len;
    image->jpeg_width = raw->width;
    image->jpeg_height = raw->height;
  }
  image->at = now();
  return image;
}

std::shared_ptr<Image> capture(uint32_t id) {
  for (auto size : {FRAMESIZE_XGA, FRAMESIZE_VGA}) {
    if (shot != id || !open(Mode::Photo, size))
      return nullptr;
    { const Frame warmup; }
    if (shot != id)
      return nullptr;
    const Frame frame;
    if (auto image = decode(frame.value, true)) {
      last_error = "none";
      return image;
    }
  }
  last_error = "invalid_jpeg";
  return nullptr;
}

void run(void *) {
  close(); // Assert PWDN before the first use after a cold boot.
  uint32_t previous_shot = 0;
  PreviewSchedule preview_timing;
  std::shared_ptr<const Image> spare;
  while (true) {
    heartbeat = uint32_t(now());
    parked = false;
    {
    PowerManager::Lease lease(power, PowerManager::Sensor);
    const auto id = shot.load();
    if (id && id != previous_shot) {
      spare.reset();
      previous_shot = id;
      auto image = capture(id);
      close();
      std::lock_guard<std::mutex> lock(frames);
      if (shot == id) {
        if (image)
          ++photos;
        completed = {id, std::move(image)};
      }
    } else if (preview_requested && !id && preview_timing.due(now())) {
      const auto at = now();
      const bool opening = mode != Mode::Preview;
      const bool fallback = preview_timing.recovery();
      if (opening && preview_timing.retrying() && !fallback && Camera.xclk_hz == 12000000)
        ++native_retries;
      if (opening && !open(Mode::Preview, FRAMESIZE_QVGA, fallback)) {
        if (!preview_requested || shot) {
          preview_timing.idle();
          retrying = false;
          continue;
        }
        ++open_errors;
        last_open_error = last_error.load();
        spare.reset();
        preview_timing.open_failed(now());
        if (!fallback && preview_timing.recovery()) fallback_reason = last_open_error.load();
      } else {
        if (opening && fallback) ++fallback_opens;
        std::shared_ptr<Image> image;
        Reject rejected_frame = Reject::Source;
        bool timed_out;
        {
          const auto wait = esp_timer_get_time();
          const Frame frame;
          timed_out = !frame.value;
          const auto started = esp_timer_get_time();
          wait_us = uint32_t(started - wait);
          image = decode(frame.value, false, std::move(spare), &rejected_frame);
          if (image)
            image->sensor_start_us = uint64_t(frame.value->timestamp.tv_sec) * 1000000
                                   + frame.value->timestamp.tv_usec;
          decode_us = uint32_t(esp_timer_get_time() - started);
        }
        if (!image) {
          ++rejected[size_t(rejected_frame)];
          const auto reason = RejectNames[size_t(rejected_frame)];
          if (!preview_ring_bytes) ++direct_drops;
          ++drops;
          last_drop = reason;
          if (preview_timing.restart_after_drop(now(), timed_out)) {
            fallback_reason = reason;
            sensor_ok = false;
            last_error = reason;
            ++resets;
            close();
          }
        } else {
          preview_timing.decoded(at, image->width == PreviewWidth);
          std::lock_guard<std::mutex> lock(frames);
          if (preview_requested && !shot) {
            last_error = "none";
            decoded_width = image->width;
            ++previews;
            // Do not overwrite a frame still being drawn. Never queue old frames.
            // It may still be in flight now. Check both owners at reuse time.
            spare = std::move(preview_image);
            preview_image = std::move(image);
            if (viewer) xTaskNotifyGive(viewer);
          }
        }
      }
    } else if ((!preview_requested || id) && mode == Mode::Preview) {
      close();
    }
    if (!preview_requested) {
      spare.reset();
      preview_timing.idle();
    }
    retrying = preview_timing.retrying();
    }
    if (!preview_requested && (!shot || shot == previous_shot) && mode != Mode::Preview) {
      parked = true;
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      heartbeat = uint32_t(now());
      parked = false;
      continue;
    }
#if PIKOO_LIVE_VIDEO
    if (ease && preview_requested && !shot) vTaskDelay(pdMS_TO_TICKS(48));
#endif
    const auto delay = pdMS_TO_TICKS(preview_timing.wait_ms(now()));
    ulTaskNotifyTake(pdTRUE, delay ? delay : 1);
  }
}

void notify() {
  if (worker) {
    if (parked.load()) {
      heartbeat = uint32_t(now());
      parked = false;
    }
    xTaskNotifyGive(worker);
  }
}
} // namespace

bool progressing(uint64_t at) { return parked || int32_t(uint32_t(at) - heartbeat.load()) < 8000; }
bool start() {
  // Keep creation, SCCB setup and teardown on the same core as cam_task.
  // Decode stays below capture, AFE and the input task.
  heartbeat = uint32_t(now());
#if CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
  // The sensor worker never writes Flash. Keep its idle stack out of
  // internal RAM so the proxy and service TLS layers can allocate DMA.
  return xTaskCreatePinnedToCoreWithCaps(
             run, "camera", 8192, nullptr, 2, &worker, 0,
             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
#else
  return xTaskCreatePinnedToCore(run, "camera", 8192, nullptr, 2, &worker, 0) == pdPASS;
#endif
}
std::shared_ptr<const Image> album_image(std::string &bytes, unsigned w,
                                         unsigned h) {
  camera_fb_t raw{};
  raw.format = PIXFORMAT_JPEG;
  raw.len = bytes.size();
  raw.buf = reinterpret_cast<uint8_t *>(bytes.data());
  raw.width = w;
  raw.height = h;
  return decode(&raw, true);
}

std::shared_ptr<const Image> thumbnail(std::string &bytes, unsigned w,
                                       unsigned h) {
  camera_fb_t raw{};
  raw.format = PIXFORMAT_JPEG;
  raw.len = bytes.size();
  raw.buf = reinterpret_cast<uint8_t *>(bytes.data());
  raw.width = w;
  raw.height = h;
  auto source=decode(&raw,false,{},nullptr,true);
  if (!source || !source->width || !source->height)
    return {};
  auto tile = std::make_shared<Image>();
  tile->width = 108;
  tile->height = 81;
  tile->pixels = allocate<uint16_t>(108 * 81);
  if (!tile->pixels)
    return {};
  for (int y = 0; y < 81; ++y)
    for (int x = 0; x < 108; ++x)
      tile->pixels.get()[y * 108 + x] =
          source->pixels.get()[(y * source->height / 81) * source->width +
                               x * source->width / 108];
  return tile;
}
void preview(bool enabled) {
  if (preview_requested.exchange(enabled) == enabled)
    return;
  {
    std::lock_guard<std::mutex> lock(frames);
    // Only the graphics task enables preview. Capture and cancel may stop it.
    viewer = enabled ? xTaskGetCurrentTaskHandle() : nullptr;
    if (!enabled) preview_image.reset();
  }
  notify();
}
std::shared_ptr<const Image> latest(uint64_t at) {
  std::lock_guard<std::mutex> lock(frames);
  return preview_requested && preview_image && at < preview_image->at + 1000
             ? preview_image : nullptr;
}
void snap(uint32_t id) {
  preview(false);
  {
    std::lock_guard<std::mutex> lock(frames);
    completed = {};
    shot = id;
  }
  notify();
}
void cancel() { snap(0); }
Capture take() {
  std::lock_guard<std::mutex> lock(frames);
  auto result = std::move(completed);
  completed = {};
  if (result.id == shot)
    shot = 0;
  return result;
}
bool detected() { return sensor_ok; }
bool preview_retrying() { return preview_requested && retrying; }
uint32_t preview_rejected(Reject reason) {
  return reason < Reject::None ? rejected[size_t(reason)].load() : 0;
}
uint32_t preview_drops() { return drops; }
uint32_t preview_resets() { return resets; }
PreviewStats preview_stats() {
  return {open_errors, native_retries, fallback_opens, decoded_width, preview_ring_bytes,
          dma_waits, direct_opens, direct_drops, last_open_error, fallback_reason};
}
const char *last_preview_drop() { return last_drop; }
uint32_t preview_frames() { return previews; }
uint32_t preview_decode_us() { return decode_us; }
uint32_t preview_wait_us() { return wait_us; }
uint32_t captured_frames() { return photos; }
const char *error() { return last_error; }
} // namespace pikoo::camera

// Shared-clock ES7210 capture and ES8311 playback.
#include "board_audio.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pikoo_audio_slots.hpp"
#include "volume_extension.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
namespace board {
static i2s_chan_handle_t tx, rx;
static const audio_codec_if_t *dac, *adc;
static std::atomic<uint32_t> epoch{0};
#if PIKOO_HAS_RGB || PIKOO_CAMERA_COMPANION
static std::atomic<uint32_t> output_epoch{UINT32_MAX};
static std::atomic<float> written_level{0};
#endif
static std::atomic<bool> collecting{false};
static std::atomic<float> mic_level{0}, ref_level{0}, out_level{0};
static std::atomic<float> mic_max{0}, ref_max{0};
static std::atomic<uint32_t> read_errors{0}, write_errors{0};
#if PIKOO_LIVE_VIDEO
// A full DMA queue evicts an older descriptor even when the next
// i2s_channel_read succeeds. Keep the ISR free of logging and PSRAM.
static DRAM_ATTR portMUX_TYPE overrun_lock=portMUX_INITIALIZER_UNLOCKED;
static DRAM_ATTR uint32_t rx_overruns=0;
static std::atomic<uint32_t> amp_retries{0};
uint32_t amplifier_retries() { return amp_retries; }
static bool IRAM_ATTR on_rx_overflow(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  portENTER_CRITICAL_ISR(&overrun_lock);
  ++rx_overruns;
  portEXIT_CRITICAL_ISR(&overrun_lock);
  return false;
}
#endif
static std::atomic<int64_t> last_write{0};
static std::atomic<bool> amp_on{false};
static uint32_t primed = UINT32_MAX;
static std::mutex rx_mutex;
static std::recursive_mutex tx_mutex;
static std::atomic<bool> tx_on{false};
static std::atomic<uint32_t> resume_failures{0};
static bool adc_on = false, rx_on = false, dac_on = false;
static bool adc_ready = false; // RX mutex. Independent of the I2S RX gate.
#if PIKOO_LIVE_VIDEO
static bool first_rx = false;
static EXT_RAM_BSS_ATTR pikoo::MicrophoneBlocks raw;
#endif
bool audio_powered() { return tx_on; }
uint32_t resume_errors() { return resume_failures; }
static std::atomic<int> volume{DefaultSpeakerGain}, volume_reg{-1};
static esp_err_t amplifier(bool enabled) {
  return pikoo::hardware::write(pikoo::hardware::SpeakerEnable, enabled);
}
esp_err_t audio_init(bool idle_capture) {
  using namespace pikoo::hardware;
  ESP_RETURN_ON_ERROR(amplifier(false), "audio", "amplifier");
  i2c_master_bus_handle_t bus;
  ESP_RETURN_ON_ERROR(i2c_bus(AudioControl, bus), "audio", "I2C bus");
  ESP_RETURN_ON_ERROR(i2c_master_probe(bus, SpeakerAddress, 100), "audio",
                      "audio initialization");
  ESP_RETURN_ON_ERROR(i2c_master_probe(bus, MicAddress, 100), "audio",
                      "audio initialization");
  i2s_chan_config_t ch = I2S_CHANNEL_DEFAULT_CONFIG(
      static_cast<i2s_port_t>(AudioPcm.port), I2S_ROLE_MASTER);
  // In video calls keep one spare after a four-descriptor AFE read.
  // The queue holds one descriptor less than the ring.
  ch.dma_desc_num = AudioDmaBlocks;
  ch.dma_frame_num = pikoo::MicrophoneBlocks::DmaFrames;
  ch.auto_clear = true;
  ESP_RETURN_ON_ERROR(i2s_new_channel(&ch, &tx, &rx), "audio",
                      "audio initialization");
  i2s_std_config_t cfg{};
  cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  // Two 32-clock slots share clocks with the 16-bit DAC. In ES7210 TDM I2S
  // mode each left slot contains ADC1 then ADC3, not ADC1 then ADC2.
  cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                     I2S_SLOT_MODE_STEREO);
  cfg.gpio_cfg.mclk = static_cast<gpio_num_t>(AudioPcm.mclk);
  cfg.gpio_cfg.bclk = static_cast<gpio_num_t>(AudioPcm.bclk);
  cfg.gpio_cfg.ws = static_cast<gpio_num_t>(AudioPcm.ws);
  cfg.gpio_cfg.dout = static_cast<gpio_num_t>(AudioPcm.dout);
  cfg.gpio_cfg.din = static_cast<gpio_num_t>(AudioPcm.din);
  ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx, &cfg), "audio",
                      "audio initialization");
  ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx, &cfg), "audio",
                      "audio initialization");
#if PIKOO_LIVE_VIDEO
  i2s_event_callbacks_t events{};
  events.on_recv_q_ovf = on_rx_overflow;
  ESP_RETURN_ON_ERROR(i2s_channel_register_event_callback(rx, &events, nullptr),
                      "audio", "RX queue monitoring");
#endif
  ESP_RETURN_ON_ERROR(i2s_channel_enable(tx), "audio", "audio initialization");
  tx_on = true;
  audio_codec_i2c_cfg_t cc{};
  cc.port = AudioControl.port;
  cc.bus_handle = bus;
  cc.addr = SpeakerAddress << 1;
  es8311_codec_cfg_t dc{};
  dc.ctrl_if = audio_codec_new_i2c_ctrl(&cc);
  if (!dc.ctrl_if) return ESP_ERR_NO_MEM;
  dc.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
  dc.pa_pin = -1;
  dc.use_mclk = true;
  dac = es8311_codec_new(&dc);
  cc.addr = MicAddress << 1;
  es7210_codec_cfg_t ac{};
  ac.ctrl_if = audio_codec_new_i2c_ctrl(&cc);
  if (!ac.ctrl_if) return ESP_ERR_NO_MEM;
  // Capture wiring: MIC1=physical microphone, MIC3=attenuated amplifier output
  // reference. Selecting four ADCs enables TDM I2S in esp_codec_dev. ADC2/4 are
  // unused.
  ac.mic_selected =
      ES7210_SEL_MIC1 | ES7210_SEL_MIC2 | ES7210_SEL_MIC3 | ES7210_SEL_MIC4;
  adc = es7210_codec_new(&ac);
  if (!dac || !adc)
    return ESP_FAIL;
  esp_codec_dev_sample_info_t fs{};
  fs.sample_rate = 16000;
  fs.channel = 2;
  fs.bits_per_sample = 16;
  ESP_RETURN_ON_ERROR(dac->set_fs(dac, &fs), "audio", "audio initialization");
  fs.channel = 4;
  ESP_RETURN_ON_ERROR(adc->set_fs(adc, &fs), "audio", "audio initialization");
  ESP_RETURN_ON_ERROR(dac->enable(dac, true), "audio", "audio initialization");
  dac_on = true;
#if PIKOO_HAS_VOLUME
  const int initial_gain = stored_speaker_gain();
#else
  const int initial_gain = DefaultSpeakerGain;
#endif
  ESP_RETURN_ON_ERROR(apply_speaker_gain(initial_gain), "audio",
                      "audio initialization");
  refresh_speaker_gain_register();
  if (!capture_enabled(idle_capture)) return ESP_FAIL;
  if (!idle_capture)
    ESP_RETURN_ON_ERROR(adc->enable(adc, false), "audio",
                        "audio initialization");
  return ESP_OK;
}
static esp_err_t capture_gain() {
  // enable() reapplies the codec's defaults; channel gains must follow it.
  ESP_RETURN_ON_ERROR(adc->set_mic_gain(adc, 0), "audio",
                      "audio initialization");
  ESP_RETURN_ON_ERROR(adc->set_mic_channel_gain(adc, 1, 30), "audio",
                      "audio initialization");
  return adc->set_mic_channel_gain(adc, 4, 24);
}
// Both codecs share TX's master clock. Acquire RX before TX on every
// path that touches both. Never start the amplifier during resume.
static bool clock_on() {
  if (!tx_on) tx_on = i2s_channel_enable(tx) == ESP_OK;
  if (!tx_on) ++resume_failures;
  return tx_on;
}
// RX and TX locks held. Do not reapply the ES7210 gains at the end of
// the connected cue: this would create another analogue startup transient.
static bool ensure_adc() {
  if (!clock_on()) return false;
  if (!adc_on) adc_on = adc->enable(adc, true) == ESP_OK;
  if (adc_on && !adc_ready) adc_ready = capture_gain() == ESP_OK;
  return adc_ready;
}
bool prepare_capture() {
  std::lock_guard<std::mutex> input(rx_mutex);
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  return adc && rx && !collecting && !rx_on && ensure_adc();
}
bool audio_sleep() {
  std::lock_guard<std::mutex> input(rx_mutex);
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  if (collecting) return false;
  if (!tx_on && !rx_on && !adc_on && !dac_on) return true;
  if (amplifier(false) != ESP_OK) return false;
  amp_on = false;
  primed = UINT32_MAX;
  adc_ready = false;
  if (rx_on && i2s_channel_disable(rx) == ESP_OK) rx_on = false;
  if (adc_on && adc->enable(adc, false) == ESP_OK) adc_on = false;
  if (dac_on && dac->enable(dac, false) == ESP_OK) dac_on = false;
  if (rx_on || adc_on || dac_on) return false;
  if (tx_on && i2s_channel_disable(tx) == ESP_OK) tx_on = false;
  return !tx_on;
}
bool capture_enabled(bool enabled) {
  std::lock_guard<std::mutex> lock(rx_mutex);
  if (!adc || !rx) return false;
  if (enabled && collecting) return true;
  if (enabled) {
    std::lock_guard<std::recursive_mutex> output(tx_mutex);
    if (ensure_adc()) {
      if (!rx_on) rx_on = i2s_channel_enable(rx) == ESP_OK;
      if (rx_on) {
#if PIKOO_LIVE_VIDEO
        first_rx = true;
        raw.reset();
#endif
        collecting = true;
        return true;
      }
    }
  }
  // Close the software gate first. Retry failed hardware teardown
  // on the next transition, even when collecting is already false.
  collecting = false;
  adc_ready = false;
  if (rx_on && i2s_channel_disable(rx) == ESP_OK) rx_on = false;
  if (adc_on && adc->enable(adc, false) == ESP_OK) adc_on = false;
  mic_level = ref_level = 0;
  const bool ok = !enabled && !rx_on && !adc_on;
  if (!ok) { ++read_errors; if (enabled) ++resume_failures; }
  return ok;
}
bool capture(int16_t *mr, size_t frames) {
  std::lock_guard<std::mutex> lock(rx_mutex);
  if (!collecting)
    return false;
  // Full-duplex AFE consumes 512 frames (VC used 256). Keep its larger
  // interleaved capture block off the audio task's stack.
#if PIKOO_LIVE_VIDEO
  // IDF copies into this task-only scratch block. The RX DMA descriptors
  // and the driver's actual ring stay in internal RAM.
  if (!raw.read(frames, [](int32_t *dst, size_t need) {
        size_t bytes = 0;
        return i2s_channel_read(rx, dst, need, &bytes, 100) == ESP_OK && bytes == need;
      })) {
    ++read_errors;
    return false;
  }
  if (first_rx) pikoo::es7210_clean_start(raw.data(), frames);
  first_rx = false;
#else
  static std::array<int32_t, 1024> raw{};
  if (frames > raw.size() / 2)
    return false;
  size_t bytes = 0;
  if (i2s_channel_read(rx, raw.data(), frames * 8, &bytes, 100) != ESP_OK ||
      bytes != frames * 8) {
    ++read_errors;
    return false;
  }
#endif
  float m = 0, r = 0;
  for (size_t i = 0; i < frames; i++) {
    pikoo::es7210_mr(raw.data()[2 * i], mr[2 * i], mr[2 * i + 1]);
    m += float(mr[2 * i]) * mr[2 * i];
    r += float(mr[2 * i + 1]) * mr[2 * i + 1];
  }
  mic_level = std::sqrt(m / frames) / 32768.f;
  ref_level = std::sqrt(r / frames) / 32768.f;
  mic_max = std::max(mic_max.load(), mic_level.load());
  ref_max = std::max(ref_max.load(), ref_level.load());
  return true;
}
void silence() {
  ++epoch;
  amplifier(false);
  amp_on = false;
  out_level = 0;
}
uint32_t generation() { return epoch.load(); }
void drain() { vTaskDelay(pdMS_TO_TICKS(PlaybackDrainMs)); }
void playback_idle(bool keep_ready) {
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  if (esp_timer_get_time() - last_write > 60000) {
    out_level = 0;
    if (!keep_ready && amp_on && amplifier(false) == ESP_OK)
      amp_on = false;
  }
}
bool prepare_playback(uint32_t expected) {
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  if (expected != generation())
    return false;
  if (!dac_on) {
    if (!clock_on() || dac->enable(dac, true) != ESP_OK ||
        dac->set_vol(dac, volume.load()) != ESP_OK) {
      if (tx_on) dac->enable(dac, false);
      ++resume_failures;
      ++write_errors;
      return false;
    }
    dac_on = true;
  }
  if (primed != expected) {
    std::array<int32_t, 320> zeros{};
    for (int i = 0; i < 6; i++) {
      size_t n = 0;
      if (i2s_channel_write(tx, zeros.data(), sizeof(zeros), &n, 100) !=
          ESP_OK || n != sizeof(zeros)) {
        ++write_errors;
        return false;
      }
    }
    drain();
    if (expected != generation())
      return false;
    primed = expected;
  }
  if (!amp_on) {
    // Enable the amplifier while I2S is still silent. Do not spend its
    // settling interval on the first phoneme of the response.
#if PIKOO_LIVE_VIDEO
    const auto retry_until = esp_timer_get_time() + 40000;
#endif
    auto result = amplifier(true);
#if PIKOO_LIVE_VIDEO
    // Camera SCCB startup can occupy consecutive expander turns. Begin
    // at most two retries within 40 ms, only while still silent. Never
    // retry PCM writes, gain changes, or a cancelled playback epoch.
    for (unsigned pause_ms : {2u, 5u}) {
      if (result != ESP_ERR_TIMEOUT || expected != generation() ||
          esp_timer_get_time() >= retry_until) break;
      vTaskDelay(pdMS_TO_TICKS(pause_ms));
      if (expected != generation() || esp_timer_get_time() >= retry_until) break;
      ++amp_retries;
      result = amplifier(true);
    }
    if (expected != generation() || result != ESP_OK) {
      amplifier(false);
      if (expected != generation()) return false;
    }
#endif
    if (result != ESP_OK) {
      ++write_errors;
      return false;
    }
    amp_on = true;
    std::array<int32_t, 320> zeros{};
    for (int i = 0; i < 3; i++) {
      if (expected != generation()) {
        amplifier(false);
        amp_on = false;
        return false;
      }
      size_t n = 0;
      if (i2s_channel_write(tx, zeros.data(), sizeof(zeros), &n, 100) !=
              ESP_OK ||
          n != sizeof(zeros)) {
        ++write_errors;
        silence();
        return false;
      }
    }
    last_write = esp_timer_get_time();
  }
  return expected == generation();
}
bool play(const int16_t *mono, size_t samples, uint32_t expected) {
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  if (!prepare_playback(expected))
    return false;
  for (size_t i = 0; i < samples; i += 160) {
    if (expected != generation()) {
      amplifier(false);
      amp_on = false;
      return false;
    }
    size_t count = std::min<size_t>(160, samples - i);
    int32_t stereo[320];
    float power = 0;
    for (size_t j = 0; j < count; j++) {
      stereo[2 * j] = stereo[2 * j + 1] = pikoo::dac_slot(mono[i + j]);
      power += float(mono[i + j]) * mono[i + j];
    }
    const float level = std::sqrt(power / count) / 32768.f;
    out_level = level;
    size_t sent = 0;
    if (i2s_channel_write(tx, stereo, count * 8, &sent, 100) != ESP_OK ||
        sent != count * 8) {
      ++write_errors;
      silence();
      return false;
    }
#if PIKOO_HAS_RGB || PIKOO_CAMERA_COMPANION
    written_level = level;
    output_epoch = expected;
#endif
    last_write = esp_timer_get_time();
  }
  return expected == generation();
}
float microphone_level() { return mic_level; }
float reference_level() { return ref_level; }
float microphone_peak() { return mic_max.exchange(0); }
float reference_peak() { return ref_max.exchange(0); }
float output_level() { return out_level; }
bool microphone_active() { return collecting; }
#if PIKOO_HAS_RGB || PIKOO_CAMERA_COMPANION
float speaker_level() {
  return amp_on && output_epoch == generation() &&
                 esp_timer_get_time() - last_write < 60000
             ? written_level.load()
             : 0.0f;
}
#endif
uint32_t capture_errors() { return read_errors; }
uint32_t capture_overruns() {
#if PIKOO_LIVE_VIDEO
  portENTER_CRITICAL(&overrun_lock);
  const auto count=rx_overruns;
  portEXIT_CRITICAL(&overrun_lock);
  return count;
#else
  return 0;
#endif
}
uint32_t playback_errors() { return write_errors; }
esp_err_t apply_speaker_gain(int db) {
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  if (!dac)
    return ESP_ERR_INVALID_STATE;
  if (!dac_on) {
    volume = db; // applied before the next silent priming sequence
    return ESP_OK;
  }
  auto result = dac->set_vol(dac, db);
  if (result == ESP_OK)
    volume = db;
  return result;
}
void refresh_speaker_gain_register() {
  std::lock_guard<std::recursive_mutex> output(tx_mutex);
  int reg = -1;
  if (dac && dac->get_reg(dac, 0x32, &reg) == ESP_OK)
    volume_reg = reg;
}
#if !PIKOO_HAS_VOLUME
esp_err_t set_volume(int) { return ESP_ERR_NOT_SUPPORTED; }
bool volume_saved() { return false; }
#endif
int volume_db() { return volume.load(); }
int volume_register() { return volume_reg.load(); }
} // namespace board

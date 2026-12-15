// SPDX-License-Identifier: Apache-2.0
// Device bindings and runtime plugin configuration.

const pikoo::Plugin extensions[] = {
    {"wifi", bool(PIKOO_HAS_WIFI), wifi_enabled,
     [] {
       if (agent_config.ssid.empty())
         return PluginState::NeedsConfig;
       if (network_ready())
         return PluginState::Ready;
       return wifi_driver_ready ? PluginState::Connecting
                                : PluginState::Unavailable;
     },
     nullptr,
#if PIKOO_HAS_WIFI
     [](bool) { apply_wifi(); }
#else
     nullptr
#endif
    },
    {"audio", bool(PIKOO_HAS_AUDIO), audio_enabled,
     [] { return readiness(audio_ready); }, nullptr,
     [](bool on) {
       if (!on) {
         gate_off();
         board::silence();
         stop_request = true;
       }
     }},
    volume_plugin,
    {"camera", bool(PIKOO_HAS_CAMERA), camera_enabled,
#if PIKOO_HAS_CAMERA
     [] { return readiness(module_seen && camera_worker && pikoo::camera::detected()); }
#else
     [] { return PluginState::Unavailable; }
#endif
    },
    {"wake", bool(PIKOO_HAS_WAKE), wake_enabled,
     [] { return readiness(wake_ready); }, [] { return audio_enabled.load(); },
     [](bool on) {
#if PIKOO_HAS_WAKE
       if (on && !wake_ready && audio_ready && wake_queue) {
         wake_ready = wake_init();
         if (!wake_ready) history.note(now(), "wake_unavailable");
       }
#endif
       if (!on) {
         ++stream_epoch;
         wakes.reset();
         wake_cancel_diagnostics();
         wake_test_until_ms = 0;
       }
     }},
    {"display", bool(PIKOO_HAS_DISPLAY), display_enabled,
     [] { return readiness(display_ready); }, nullptr,
     [](bool on) {
       if (display_ready)
         board::display_enable(on);
     }},
    {"button", bool(PIKOO_HAS_BUTTON), button_enabled,
     [] { return readiness(button_ready); }},
    {"touch", bool(PIKOO_HAS_TOUCH), touch_enabled,
     [] { return readiness(touch_ready); },
     [] { return display_enabled.load(); }},
    {"rgb", bool(PIKOO_HAS_RGB), rgb_enabled,
     [] { return readiness(rgb_ready); }},
    {"sd", bool(PIKOO_HAS_SD), sd_enabled, [] { return readiness(sd_ready); },
     nullptr,
#if PIKOO_HAS_SD
     [](bool) {
       if (sd_worker) {
         ++sd_request;
         xTaskNotifyGive(sd_worker);
         ESP_LOGI(
             "pikoo",
             "SD setting saved; query status after the mount task completes");
       }
     },
#else
     nullptr,
#endif
     true},
};
#include "agent_tools.inc"

bool plugin_startup_enabled(const pikoo::Plugin &plugin) {
  for (const auto &config : agent_config.plugins)
    if (config.id == plugin.id)
      return config.enabled;
  for (const auto &entry : pikoo::hardware::Defaults)
    if (entry.extension && std::strcmp(entry.extension, plugin.id) == 0)
      return entry.enabled;
  return plugin.default_enabled;
}
void load_extensions() {
  for (const auto &e : extensions)
    e.enabled = e.compiled && plugin_startup_enabled(e);
  nvs_handle_t nvs;
  if (nvs_open("extensions", NVS_READONLY, &nvs) != ESP_OK)
    return;
  for (const auto &e : extensions) {
    uint8_t enabled;
    if (e.compiled && nvs_get_u8(nvs, e.id, &enabled) == ESP_OK)
      e.enabled = enabled != 0;
  }
  nvs_close(nvs);
}

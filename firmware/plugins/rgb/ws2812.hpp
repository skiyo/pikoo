#pragma once
#include "esp_err.h"
#include "ring.hpp"

namespace board::rgb {
struct Status {
  Effect effect = Effect::Off;
  Frame frame{};
  uint32_t writes = 0, errors = 0;
  bool microphone = false, preview = false, test = false;
};

esp_err_t init();
bool park();
bool temporary_effect(uint64_t now);
void tick(Snapshot state, uint64_t now);
void notify(Feedback feedback, uint64_t now);
bool test(std::string_view effect, uint64_t now);
Status status();
} // namespace board::rgb

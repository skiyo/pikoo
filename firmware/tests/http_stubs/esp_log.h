#pragma once
#include <cstdio>
#define ESP_LOGI(tag, ...) do { (void)(tag); if (false) std::fprintf(stderr, __VA_ARGS__); } while (0)
#define ESP_LOGW(tag, ...) do { (void)(tag); if (false) std::fprintf(stderr, __VA_ARGS__); } while (0)
#define ESP_LOGE ESP_LOGW

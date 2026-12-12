// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "esp_heap_caps.h"
#include "tensorflow/lite/kernels/internal/common.h"
#include "tensorflow/lite/micro/kernels/conv.h"
#include "tensorflow/lite/micro/kernels/kernel_util.h"
#include <algorithm>
#include <cstring>

namespace pikoo::stream_conv {

// A convolution with one output position covering its entire input is a
// matrix-vector product. Pack constant rows once instead of preparing a
// general convolution and padding them again on every 30 ms audio step.
struct Plan {
  void *native;
  tflite::OpDataConv quant;
  int width, stride, channels, row_bytes, step;
  int8_t *weights;
  int32_t *bias;
  int scratch;
};

inline void *init(TfLiteContext *ctx, const char *buffer, size_t length) {
  auto *p = static_cast<Plan *>(ctx->AllocatePersistentBuffer(ctx, sizeof(Plan)));
  if (!p)
    return nullptr;
  *p = {};
  p->native = tflite::Register_CONV_2D().init(ctx, buffer, length);
  return p;
}

inline TfLiteStatus prepare(TfLiteContext *ctx, TfLiteNode *node) {
  auto *p = static_cast<Plan *>(node->user_data);
  TF_LITE_ENSURE(ctx, p && p->native);
  const auto *x = tflite::micro::GetEvalInput(ctx, node, 0);
  const auto *w = tflite::micro::GetEvalInput(ctx, node, 1);
  const auto *y = tflite::micro::GetEvalOutput(ctx, node, 0);
  const auto &params = *static_cast<TfLiteConvParams *>(node->builtin_data);
  auto *d = x->dims->data;
  auto *f = w->dims->data;
  auto *o = y->dims->data;
  if (x->dims->size != 4 || w->dims->size != 4 || y->dims->size != 4 ||
      x->type != kTfLiteInt8 || w->type != kTfLiteInt8 ||
      y->type != kTfLiteInt8 || !w->data.int8 || node->inputs->size != 3 ||
      d[0] != 1 || o[0] != 1 || o[1] != 1 || o[2] != 1 || o[3] != f[0] ||
      node->inputs->data[2] < 0 || params.dilation_height_factor <= 0 ||
      d[1] != 1 + (f[1] - 1) * params.dilation_height_factor ||
      d[2] != f[2] || d[3] != f[3] ||
      params.padding != kTfLitePaddingValid ||
      params.dilation_width_factor != 1) {
    TfLiteNode fallback = *node;
    fallback.user_data = p->native;
    return tflite::Register_CONV_2D().prepare(ctx, &fallback);
  }
  const auto *bias = tflite::micro::GetEvalInput(ctx, node, 2);
  TF_LITE_ENSURE(ctx, bias && bias->type == kTfLiteInt32 && bias->data.i32);
  TfLiteNode conv = *node;
  conv.user_data = &p->quant;
  TF_LITE_ENSURE_STATUS(tflite::ConvPrepare(ctx, &conv));
  TF_LITE_ENSURE_EQ(ctx, p->quant.filter_zero_point, 0);
  p->row_bytes = d[2] * d[3];
  p->step = p->row_bytes * params.dilation_height_factor;
  p->width = f[1] * p->row_bytes;
  TF_LITE_ENSURE(ctx, p->width > 0 && p->width <= 32768);
  p->stride = (p->width + 15) & ~15;
  p->channels = f[0];
  // The packed weights and corrected bias live as long as the interpreter.
  const size_t bytes = p->channels * p->stride;
  p->weights = static_cast<int8_t *>(heap_caps_aligned_alloc(
      16, bytes + p->channels * sizeof(int32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  TF_LITE_ENSURE(ctx, p->weights);
  p->bias = reinterpret_cast<int32_t *>(p->weights + bytes);
  for (int i = 0; i < p->channels; ++i) {
    auto *row = p->weights + i * p->stride;
    std::memcpy(row, w->data.int8 + i * p->width, p->width);
    std::memset(row + p->width, 0, p->stride - p->width);
    int32_t sum = 0;
    for (int j = 0; j < p->width; ++j)
      sum += row[j];
    p->bias[i] = bias->data.i32[i] - sum * p->quant.input_zero_point;
  }
  return ctx->RequestScratchBufferInArena(ctx, p->stride + 15, &p->scratch);
}

inline int32_t dot(const int8_t *a, const int8_t *b, int blocks) {
  int32_t value;
  asm volatile("ee.zero.accx\n"
               "1: ee.vld.128.ip q0, %[a], 16\n"
               "ee.vld.128.ip q1, %[b], 16\n"
               "ee.vmulas.s8.accx q0, q1\n"
               "addi %[n], %[n], -1\n"
               "bnez %[n], 1b\n"
               "rur.accx_0 %[v]\n"
               : [a] "+r"(a), [b] "+r"(b), [n] "+r"(blocks), [v] "=r"(value)
               : : "memory");
  return value;
}

inline TfLiteStatus invoke(TfLiteContext *ctx, TfLiteNode *node) {
  const auto &p = *static_cast<const Plan *>(node->user_data);
  if (!p.weights) {
    TfLiteNode fallback = *node;
    fallback.user_data = p.native;
    return tflite::Register_CONV_2D().invoke(ctx, &fallback);
  }
  auto *src = tflite::micro::GetEvalInput(ctx, node, 0)->data.int8;
  auto *dst = tflite::micro::GetEvalOutput(ctx, node, 0)->data.int8;
  auto addr = reinterpret_cast<uintptr_t>(ctx->GetScratchBuffer(ctx, p.scratch));
  auto *input = reinterpret_cast<int8_t *>((addr + 15) & ~uintptr_t(15));
  if (p.step == p.row_bytes)
    std::memcpy(input, src, p.width);
  else
    for (int row = 0; row * p.row_bytes < p.width; ++row)
      std::memcpy(input + row * p.row_bytes, src + row * p.step, p.row_bytes);
  std::memset(input + p.width, 0, p.stride - p.width);
  const auto &q = p.quant;
  for (int i = 0; i < p.channels; ++i) {
    int32_t sum = p.bias[i] + dot(input, p.weights + i * p.stride, p.stride / 16);
    int32_t output = tflite::MultiplyByQuantizedMultiplier(
        sum, q.per_channel_output_multiplier[i], q.per_channel_output_shift[i]);
    dst[i] = std::clamp(output + q.output_zero_point, q.output_activation_min,
                        q.output_activation_max);
  }
  return kTfLiteOk;
}

inline TFLMRegistration registration() {
  auto op = tflite::Register_CONV_2D();
  op.init = init;
  op.prepare = prepare;
  op.invoke = invoke;
  return op;
}
} // namespace pikoo::stream_conv

// SPDX-License-Identifier: Apache-2.0
// ESP-SR 2.5.3 references this inline ESP-DL helper from its prebuilt
// WakeNet object even when AFE WakeNet is off. Retain the upstream helper
// without linking the general-purpose neural network operator registry.
#include "dl_define.hpp"
namespace {
[[gnu::used]] constexpr auto dtype_size = &dl::dtype_sizeof;
}

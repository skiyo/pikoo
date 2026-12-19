// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define PIKOO_PREVIEW_RING_BYTES (8u * 1024u)

static inline bool preview_ring_fits(size_t free_bytes, size_t largest) {
    // Prefer direct DMA over taking the last block needed for audio/TLS.
    return free_bytes >= 48u * 1024u + PIKOO_PREVIEW_RING_BYTES &&
           largest >= 8u * 1024u + PIKOO_PREVIEW_RING_BYTES;
}

#ifdef __cplusplus
extern "C"
#endif
void pikoo_camera_dma(bool staged);

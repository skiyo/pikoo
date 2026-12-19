// SPDX-License-Identifier: Apache-2.0
// The OV5640 JPEG stream can lose bytes when sharing PSRAM DMA with
// Live. Use the driver's SRAM staging path only for preview. Keep the
// image buffers in PSRAM and restore direct DMA for large stills.
#include "freertos/FreeRTOS.h"
#include "cam_hal.h"
#include "ll_cam.h"
#include "preview_dma.h"

void pikoo_camera_dma(bool staged) {
    // Camera worker only, after deinit and before esp_camera_init().
    // The public setter reopens the previous sensor configuration.
    cam_set_psram_mode(!staged);
}

bool __real_ll_cam_dma_sizes(cam_obj_t *cam);

bool __wrap_ll_cam_dma_sizes(cam_obj_t *cam) {
    if (!__real_ll_cam_dma_sizes(cam)) return false;
    if (cam->psram_mode || !cam->jpeg_mode || cam->frame_cnt != 2) return true;

    // esp32-camera 2.2.0 derives descriptor count, copy count and the
    // event queue from these values *after* this hook, before allocation.
    // Never reduce the JPEG capacity or change the ISR's 1 KiB unit.
    if (cam->dma_half_buffer_size != 1024 || cam->dma_node_buffer_size != 1024 ||
        cam->dma_half_buffer_cnt != 16 || cam->dma_buffer_size != 16 * 1024)
        return false;
    cam->dma_buffer_size = PIKOO_PREVIEW_RING_BYTES;
    cam->dma_half_buffer_cnt = cam->dma_buffer_size / cam->dma_half_buffer_size;
    return true;
}

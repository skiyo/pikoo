# Pikoo R6.1 printable enclosure for Audio Board

**English** · [简体中文](README.zh-CN.md) · [Documentation](../../docs/README.md) · [Audio Board controls](../../docs/audio-board.md)

This shell fits the **Waveshare ESP32-S3 Audio Board v1.1** layout with the original black barrel, light ring, speaker, landscape 1.47-inch display (SKU 30499) and OV5640 camera. The design assumes the original speaker bottom cover has been removed. Check your [board, camera module and wiring](../../docs/hardware.md) first. For two round displays, use the [three-part DualEye 1.28 enclosure](../enclosure/README.md).

| Face, lens opening and speaker vents | Display, keycaps and slider location |
|:---:|:---:|
| ![Front render of the Audio Board shell](images/front.png) | ![Rear render of the Audio Board shell](images/rear.png) |

**[Get the original four-color plate](Pikoo-R6.1-NoBrim.3mf)** using **Download raw file** on GitHub. Open it as a project in Bambu Studio to keep the layout, color assignments and support blocker. Check your printer, nozzle, filament mapping and build plate before slicing. The repository does not distribute pre-sliced machine instructions.

> **The short power slider is an optional prototype.** It did not reliably move the board switch on the original build. The plate includes it for reproducibility. You can leave it out and set the board switch to ON before closing the case. Pikoo starts in standby. Hold K1 for one second to start or end a call. Standby still draws power.

After assembly, check the edges of the lens opening and the three keycaps. In standby, use the muted button check before making any call. During an authorized video call the case must let K1 hang up without pressing K2. A short K2 press keeps the local view even when Live skips a duplicate. After hanging up, tap K3 to confirm the saved picture in the album.

## Single-color prints and replacement parts

Import the STLs in millimeters at 100% scale, keeping their supplied orientations. The face artwork is flush with the shell and depends on the color boundaries in the 3MF. Use that project for the face design. STLs contain no support settings.

| Part | Print envelope X × Y × Z (mm) | Identification and orientation |
|---|---|---|
| [01 Front shell](stl/01_front_camera.stl) | 79.70 × 83.50 × 42.51 | Face down, keep the inner lens ring |
| [02 Rear shell](stl/02_rear_screen.stl) | 70.65 × 78.70 × 44.32 | Display side down, keep the perimeter ledge |
| [03 K1](stl/03_k1.stl) | 7.15 × 5.78 × 3.96 | One dot, call |
| [04 K2](stl/04_k2.stl) | 7.15 × 5.78 × 3.96 | Two dots, take a photo during a call |
| [05 K3](stl/05_k3.stl) | 7.15 × 5.78 × 3.96 | Three dots, open the album from standby |
| [06 Short power slider](stl/06_power_slider.stl) | 15.47 × 7.60 × 8.40 | Optional, on its side with the fork opening sideways |

## Slicing and support removal

The original plate used a Bambu Lab P3C, a 0.4 mm nozzle, textured PEI and four PLA colors (white, pink, black and blue). The first layer is 0.20 mm, followed by 0.16 mm layers, four walls, six top and bottom layers and 10% sparse infill. The original slice estimated **277 layers, 93.86 g and 5 h 2 min**. Check the estimate again for your printer and materials.

- The NoBrim plate still needs supports. Enable normal automatic supports for both shells. Check the display window, lens opening and latches. Keep supports out of the key guides and slider fork. Check the small parts for lifting or shifting during the first three layers.
- The diagram shows the original slice before (top) and after (bottom) cleanup. Yellow circles mark where to grip. Blue inside the openings denotes support material. Your colors may differ. With electronics removed, pull identified supports inward. Preserve the display ledge, white inner lens ring and pink outer rim. Stop if the shell flexes.

![Support removal at the display window on the left and lens opening on the right](images/supports.png)

## Assembly checks

1. Test the modules on the bare board. Disconnect USB and the battery before assembly. Facing the display with the ears up, fit the right-hand keys from bottom to top in one-, two-, three-dot order. K3 has different internal travel.
2. Align the three screw holes before securing the board. Keep both ribbons clear of the posts and four latches. If the halves resist closing, check for leftover supports or trapped cables before tightening the screws.
3. Check independent key return, latch engagement, USB access and the lens view. With the board in standby, arm [`button check`](../../docs/usb.md) over USB. Once armed, press and release each key within its 15-second window to check the mapping without dialing. Check the light ring, touch response, microphone openings and speaker vents.
4. This revision preserves the original geometry and its known limitations. Adults should keep small parts out of children’s reach. Check retention and cable clearance on each assembly. Drop resistance, durability and suitability for children to wear have not been certified.

Re-slicing the original 3MF in Bambu Studio 02.09.02.65 reproduced the original 277-layer toolpath byte for byte. The command-line preview flagged `T65535` in the P3C end sequence in both runs. Check the end sequence against your own printer profile before printing.

[File checksums](checksums.sha256) · Run `shasum -a 256 -c checksums.sha256` in this directory to verify the downloaded files.

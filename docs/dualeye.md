# Dual-eye display

**English** | [简体中文](dualeye.zh-CN.md)

This guide covers the DualEye display extension. Its two round panels and rendered eye controls are specific to the DualEye profile. For the Audio Board single panel and its orientation, see [Board profiles](hardware-profiles.md).

Two circular 240 × 240 panels share the C++ renderer in `firmware/plugins/eyes`. ESP and desktop use the same pose and pixel drawing code. Device lifecycle and output level drive expressions; preview-only poses never change Agent state.

The DualEye JSON selects two GC9A01 panels, `display_view: eyes` and `interaction: companion`. The controller drives the panels, the view selects eye rendering, and the preset supplies BOOT and standby behavior. For supported changes to wiring or rotation defaults, start with the board JSON. [Board profiles](hardware-profiles.md)

Run the offline [eye preview](#run-the-preview). It does not capture audio or contact providers. A slow browser receives the latest pose instead of an unbounded frame backlog. Hardware frame rate and transfer time must be measured on the target board.

## Run the preview

```sh
(cd firmware/simulator && npm ci --ignore-scripts)
bash tools/start-dualeye.sh
```

Open `http://127.0.0.1:8793/dualeye`. Use state/expression controls to compare idle, listening, thinking and speaking poses. English is the default UI; use its language control for Chinese. Stop with Ctrl+C or `bash tools/stop-dualeye.sh`. The preview runs locally and uses no microphone, speaker or model key.

## Expressions, gaze and mounting

Session state supplies natural expressions; the body controller independently schedules temporary expressions, blinks and gaze. Expiry restores the current conversation appearance. An explicit single-eye blink overrides automatic binocular blinking; necessary states such as microphone-off retain priority. Directions follow a person facing the screens. Board-level `mounted_pose` reverses horizontal gaze and swaps the commanded blink side for the current wiring/mounting; the common renderer retains logical coordinates.

Both backlights use synchronized 20 kHz PWM from 0 to 100%, saved as a device preference. Zero switches off backlights without ending the conversation. See the [user guide](usage.md) for commands and recovery.

Preview body actions offline using the same C++ controller and renderer:

```sh
bash tools/build-body-host.sh
python tools/body-preview.py --out /tmp/pikoo-body-preview
```

Open the generated `index.html` to compare single-eye blinks, gaze and expiry restoration. The preview does not establish physical mounting direction, brightness, acoustics or hardware latency.

The eyes plugin uses the display wiring and mounting mapping supplied by the board. For pin changes or orientation, start with [Hardware](hardware.md#dualeye-board-and-wiring). Change the shared eyes renderer for expression behavior.

## Change expressions carefully

Keep pose/state mapping separate from provider messages. A decorative expression does not confirm network readiness or a saved tool action. Check both panels, clipping at the circular boundary and transitions at different expression intensities. Use the shared renderer to avoid platform drift.

For hardware, verify brightness, orientation and SPI timing with audio running. Set orientation through USB (`rotate 90` / `rotate 270`) and restart to check persistence. Browser smoothness cannot establish the panel frame rate; collect board timing and heap/queue metrics separately.

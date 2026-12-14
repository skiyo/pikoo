# DualEye 1.28 · BOOT and expressions

**English** | [简体中文](dualeye.zh-CN.md) · [Documentation](README.md)

DualEye shares [onboard memory](context-memory.md), lists and configured services with Audio Board. Use BOOT and eye animations to test conversation. The stock profile has no camera, rear touch display or SD library. Keep a short progress note here. Preserving an entire document requires a board with file support.

Choose the non-touch DualEye board to give Pikoo a face. Ask “Blink left” and match the result to the child's left as they face the screens. The [`eyes` Skill](../firmware/plugins/eyes/SKILL.md) describes expressions, the [body plugin](../firmware/plugins/body/plugin.hpp) exposes the actions and the [display plugin](../firmware/plugins/display/) drives the screens. A printed [enclosure](../hardware/enclosure/README.md) is optional. For photo experiments use [Audio Board](audio-board.md).

Two circular 240 × 240 panels share the C++ renderer in `firmware/plugins/eyes`. ESP and desktop use the same pose and pixel drawing code. Device lifecycle and output level drive expressions; preview-only poses never change Agent state.

The DualEye JSON selects two GC9A01 panels, `display_view: eyes` and `interaction: companion`. The controller drives the panels, the view selects eye rendering, and the preset supplies BOOT and standby behavior. For supported changes to wiring or rotation defaults, start with the board JSON. [Board profiles](hardware-profiles.md)

Run the offline [eye preview](#run-the-preview). It does not capture audio or contact providers. A slow browser receives the latest pose instead of an unbounded frame backlog. Hardware frame rate and transfer time must be measured on the target board.

| Listening | Thinking | Speaking | Muted |
|:---:|:---:|:---:|:---:|
| ![Listening](images/dualeye/listening.png) | ![Thinking](images/dualeye/thinking.png) | ![Speaking](images/dualeye/speaking.png) | ![Muted](images/dualeye/muted.png) |

## DualEye wake and BOOT controls

With valid configuration and an unmuted device, say **“Hi, Pikoo”**. Wake detection runs locally; wait for the greeting before asking a question. Network availability and provider response time affect readiness. The default language is English; `agent.language: "zh-CN"` selects Chinese without changing the wake phrase.

| Control | Effect |
|---|---|
| BOOT short press | Wake from standby; stop an active answer |
| BOOT double press | End the conversation and clear short-term context |
| BOOT hold | Toggle microphone mute |
| RESET | Restart with saved configuration and stored data |
| Spoken interruption | Cancel the current work and queued speech when recognized |
| Farewell | Finish goodbye playback and return to local standby |

Natural-language recognition is probabilistic. Use BOOT or USB `stop`/`end` when an immediate explicit action is needed. Mute clears playback and closes the session. Inactive DualEye sessions close after 60 seconds. Audio Board enters local standby after 30 seconds of quiet. Explicit End clears recent context. Idle standby keeps it in RAM for up to five minutes.

**Try a gesture.** Say “blink left” or “look right” after the greeting. Directions follow the person facing the screen. A blink lasts 350 ms. Expressions and gaze can be timed for up to 10 seconds. The rendered eyes have no camera. If the response looks wrong, compare with the offline preview below.

## Run the preview

```sh
(cd firmware/simulator && npm ci --ignore-scripts)
bash tools/start-dualeye.sh
```

Open `http://127.0.0.1:8793/dualeye`. Use state/expression controls to compare idle, listening, thinking and speaking poses. English is the default UI; use its language control for Chinese. Stop with Ctrl+C or `bash tools/stop-dualeye.sh`. The preview runs locally and uses no microphone, speaker or model key.

## Expressions, gaze and mounting

Session state supplies natural expressions; the body controller independently schedules temporary expressions, blinks and gaze. Expiry restores the current conversation appearance. An explicit single-eye blink overrides automatic binocular blinking; necessary states such as microphone-off retain priority. Directions follow a person facing the screens. Board-level `mounted_pose` reverses horizontal gaze and swaps the commanded blink side for the current wiring/mounting; the common renderer retains logical coordinates.

The two backlights share synchronized 20 kHz PWM. On the device `body_set_display` clamps brightness to 5–100% and saves the preference. Use `display_power` for temporary screen sleep during chat. [Controls and recovery](usage.md)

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


![DualEye state reference](images/dualeye/states.png)

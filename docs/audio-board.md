# Audio Board v1.1 · Controls and status

**English** | [简体中文](audio-board.zh-CN.md) · [Documentation](README.md)

**Long-press K1 for one second to start a call with the camera.** A configured video call sends speech and sampled images to Live. Charges may apply. Point the lens at a safe subject before calling. Hold K1 again to stop. The physical switch can stay ON.

[Wiring](hardware.md) · [R6.1 printable enclosure](../hardware/audio-board-enclosure/README.md) · [First installation](getting-started.md) · [Video and privacy](camera.md) · [Diagnostics](stability.md)

## Start a conversation

Every reset leads to standby. Release all keys. The first K1 hold starts a local view and connects. After the connected tone, speak immediately. After about 1.5 seconds of quiet, Pikoo requests a short hello from Live. Network response time affects when you hear it. Speech has priority. A quiet call ends with a goodbye after about 20 seconds, even when the scene changes. Manual hangup has no goodbye.

## Buttons change with the screen

| State | Hold K1 for 1 s | Tap K2 | Tap K3 |
| --- | --- | --- | --- |
| Standby | Start Live | No action | Open album |
| Dialling | Cancel | No action | No action |
| Video call | Hang up | Save one frame locally | No action |
| Voice only or goodbye | Hang up | No action | No action |
| Album or works | Stop reading if active | No action | Stop reading and exit |

Holding K2 or K3 does nothing. A K3 tap during a call is ignored, even if you release it after hang-up. In the library, wait until the confirmation has been fully visible for 600 ms, then tap K1 to approve the displayed action. The first input on a dim page only wakes it. Hold K1 + K2 together for three seconds to enter [Wi-Fi setup](configuration.md#wifi-setup) from standby or to leave setup. Release all keys after a chord, missed sample or bus error.

The viewfinder, outgoing video and album run at different speeds. A still picture may remain on Live for a few seconds as Pikoo skips duplicates. K2 can still save what you see right now. [How frames are selected](parallel-vision.md#frame-selection)

## If a module is missing

A missing lens, an unconfirmed display or a camera fault prevents image sharing. Voice may continue. K2 cannot add a video track to a voice-only connection. With no SD card, conversation and SQLite memory remain available. With a microphone or playback fault, check [the first disconnect reason](troubleshooting.md). A failed call does not redial.

## Screen, touch and status ring

A red camera means the sender accepted a frame from this view. A separate red microphone shows live input. The ring goes from blue to green on connection. A yellow bar means a save is pending, a check confirms the file and an exclamation means the save could not be confirmed. These indicators and the image are touch-inert. Use `rgb status` and `touch trace` for diagnostics.

## Optional microSD

[Enable and authorize local files](files.md) before the first photo. A tap on K2 saves one JPEG. Tap K3 in standby to browse the four-picture grid and works offline. Only a separately confirmed reading sends a work to Live.

## Battery standby

Ending the call stops capture, releases the view, closes the transport and returns to dark standby. This is software standby with power still connected. The [precompiled ZIP](quick-install.md) omits the wake plugin. When compiled from source with the plugin, this board supports local wake tests only. Preserved wake settings do not start a call. USB maintenance may prevent automatic light sleep. Measure current on battery power.

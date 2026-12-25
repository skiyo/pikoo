# Audio Board v1.1 · Controls and status

**English** | [简体中文](audio-board.zh-CN.md) · [Documentation](README.md)

**Long-press K3 for one second to start a call with the camera.** A configured video call sends speech and sampled images to Live. Charges may apply. Point the lens at a safe subject before calling. Hold K3 again to stop. The physical switch can stay ON.

[Wiring](hardware.md) · [First installation](getting-started.md) · [Video and privacy](camera.md) · [Diagnostics](stability.md)

## Start a conversation

Every reset leads to standby. Release all keys. The first K3 hold starts a local view and connects. After the connected tone, speak immediately. After about 1.5 seconds of quiet, Pikoo requests a short hello from Live. Network response time affects when you hear it. Speech has priority. A quiet call ends with a goodbye after about 20 seconds, even when the scene changes. Manual hangup has no goodbye.

## Buttons change with the screen

| State | Hold K1 | Hold K2 | Hold K3 |
| --- | --- | --- | --- |
| Standby | Browse files when available | No action | Start Live |
| Dialling | No action | No action | Cancel |
| Connected | No action | Toggle lens if available | End call |
| Goodbye | No action | No action | Stop and return to standby |
| Library or reading | Close | No action | Close without dialling |

A hold fires once at one second. Release before the next gesture. Only a fresh short K1 on a lit, stable file confirmation page can approve access, reading or deletion. Taps never start a call. For [Wi-Fi setup](configuration.md#wifi-setup), hold K1 + K2 together for three seconds in standby. Hold K2 one second to leave setup. Release all keys after a chord, missed sample or bus fault.

## If a module is missing

A missing lens, an unconfirmed display or a camera fault prevents image sharing. Voice may continue. K2 cannot add a video track to a voice-only connection. With no SD card, conversation and SQLite memory remain available. With a microphone or playback fault, check [the first disconnect reason](troubleshooting.md). A failed call does not redial.

## Screen, touch and status ring

The ring on the screen turns from blue to a green check on connection. A red camera indicates a submitted frame on the current view. The microphone has a separate red indicator. USB indicates a data host. Touch controls the library, setup and maintenance. The live image and its badges have no tap actions. Use `rgb status` for actual ring feedback and `touch trace` for touch diagnostics.

## Optional microSD

[Enable local files](files.md) and use K1 in standby. Existing photos, their linked memories and documents remain accessible. The Live camera creates no still files. Reading a work uses a separate, confirmed online session with the mic off.

## Battery standby

Ending the call stops capture, releases the view, closes the transport and returns to dark standby. This is software standby with power still connected. On this board the wake plugin is available for explicit local testing only. Preserved wake settings do not start a call. USB maintenance may prevent automatic light sleep. Measure current on battery power.

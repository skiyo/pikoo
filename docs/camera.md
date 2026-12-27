# Live camera · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

**A K1 call can send live images and audio to the configured service and incur charges.** Clear private material from view before starting. There is no separate image approval step during a video call.

## From a question to an answer

1. Point at a simple object and hold K1 one second. During ringback the preview is local.
2. After the connected cue, ask “Which shape is in my hand?” The mic opens before any optional greeting. Keep the subject still for a moment.
3. The red mic indicates live input. The camera symbol turns red after the sender first accepts a frame from this view. Neither indicator proves that the model understood it. Ask for a detail that could not be guessed from the question.
4. Tap K2 to keep a local JPEG. K2 never closes the lens. Hold K1 again to end the call and stop sharing.

## Controls and time limits

Live says goodbye after 20 quiet seconds. Motion and the shutter do not reset this timer. K3 has no effect during the call. Once back in standby, tap it again to [browse the album](files.md).

**Which frame is saved?** The first contact on K2 holds a reference to the latest fully displayed preview. Release before one second to save it. Holding, a second key, a missed sample or a change of call, lens or card cancels the gesture. Seeing another frame before release does not replace your picture. The screen cannot take a photo.

Only an authorized, ready SD card can accept the signed original. Each K2 press holds the frame already on the screen. Release it before pressing again. The camera starts with room for up to four saves and can grow to 12, including the photo being written. With less memory this limit falls. The indicator follows the latest tap. A yellow bar means pending, a check confirms that photo, and an exclamation means the tap failed or the card could not confirm it. When full, the queue refuses a new tap. Hang-up can stop the call immediately while a confirmed write finishes locally. After an uncertain write, check the album on the original card before taking another photo. No automatic retry, Flash copy or independent JPEG upload occurs.

## If something goes wrong

| Observation | Check |
| --- | --- |
| Local picture only | Compare `rtc`, `rtc_permitted`, `rtc_sharing` and changes in `rtc_frames`. The local display can run before the service connects. |
| No video | Check camera, brightness, module detection and the Live configuration. A voice-only call stays voice-only. |
| Video pauses | Speech takes priority. After successful sharing, a load-related pause permits one retry after five healthy seconds. A hang-up cancels recovery. |
| End of call | Check `session trace`. An interrupted session can lack a close receipt. Avoid inferring cost from a local timer. |

## Live 1.2 transport experiment

Video is now compiled into the standard Audio Board image. `--live-video` is an optional explicit build check. The device selects WebRTC for the configured `gpt-live-1.2` model, supported OpenAI Live URL and configured proxy. Other eligible voice setups use the voice path. A failed media connection does not start another paid session. Existing keys, voice and network settings remain unchanged.

The LCD target is 224 × 168 at 15 FPS. At normal load the H.264 sender checks a reduced 128 × 96 view about once a second. It sends the first two eligible views, then checks for changes and refreshes a steady view about every three seconds. Audio has priority. K2 uses the local frame even when a remote sample is skipped. The board does not save the video, submit a separate JPEG request or generate per-frame memories. Normal conversation and explicit memory rules still apply. See [media flow](parallel-vision.md), [test requirements](stability.md) and [data boundaries](../SECURITY.md).

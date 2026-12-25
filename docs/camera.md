# Live camera · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

**A K3 call can send live images and audio to the configured service and incur charges.** Clear private material from view before starting. There is no separate image approval step during a video call.

## From a question to an answer

1. Point at a simple object and hold K3 one second. During ringback the preview is local.
2. After the connected cue, ask “Which shape is in my hand?” The mic opens before any optional greeting. Keep the subject still for a moment.
3. The red mic indicates live input. The camera symbol turns red after the sender first accepts a frame from this view. Neither indicator proves that the model understood it. Ask for a detail that could not be guessed from the question.
4. Hold K2 to close the lens and keep talking. Hold it again to share a fresh view. Hold K3 to stop both.

## Controls and time limits

Live says goodbye after 20 quiet seconds. Frames alone cannot extend the call. There is no shutter, image confirmation or standalone photo request. Touching the picture or green connection check has no effect. K3 in a file page only closes the library. To review earlier photos, hold K1 in standby and use [local files](files.md).

## If something goes wrong

| Observation | Check |
| --- | --- |
| Local picture only | Compare `rtc`, `rtc_permitted`, `rtc_sharing` and changes in `rtc_frames`. The local display can run before the service connects. |
| No video | Check camera, brightness, module detection and the Live configuration. A voice-only call stays voice-only. |
| Video pauses | Audio takes priority. After successful sharing, a load-related suspension permits one retry after five healthy seconds. Manually turning the lens off prevents automatic resumption. |
| End of call | Check `session trace`. An interrupted session can lack a close receipt. Avoid inferring cost from a local timer. |

## Live 1.2 transport experiment

Video is now compiled into the standard Audio Board image. `--live-video` is an optional explicit build check. The device selects WebRTC for the configured `gpt-live-1.2` model, supported OpenAI Live URL and configured proxy. Other eligible voice setups use the voice path. A failed media connection does not start another paid session. Existing keys, voice and network settings remain unchanged.

The LCD target is 224 × 168 at 15 FPS. The H.264 sender normally samples one 128 × 96 frame per second. The board does not save the video, submit a separate JPEG request or generate per-frame memories. Normal conversation and explicit memory rules still apply. See [media flow](parallel-vision.md), [test requirements](stability.md) and [data boundaries](../SECURITY.md).

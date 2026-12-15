# Use Pikoo with your family

**English** | [简体中文](usage.zh-CN.md) · [Documentation](README.md)

Start with a short spoken question on a configured voice board, or use USB below. Online turns can send audio, selected context and search terms to your providers and may be billed. The [memory guide](context-memory.md) explains what can survive a reboot. To keep the exact text of something you create, see [My Works](files.md).

| Activity | First request | How to check it |
|---|---|---|
| Read a word | “Read this word.” | On Audio Board, review the picture together. Tap × to discard or make a fresh physical confirmation to send. |
| Explore expressions | “Blink left.” | On DualEye, watch from the viewer's left. Without a board, see the [expression snapshots](dualeye.md#run-the-preview). |
| Prepare a project | “Add cardboard to the shopping list.” | Read back the exact entry, then remove it when done. Lists are shared. |
| Try a local record | Use the USB steps below. | Find the same ID after a restart. |

An adult can check [service settings](configuration.md) first. Voice needs Wi-Fi and Live. Tasks that call tools need the configured reasoning service.

## Choose your board

Choose [Audio Board](audio-board.md) for K1, K2 and the touch display or [DualEye](dualeye.md) for BOOT and eye expressions. All boards support the USB exercise below. Start with [installation](getting-started.md) if `status` does not show Agent 3.

## Try the local tools

**Goal** — Prove that a record survives a restart without sending anything to a model. Close other serial monitors. Use a unique disposable value and a new terminal command for each step.

```sh
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command status
```

Wait for muted standby. The next line writes one shared test fact. Use a fictional value you can identify later.

```sh
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_save","type":"fact","value":"bench-check-01"}'
```

In `PIKOO_AGENT_MEMORY` look for `"saved":true` and copy the returned `id`, for example `mem_27`. If the receipt is missing, search first to avoid a second write.

```sh
python tools/local-agent-usb.py --port PORT reboot
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_search","query":"bench-check-01"}'
```

Wait for the USB port to return after reboot. Recheck its name with `python -m serial.tools.list_ports`. Verify both ID and value in `entries`. **Replace `YOUR_TEST_ID` only with your own verified ID** before running the next command.

```sh
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_forget","id":"YOUR_TEST_ID"}'
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_search","query":"bench-check-01"}'
```

The ID should be absent. Search ranks approximate matches, so other results are possible. Removing a record also clears recent context. If the ID is missing before deletion, stop and [check storage](troubleshooting.md).

## Lists and preferences

With Wi-Fi, a synced clock and the [LLM service](configuration.md), use `agent ask` in muted standby. Core needs a build with `--wifi`. For speech, also configure Live and unmute.

**Online example.** The LLM receives the request and may charge for it. This can add an item to the shared shopping list. Check the receipt and remove only the test entry.

```sh
python tools/device.py diagnose --port PORT --command 'agent ask Add apples to the shopping list'
```

| Request | What to check |
|---|---|
| “Read my shopping list.” Then “Replace apples with green apples on my shopping list.” | Read again. Replacing needs the exact old entry. |
| “Remember that Lin likes planets.” Then “What does Lin like?” | Name the person in the request. Shared memory has no speaker recognition. |
| “Update Lin's preference to rockets.” | Check the corrected value. If two records match, identify one before changing it. |

## Time, weather and search

Ask “What day is it?” Check [the time zone](configuration.md) if the date is off. For “Will it rain in Shanghai tomorrow?” enable Search. A later “Will it rain the day after tomorrow?” can use the recent city. Otherwise give a city or explicitly save a default. Weather covers today through 14 days ahead.

For “How many moons does Mars have? Find a NASA source.”, check the links in `PIKOO_AGENT_REPLY`. For a long answer, use the [raw serial console](firmware.md). Missing sources, a missing city or an unsynced clock need different remedies in [Troubleshooting](troubleshooting.md).

## Voice and display controls

| Say | Expected behavior on a ready device |
|---|---|
| “A bit louder” / “much quieter” | +3 / −6 dB, subject to the configured ceiling and hardware range |
| “Set volume to half” | 50% corresponds to −25 dB before applying the ceiling |
| “Make the screen brighter” | +10 percentage points within 5–100% |
| “Turn off the screen” | Chat continues. Close the camera first on Audio Board or the screen stays on (`busy`). |
| “Stop talking” / “go to sleep” / “mute microphone” | Interrupt playback / end the session / stop capture including local wake |

The codec range is −50 to 0 dB. Zero is the highest gain. A fresh Audio Board starts at −6 dB and DualEye at −24 dB, limited by `agent.max_volume_db`. Existing saved gains survive upgrades. The scale does not measure acoustic loudness. [Session controls](conversation-lifecycle.md) · [Tool receipts](family-tools.md)

## USB settings and recovery

With other serial monitors closed, inspect a ready voice board or restore brightness. Run `unmute` only when you want capture to resume.

```sh
python tools/body.py --port PORT body_get_state
python tools/body.py --port PORT body_set_display '{"percent":100}'
python tools/device.py diagnose --port PORT --command unmute
```

Check `applied` and `saved`. Screen sleep is separate from brightness. See [plugin switches](hardware-profiles.md), [capability queries](capabilities.md) and [backup and restore](firmware.md).

### Change plugin switches

To test disabling the volume tool on a voice board, save the current settings first. In muted standby, use `off` to disable adjustments without changing gain. Read `PIKOO_EXTENSIONS` after each change.

```sh
python tools/device.py diagnose --port PORT --command 'extension volume off'
python tools/device.py diagnose --port PORT --command status
```

Use `on` to force the plugin on, or `default` to remove its USB override and follow the [startup settings](configuration.md). Run only the line that restores your intended setting. Check the build and dependencies if it stays unavailable.

```sh
python tools/device.py diagnose --port PORT --command 'extension volume default'
python tools/device.py diagnose --port PORT --command 'extension volume on'
```

## Camera

From standby, hold K1 to frame your shot, then press briefly to take it. Try discarding one with ×. To send a different shot, check the background, wait 600 ms after the full picture appears, then make a new press on K1 or tap the check mark. You can also save to a card before sending. [Camera controls](camera.md)

If you are already talking, keep asking questions while the picture is analyzed. Hold K2 to hang up and keep the picture. To stop analysis, briefly press K1 while sending. Closing the camera restarts the 45-second idle timer on an active call. [Voice and camera together](parallel-vision.md)

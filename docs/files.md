# Photos and writing on Audio Board

**English** · [简体中文](files.zh-CN.md) · [Documentation](README.md) · [Camera](camera.md) · [Privacy](../SECURITY.md)

**Anyone holding the card can read its contents.** Use an adult-supervised test card. A signature lets this board detect edits. It offers no confidentiality. You can leave the card out and still use [onboard memory](context-memory.md). The current library interface uses Chinese labels. Physical tests are pending.

## Enable saving once

1. Use [Audio Board v1.1](audio-board.md) with the rear touch module. Insert a working FAT card. Pikoo never formats it. In [USB maintenance](firmware.md), `extension sd on` persists the plugin override. Check `files status` for `mounted=1`.
2. Hold K2 to preview and touch the album icon. Capture stops. Read the disclosure and tap K3 to allow saving or × to cancel. USB `files enable` works in muted standby. Permission is device-wide. `files off` revokes it and keeps existing files.
3. Check `mounted`, `allowed` and `ready` are 1. Browse locally with wake test off. Unmute before requesting online narration. Hold K2 to exit.

## Keep a photograph

Tap the white shutter or K3 to capture. Review the full photo for at least 600 ms. Tap **✓** or press **K3** again to send it for analysis. Vision and Live may both charge. Successful recognition automatically saves a new photo to an authorized card. An existing album photo keeps its original file. If the card is missing, full or unauthorized, [text memory](context-memory.md) can still succeed. On recognition failure the board returns to review without saving or resending.

### Four pictures per page

Tap the album in preview. The newest photos come first. Tap a thumbnail to open, swipe to switch and tap the grid to return. The camera opens preview. The document opens writing. Browsing alone stays offline. Hold K1 to talk or continue an existing call. Switching photos changes the text context. A gold star marks a memory. For missing detail tap the eye, review for 600 ms and tap ✓ or K3 to request analysis. See [camera controls](camera.md) and [voice](parallel-vision.md).

**Back up before deleting.** Tap the bin in single-photo view. Choose the bin for the original, crossed star for the memory or combined icon for both. Check the selection and tap K3 afresh. Tap × to cancel. Deleting only the original detaches the memory. Check both results because either operation can fail independently. Existing backups remain.

## Create and reopen a work

Try “Write a short poem about our paper plane” during a voice session with reasoning enabled. After opt-in, a complete work can be saved automatically. The device expects one title (up to 96 UTF-8 bytes, one line) and a non-empty Markdown body (up to 8,192 UTF-8 bytes, or 8 KiB). The saved document can be longer than the spoken summary. Check the result in the library. USB text tests, incidental answers, transcripts and search results do not produce automatic files.

```mermaid
flowchart TD
    Q["Explicit writing request"] --> V{"Complete and within limits?"}
    V -->|No| E["Report unsaved"]
    V -->|Yes| C{"Authorized card and current job?"}
    C -->|No| E
    C -->|Yes| T["Temp write · sync · close · verify · rename"]
    T --> M["Commit signed metadata last"]
    M -->|Success| B["Browse locally"]
    M -->|Failure| E
    B --> R{"Read selected work aloud?"}
    R -->|K3| A["Verify again · send text in chunks to Live"]
    R -->|Cancel| B
```

Tap the document icon in the grid to open writing. Choose **全部** to find every kind of writing, including poems. The other four filters cover stories, notes, reports and plans. Use left/right to move through entries in descending number order, the check to open and arrows to page through text.

- **Read aloud** uses a potentially billable Live session. Tap Play, verify the title and tap K3. After checking the file again, the board sends this work in chunks with the mic and tools off. Hold K1 to stop and return to your page. Hold K2 or tap × to stop and exit. Sent text cannot be recalled.
- **Delete permanently** removes the selected document. Make a private copy first. Tap Delete, verify the title, then press K3. Tap × to abandon the confirmation. The associated experience remains until separately forgotten.

## Move the card to a computer

Wait for saves to finish. Use `extension sd off` and wait for both `sd_busy` and `sd_mounted` to clear before removal. After insertion use `extension sd on`. There is no card-detect pin. Access checks the mount and retries status or mounting after 250 ms, 1 s and 3 s. A lost generation invalidates confirmations. Failed writes are never replayed. Rapid live swaps can evade detection.

```text
PIKOO/
  PHOTOS/00000001.JPG
  WORKS/00000002.MD
  STORIES/
  NOTES/
  REPORTS/
  PLANS/
  META/00000001.SIG
  META/00000002.SIG
```

The [file service](../firmware/core/pikoo_files.cpp) chooses a folder after creation. The Agent accepts open-ended goals. Keep the directory tree and signatures intact. Edit copies on your computer. Files from another device, renamed files and altered content may fail verification.

**Trouble saving?** Check `free` and `operation` in `files status`. A full, read-only, damaged or removed card can leave a temporary or unsigned file. It cannot become a verified work on its own. No copy is redirected to Flash. Preserve the card, remount safely and inspect the library before retrying. Shorten an overlong work and request a complete new version. [Diagnostics](troubleshooting.md) · [Storage](storage.md)

`files status` reports `metadata_names` for META, including damaged and temporary entries. `near_limit` warns at about 90%. At 65,536 names new saves stop. Existing entries remain readable in bounded windows. Back up the entire PIKOO directory including META on a computer before switching cards. `index_io` means enumeration failed. Try browsing again before concluding the album is empty.

A `.TMP` file can contain plaintext. Back up the original card, enter muted standby and check consent for this card. Use `files inspect` for read-only counts. If a computer shows matching staged content and a local sidecar, `files finish ID` can complete the write. Use the one to eight decimal digits from the filename. The device verifies both signatures and refuses overwrites. Preserve unsigned files for manual inspection. Pikoo never automatically adopts or deletes them.

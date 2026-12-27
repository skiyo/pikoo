# Photos and writing on Audio Board

**English** · [简体中文](files.zh-CN.md) · [Documentation](README.md) · [Camera](camera.md) · [Privacy](../SECURITY.md)

**Anyone holding the card can read its contents.** Use an adult-supervised test card. A signature lets this board detect edits. It offers no confidentiality. You can leave the card out and still use [onboard memory](context-memory.md). The current library interface uses Chinese labels. Physical tests are pending.

The album contains files saved on the card. Repeated views can be skipped in a call and a K2 photo can still be saved. Conversely, a picture shared with Live does not appear in the album unless you save it. Look for the save check mark before relying on a copy.

## Enable saving once

1. Use [Audio Board v1.1](audio-board.md) with the rear touch module. Insert a working FAT card. Pikoo never formats it. In [USB maintenance](firmware.md), `extension sd on` persists the plugin override. Check `files status` for `mounted=1`.
2. Tap K3 in standby. Read the disclosure. After the page is fully visible for 600 ms, tap K1 to allow saving or × to cancel. USB `files enable` works in muted standby. Permission is device-wide. `files off` revokes it and keeps existing files.
3. Check `mounted`, `allowed` and `ready` are 1. Unmute before online narration. Tap K3 to exit without dialling.

## Browse existing photographs

During a [video call](camera.md) tap K2 to save a frame. You can tap again while the card is writing. As the card falls behind the camera can hold up to 12 outstanding saves, depending on available memory. If the queue is full, it rejects the new shot without changing the ones already accepted. After hang-up, tap K3 to browse locally. This never uploads a file.

### Four pictures per page

The grid opens first. Tap a thumbnail to open it, swipe to switch and tap the grid to go back. Use the works icon for documents. A star marks a verified link to an experience or an older photo memory. It says nothing about the exact content of a K2 photo. Changing cards invalidates all previous selections.

**Back up before deleting.** Tap the bin and check the target. For a K2 photo, delete the original or unlink just this photo. Both leave the shared activity and its other photos alone. Forget the whole activity through memory management to unlink all its photos while retaining the originals. Legacy single-photo memories still offer separate or combined deletion. Wait for a fully lit confirmation page for 600 ms and tap K1 again. Tap × to cancel. Check both outcomes if the card or database reports an error.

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
    R -->|K1| A["Verify again · send text in chunks to Live"]
    R -->|Cancel| B
```

Tap the document icon in the grid to open writing. Choose **全部** to find every kind of writing, including poems. The other four filters cover stories, notes, reports and plans. Use left/right to move through entries in descending number order, the check to open and arrows to page through text.

- **Read aloud** uses a potentially billable Live connection. Tap Play, verify the title and tap K1. Only the selected text is sent in chunks. The mic stays closed. Hold K1 to stop or tap K3 to stop and exit.
- **Deletion is permanent.** Make a private copy first. Tap Delete, verify the title and tap K1. Related memories remain.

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

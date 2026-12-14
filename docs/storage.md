# Shared activities and local files

[简体中文](storage.zh-CN.md) · [Documentation](README.md) · [Privacy](../SECURITY.md)

**Development branch awaiting hardware acceptance.** RAM holds recent speech fragments. Onboard Flash holds compact memories. An optional SD card holds reviewed photos and complete documents. Chat, explicit memory and continuity work independently of the card.

## One record per shared activity

A stable ID ties together a short goal in natural language, title, verified highlights, progress, state, search terms and revision. There is no task taxonomy. A child can invent a new activity without adding a tool or changing code.

For example, two attempts at “arranging seats for shadows” might be called Sycamore and Ginkgo. Sycamore uses a semicircle of pebbles, while Ginkgo uses a triangle of twigs. Continuing Sycamore updates just that record. In an active conversation, “continue” favors the current activity. When no single record fits, ask for a clue. A shared goal alone cannot merge unrelated activities.

The device checks playback before updating progress. It can request up to two short summaries per connected Live session, each with up to 4 KiB of already played text. It never starts networking for consolidation. A bare non-personal topic label requires two sessions before recall. Ordinary greetings, weather and one-off questions are filtered. These checks use language heuristics and can miss context. Use `memory auto off` to opt out. Explicit facts, lists and the [developer profile](configuration.md) remain separate. See [working memory and authorization](context-memory.md).

## Audio Board files

1. Insert a FAT card. Use `extension sd on` and wait for the mount. Press K1 in standby for the library. Read the disclosure and press K1 to enable saving. Administrators can also use `files enable` or `files off` in muted standby. **Anyone holding the card can read the files.**
2. Hold K1 for preview, then press K1 for capture. Review the full frame, wait 600 ms and use a new gesture on the save icon to keep the JPEG. K1 or the green check separately confirms analysis. Either operation works independently. A missing card disables saving. An unreliable display blocks both.
3. Explicit requests for finished text, including a poem or letter, can save a titled UTF-8 Markdown document. Only after validation does the file service select a directory. Any other manuscript goes in WORKS. The reasoning service must return a complete document with at most 8192 bytes of body text. Incomplete work, raw tool results and chat are excluded. The device requires a successful save receipt. No file is redirected to Flash.
4. Open photos by newest number, browse all documents together or filter by folder. Use arrows, then the check to open. Paging is local. Select play or delete and confirm that file with K1. Reading rechecks the file and sends only its text in chunks to an isolated Live session without microphone input, task tools or family context. K2 stops further reading. Sent bytes cannot be recalled.
5. Use `extension sd off` and wait for both `sd_busy` and `sd_mounted` to become false before removal. Mount again after insertion. The firmware never formats a card. Without a card-detect line, status polling and mount generations cannot guarantee detection of every rapid swap.

Under `PIKOO/`, eight-digit filenames use `PHOTOS/*.JPG` or Markdown in `STORIES`, `NOTES`, `REPORTS`, `PLANS` and `WORKS`. The device verifies HMAC-SHA256 metadata in `META/*.SIG` and checks content before opening. Temporary writes are synced, closed, reread and renamed. Signatures publish last. Interrupted writes may leave temporary or unsigned files on the card. Forgetting an activity and deleting a file are independent operations.

## USB and Flash

In muted standby, use `python tools/device.py diagnose --port PORT --command "memory status"`. Keep all titles, searches and record contents private.

| Commands | Purpose |
|---|---|
| `memory status`, `memory check` | Used page bytes, budget, counts, summary status and read-only SQLite quick check |
| `memory list 0`, `memory episodes 5`, `memory tasks 5` | Explicit records, detailed notes or a short index, five at a time by offset |
| `memory search Moon`, `memory forget ep_7` | Find related data or immediately remove a verified ID |
| `memory auto on`, `memory auto off` | Persistent automatic memory preference |
| `files status`, `files list 0`, `files list photos 0` | Card capacity, readiness, consent, last result and library index |

The 2 MiB `agent_memory` partition spans [0xA70000, 0xC70000). Its 384 × 4096 byte database budget reserves room for FatFS, safe wear levelling and rollback journals. SQLite uses one connection, a dedicated queue, PERSIST, FULL and a 32 KiB cache. Journal space may limit large replacements. At 80% usage, idle work shortens older completed notes. At 90%, pause new automatic entries and reclaim temporary labels and older completed entries in batches. Explicit, pinned and unfinished records are protected.

## Migration and recovery

**Use only the preflight until physical power-loss tests pass.** This command checks the local build. It does not inspect a live device.

```sh
python tools/device.py migrate-layout --port PORT --board waveshare-audio-v1.1 --build firmware/build-audio --backup /absolute/private/layout1 --dry-run
```

For an approved migration after acceptance, remove `--dry-run`. The tool checks the running board, exports the v2 household data, verifies 16 MiB capacity, makes and verifies a private full image, checks the exact old layout and erased new range, and writes and verifies only the application and partition table. Back up outside Git. A failed partition-table write requires full recovery. SQLite initialization can retry an interrupted import. First boot verifies imported rows, counts, lists and receipts within a transaction. Legacy history is ignored. After successful migration, the old slots stay read-only. A damaged store falls back to session-only chat without replaying stale records. Verify `memory check` and compare counts.

```sh
python tools/local-agent-usb.py --port PORT export /absolute/private/family.pikoo3
python tools/local-agent-usb.py --port PORT export /absolute/private/family-v2.json --legacy
```

Native backups are chunked, SHA-256 checked and private plaintext. They exclude credentials, SD files, developer settings and ordinary transcripts. Full Flash images may contain all secrets and old dialogue. Back up the current destination before running `python tools/local-agent-usb.py --port PORT restore /absolute/private/family.pikoo3`, which replaces a working database and reboots. Use `import` for v2 only. Lossless Memory 2.0 export refuses unsupported open-ended notes or data exceeding 128 facts, 32 episodes or 48 KiB. For a failed mount, preserve the device image. [Full rollback](firmware.md) loses subsequent changes and can revive deleted content.

## Release checks

Run `bash tools/test-storage.sh` with C++17, cJSON, SQLite 3.38+ and OpenSSL development headers. Tests use fictional records, a temporary filesystem and host SQLite. They exercise unrelated activities, both reasoning protocols, capacity pressure, at least 2,048 records, 100 revisions, 100 interrupted transactions and 1,000 file round trips.

Hardware acceptance separately covers three boards, migration, 100 physical power interruptions, full, missing, swapped, damaged or read-only cards, absent displays and cameras, zero unauthorized uploads, progress after reboot, concurrent audio gaps, memory usage and [72 hours in standby](stability.md). Record board, commit, counts and failures without household content.

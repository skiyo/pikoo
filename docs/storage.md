# Shared activities and local files

[简体中文](storage.zh-CN.md) · [Documentation](README.md) · [Privacy](../SECURITY.md)

**Hardware acceptance pending.** RAM holds recent speech fragments, Flash keeps compact memory, optional SD holds existing photographs and documents. Video frames are transient.

**What stays out of the database.** The latest comparison tiles and PCMU queue exist only in RAM. Usage snapshots are volatile too. Repeated live views consume no photo storage. Only an authorized K2 save adds a JPEG to the card. See [how a photo can link to an activity](files.md).

## One record per shared activity

A stable ID ties together a short goal in natural language, title, verified highlights, progress, state, search terms and revision. There is no task taxonomy. A child can invent a new activity without adding a tool or changing code.

For example, two attempts at “arranging seats for shadows” might be called Sycamore and Ginkgo. Sycamore uses a semicircle of pebbles, while Ginkgo uses a triangle of twigs. Continuing Sycamore updates just that record. In an active conversation, “continue” favors the current activity. When no single record fits, ask for a clue. A shared goal alone cannot merge unrelated activities.

The device checks playback before updating progress. It can request up to two short summaries per connected Live session, each with up to 4 KiB of already played text. It never starts networking for consolidation. A bare non-personal topic label requires two sessions before recall. Ordinary greetings, weather and one-off questions are filtered. These checks use language heuristics and can miss context. Use `memory auto off` to opt out. Explicit facts, lists and the [developer profile](configuration.md) remain separate. See [working memory and authorization](context-memory.md).

## Audio Board files

See [Photos and writing](files.md) for mounting, consent, local browsing, library controls and safe removal. The SD worker owns the card and verifies signatures. Memory and files have different lifetimes. A lost card leaves the SQLite database usable, and forgetting a note leaves the document on the card.

## USB and Flash

```mermaid
flowchart LR
    A["Agent Core"] --> R["SRAM · runtime and DMA"]
    A --> P["PSRAM · working data and buffers"]
    A --> Q["Storage queue"] --> D["Flash · agent_memory · SQLite"]
    A --> C["Flash · agent_secret · configuration"]
    O["Flash · agent_data"] -.->|First import| D
    A --> W["Independent file queue"] --> F["SD · JPEG and Markdown"]
```

SRAM serves real-time tasks and DMA. Large buffers and JSON allocations can use the 8 MiB octal PSRAM. Both lose contents at reset. The [partition table](../firmware/partitions.csv) leaves the following ranges on 16 MiB boards. End addresses are exclusive.

| Region | Start | End | Capacity | Use |
|---|---|---|---|---|
| System | `0x000000` | `0x020000` | 128 KiB | Boot, table, system NVS, PHY and gaps |
| `factory` | `0x020000` | `0x620000` | 6 MiB | Application |
| `model` | `0x620000` | `0xA20000` | 4 MiB | Reserved model space |
| `agent_secret` | `0xA20000` | `0xA30000` | 64 KiB | Private configuration |
| `agent_data` | `0xA30000` | `0xA70000` | 256 KiB | Legacy import source |
| `agent_memory` | `0xA70000` | `0xC70000` | 2 MiB | SQLite on FatFS |
| Free | `0xC70000` | `0x1000000` | 3.5625 MiB | Unallocated |

### What a successful save means

The [storage worker](../firmware/platform/esp32/main/flash_memory.cpp) serializes requests on one connection. [Schema v4](../firmware/core/pikoo_store.cpp) separates `memories` and `episodes`, links `topics`, `tags` and `record_tags`, and keeps `items`, `operations` and `metadata`. A transaction commits the changed data and receipt together. An error must reach the caller. A spoken promise alone does not demonstrate a successful write.

**Upgrade on the existing layout.** First boot checks v3, creates `episode_photos` and validates the new schema in a single transaction. The NVS marker follows the commit. Interrupted upgrades can retry. If space runs out and v3 is intact, it can serve read-only queries and exports. Inspect `schema`, `read_only` and `photo_links` in `memory status`. Preserve the media on failure. Do not format it.

Each link stores `photo_uid`, `episode_id`, `file_id`, `file_seal` and `captured_at`. One activity can have many photos. Each photo can belong to at most one activity. Updating progress preserves the ID. Forgetting, clearing or evicting an activity removes its links in the same transaction and keeps the originals on SD. The waiting queue holds metadata for at most 32 photos. Card changes, revoked consent and restore invalidate earlier requests.

`page_size=4096` × `max_page_count=384` gives 1.5 MiB. `cache_size=-32` targets 32 KiB. `journal_mode=PERSIST` reuses the rollback journal, `synchronous=FULL` requests durable synchronization. FatFS uses safe wear levelling. Leave space for filesystem overhead and the journal. A large restore can fail before the page budget is full.

Session [queues work and consumes receipts](../firmware/core/memory/async.inc) without waiting for an SQLite semaphore. Foreground queries and explicit changes take priority over automatic work. A lost write acknowledgement can be checked against a new operation ID and the expected database header. If that check fails, inspect the record before retrying. A read error does not establish that a memory is absent.

The SQLite worker coalesces automatic activity drafts in a RAM-only temporary table. Automatic drafts accept up to 32 entries within a 128 KiB content budget. The current conversation can retrieve drafts. An idle turn flushes one. Live frames never enter the draft table or the SD library. Existing photo IDs and file signatures survive the upgrade.

In `storage stats`, `drafts_waiting` indicates any automatic drafts. `drain_error` reports 0 for success, 1 for lock contention, 2 for capacity, 3 for rejection and 4 for an uncertain outcome. Only lock contention schedules retries, after 250, 1,000 and 3,000 ms at the next safe idle window. `retry_ms` is the remaining wait and `drain_retries` counts scheduled retries. Use changes in `worker_progress` to track the storage worker. A counter increment alone cannot confirm that a particular record was saved. Import and restore allow 75 seconds for the final receipt. For unknown outcomes, let the device finish, reconnect, run `memory check --deep` and verify counts with `memory status` before considering another write.

A disposable search index has a 256 KiB budget. Oversized datasets use SQLite ranking. Opening the database uses a lightweight check. The maintenance commands and native export validate records and relationships against the backup rules. The SD worker maintains a bounded directory index for each mount and writes and verifies 4 KiB blocks. During deletion a signed metadata file moves to a temporary `.DEL` name so a remount can reconcile an interrupted unlink. Opening, reading aloud and deletion still require signature verification.

At 80% idle maintenance shortens up to eight eligible summaries at a time. At 90% it can remove up to twelve eligible completed notes, favoring empty progress or entries older than 30 days. Automatic additions are restricted under pressure. Explicit records, pinned notes and unfinished activities remain protected. Use `memory status` for bytes and counts and `memory check` for a read-only integrity check. The result depends on content size.

## Migration and recovery

**Use only the preflight until physical power-loss tests pass.** This command checks the local build. It does not inspect a live device.

```sh
python tools/device.py migrate-layout --port PORT --board waveshare-audio-v1.1 --build firmware/build-audio --backup /absolute/private/layout1 --dry-run
```

For an approved migration after acceptance, remove `--dry-run`. The tool checks the running board, exports the v2 household data, verifies 16 MiB capacity, makes and verifies a private full image, checks the exact old layout and erased new range, and writes and verifies only the application and partition table. Back up outside Git. A failed partition-table write requires full recovery. SQLite initialization can retry an interrupted import. First boot verifies imported rows, counts, lists and receipts within a transaction. Legacy history is ignored. After successful migration, the old slots stay read-only. A damaged store falls back to session-only chat without replaying stale records. Verify `memory check` and compare counts.

```mermaid
flowchart TD
    A["Local preflight"] --> G{"Spare board passed acceptance?"}
    G -->|No| H["Stop before writes"]
    G -->|Yes| B["Verify old layout, export, backup and erased range"]
    B -->|Mismatch| H
    B -->|OK| C["Write and verify app and table"]
    C --> D["First boot · import without history"]
    D -->|Interrupted| D
    D --> E["Verify rows · commit · mark complete"]
    E --> F["SQLite only"]
    F -->|Cannot open| S["Session only · preserve data"]
```

**Backups contain private data.** Use new files outside Git. The native format starts with `PIKOO4-SHA256` and a `PIKOO4` payload. The checksum detects damage. Anyone with access can read the contents. Exporting enters muted maintenance and clears temporary context.

```sh
python tools/local-agent-usb.py --port PORT export /absolute/private/family.pikoo4
python tools/local-agent-usb.py --port PORT export /absolute/private/family-v3.pikoo3 --v3
python tools/local-agent-usb.py --port PORT export /absolute/private/family-v2.json --legacy
```

Native backups are chunked, SHA-256 checked and private plaintext. They exclude credentials, SD files, developer settings and ordinary transcripts. Full Flash images may contain all secrets and old dialogue. Back up the current destination before running `python tools/local-agent-usb.py --port PORT restore /absolute/private/family.pikoo4`, which replaces a working database and reboots. Use `import` for v2 only. Lossless Memory 2.0 export refuses unsupported open-ended notes or data exceeding 128 facts, 32 episodes or 48 KiB. For a failed mount, preserve the device image. [Full rollback](firmware.md) loses subsequent changes and can revive deleted content.

**Rollback.** The new firmware accepts validated `PIKOO3` and `PIKOO4` backups. Older firmware cannot open v4 directly. Both `export --v3` and `export --legacy` refuse conversion when links exist. With no links the former preserves native v3 rows. The latter also checks v2 sizes and types. Choose a v4-compatible image first. Save the current data and verify the recovery path before restoring an entire Flash image. Copy the card separately, including `META`.

## Release checks

Run `bash tools/test-storage.sh` with C++17, cJSON, SQLite 3.38+ and OpenSSL development headers. Tests use fictional records, a temporary filesystem and host SQLite. They exercise unrelated activities, both reasoning protocols, capacity pressure, at least 2,048 records, 100 revisions, 100 interrupted transactions and 1,000 file round trips.

Hardware acceptance separately covers three boards, migration, 100 physical power interruptions, full, missing, swapped, damaged or read-only cards, absent displays and cameras, zero unauthorized uploads, progress after reboot, concurrent audio gaps, memory usage and [72 hours in standby](stability.md). Record board, commit, counts and failures without household content.

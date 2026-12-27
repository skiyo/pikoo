# Context, lists and shared memory

**English** | [简体中文](context-memory.zh-CN.md) · [Documentation](README.md)

## Pick up a shared activity

The child names two planes **Swift** and **Glider**. Both have the goal “fly straight”. Yesterday you adjusted Swift's left wing. Today “continue Swift” can bring back that step. “Continue” favors the current activity. After a restart, if two notes fit, supply a title or a detail before changing either. A common goal alone cannot safely identify a record.

An activity keeps a stable ID, free-text goal, title, verified highlights, progress, state, keywords and revision. Each confirmed change can advance the same record. A child can invent a new activity without defining a task type.

| Moment | Useful continuity | Boundary |
|---|---|---|
| Compare shadows at noon | Which pebbles marked the shortest shadow and what to measure next | A single factual question can leave no note. |
| Discuss a design | The agreed change to the wings | A rejected suggestion is not a new decision. |
| Write a flight log together | A short outline or next step | Keep the exact text as a separate [work](files.md). |
| “Remember I don't eat spicy food.” | A requested fact, including the negative | “Don't remember this” cancels pending learning. Identify existing records separately. |

### Example · Continue a shared story

The last confirmed event is a rabbit finding a key. If playback stops before the cave opens, the opening cannot be assumed. Ask about the key to continue, request a different plot or ask for a retelling. A summary preserves clues, so wording may change. If the child asks what to do, Pikoo can suggest resuming once per connection, wait for consent and stop after a refusal. Background learning never wakes the device or starts a call.

### What stays on the device

| Data | Location and limit | Lifetime |
|---|---|---|
| [Developer settings](configuration.md) | Private settings, up to 2048 bytes each for role and household profile | USB only. Relevant profile facts take precedence over shared notes |
| Working context | 24 RAM fragments of up to 512 UTF-8 bytes each | Up to five minutes of idle standby. End, mute or reboot clears it |
| Explicit memory | Up to 512 bytes per value | “Remember I don't eat spicy food.” Everyone shares the records. Voice does not authenticate a speaker |
| Automatic episodes | Shared SQLite budget | Recall by goal, title and progress. Bare topic labels require two sessions. |
| Shopping and todo | 32 entries each | Changes leave episodes intact |
| Write receipts | Last 32 tool call IDs | Replaying a write can return `already_applied` |

Facts, notes, lists and receipts share a 1.5 MiB database budget. “Remember this task” pins a verified note. Compaction protects explicit records, pins and unfinished activities. Removing either a pin or its linked note removes both.

### From playback to recall

1. Only addressed turns are candidates. Match transcript timestamps, playback generation and drained samples. Text alone cannot enter follow-up context. On interruption require a timed, complete prefix. Without timestamps, require drain, sufficient duration and a quiet interval. Inconclusive playback can leave gaps.
2. Select short event and progress phrases locally. Skip greetings, photo sessions and likely personal details or credentials. Detection and transcription are fallible. Keep secrets out of speech. Notes can contain short excerpts.
3. **Automatic notes are on by default.** Eligible turns can send up to 4 KiB of played assistant text per request to the configured `llm` while foreground tasks are idle. Limit two extra requests per Live connection. Provider charges may apply. The request omits tools, household settings and general history. Verify extracted fields against the evidence. Offline or invalid responses leave local progress intact. Learning never starts Wi-Fi.
4. The session task checks the request token and content revision before committing. Late jobs cannot undo a deletion, correction, opt-out or disconnect. “Don't remember this” cancels pending extraction and stops further automatic notes for this conversation. Delete existing notes separately.
5. Connections start without transcript replay. Follow-ups may include up to four recent RAM fragments. Live and reasoning share episode retrieval by time, state, title, characters and keywords. Without a valid clock Pikoo cannot identify yesterday. Live alone supports local progress and continuation. Configure reasoning for voice tool writes.

### Inspect and delete

Enter [muted standby](firmware.md) first. These local USB commands work offline. Share only redacted status. Lists, search results and exports contain private data.

`python tools/device.py diagnose --port PORT --command "memory status"`

| Command | Result |
|---|---|
| `memory status` | Bytes, counts, auto setting, busy state and request/error counters since boot |
| `memory list` or `memory list 5` | Five explicit records starting at the supplied offset |
| `memory tasks 0` | Recent goals, titles, state and progress |
| `memory episodes` | Episode details and revisions |
| `memory search Moon` | Search records and episodes |
| `memory forget ep_7` or `memory forget mem_3` | Immediately delete the verified ID. Check and back up first |
| `memory auto off` or `memory auto on` | Persist the automatic notes and extra requests setting. Keep existing records |
| `memory check` | Read-only database check |

For a scoped clear, specify a literal goal or title and repeat the same target in an independent confirmation within 30 seconds. Only exact matches and their pins are removed. Inspect the affected IDs before clearing. Names must be unambiguous for individual actions.

[Memory policy](../firmware/core/memory/SKILL.md) · [Extractor](../firmware/core/memory/manager.inc) · [Data flow](../SECURITY.md)

### What happens to earlier photos?

An older episode may contain `photo_uid`, `file_id`, `file_seal`, `description` and `captured_at`. Existing summaries are searchable. The [album](files.md) verifies the selected file number and signature. SQLite holds no JPEG.

**One activity, several pictures.** If a child explicitly resumes a known castle project, two K2 photos can point to the same activity. The input task freezes a confirmed target at key-down. Only a verified file and an existing ordinary activity can be linked. After an interruption, a change of topic or a tie between two castles, new pictures stay on the card alone. Resuming later cannot attach them retroactively.

A picture never forces a checkpoint, an image analysis or another summary request. With automatic memory disabled, an authorized card can still store pictures. Pending links can be lost on power failure. When asked about unanalysed photos, describe only the associated activity. Never guess a visual detail from a title.

[Live video](camera.md) does not automatically save a picture or make an episode for each frame. Spoken discussion still follows the ordinary memory rules. Ask explicitly to remember a conclusion. An unavailable detail should remain unknown.

For “Do you remember the red plane?”, distinguish three sources. Live can see a recent sampled view during a call. A saved JPEG is available in the offline album. A short activity note can survive a reboot even if the card is absent. Repeating a view, refreshing a frame or reading a duration receipt never creates a new note. [File and note controls](files.md)

## Write and retrieve a record

```mermaid
flowchart TD
    U["Latest request"] --> Q{"Read, write or forget?"}
    Q -->|Read| S["Select relevant, permitted records"] --> R["Recall or clarify"]
    Q -->|Write| A["Check content, target and authorization"]
    Q -->|Forget| F["Verify ID or confirm exact scope"] --> B["Invalidate stale jobs"]
    B --> T["SQLite transaction"]
    A --> T
    P["Confirmed playback"] --> L["Filter and capture progress"] --> V{"Still current?"}
    L -.-> E["Optional background summary"] --> V
    V -->|Yes| T
    V -->|No| X["Discard"]
    T --> C["Return commit result or report failure"]
```

**Before changing real data**, back it up privately. A read-only question grants no write permission. Name the exact fact or title when correcting or deleting. A mismatched ID, unrelated text or a negative request should stop the action. For bulk clearing, only the next independent delegation on the same connection can confirm the identical target within 30 seconds. The developer profile takes precedence and voice cannot edit it.

In [muted USB standby](firmware.md) use the following examples on test data. The first command writes a preference. Use the returned ID for later changes. [Full cleanup exercise](usage.md#try-the-local-tools)

```text
agent memory {"tool":"memory_save","type":"preference","subject":"Lin","key":"favorite_fruit","value":"apples","tags":["fruit","苹果"]}
agent memory {"tool":"memory_search","query":"苹果"}
agent memory {"tool":"memory_list","type":"preference","offset":0}
```

- The six types are `profile`, `preference`, `relationship`, `fact`, `experience` and `instruction`. Even stored instructions are reference data. No record authenticates a speaker or authorizes an action.
- `subject` and `key` allow 96 bytes each. Up to eight tags of 64 bytes each are accepted. A stable `mem_…` ID identifies a record. Sequence advances on changes. Timestamps can be null before clock sync.
- Search uses text, tags, short adjacent Chinese character sequences and English words. Use specific terms, then check the subject and ID. Browse in pages of five by increasing `offset`. Corrections, deletions and clears discard recent RAM context to prevent stale answers.
- For relevant personal questions the Agent can include matching records in the LLM request. If neither the conversation nor the private settings supply a city, weather can use a saved `profile` with `key` set to `default_city`. Ask before saving a default. [Privacy](../SECURITY.md)

## Board acceptance checklist

Use the integrated development branch and fictional data on a test device. Record firmware commit, board and redacted counters. Check continuity **before** entering USB maintenance, since mute clears working context.

| Exercise | Pass condition |
|---|---|
| Resume Swift after standby, explicit End and reboot | Committed progress survives. Glider stays unchanged. No new call from learning. |
| Interrupt before a key step | No unheard step in `memory episodes`. Compare with actual sound. |
| Alternate ten activities including stories. Decline an invitation. | Relevant titles and revisions. Ask on ambiguity. No repeat invitation. |
| Change a list, erase one note, disconnect during extraction | Other records survive. A late result cannot restore the deletion. |
| Opt out, try a conflicting fact and export | No new automatic records. Private settings unchanged. No transcript in the family backup. |

Check voice on both voice boards and local USB operations on all three. See [acceptance](stability.md) and [host tests](../firmware/tests/memory_cases.inc).

## Storage and recovery

Layout 2 uses `agent_memory`. The two legacy `agent_data` slots are read only for migration. Legacy transcripts are ignored. Chat can continue with persistent tools disabled when the store is unavailable. For migration, backup, compatibility and rollback, see [Shared activities and local files](storage.md).

# Context, lists and shared memory

**English** | [简体中文](context-memory.zh-CN.md) · [Documentation](README.md)

## Pick up a shared activity

A child might name an invention and later ask how far they got. Pikoo looks for a matching goal, title, verified step or associated term. Ask for a clue if several records fit. Each activity has its own ID and revisions without a fixed taxonomy. See [Shared activities and local files](storage.md) for an example of two activities that share one goal.

### Example · Continue a shared story

Suppose the rabbit found a key at Moon Bridge and has yet to open the cave. Once playback is verified, Pikoo can keep a title, characters, key event, last played progress and completion state. “Continue the story” prioritizes unfinished stories. “What happened next to the key?” uses plot details. “Tell a new story” supplies a recent index to avoid repetition. “Tell that one again” permits a retelling. Ask which title if ambiguous. Wording can change because only short notes survive reboot.

“What should we do?” can prompt an invitation to finish a story or game. Offer once per connection at most and wait for consent. “No story today” suppresses further suggestions. Memory never wakes the device, dials or adds stories to greetings.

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

## Write and retrieve a record

```mermaid
flowchart TD
    Q["Latest request"] --> W{"Explicit change?"}
    W -->|Yes| V["Check fields, ID, confirmation and size"]
    V --> B["Write other slot and read back"]
    B -->|Verified| F["Switch current slot and return receipt"]
    B -->|Failed| O["Keep prior snapshot"]
    W -->|Recall| S["Rank matching records"]
    S --> T["Up to five results for reference"]
    T --> I["Use ID for a requested correction or deletion"]
    I --> V
```

In [muted USB standby](firmware.md) use the following examples on test data. The first command writes a preference. Use the returned ID for later changes. [Full cleanup exercise](usage.md#try-the-local-tools)

```text
agent memory {"tool":"memory_save","type":"preference","subject":"Lin","key":"favorite_fruit","value":"apples","tags":["fruit","苹果"]}
agent memory {"tool":"memory_search","query":"苹果"}
agent memory {"tool":"memory_list","type":"preference","offset":0}
```

- The six types are `profile`, `preference`, `relationship`, `fact`, `experience` and `instruction`. Even stored instructions are reference data. No record authenticates a speaker or authorizes an action.
- `subject` and `key` allow 96 bytes each. Up to eight tags of 64 bytes each are accepted. A stable `mem_…` ID identifies a record. Sequence advances on changes. Timestamps can be null before clock sync.
- Search uses text, tags, short adjacent Chinese character sequences and English words. Use specific terms, then check the subject and ID. Browse in pages of five by increasing `offset`. Corrections, deletions and clears discard recent RAM context to prevent stale answers.
- For relevant personal questions the Agent can include matching records in the LLM request. Weather can use a saved `profile` with `key` set to `default_city`. Ask before saving a default. [Privacy](../SECURITY.md)

## Board acceptance checklist

Check dialing and missing peripherals separately on the stability branch before testing this branch. Use a test board, fictional data and a private backup. Record the firmware commit, board, `boot_id`, `session_id` and redacted counters. USB memory commands require mute, which clears working context. Finish spoken follow-ups before using USB to inspect an idle session.

| Exercise | Pass condition |
|---|---|
| Tell a two-part story. Test idle standby, K2 End and reboot separately | No story during greetings. Continuation uses saved progress. Finishing advances the same record's revision |
| Interrupt before a key event in part two and ask how far the story got | No unheard ending. Compare actual speaker output with `memory episodes` |
| Rotate ten stories, search by character, request a new one and then a replay | Novel plots when asked, retelling on request and clarification for ambiguous matches |
| Ask what to play, decline and ask again | At most one invitation per session. Wait for consent |
| Delete a shopping item, forget a story, decline a clear, then separately confirm a clear | Other records survive. Deleted content stays gone after late results and reboot |
| Disconnect the provider and exercise `memory auto off` and `memory auto on` | Foreground chat continues or exits normally. No automatic writes while disabled. No learning-related standby calls or Wi-Fi starts |
| Ask about a name, save an explicit conflicting fact and export | Developer profile unchanged. Export omits settings and ordinary transcripts. Empty `history` |

Check speaker output, heap margin, disconnects and provider request counts on both voice boards. Test USB and storage on minimal Core. [Service fixtures](../tools/test-agent-services.py) and [playback and storage tests](../firmware/tests/memory_cases.inc) do not measure real speakers, speech recognition or live providers.

## Storage and recovery

Layout 2 uses `agent_memory`. The two legacy `agent_data` slots are read only for migration. Legacy transcripts are ignored. Chat can continue with persistent tools disabled when the store is unavailable. For migration, backup, compatibility and rollback, see [Shared activities and local files](storage.md).

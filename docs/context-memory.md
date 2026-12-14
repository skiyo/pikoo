# Context, lists and shared memory

**English** | [简体中文](context-memory.zh-CN.md) · [Documentation](README.md)

## Continue a shared story

Suppose the rabbit found a key at Moon Bridge and has yet to open the cave. Once playback is verified, Pikoo can keep a title, characters, key event, last played progress and completion state. “Continue the story” prioritizes unfinished stories. “What happened next to the key?” uses plot details. “Tell a new story” supplies a recent index to avoid repetition. “Tell that one again” permits a retelling. Ask which title if ambiguous. Wording can change because only short notes survive reboot.

“What should we do?” can prompt an invitation to finish a story or game. Offer once per connection at most and wait for consent. “No story today” suppresses further suggestions. Memory never wakes the device, dials or adds stories to greetings.

### What stays on the device

| Data | Location and limit | Lifetime |
|---|---|---|
| [Developer settings](configuration.md) | Private settings, up to 2048 bytes each for role and household profile | USB only. Relevant profile facts take precedence over shared notes |
| Working context | 24 RAM fragments of up to 512 UTF-8 bytes each | Up to five minutes of idle standby. End, mute or reboot clears it |
| Explicit memory | Up to 128 records of up to 512 bytes each | “Remember I don't eat spicy food.” Everyone shares the records. Voice does not authenticate a speaker |
| Automatic episodes | Up to 32 | Stories, games, lessons, promises, ideas and repeated topics. A first topic stores a short label and count. Retrieval requires two sessions |
| Shopping and todo | 32 entries each | Changes leave episodes intact |
| Write receipts | Last 32 tool call IDs | Replaying a write can return `already_applied` |

Explicit records, episodes, lists and receipts share a **48 KiB** snapshot. Compact and reclaim older completed episodes before unfinished ones. “Remember this story” pins a verified episode using an explicit record. Full storage can reject a write. Automatic eviction preserves explicit memories and pinned episodes. Deleting a pinned episode or its explicit pin removes both in one write.

### From playback to recall

1. Only addressed turns are candidates. Match transcript timestamps, playback generation and drained samples. Text alone cannot enter follow-up context. On interruption require a timed, complete prefix. Without timestamps, require drain, sufficient duration and a quiet interval. Inconclusive playback can leave gaps.
2. Select short event and progress phrases locally. Skip greetings, photo sessions and likely personal details or credentials. Detection and transcription are fallible. Keep secrets out of speech. Notes can contain short excerpts.
3. **Automatic notes are on by default.** Eligible turns can send up to 4 KiB of played assistant text per request to the configured `llm` while foreground tasks are idle. Limit two extra requests per Live connection. Provider charges may apply. The request omits tools, household settings and general history. Verify extracted fields against the evidence. Offline or invalid responses leave local progress intact. Learning never starts Wi-Fi.
4. The session task checks the request token and content revision before committing. Late jobs cannot undo a deletion, correction, opt-out or disconnect. “Don't remember this” cancels pending extraction and stops further automatic notes for this conversation. Delete existing notes separately.
5. Connections start without transcript replay. Follow-ups may include up to four recent RAM fragments. Live and reasoning share episode retrieval by time, state, title, characters and keywords. Without a valid clock Pikoo cannot identify yesterday. Live alone supports local progress and continuation. Configure reasoning for voice tool writes.

### Inspect and delete

Enter [muted standby](firmware.md) first. These local USB commands work offline. Share only redacted status. Lists, search results and exports contain private data.

Try `python tools/device.py diagnose --port PORT --command "memory status"`. The monitor blocks raw `memory export` to avoid printing a complete private backup. Use the file export tool below.

| Command | Result |
|---|---|
| `memory status` | Bytes, counts, auto setting, busy state and request/error counters since boot |
| `memory list` or `memory list 5` | Five explicit records starting at the supplied offset |
| `memory episodes` | Episode details and revisions |
| `memory search Moon` | Search records and episodes |
| `memory forget ep_7` or `memory forget mem_3` | Immediately delete the verified ID. Check and back up first |
| `memory auto off` or `memory auto on` | Persist the automatic notes and extra requests setting. Keep existing records |
| `memory export` | Private snapshot. Use the tool below to save a file |

Try “Which stories do you remember?”, “This story is finished” or “Forget the Moon Bridge story”. To correct or delete an explicit fact, name the original value or ID. Say “Clear all story memories”, then “Confirm clear all story memories” in a separate turn on the same connection within 30 seconds. Clearing all memory includes episodes and requires confirmation of that exact target. Settings and lists are independent.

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

The v2 envelope adds optional `episodes` and `memory_auto`. Keep the original full backup before upgrading. Older `history` is ignored on load and never used for learning. New snapshots and exports have empty history. Old backups and inactive slots may retain prior bytes. Before rollback, save the full export and then a copy containing explicit records, lists and receipts for older firmware. Old firmware writes can lose episodes.

```sh
python tools/local-agent-usb.py --port PORT export /absolute/private/family.json
python tools/local-agent-usb.py --port PORT export /absolute/private/family-v2.json --legacy
```

`agent_data` holds two family snapshot slots in Flash. `agent_secret` holds private configuration, including network and service credentials. Ordinary `nvs` holds preferences and USB overrides. The optional microSD card stores none of these. A reviewed photo stays in RAM.

A new store starts empty. Existing valid **v2** snapshots remain readable. New writes include a generation, byte count and checksum. If the first write lost its selector, only a valid lone A slot consistent with the first write can be recovered. A conflicting selector or corrupt committed data disables persistent tools without rolling back. With valid configuration, `memory_mode=session_only` allows voice chat and clears temporary context on disconnect.

[Back up the full Flash](firmware.md) first. Use `export` while the store is healthy. Only for an unavailable store, an administrator can run `python tools/local-agent-usb.py --port PORT recover /absolute/private/family.json`. This writes the selected v2 snapshot and switches the active slot. Check for previously deleted records before choosing the file. After a success receipt, reboot and verify `memory_mode=persistent`. Keep the backup if recovery fails. Avoid erasing the partition.

[Import](firmware.md) replaces the destination snapshot. Exported data excludes credentials and still contains private content. [Records](../firmware/core/memory.inc) · [Flash storage](../firmware/platform/esp32/main/agent_storage.cpp)

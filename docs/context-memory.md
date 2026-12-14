# Context, lists and shared memory

**English** | [简体中文](context-memory.zh-CN.md) · [Documentation](README.md)

A child asks “Why does it move?” after talking about a rocket. The answer may use **recent context**. “Add cardboard to my shopping list” changes a **list**. “Remember that Lin likes planets” explicitly creates a **record** that can be found and corrected later.

Everyone with access to this board shares its records. Use invented names for experiments. A parent can [check and remove test records over USB](usage.md#try-the-local-tools). Ending the conversation clears recent context but keeps saved memories and lists. [Memory Skill](../firmware/core/memory/SKILL.md) · [Data flow](../SECURITY.md)

| Content | Limit | Lifecycle |
|---|---|---|
| Shopping / to-do | 32 items each | Exact text for edits, explicit confirmation to clear |
| Structured records | 128, each value up to 512 UTF-8 bytes | Persistent. Shared by everyone with access to the device. |
| Recent context | 24 fragments, up to 512 bytes each | Ordinary idle sleep keeps context. Explicit End clears it. |
| List and memory write receipts | Last 32 call IDs combined | Stored with the changes. A replay can return `already_applied`. |

All four share a **48 KiB** serialized snapshot. A large record can fill the snapshot before the record count limit. Temporary gestures and body receipts have a [different lifetime](family-tools.md).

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
- Search uses text, tags, short adjacent Chinese character sequences and English words. Use specific terms, then check the subject and ID. Browse in pages of five by increasing `offset`. Corrections, deletions and clears discard saved recent history to prevent stale answers.
- For relevant personal questions the Agent can include matching records in the LLM request. Weather can use a saved `profile` with `key` set to `default_city`. Ask before saving a default. [Privacy](../SECURITY.md)

## Storage and recovery

`agent_data` holds two family snapshot slots in Flash. `agent_secret` holds private configuration, including network and service credentials. Ordinary `nvs` holds preferences and USB overrides. The optional microSD card stores none of these. A reviewed photo stays in RAM.

A new store starts empty. Existing valid **v2** snapshots remain readable. New writes include a generation, byte count and checksum. If the first write lost its selector, only a valid lone A slot consistent with the first write can be recovered. A conflicting selector or corrupt committed data disables persistent tools without rolling back. With valid configuration, `memory_mode=session_only` allows voice chat and clears temporary context on disconnect.

[Back up the full Flash](firmware.md) first. Use `export` while the store is healthy. Only for an unavailable store, an administrator can run `python tools/local-agent-usb.py --port PORT recover /absolute/private/family.json`. This writes the selected v2 snapshot and switches the active slot. Check for previously deleted records before choosing the file. After a success receipt, reboot and verify `memory_mode=persistent`. Keep the backup if recovery fails. Avoid erasing the partition.

[Import](firmware.md) replaces the destination snapshot. Exported data excludes credentials and still contains private content. [Records](../firmware/core/memory.inc) · [Flash storage](../firmware/platform/esp32/main/agent_storage.cpp)

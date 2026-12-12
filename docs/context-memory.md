# Context and memory

**English** | [简体中文](context-memory.zh-CN.md)

Every profile shares onboard family storage. USB muted standby supports offline explicit memory. Follow the [disposable memory workflow](usage.md#try-the-local-tools) to write, read back and remove an item. Shopping and todo each allow up to 32 items. Explicit memory supports up to 128 items of 512 UTF-8 bytes. Recent context holds up to 24 fragments, and the full snapshot is bounded to 48 KiB.

Hardware JSON and chip driver selection are independent of the data stores below. On the same board, changing the plugin build preserves offline memory in `agent_data` when using the application-only upgrade. USB overrides remain in preferences when `device.json` is replaced. [Configuration precedence](configuration.md#plugin-switch-precedence)

## Distinguish the stores

| Location | Content and lifetime |
|---|---|
| Onboard Flash `agent_data` | Shopping, todo, explicit memory, write receipts and bounded recent context |
| Onboard Flash `agent_secret` | Separately updated Wi-Fi and service configuration and plugin startup settings |
| Onboard Flash `nvs` | Device preferences and USB plugin-switch overrides |
| Audio Board `/sdcard` | microSD mount point. Memory and configuration live in onboard Flash. The Agent currently supplies no card file tools. |

Explicit requests control long-term memory. End clears recent context and ordinary idle sleep retains it. Two-slot commits preserve the previous snapshot on incomplete writes. Data shares one snapshot budget, and excess writes return an error. Family import replaces the snapshot; family export excludes credentials. See [USB maintenance](firmware.md).

## Durable does not mean unlimited recovery

Two slots protect against an incomplete software commit; they are not a replacement for a private backup or a guarantee against all Flash/power faults. Export before importing or destructive clear operations. A full-Flash backup contains credentials as well as data; a family export excludes credentials but remains private. Import replaces rather than merges. See [USB maintenance](firmware.md) for commands and reboot requirements.

Only one shared device store is provided. There is no per-speaker access control, automatic synchronization, conflict resolution across devices or automatic learning from ambient conversation.

## Snapshot v2 and retrieval

The first v1 read gives each text a stable ID, preserving lists, context and receipts. The device writes and reads back the other slot before switching. Keep a pre-upgrade backup for rollback because older firmware cannot read v2. The full snapshot limit can bind before the entry count. New writes fail without evicting long-term records.

Use `memory_save` only on explicit requests. Types are `profile`, `preference`, `relationship`, `fact`, `experience` and `instruction`. Timestamps may be null before sync. Sequence numbers order changes. Retrieval uses adjacent Chinese characters, English terms, tags and structured fields. `memory_search` returns up to five hits. `memory_list` supports type and offset. Target `memory_update` or `memory_forget` by ID. Confirm `memory_clear` explicitly. Corrections and deletions clear saved recent context. Photos stay in RAM during review and vision text supports follow-up in the current conversation. Ask when household attribution is ambiguous.

```text
agent memory {"tool":"memory_search","query":"恐龙"}
agent memory {"tool":"memory_list","type":"profile","offset":0}
```

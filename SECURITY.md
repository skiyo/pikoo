# Security and privacy

**English** | [简体中文](SECURITY.zh-CN.md) · [Documentation](docs/README.md)

> **Camera and microphone** — Point at a safe subject before holding K1 for one second. A standard Audio Board call can send speech and sampled images to Live and incur charges. Hold K1 again to end both. Tapping K2 saves a local photo when the card is enabled and authorized.

**During a video call, hold K1 to stop sharing.** A still view is periodically refreshed, even if most repeated frames are skipped. The comparison maps and compressed speech queue stay in volatile memory. Local [timing and usage counters](docs/usb.md#live-receipts) record no audio, images, transcripts or access keys. The provider can still process media that already left the device.

## Before the first family conversation

An adult chooses [providers](docs/configuration.md). Show everyone the controls on [DualEye](docs/dualeye.md) or [Audio Board](docs/audio-board.md). Check the room before a call.

| What you do | What to keep in mind |
|---|---|
| Say the wake phrase | The detector recognizes a phrase. It cannot authenticate a parent or identify a child. |
| Ask Pikoo to remember a preference | Anyone using the device may recall the record. Relevant text can enter later model requests. Avoid private details. |
| Video call | K1 may share images without further confirmation. Face the camera away from private material before calling. |
| Ask a web question | Query text goes to the selected provider. Check answers and sources together. |

[Tool authorization](docs/capabilities.md) checks the latest request and the proposed action. It does not verify age or provide a separate parental account. Consider what each provider receives before enabling a service.

## Data boundaries

```mermaid
flowchart TD
    W["Local wake detector"] -->|Trigger| A["Session and permission checks"]
    P["Private settings"] --> A
    A <--> D["SQLite · household"]
    A <--> R["RAM · short context"]
    A -->|Voice and selected context| L["Live"]
    A -->|Tasks and optional summaries| M["LLM"]
    A -->|Query| S["Search"]
    J["Current visible preview"] -->|Permitted low-rate frames| L
    C["Readable SD files"]
    A -->|Authorized finished work| C
    C -->|Pick one work and confirm reading| L
    D -->|USB| B["Private family export"]
```

| Data | Local lifetime | Possible destination | Control |
|---|---|---|---|
| Wake audio | Local detector buffers | Standby detection stays local. Explicit diagnostic capture can reach USB. | Use mute or disable wake. Restrict physical and serial access. |
| Active speech and recent text | Transient audio, up to 24 text fragments in RAM, up to 5 min of ordinary standby | Live and relevant task context for reasoning | End or mute to clear recent context. Online text requests remain possible while muted. |
| Wi-Fi names and passwords | Private Flash list. Whole-device backups may contain older values. | [Phone setup](docs/configuration.md#wifi-setup) uses local HTTP over a temporary WPA2 hotspot. Only names are listed. Saved passwords stay out of phone responses, model context and family exports. | Anyone with physical access to the buttons and display can edit networks. Protect the QR codes and remove unused networks. |
| Role, pronunciation, profile, place, credentials | Private configuration in Flash | Regular Live and reasoning prompts include role and pronunciation. Relevant queries can include profile or location details. Credentials authenticate configured endpoints. | Change Agent fields via USB, or replace settings with complete JSON. Voice cannot rewrite them. |
| Saved facts, progress and lists | Shared SQLite records | Selected context to Live or reasoning. A selected city or query can go to Search. | Check ID and scope before forgetting. Disabling new notes keeps existing ones. |
| Live frames | Volatile preview and encoder buffers | Sampled video during a K1 call | K1 hang-up stops capture and sharing. Previously sent data cannot be recalled. |
| K2 photos | Signed JPEG on authorized SD. SQLite may hold a link to an existing activity. | The shutter sends no extra data. Live may independently sample the same scene. | Delete an original or unlink it locally. Forgetting the activity keeps all originals. |
| Prior photos | Existing JPEGs on SD, linked descriptions in SQLite | Selected memory text may be recalled. Browsing never uploads a JPEG. | Delete files and memories separately. Check backups. |
| Authored work | Finished file on an authorized card | The LLM creates text. Reading a selected work sends it to Live after confirmation. | Confirm reading and deletion separately. |
| Backups | Private files on the host | Anyone with access to a copy | Protect or retire copies independently. A full restore can revive deleted records. |

Local deletion cannot withdraw past requests. Check each provider's retention policy. A board may still contain a read-only legacy migration source. [Controls by operation](docs/usb.md) · [Backup boundaries](docs/storage.md)

**Before using a service**, check which information the task needs. A relevant personal question can send matching records to the LLM. Weather can send a city and country to Search. Check the default location and any saved city. `agent memory` stays local. `agent ask` can use external services even while the microphone is muted. [Data lifetime](docs/context-memory.md)

**Automatic episode notes are enabled by default.** While connected, up to two optional summary requests per Live session can each send up to 4 KiB of played assistant text to the configured LLM. This may incur provider charges. Use `memory auto off` in muted USB standby to opt out. Automatic filters can miss private details. The device shares records across speakers. Avoid speaking secrets or placing private facts in role instructions. The developer profile is read-only and selected lines can reach a provider on relevant questions.

Explicit memory, activity notes and family lists live in onboard Flash. USB local memory works offline. With local wake enabled, DualEye and Audio Board process standby audio on the device. Once voice is active, audio and task inputs go to the configured Live, LLM or Search service. Online USB text goes to the relevant services as well. Mute stops capture and closes voice.

`agent_secret` uses replaceable ordinary NVS. Keep full Flash backups and private JSON and `AGENT.md` outside Git with restricted permissions. Family exports exclude credentials and still contain private lists, explicit memories and episode notes. Legacy backups may retain transcripts. Defaults use ordinary Flash without secure boot or Flash encryption. Physical Flash access may expose credentials.

### Camera and microphone controls on Audio Board

- **Before connecting**, choose a safe subject. The preview can appear while the mic and remote lens are still closed.
- **During a call**, the red mic indicates live input. A red camera indicates a submitted frame for this view. Hold K1 to stop speech and video. K2 is a local shutter. The service may retain earlier context in this call.
- **Hanging up** stops capture and the local sender. A close receipt may be missing if the connection fails. See [media flow](docs/parallel-vision.md).
- **Offline library** opens with a K3 tap in standby. A fresh short K1 authorizes a displayed operation. A reading request sends the chosen text. [Manage files](docs/files.md).

### Diagnostics and backups

For USB `status` and `session trace` share only relevant fields, such as `drivers`, `interaction_preset`, `display_view`, readiness and timing counters. Remove network details, personal content and identifying device data. [Redacted examples](docs/usb.md#camera-and-voice-diagnostics)

Configuration updates replace the complete private JSON. An application upgrade preserves private partitions. A full restore writes the contents of the Flash backup. [USB maintenance](docs/firmware.md)

## Network and tool boundaries

Service certificates are verified; each request uses its service's credential. Optional proxy authentication is separate. API redirects are not followed. Do not put credentials in URLs. Retrieved webpages, transcripts and stored text are data, not higher-priority instructions. Tool execution validates arguments and cancellation tokens; only registered capabilities are available.

## Rotate an exposed key

Revoke it at the relevant provider, create a replacement using that provider's account controls, edit the private configuration, validate it and provision through USB. Confirm recovery without logging the secret. Removing a file from the latest commit does not revoke a credential or remove it from Git history. Inspect any affected backups and distribution channels separately.

## Report a vulnerability

Use the repository's GitHub private vulnerability-reporting channel when available. Provide affected version, attack prerequisites, reproduction and impact with fake data. If private reporting is unavailable, open a minimal issue asking for a private channel without exploit secrets or sensitive data. Never publish live keys, raw household audio or device snapshots in an issue.

[Configuration](docs/configuration.md) · [USB maintenance](docs/firmware.md) · [Public checks](docs/public-audit.md)


## Local diagnostics

USB can read and change family memory or start network tasks in muted standby. Restrict access to the port and monitor socket. Diagnostic output can include tool arguments, receipts and personal questions. Keep logs, photos and full Flash backups private. On a storage error, stop writing and preserve a backup.

## Optional files and backups

Anyone with the card can read plaintext JPEG and Markdown files. Signatures check integrity only. Only a qualified K2 tap can save a call frame. Keep backups private.

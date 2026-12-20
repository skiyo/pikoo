# Security and privacy

**English** | [简体中文](SECURITY.zh-CN.md) · [Documentation](docs/README.md)

> **Experimental build privacy notice** — On the Audio Board built with `--live-video`, holding K1 dials and starts the camera. Live receives video once connected. Charges may apply. Hold K3 in standby for the album. See [video controls and test limits](docs/camera.md#live-12-transport-experiment). The regular controls below apply to the default build.

## Before the first family conversation

An adult chooses the providers in [device configuration](docs/configuration.md). Show everyone the microphone controls on [DualEye](docs/dualeye.md) or [Audio Board](docs/audio-board.md). Try a made-up word on a card before using [photo review](docs/camera.md).

| What you do | What to keep in mind |
|---|---|
| Say the wake phrase | The detector recognizes a phrase. It cannot authenticate a parent or identify a child. |
| Ask Pikoo to remember a preference | Anyone using the device may recall the record. Relevant text can enter later model requests. Avoid private details. |
| Review a photo | Anyone holding the device can confirm. Inspect the frame. Hold K2 to discard or tap ✓ or K3 after review to send one image for analysis. |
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
    J["Photo under review"] -->|Confirmed JPEG and question| M
    M -->|Observation text| A
    A -->|Quoted result for narration| L
    J -->|Successful analysis with storage permission| C["Card · readable files"]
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
| Camera image | JPEG in RAM. Successful recognition triggers an automatic save to an authorized card. | Configured `llm` receives one confirmed JPEG and relevant question over HTTPS. | Use `files off` to stop new files. Browsing cannot resubmit an image. |
| Observations | With automatic memory on, screened detail, time and identifiers can enter SQLite and backups. Filters can miss private data. | During calls the selected observation can go to Live and relevant follow-ups to reasoning. | Use `memory auto off` to stop new automatic memories. Hold K1 to hang up. |
| Authored work | Finished file on an authorized card | The LLM creates text. Reading a selected work sends it to Live after confirmation. | Confirm reading and deletion separately. |
| Backups | Private files on the host | Anyone with access to a copy | Protect or retire copies independently. A full restore can revive deleted records. |

Local deletion cannot withdraw past requests. Check each provider's retention policy. A board may still contain a read-only legacy migration source. [Controls by operation](docs/usb.md) · [Backup boundaries](docs/storage.md)

**Before using a service**, check which information the task needs. A relevant personal question can send matching records to the LLM. Weather can send a city and country to Search. Check the default location and any saved city. `agent memory` stays local. `agent ask` can use external services even while the microphone is muted. [Data lifetime](docs/context-memory.md)

**Automatic episode notes are enabled by default.** While connected, up to two optional summary requests per Live session can each send up to 4 KiB of played assistant text to the configured LLM. This may incur provider charges. Use `memory auto off` in muted USB standby to opt out. Automatic filters can miss private details. The device shares records across speakers. Avoid speaking secrets or placing private facts in role instructions. The developer profile is read-only and selected lines can reach a provider on relevant questions.

Explicit memory, activity notes and family lists live in onboard Flash. USB local memory works offline. With local wake enabled, DualEye and Audio Board process standby audio on the device. Once voice is active, audio and task inputs go to the configured Live, LLM or Search service. Online USB text goes to the relevant services as well. Mute stops capture and closes voice.

`agent_secret` uses replaceable ordinary NVS. Keep full Flash backups and private JSON and `AGENT.md` outside Git with restricted permissions. Family exports exclude credentials and still contain private lists, explicit memories and episode notes. Legacy backups may retain transcripts. Defaults use ordinary Flash without secure boot or Flash encryption. Physical Flash access may expose credentials.

### Camera and microphone controls on Audio Board

- **Offline review.** End an existing call. Hold K2, then tap the shutter or K3. Hold K2 again to discard the picture. The review checkmark sends the photo for analysis. It becomes active 600 ms after the entire picture appears. A fresh K3 press has the same effect.
- **While chatting.** The mic may upload audio. Preview and review leave the 20-second farewell timer running. Hold K1 to end voice. Touch × during sending to stop analysis. Sent data cannot be recalled.
- **Standalone analysis.** After confirmation the board may connect to vision and Live in parallel. Live receives synthetic silence until narration drains. Both services may charge. [Compare paths](docs/parallel-vision.md)
- **After analysis.** Star and check indicate memory and file success respectively. Select one or both for removal and confirm with K3. Manage existing backups separately. [Manage files](docs/files.md)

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

Anyone with the card can read plaintext JPEG and Markdown files. Signatures check integrity. Analysis can also save an authorized copy. Browsing is local. Confirming reading sends that document to Live in chunks. Deleting a file leaves its related notes intact. Full Flash backups can contain service credentials, private keys and legacy transcripts. Keep them outside Git. [Shared activities and local files](docs/storage.md)

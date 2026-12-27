# Configuration reference

**English** | [简体中文](configuration.zh-CN.md) · [Documentation](README.md)

**Choose who controls each setting.** Board profiles control built hardware. USB provisioners replace private settings, including the optional [AGENT.md example](../examples/AGENT.example.md). Per-device switches can override startup choices. [Shared memories](context-memory.md) and [SD consent](files.md) have their own controls. Before provisioning, keep a private copy of the complete JSON and Markdown. Network services can become active after reboot.

## Decide what to connect

Start with [offline USB memory](local-agent.md). Configure Wi-Fi and Live to talk. Add an LLM for tool requests and Search for web results. Before a call review the [sharing controls](camera.md).

A board profile enables hardware. A [Skill](../firmware/plugins/README.md) guides the model when that capability is available. Only compiled extensions accept startup switches. The model instructions in `agent.instructions` cannot add a camera or grant upload permission.

Configuration is a complete versioned JSON document, stored privately outside Git and provisioned over USB. Start from [device.example.json](../examples/device.example.json). Example domains and `YOUR_...` strings are placeholders, not operational service settings.

The source-controlled board JSON selects hardware and build defaults. Private `device.json` configures Agent identity, network, services and installed plugins. USB `extension` commands store a separate override on the device.

## Lifecycle

For round-board video, start with the [video configuration](../examples/device.video.example.json) or supply the HTTPS CONNECT proxy when running the setup assistant. A blank proxy at that prompt selects voice only.

Copy the [complete example](../examples/device.example.json) or use `tools/configure.py --init` to create a new private file. Each service update supplies the complete JSON document. Family exports exclude service settings. Wi-Fi credentials, service endpoints and models can all be changed through a USB configuration update.

```sh
python tools/configure.py --config /absolute/private/device.json --dry-run
```

**After validation only.** This replaces the private configuration and reboots. Check the service destinations before enabling network access.

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json
```

The device reboots after writing settings. Validation checks structure and limits. Online tasks also need a working network, device time and services. The smallest offline configuration is:

```json
{"version": 1}
```

Live, LLM and Search each use a configured URL, model and credential. Omit unused service sections. Supply the `wifi` section when configuring the Wi-Fi plugin. See [Quick start](getting-started.md).

For Audio Board video use `openai_live`, `gpt-live-1.2` and the existing HTTPS proxy with media support. The firmware accepts `wss://api.openai.com/v1/live/sessions` or `wss://api.openai.com/v1/live` for this path. Use the configured voice, for example `marin`. Preserve private settings when upgrading.

The ordinary `llm` service handles delegated reasoning. The Live camera needs no image-analysis credential. Review [what the K1 hold sends](camera.md) before use.

<a id="wifi-setup"></a>

## Change Wi-Fi away from home

Provision the Audio Board once over USB. After that you only need a phone and the display to switch networks. Use a 2.4 GHz home network or mobile hotspot. Web sign-in, enterprise identity prompts and 5 GHz-only networks are unsupported.

1. Close Live, the camera and Files. In standby, hold **K1 + K2 together for three seconds** and release. The first QR code appears. Keyword listening pauses during setup.
2. Scan with a phone and join the temporary WPA2 network starting with `PIKOO-`. Stay connected if the phone warns about no internet. For manual entry, type the two password lines consecutively.
3. Scan the second code or open `http://192.168.4.1/` in the browser. Select a nearby network or type its exact name, enter the password and tap Verify and save (验证并保存). Use the same network name to update a password. Remove (移除) forgets a saved network after confirmation.
4. Pikoo allows up to 12 seconds to verify the new connection. It saves only after joining the requested network and receiving an IP address. Look for `SAVED` on the device. The hotspot closes and the board returns to standby. Failed checks and writes leave the list intact. Getting an IP address does not verify model service access.

Hold K1 + K2 together for three seconds or tap Exit (退出) to leave early. Three minutes of inactivity ends setup even with the page polling. The hotspot accepts one phone and generates a new password each time. A parent should keep the screen private. Setup starts no Live, image analysis or time sync. To share the same phone's hotspot, use a second phone for setup or preload the credentials over USB.

### Saved networks

Pikoo saves up to 10 networks. Each successful connection, including automatic fallback, moves that network to the front. The order survives a reboot. When the list is full, phone setup shows which network will be replaced. Only after verifying and saving a new network does Pikoo remove the least recently used entry. Changing the password for an existing name keeps all other entries. Cancellation, timeout, verification failure or a failed write leaves the previous list and order intact.

The Audio Board leaves the radio off in standby. On demand it tries the last successful network first, then scans and ranks other known networks by signal strength. It never joins an unknown network or starts a setup hotspot automatically. Voice still has one 20-second connection budget and may time out before reaching every entry.

At first boot the firmware migrates `wifi.ssid` and `wifi.password` to a separate list in `agent_secret`. Phone edits leave service keys, proxy settings and family records untouched. Every Wi-Fi build supports USB provisioning. This fragment uses fictional values.

```json
{"wifi":{"networks":[{"ssid":"Home-24","password":"example-home"},{"ssid":"Trip-24","password":"example-trip"}]}}
```

**Check what will be replaced before writing.** Passing `--config` replaces the other service settings, so use a complete private file. Omitting `wifi` keeps the on-device list. The single-entry format adds or updates that name and places it first. USB does not test connectivity, so a full list rejects a new name in this format. Use phone setup or explicitly supply the full list instead. The `wifi.networks` array replaces the entire list. An empty array clears all networks. Use only one format. USB validates syntax only. Check passwords before writing. Phone edits do not update the private file on the computer.

## Import a private AGENT.md

Copy the [Chinese template](../examples/AGENT.example.md) outside Git as `AGENT.md`. Save as UTF-8 and supply it explicitly with `--agent-file`. The tool ignores repository instructions in `AGENTS.md`. The equivalent English headings and keys work too.

```markdown
## Settings

name = Pikoo
pronunciation = pī kū
pronunciation_en = PEE-koo
language = zh-CN
timezone = Asia/Shanghai
country = China
city =
```

- **Name** stays spelled Pikoo. Regular Live and reasoning prompts request `pī kū` with two high, level first tones in Mandarin. Pikoo can also answer to `pī kōu`. Set that as the pronunciation if preferred. Delivery depends on the voice model. Verbatim reading, the [local wake model](../models/hi-pikoo/README.md) and wake settings are independent.
- **Time zone** controls the clock, forecast dates and photo day boundaries. Use a default city for local forecasts. This provides no live position. Mention a different destination when travelling.
- **Personality, Communication and Rules** share `agent.instructions`. Providing any role text replaces the entire instruction field. Keep private facts out of it.
- **Family** or **Profile** takes one line per person, e.g. `- Jo, enjoys drawing`. Nonempty content replaces the entire read-only `agent.profile`. Relevant questions can select matching facts. Speech, tools and automatic notes cannot edit these settings.

For Mandarin role lookups, use `- 小林，称谓=姐姐，8岁`. The age is optional and needs manual updates. A family list returns roles for these entries. An age question selects just the role and age. An explicit name question can send the relevant name to the model.

Use `- 仅本机，private term A，private term B` in the family section with full-width commas. The device keeps these terms in private settings, excludes the row from household answers and skips automatic conversation summaries containing these terms. This does not filter speech, photos or text that users send themselves. A full flash backup still contains the settings.

Use supported level-two headings and one `key = value` per settings line. Unknown headings or keys, duplicate settings and oversized fields fail validation. The template supplies China and Shanghai time. Edit these defaults or leave them blank to keep existing values.

**Update only the Agent** on an already configured board with compatible firmware. Preflight validates the file offline. Applying it enters muted maintenance and reboots. It preserves service credentials, proxy, Wi-Fi, plugins, volume limits and omitted or blank fields. Older firmware rejects this standalone update.

```sh
python tools/device.py configure --port PORT --agent-file /absolute/private/AGENT.md --dry-run
```

Review the settings before writing. Configured services may become active after restart.

```sh
python tools/device.py configure --port PORT --agent-file /absolute/private/AGENT.md
```

**To also replace service settings**, supply a complete private JSON file. Nonempty Markdown settings take precedence. With both files supplied, new firmware preserves the household profile, country, city and time zone when omitted from both. To clear the profile or a location field, set it to an empty string in JSON and leave it blank in Markdown.

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json --agent-file /absolute/private/AGENT.md --dry-run
```

**After validation only.** This replaces the private configuration and reboots. Check the service destinations before enabling network access.

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json --agent-file /absolute/private/AGENT.md
```

Include the file on subsequent configuration updates or keep the corresponding fields in the private JSON. Role instructions go to providers every session. Put private facts in the profile so they can be selected for family and named queries. Voice, tools and automatic notes cannot modify developer settings. [Automatic notes and additional usage](context-memory.md)

## Pick the services for a task

| Goal | Required configuration | First check |
|---|---|---|
| Local memory | `{"version":1}` | [USB write and readback](usage.md) |
| USB text or time | Wi-Fi, synced clock, `llm` | `agent ask What day is it?` |
| Spoken tasks | Add `live` on a voice board | On Audio Board speak after the cue. On DualEye wait for the greeting. |
| Weather and web | Add `search` to LLM access | Ask for a named city and date, check sources |
| Live video | Audio Board, working camera, verified screen, Live 1.2 and proxy | Hold K1 to start or stop. K2 can save locally with separate SD permission. |

If you include `agent`, supply both `name` and `language`. This standalone offline example sets a ceiling and a fixed time zone. Merge it into your private config before provisioning an online device. Writing it alone replaces all service settings.

```json
{"version":1,"agent":{"name":"Pikoo","language":"zh-CN","timezone":"UTC+08:00","max_volume_db":-6}}
```

All service URLs are limited to 2048 characters. Required model IDs are 1–128 UTF-8 bytes. Run the validation command above, then check the relevant service with a real request. Validation alone does not exercise the network.

## Fields and limits

Limits on ordinary strings are UTF-8 bytes unless stated otherwise. The normalized complete document is limited to 16 KiB.

| Field | Meaning and constraint |
|---|---|
| `version` | Integer `1` |
| `wifi.ssid` | Single network name, 1–32 bytes, 2.4 GHz |
| `wifi.networks` | 0–10 unique names with passwords, same per-entry limits |
| `wifi.password` | Empty for open network; otherwise 8–63 bytes |
| `agent.name` | 1–64 bytes; default Pikoo when the whole agent section is omitted |
| `agent.language` | 1–32 bytes; default `en`; use `zh-CN` for Chinese |
| `agent.pronunciation` · `agent.pronunciation_en` | Optional single-line pronunciation cues, up to 64 bytes each. Pikoo defaults to `pī kū` and `PEE-koo`. |
| `agent.country` · `agent.city` | Optional single-line [forecast defaults](family-tools.md), up to 64 and 96 bytes respectively. |
| `agent.instructions` | Optional role instructions, at most 2048 bytes |
| `agent.profile` | Optional read-only household profile, at most 2048 bytes, excluded from family backups |
| `agent.timezone` | Default `Asia/Shanghai`. Also `UTC` or a fixed `UTC±HH:MM` through ±14:00, with no daylight saving changes. |
| `agent.max_volume_db` | Integer −50…0, default 0. Caps both restored gain and new requests. Audio Board starts at −6 dB and DualEye at −24 dB before this cap. |
| `live.protocol` | Defaults to `openai_live` |
| `live.url` | Complete WSS endpoint, at most 2048 characters |
| `live.api_key` | Service credential; empty omits Authorization |
| `live.model` | Required if the Live section is supplied, at most 128 bytes |
| `live.voice` | Voice ID, default `marin`, at most 64 bytes |
| `live.audio_rate` | Integer `16000` or `24000`; default 16000 |
| `llm.protocol` | Defaults to `openai_responses`, also accepts `openai_chat_completions` |
| `llm.url`, `api_key`, `model` | Independent full HTTPS endpoint, credential and model |
| `search.url`, `api_key`, `model` | Full HTTPS search URL, independent credential and model. Responses needs hosted `web_search` and a model name. |
| `search.enabled` | Optional boolean. Providing a URL enables search, and explicit `false` pauses calls |
| `search.protocol` | `openai_responses` by default. `tavily` and `deepseek` do not require a model. |
| `search.direct` | Defaults to `false` and follows the device network policy. Only the official DeepSeek search endpoint accepts `true`. |
| `search.extract_url` | Optional for Tavily only. HTTPS, same host and effective port as search. Enables `read_webpage`. |
| `plugins.<id>.enabled` | Optional boolean startup preference. See [Plugin switch precedence](#plugin-switch-precedence) |
| `network.proxy_url` | Optional HTTPS proxy origin, without path/query |
| `network.proxy_basic` | Optional Base64 of username:password; requires proxy URL |

API keys/proxy credentials are bounded to 1024 non-whitespace printable ASCII characters. URLs cannot embed a username/password or fragment. Do not place keys in URL query parameters. There is no custom-header or custom-CA setting. Keep the example's complete `agent` section when editing individual fields.

### Plugin switch precedence

The default build compiles the keys listed under `extensions` in the board JSON. Each value sets the startup default. Audio Board `"sd": false` ships the microSD plugin with startup disabled. `--no-sd` omits it. USB and `device.json` can switch an included plugin. The first applicable setting wins.

1. Persistent USB override in the device's `extensions` NVS namespace.
2. `plugins.<id>.enabled` in the private `device.json`.
3. Board default.

```json
{"version":1,"plugins":{"volume":{"enabled":false}}}
```

The optional `plugins` object accepts up to 16 IDs. Use 1–15 lowercase letters, digits, underscores or hyphens, starting with a letter. Each entry has one boolean `enabled` field. Reprovisioning leaves the USB override in effect. Use `extension <id> default` to clear it for that plugin. See the [User guide](usage.md#usb-settings-and-recovery) for commands.

In `PIKOO_EXTENSIONS`, `absent` means the plugin was omitted at build time. `disabled` means its own switch or a dependency is off. `ready` means the driver is initialized. `unavailable` means the capability is currently unusable. Wi-Fi can also report `needs_config` or `connecting`. Driver readiness and service authentication are separate checks.

`drivers` lists compiled instances. `interaction_preset` and `display_view` identify the selected behavior and presentation. Check the runtime switches, readiness and service configuration separately.

## Adapter compatibility

| Role | Protocol | Required behavior |
|---|---|---|
| Voice | `openai_live` | WSS, client delegation, input/output transcripts, PCM16 mono, Decisions interaction events |
| Audio Board video | `openai_live` | WebRTC peer carrying PCMU, sampled H.264 and control messages |
| Reasoning | `openai_responses` | Responses requests, function calls, completed output and tool results |
| Reasoning | `openai_chat_completions` | Non-streamed Chat Completions, function tools and tool-result messages |
| Search | `openai_responses` | Responses with hosted `web_search` capability and available citations |
| Search | `tavily` | Search results and optional extraction on the same origin |
| Search | `deepseek` | [DeepSeek text search](https://api-docs.deepseek.com/guides/search/), using titles, HTTPS links and summaries |

Ordinary WebSocket, reasoning and search requests use the configured endpoint. Audio Board video has a dedicated route. With `openai_live`, `gpt-live-1.2`, a media proxy and either `wss://api.openai.com/v1/live` or `wss://api.openai.com/v1/live/sessions`, a video call submits one connection request to `https://api.openai.com/v1/live/connections`. WebRTC media then travels through the approved proxy. Keep the existing credentials and voice. Standby requests no ticket. See [media flow](parallel-vision.md) and [usage receipts](usb.md#live-receipts).

[OpenAI Live WebSocket](https://developers.openai.com/api/reference/resources/live/primary-websocket) · [OpenAI Responses](https://developers.openai.com/api/reference/resources/responses/methods/create) · [OpenAI Web Search](https://developers.openai.com/api/docs/guides/tools-web-search?api-mode=responses)

## Reasoning and search examples

Replace only the corresponding section of the complete private configuration. These are fragments, not complete installable files:

```json
{"llm":{"protocol":"openai_chat_completions","url":"https://llm.example.com/v1/chat/completions","api_key":"YOUR_LLM_KEY","model":"YOUR_LLM_MODEL"}}
```

```json
{"search":{"url":"https://search.example.com/v1/responses","api_key":"YOUR_SEARCH_KEY","model":"YOUR_SEARCH_MODEL"}}
```

When Search is disabled, guarded inference omits `web_search` and `weather_forecast`. An enabled service can still return `search_unavailable`. Only same-origin Tavily extraction exposes `read_webpage`. [Tool reference](family-tools.md)

### Separate DeepSeek search

Pikoo uses [Live client delegation](https://developers.openai.com/api/docs/guides/live-delegation). The local Agent can issue a separate HTTPS search request. Choosing this provider leaves Live, reasoning, memory tools and their network settings unchanged.

On compatible firmware, `--search-file` replaces the whole search section and its key. Keep a private copy of your previous settings first. The file contains only the inner object shown below. Keep it outside the repository and use a dedicated DeepSeek key.

```json
{"protocol":"deepseek","url":"https://api.deepseek.com/v1/tools/search","direct":true,"api_key":"YOUR_DEEPSEEK_KEY"}
```

The following preflight runs locally. Omitting `--dry-run` puts the device in maintenance mode, writes the provider and reboots. Never combine this flag with `--config` or `--agent-file`.

```sh
python3 tools/device.py configure --port "$PORT" --search-file "$HOME/.config/pikoo/search.json" --dry-run
```

With `direct: true`, the board connects to DeepSeek over verified TLS without the configured CONNECT proxy. It sends a query, `count: 3` and `need_content: false`. A query can contain personal details or a forecast location. The reasoning service receives summaries and source links. Network usage and service charges may apply. Errors stay on the selected route. A search never falls back to another provider. Inspect `search.route` and `backend.route` in [network stats](usb.md#read-only-performance-counters) after a lookup.

DeepSeek may link to a section or highlighted text (for example, `#:~:text=`). Pikoo drops that fragment before validating a citation and keeps the page path and query. Service endpoints still reject `#`. When testing, check the answer and source link as well as the HTTP status.

## Transport, credentials and language

Use `network: {}` for direct verified TLS. An optional standard HTTPS CONNECT proxy can be supplied as an HTTPS origin. Proxy credentials authenticate only the outer connection; service credentials travel inside the service TLS connection. Each request builds authentication for its own service. API redirect handling is intentionally disabled to avoid forwarding credentials elsewhere.

Set `agent.language` to `zh-CN` for Chinese dialogue; leave `en` for the default English experience. The `--language` option of the interactive setup tools changes their UI prompts, independently of the configuration value. Changing a display name does not retrain the English wake phrase. Role instructions guide responses but cannot add an unimplemented tool or protocol.

[Quick start](getting-started.md) · [FAQ](faq.md) · [Security](../SECURITY.md)

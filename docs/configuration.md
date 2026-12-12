# Configuration reference

**English** | [简体中文](configuration.zh-CN.md)

Configuration is a complete versioned JSON document, stored privately outside Git and provisioned over USB. Start from [device.example.json](../examples/device.example.json). Example domains and `YOUR_...` strings are placeholders, not operational service settings.

The source-controlled board JSON selects hardware and build defaults. Private `device.json` configures Agent identity, network, services and installed plugins. USB `extension` commands store a separate override on the device.

## Lifecycle

Copy the [complete example](../examples/device.example.json) or use `tools/configure.py --init` to create a new private file. Each update supplies the complete JSON document. Family exports exclude service settings. Wi-Fi credentials, service endpoints and models can all be changed through a USB configuration update.

```sh
python tools/configure.py --config /absolute/private/device.json --dry-run
python tools/device.py configure --port PORT --config /absolute/private/device.json
```

The device reboots after writing settings. Validation checks structure and limits. Online tasks also need a working network, device time and services. The smallest offline configuration is:

```json
{"version": 1}
```

Live, LLM and Search each use a configured URL, model and credential. Omit unused service sections. Supply the `wifi` section when configuring the Wi-Fi plugin. See [Quick start](getting-started.md).

Audio Board uses the existing `llm` settings for photo analysis. Sending requires `openai_responses` and an image-capable model. Use `"plugins":{"camera":{"enabled":false}}` to disable the built-in camera at startup.

## Fields and limits

Limits on ordinary strings are UTF-8 bytes unless stated otherwise. The normalized complete document is limited to 16 KiB.

| Field | Meaning and constraint |
|---|---|
| `version` | Integer `1` |
| `wifi.ssid` | Required when configuring Wi-Fi, 1–32 bytes, use 2.4 GHz Wi-Fi |
| `wifi.password` | Empty for open network; otherwise 8–63 bytes |
| `agent.name` | 1–64 bytes; default Pikoo when the whole agent section is omitted |
| `agent.language` | 1–32 bytes; default `en`; use `zh-CN` for Chinese |
| `agent.instructions` | Optional role instructions, at most 2048 bytes |
| `live.protocol` | Defaults to `openai_live` |
| `live.url` | Complete WSS endpoint, at most 2048 characters |
| `live.api_key` | Service credential; empty omits Authorization |
| `live.model` | Required if the Live section is supplied, at most 128 bytes |
| `live.voice` | Voice ID, default `marin`, at most 64 bytes |
| `live.audio_rate` | Integer `16000` or `24000`; default 16000 |
| `llm.protocol` | Defaults to `openai_responses`, also accepts `openai_chat_completions` |
| `llm.url`, `api_key`, `model` | Independent full HTTPS endpoint, credential and model |
| `search.url`, `api_key`, `model` | Full Responses HTTPS endpoint supporting hosted `web_search`, independent key and model |
| `search.enabled` | Optional boolean. Providing a URL enables search, and explicit `false` pauses calls |
| `search.protocol` | Defaults to `openai_responses` |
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
| Reasoning | `openai_responses` | Responses requests, function calls, completed output and tool results |
| Reasoning | `openai_chat_completions` | Non-streamed Chat Completions, function tools and tool-result messages |
| Search | `openai_responses` | Responses with hosted `web_search` capability and available citations |

The firmware uses the **full endpoint exactly as configured**. It does not append `/v1`, infer a protocol from a hostname or follow API redirects. A text-chat provider is not automatically a Live provider. Confirm model/voice availability and capabilities with the selected deployment; model names are intentionally not hardcoded into the example.

[OpenAI Live WebSocket](https://developers.openai.com/api/reference/resources/live/primary-websocket) · [OpenAI Responses](https://developers.openai.com/api/reference/resources/responses/methods/create) · [OpenAI Web Search](https://developers.openai.com/api/docs/guides/tools-web-search?api-mode=responses)

## Reasoning and search examples

Replace only the corresponding section of the complete private configuration. These are fragments, not complete installable files:

```json
{"llm":{"protocol":"openai_chat_completions","url":"https://llm.example.com/v1/chat/completions","api_key":"YOUR_LLM_KEY","model":"YOUR_LLM_MODEL"}}
```

```json
{"search":{"url":"https://search.example.com/v1/responses","api_key":"YOUR_SEARCH_KEY","model":"YOUR_SEARCH_MODEL"}}
```

`web_search` reports unavailability when the search service is absent or paused. Existing Tavily configurations still load. Legacy `extract_url` applies to same-origin HTTPS Tavily extraction only.

## Transport, credentials and language

Use `network: {}` for direct verified TLS. An optional standard HTTPS CONNECT proxy can be supplied as an HTTPS origin. Proxy credentials authenticate only the outer connection; service credentials travel inside the service TLS connection. Each request builds authentication for its own service. API redirect handling is intentionally disabled to avoid forwarding credentials elsewhere.

Set `agent.language` to `zh-CN` for Chinese dialogue; leave `en` for the default English experience. The `--language` option of the interactive setup tools changes their UI prompts, independently of the configuration value. Changing a display name does not retrain the English wake phrase. Role instructions guide responses but cannot add an unimplemented tool or protocol.

[Quick start](getting-started.md) · [FAQ](faq.md) · [Security](../SECURITY.md)

## Agent 3.0

Optional `agent.max_volume_db` accepts an integer from −50 to 0, default 0. A fresh Audio Board starts at −6 dB. Existing gain is retained subject to the ceiling. `agent.timezone` defaults to `Asia/Shanghai` and also accepts `UTC` or a fixed offset such as `UTC+08:00`. Fixed offsets do not track daylight saving changes. Weather reuses Search.

```json
{"version":1,"agent":{"name":"Pikoo","language":"zh","timezone":"Asia/Shanghai","max_volume_db":-6}}
```

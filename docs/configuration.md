# Configuration reference

**English** | [简体中文](configuration.zh-CN.md)

Configuration is a complete versioned JSON document, stored privately outside Git and provisioned over USB. Start from [device.example.json](../examples/device.example.json). Example domains and `YOUR_...` strings are placeholders, not operational service settings.

## Lifecycle

1. Copy the example or run `python tools/configure.py --init /absolute/private/device.json`.
2. Configure Wi-Fi and reasoning for online tasks. Add Live for voice and enable a search provider when needed.
3. Run `python tools/configure.py --config /absolute/private/device.json --dry-run`.
4. Run `python tools/device.py configure --port PORT --config /absolute/private/device.json`.
5. The configure command writes service settings and reboots without replacing firmware. Check status afterward. Unmute before using voice.

Supply the complete configuration on each update; this is not a partial JSON patch. Store the source file securely so key rotation or network changes are repeatable. Validation makes no API calls. Settings use ordinary replaceable `agent_secret` NVS; family exports exclude them.

The Agent includes Live, LLM and Search. Set `url`, `model` and `api_key` for each service, with independent endpoints and credentials. Omit any unused service. `{"version":1}` is enough for offline local memory. Wi-Fi is a separate extension and uses the `wifi` section. USB switch overrides are stored separately on the device. See [Board profiles](hardware-profiles.md).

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
| `plugins.<id>.enabled` | Optional boolean startup preference. A saved USB override takes precedence. See the [Plugin SDK](plugin-sdk.md) |
| `network.proxy_url` | Optional HTTPS proxy origin, without path/query |
| `network.proxy_basic` | Optional Base64 of username:password; requires proxy URL |

API keys/proxy credentials are bounded to 1024 non-whitespace printable ASCII characters. URLs cannot embed a username/password or fragment. Do not place keys in URL query parameters. There is no custom-header or custom-CA setting. Keep the example's complete `agent` section when editing individual fields.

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

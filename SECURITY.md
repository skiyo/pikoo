# Security and privacy

**English** | [简体中文](SECURITY.zh-CN.md)

## Data boundaries

Explicit memory and family lists live in onboard Flash. USB local memory works offline. With local wake enabled, DualEye processes standby audio on the device. Audio Board keeps capture off in standby. Once voice is active, audio and task inputs go to the configured Live, LLM or Search service. Online USB text goes to the relevant services as well. Mute stops capture and closes voice.

`agent_secret` uses replaceable ordinary NVS. Keep full Flash backups and private JSON outside Git with restricted permissions. Family exports exclude credentials and still contain private lists, memory and context. Defaults use ordinary Flash without secure boot or Flash encryption. Physical Flash access may expose credentials.

## Network and tool boundaries

Service certificates are verified; each request uses its service's credential. Optional proxy authentication is separate. API redirects are not followed. Do not put credentials in URLs. Retrieved webpages, transcripts and stored text are data, not higher-priority instructions. Tool execution validates arguments and cancellation tokens; only registered capabilities are available.

## Rotate an exposed key

Revoke it at the relevant provider, create a replacement using that provider's account controls, edit the private configuration, validate it and provision through USB. Confirm recovery without logging the secret. Removing a file from the latest commit does not revoke a credential or remove it from Git history. Inspect any affected backups and distribution channels separately.

## Report a vulnerability

Use the repository's GitHub private vulnerability-reporting channel when available. Provide affected version, attack prerequisites, reproduction and impact with fake data. If private reporting is unavailable, open a minimal issue asking for a private channel without exploit secrets or sensitive data. Never publish live keys, raw household audio or device snapshots in an issue.

[Configuration](docs/configuration.md) · [USB maintenance](docs/firmware.md) · [Public checks](docs/public-audit.md)

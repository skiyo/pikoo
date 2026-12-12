# Public repository quality

**English** | [简体中文](public-audit.zh-CN.md) · [Documentation](README.md)

Public documentation describes the product, its interfaces and reproducible workflows. Examples use placeholders. Personal deployment details, private endpoints, credentials, device backups, recordings and user snapshots do not belong in source or release packages.

## Review the documentation by purpose

| Content | What to verify |
|---|---|
| [Home](../README.md) and [guide index](README.md) | Both languages reach the same setup, usage, developer and recovery tasks. Check anchors and Mermaid rendering as well as file paths. |
| [Tools](family-tools.md), [configuration](configuration.md), [USB](firmware.md) | Compare registered names, fields, default values, errors and response prefixes with the current checkout. Validate example payloads using synthetic data. |
| SDK and embedded Skills | Treat `SKILL.md` files as runtime inputs. Confirm a documentation edit does not change model behavior. |
| Wake model and enclosure docs | Verify the affected `SHA256SUMS` or `checksums.sha256`. Preserve weight, policy, STL and license identities. |
| [Historic evidence](release.md), attribution and vendor material | Keep measurements with the tested version. Reference upstream notices verbatim. Route users to current controls separately. |

## Technical review

Run `python tools/check-public-repo.py` from the repository root. It checks tracked artifacts, placeholder secrets in examples, local Markdown targets and the model checksum set. CI adds redacted Gitleaks history scanning. Review findings without printing the matching secret. A clean result covers implemented patterns, not every possible private value.

Before publishing, inspect the exact tracked diff and archive file list. Ensure English/Chinese navigation and commands agree, binary downloads point to the intended release, and examples are structurally valid. Keep generated build outputs out of source commits. A private full-Flash backup remains private even if it is useful for reproducing a device failure.

After an architecture change, cross-check JSON profiles, capability IDs, chip drivers, presets and USB status fields. Align the release index to the run, source commit, board ZIP and SHA256. Label simulator, built-image and hardware evidence separately. Preserve versioned history and upstream license text.

## Licensing boundaries

Original source and documentation use Apache-2.0. Model weights have separate non-commercial terms; dependencies retain their own licenses. See [third-party attribution](../THIRD_PARTY.md), [model terms](../models/hi-pikoo/LICENSE.md) and the [publication record](../models/hi-pikoo/PERMISSION.md). Preserve those documents in redistribution.

`distribution-status.json` binds publication metadata to the model hash. The package tool checks the record and file integrity before creating model-containing artifacts. This does not grant a new commercial license or rights to redistribute raw training recordings. Non-commercial model terms are not an OSI open-source license.

## Review checklist

For documentation changes, check the firmware revision, profile, plugin selection and verification environment. Review both languages, existing links, public configuration examples and historical evidence links. Read dependency and model permissions and released archives with their original revisions.

- Source and examples contain no personal credentials or data.
- All advertised capabilities map to implemented adapters/tools.
- English is the default; Chinese instructions describe the same configuration and behavior.
- Links, artifact names and checksums resolve to actual files.
- Firmware claims identify the board profile and the distinction between published Releases and Actions bench artifacts. Hardware results identify firmware and board revision.
- License, source attribution and model terms accompany relevant assets.

[Security](../SECURITY.md) · [Release process](release.md) · [Contributing](../CONTRIBUTING.md)

# Review a public change

**English** | [简体中文](public-audit.zh-CN.md) · [Documentation](README.md)

[Precompiled Audio Board installation](quick-install.md) · [Backups and recovery](firmware.md)

For documentation changes run `python tools/check_docs.py` from the checkout after staging new pages. It reads tracked Markdown, local manifests, the partition map and command definitions offline. It never executes a pasted command. Review warning placement, translations and actual Mermaid rendering separately. Keep screenshots and diagnostic samples free of household data.

Before pushing, inspect all tracked changes, including generated and binary files. Use the [contributor setup](development.md) and run from the repository root.

```sh
git status --short
git diff --cached --check
python tools/check-public-repo.py
(cd models/hi-pikoo && shasum -a 256 -c SHA256SUMS)
(cd hardware/enclosure && shasum -a 256 -c checksums.sha256)
(cd hardware/audio-board-enclosure && shasum -a 256 -c checksums.sha256)
bash tools/check.sh
```

## Review by component

Trace one [homepage example](../README.md#what-pikoo-can-do) to the matching [plugin and Skill](../firmware/plugins/README.md). Check the hardware, provider and physical confirmation it requires. A claim about children needs evidence from that population. Synthetic wake fixtures and successful builds only describe those tests.

| Change | Verify |
|---|---|
| Firmware and plugins | Board profiles, capability readiness, current-turn permissions, cancellation and receipts. Check [all three builds](release.md). |
| Documentation | Both languages, relative links, images, anchors, Mermaid, command flags and placeholder-only examples. |
| Detector | One tracked weight, matching policy, complete checksums, permission record and [model card](../models/hi-pikoo/MODEL_CARD.md). Keep checkpoints and training data private. |
| Assets and dependencies | Match locks, source attributions, license texts, prompt hashes, font and enclosure files. [Inventory](../THIRD_PARTY.md) |

The [checker](../tools/check-public-repo.py) reads tracked files. CI also scans reachable Git history with redacted Gitleaks output. Investigate failures locally. Keep recordings, personal paths, device identifiers, backups, private endpoints and logs outside Git. If a credential is exposed, follow [Security](../SECURITY.md).

Before publishing, compare the [candidate tag](release.md#media-changes), website download, application ZIP and source tree. Verify checksums from a fresh download. Keep the full Flash backup, SQLite export, provider messages and raw serial logs private. The public media report needs only outcomes and non-identifying counts.

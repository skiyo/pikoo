# Contributing

**English** | [简体中文](CONTRIBUTING.zh-CN.md) · [Documentation](docs/README.md)

Keep the English and Simplified Chinese manuals in the same change. Match a new goal to an existing request flow before adding a tool. Update both [documentation indexes](docs/README.md), keep stable links and run `python tools/check_docs.py`. Record separate results for host fixtures, board builds and physical tests. See the [release gate](docs/release.md).

Pikoo is a real-time hardware agent for children. Start a change with something a family can try and a builder can reproduce. For example, “blink left” needs a DualEye display, a permitted gesture and a visible response. The same build should explain why this action is unavailable on a single status panel.

[Agent Core](firmware/core/README.md) · [Hardware plugins and Skills](firmware/plugins/README.md) · [Run examples](examples/README.md)

For a media change, attach counts from [the silent checks](docs/stability.md#sample-check). Record the board profile, application digest, input source, intentional skips, local drops and the last receiver report. State explicitly whether a person heard a reply. Keep private USB dumps and provider payloads out of a pull request.

## Changing an Agent capability

Follow one concrete request across [catalog installation](firmware/core/include/pikoo_runtime.hpp), [turn policy](firmware/core/include/pikoo_policy.hpp), [tool reference](docs/family-tools.md) and [host tests](firmware/tests/agent_v3_test.cpp). Include a permitted case and a denied or unavailable case in both languages. For a device action, verify what happens after cancellation or a save failure. Keep the board profile, Skill and executor consistent.

## Prepare a focused change

Read the [architecture](docs/architecture.md) and [development guide](docs/development.md). Describe the user-visible problem and expected behavior before adding a protocol or tool. Keep board-specific code outside shared core logic. Use explicit protocol names and bounded data structures.

## Validate the affected layers

Run `bash tools/check.sh` in the documented environment. Run targeted network fixtures when changing transport/adapters and cross-compile when touching firmware. Record each affected board profile and its compile result. Hardware claims require measurements on that physical revision and firmware. Normal checks must not capture household audio or call paid providers. Include actual results and limitations, including skipped tests.

Documentation changes should update English and Chinese together. Check commands against `--help`, validate JSON examples, inspect links and explain expected output. Keep examples free of real hosts, keys, recordings and user data. Do not rewrite copyright or third-party terms while translating prose.

## Submit and review

A useful PR explains the trigger, resulting behavior, implementation boundary and validation. For UI/eye changes include a safe preview; for performance include workload, units and measurement environment. Do not claim simulator measurements as board evidence. Keep unrelated formatting/dependency upgrades separate.

Preserve dependency locks and notices. Model changes require matching policy, hashes, provenance and publication permission; source licensing does not override model/data terms. See [build rules](docs/release.md) and [public checks](docs/public-audit.md).

In the PR, name the affected board JSON, driver or capability, interaction preset, plugin options and test environment. Include the source commit or image hash. Distinguish silent tests, simulated services, Core and detector-free Audio Board ZIPs, offline hardware and real-provider evidence. [Development](docs/development.md)


For voice boards submit source and test results. Only release automation should package the detector-free Audio Board profile. Exclude firmware containing weights, personal snapshots and unlicensed audio. Test that invalid family snapshots leave stored data intact.

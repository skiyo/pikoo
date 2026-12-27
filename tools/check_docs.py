#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check tracked documentation offline. Never run commands found in Markdown."""
import ast
import contextlib
import io
import stability
import csv
import html
import json
import posixpath
import re
import shlex
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote, urlsplit

from monitor_control import supported

ROOT = Path(__file__).resolve().parents[1]
SUFFIXES = (".md", ".zh-CN.md")
SCRIPTS = ("device.py", "local-agent-usb.py", "configure.py")


def tracked():
    files = subprocess.check_output(["git", "ls-files", "-z", "*.md"], cwd=ROOT)
    return {f: (ROOT / f).read_text(encoding="utf-8")
            for f in files.decode().split("\0") if f}


def markdown(path, text, errors):
    """Separate fenced examples from prose and collect GitHub-style heading IDs."""
    ids, links, blocks = set(), [], []
    fence = None
    start, language, body = 0, "", ""
    for n, line in enumerate(text.splitlines(), 1):
        # Commands in code spans and fences are invisible to the link checker.
        for script in re.findall(r"(?<![\w/])((?:tools|training)/[\w.-]+\.(?:sh|py|mjs|command))\b", line):
            if not (ROOT / script).is_file():
                errors.append(f"{path}:{n} missing script {script}")
        if fence:
            if re.fullmatch(r" {0,3}" + fence[0] + "{%d,}" % len(fence) + r"\s*", line):
                if language == "mermaid" and not re.match(
                        r"\s*(flowchart|graph|sequenceDiagram|stateDiagram-v2|classDiagram|erDiagram|pie|journey|gantt|mindmap)\b", body):
                    errors.append(f"{path}:{start} invalid Mermaid block header")
                blocks.append((language, body))
                fence = None
            else:
                body += line + "\n"
            continue
        opening = re.match(r"^ {0,3}(`{3,}|~{3,})(.*)", line)
        if opening:
            fence, language, start, body = opening[1], opening[2].strip(), n, ""
            continue
        heading = re.match(r"^ {0,3}#{1,6}\s+(.+)", line)
        if heading:
            title = re.sub(r"\s+#+\s*$", "", heading[1]).strip()
            title = re.sub(r"\[([^]]+)\]\([^)]+\)", r"\1", title)
            title = html.unescape(re.sub(r"<[^>]*>", "", title)).lower()
            slug = re.sub(r"[^\w -]", "", title).replace(" ", "-")
            anchor, count = slug, 0
            while anchor in ids:
                count += 1
                anchor = f"{slug}-{count}"
            ids.add(anchor)
        line = re.sub(r"`[^`]+`", "", line)
        ids.update(re.findall(r'<a\b[^>]*\b(?:name|id)=["\']([^"\']+)', line))
        targets = re.findall(r"\]\(\s*<?([^\s)>]+)", line)
        targets.extend(re.findall(r'<(?:a|img)\b[^>]*\b(?:href|src)=["\']([^"\']+)', line))
        targets.extend(re.findall(r"^ {0,3}\[[^\]]+\]:\s*<?([^\s>]+)", line))
        for target in targets:
            ref = urlsplit(html.unescape(target))
            if ref.scheme or ref.netloc:
                continue
            dest = posixpath.normpath(posixpath.join(
                posixpath.dirname(path), unquote(ref.path))) if ref.path else path
            links.append((n, dest, unquote(ref.fragment)))
    if fence:
        errors.append(f"{path}:{start} unclosed {language} block")
    return ids, links, blocks


def navigation(pages, errors):
    for path, (_, links, _) in pages.items():
        for n, dest, fragment in links:
            location = (ROOT / dest).resolve()
            if ROOT not in (location, *location.parents) or not location.exists():
                errors.append(f"{path}:{n} missing local file {dest}")
            elif fragment and dest in pages and fragment not in pages[dest][0]:
                errors.append(f"{path}:{n} missing anchor {dest}#{fragment}")
    pairs = {p.removesuffix(".zh-CN.md") for p in pages if p.endswith(".zh-CN.md")}
    pairs.update(p[:-3] for p in pages if p.startswith("docs/") and not p.endswith(".zh-CN.md"))
    pairs.update(("README", "CONTRIBUTING", "SECURITY", "THIRD_PARTY", "examples/README",
                  "firmware/core/README", "firmware/plugins/README", "hardware/enclosure/README",
                  "training/README", "models/hi-pikoo/README", "models/hi-pikoo/MODEL_CARD"))
    for base in sorted(pairs):
        for suffix, other in zip(SUFFIXES, reversed(SUFFIXES)):
            page, peer = base + suffix, base + other
            if page not in pages:
                errors.append(f"{page} missing translation")
                continue
            dests = {d for _, d, _ in pages[page][1]}
            if peer not in dests:
                errors.append(f"{page} missing language switch to {peer}")
            index = "docs/README" + suffix
            if page != index and index not in dests:
                errors.append(f"{page} missing index link")
            if page != index and page not in {d for _, d, _ in pages.get(index, ((), (), ()))[1]}:
                errors.append(f"{page} missing from {index}")
    return pairs


def interface(script):
    """Read literal argparse declarations without importing a serial utility."""
    flags, actions = set(), set()
    for node in ast.walk(ast.parse((ROOT / "tools" / script).read_text(encoding="utf-8"))):
        if not isinstance(node, ast.Call) or getattr(node.func, "attr", "") != "add_argument":
            continue
        name = ast.literal_eval(node.args[0])
        if name.startswith("--"):
            flags.add(name)
        elif name in ("action", "operation"):
            actions.update(ast.literal_eval(next(k.value for k in node.keywords if k.arg == "choices")))
    return flags, actions


def command(path, script, args, interfaces, errors, *, template=False):
    flags, actions = interfaces[script]
    options = {a.split("=")[0] for a in args if a.startswith("--")}
    if options - flags:
        errors.append(f"{path} {script} unknown flags {sorted(options - flags)}")
    action = ""
    if actions:
        index = 2 if args[:1] == ["--port"] else 0
        action = args[index] if len(args) > index else ""
        if action not in actions:
            errors.append(f"{path} {script} unknown operation {action!r}")
        if not template and "--port" not in options:
            errors.append(f"{path} {script} no --port")
    if action == "migrate-layout" and "--dry-run" not in options:
        errors.append(f"{path} migration example must use --dry-run")
    if options.intersection({"--legacy", "--v3"}) and action != "export":
        errors.append(f"{path} --legacy or --v3 is only for export")
    if {"--legacy","--v3"} <= options:
        errors.append(f"{path} choose one backup format")
    usb = ""
    if "--command" in args and not template:
        usb = next(iter(args[args.index("--command") + 1:]), "")
        if not supported(usb):
            errors.append(f"{path} unknown USB command {usb!r}")
        if usb.startswith("agent memory "):
            try:
                data = json.loads(usb[len("agent memory "):])
                usb = ("agent memory", data["tool"], tuple(sorted(data)))
            except (ValueError, KeyError, TypeError):
                errors.append(f"{path} malformed agent memory example")
        elif usb.startswith("agent ask "):
            usb = "agent ask"
    board = ""
    if "--board" in args:
        board = next(iter(args[args.index("--board") + 1:]), "")
        if board not in ("$BOARD", "BOARD") and board not in {f.stem for f in (ROOT / "firmware/boards").glob("*.json")}:
            errors.append(f"{path} unknown board {board!r}")
    if not template:
        for i, arg in enumerate(args):
            if (arg in flags - {"--dry-run", "--legacy", "--v3"}
                    and (i + 1 == len(args) or args[i + 1].startswith("--"))):
                errors.append(f"{path} missing argument for {arg}")
    return script, action, sorted(options), usb, board


def examples(path, blocks, interfaces, errors):
    operations = []
    for language, body in blocks:
        if language not in ("sh", "bash", "shell", "zsh", "console"):
            continue
        for line in body.replace("\\\n", " ").splitlines():
            match = re.match(r"\s*(?:\$ )?python3? tools/([\w-]+\.py)\b(.*)", line)
            if match and match[1] == "stability.py":
                # Parse arguments only. Never call main(), open a log or access USB.
                try:
                    with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
                        parsed = stability.command_parser().parse_args(shlex.split(match[2], comments=True))
                    operations.append(("stability", parsed.action, getattr(parsed, "mode", ""),
                                       getattr(parsed, "setup", ""), getattr(parsed, "seconds", 0)))
                except (ValueError, SystemExit):
                    errors.append(f"{path} invalid stability command")
            elif match and match[1] in interfaces:
                try:
                    args = shlex.split(match[2], comments=True)
                except ValueError as exc:
                    errors.append(f"{path} shell quoting: {exc}")
                    continue
                operations.append(command(path, match[1], args, interfaces, errors))
    return operations


def usb_reference(path, text, interfaces, errors):
    script = None
    rows, covered = [], {s: set() for s in SCRIPTS[:2]}
    for line in text.splitlines():
        if line.startswith("[device.py]"):
            script = "device.py"
        if line.startswith("[local-agent-usb.py]"):
            script = "local-agent-usb.py"
        if not line.startswith("|"):
            continue
        for value in re.findall(r"`([^`]+)`", line.split("|")[1]):
            rows.append(value)
            if script:
                args = value.split()
                covered[script].add(args[0])
                command(path, script, args, interfaces, errors, template=True)
            elif not supported(value):
                errors.append(f"{path} unknown USB command {value!r}")
    for tool, names in covered.items():
        if names != interfaces[tool][1]:
            errors.append(f"{path} operation list differs for {tool}")
    for required in ("power status", "power stats", "status", "session trace", "memory status", "memory check", "files status",
                     "perf status", "heap status", "tasks status", "audio stats", "network stats",
                     "storage stats", "camera stats", "memory check --deep", "files inspect", "files finish ID",
                     "wake test on", "memory auto off", "export NEW_FILE --v3", "export NEW_FILE --legacy"):
        if required not in rows:
            errors.append(f"{path} missing command {required}")
    return rows

def table_rows(text):
    return [[c.strip() for c in line.split("|")[1:-1]]
            for line in text.splitlines() if line.startswith("|")]


def architecture(docs, suffix, errors):
    def rows(name):
        return table_rows(docs.get(name + suffix, ""))

    catalog = {}
    for cells in rows("firmware/plugins/README"):
        match = re.match(r"\[`(\w+)`\]\(([^)]+/plugin.json)\)", cells[0])
        if match:
            catalog[match[1]] = (match[2], set(re.findall(r"`(\w+)`", cells[-1])))
    expected = {}
    counts = {}
    for group in ("core", "plugins"):
        manifests = list((ROOT / "firmware" / group).glob("*/plugin.json"))
        counts[group] = len(manifests)
        for file in manifests:
            manifest = json.loads(file.read_text(encoding="utf-8"))
            expected[manifest["id"]] = (f"../{group}/{file.parent.name}/plugin.json",
                                        set(manifest["tools"]))
    if catalog != expected:
        errors.append(f"firmware/plugins/README{suffix} plugin IDs, paths or tool ownership differ")
    tools = set().union(*(item[1] for item in expected.values()))
    home = docs.get("README" + suffix, "")
    if (counts["core"] != 4 or not re.search(r"Four \[core capabilities|四项核心能力", home)
            or f'[{counts["plugins"]} ' not in home or f"[{len(tools)} " not in home):
        errors.append(f"README{suffix} catalog counts differ")
    board_table = rows("docs/hardware-profiles")
    for file in (ROOT / "firmware/boards").glob("*.json"):
        board = json.loads(file.read_text(encoding="utf-8"))
        entries = [r for r in board_table if r[0] == f'`{board["id"]}`']
        switches = board["extensions"]
        if (len(entries) != 1 or len(entries[0]) < 3
                or set(re.findall(r"`(\w+)`", entries[0][1])) != set(switches)
                or set(re.findall(r"`(\w+)`", entries[0][2])) != {k for k, v in switches.items() if not v}):
            errors.append(f'docs/hardware-profiles{suffix} board defaults differ for {board["id"]}')
    storage = rows("docs/storage")
    end = 0
    with (ROOT / "firmware/partitions.csv").open(encoding="utf-8") as stream:
        for name, _, _, offset, size in csv.reader(row for row in stream if not row.startswith("#")):
            start = int(offset, 0) if offset else end
            length = int(size[:-1]) << 20 if size.endswith("M") else int(size, 0)
            end = start + length
            if name in ("nvs", "phy_init"):
                continue
            capacity = f"{length >> 20} MiB" if length % (1 << 20) == 0 else f"{length >> 10} KiB"
            expected_row = [f"`{name}`", f"`0x{start:06X}`", f"`0x{end:06X}`", capacity]
            if not any(row[:4] == expected_row for row in storage):
                errors.append(f"docs/storage{suffix} partition details differ for {name}")
    source = (ROOT / "firmware/core/pikoo_store.cpp").read_text(encoding="utf-8")
    for key in ("page_size", "cache_size", "max_page_count", "journal_mode", "synchronous"):
        setting = re.search(r"PRAGMA " + key + r"=[-\w]+", source)
        if not setting or "`" + setting[0][7:] + "`" not in docs.get("docs/storage" + suffix, ""):
            errors.append(f"docs/storage{suffix} SQLite setting differs for {key}")


def runtime_limits(docs, suffix, errors):
    """Check values in both manuals directly against the compiled policies."""
    def value(file, pattern):
        match = re.search(pattern, (ROOT / "firmware" / file).read_text(encoding="utf-8"))
        if not match:
            errors.append(f"cannot read policy constant in {file}: {pattern}")
            return -1
        return int(match[1])

    store = "core/include/pikoo_store.hpp"
    count = value(store, r"DraftLimit\s*=\s*(\d+);")
    kib = value(store, r"DraftKiB\s*=\s*(\d+);")
    quiet = value("plugins/interaction/camera_companion.hpp", r"QuietMs\s*=\s*(\d+);") // 1000
    dual = value("core/pikoo_agent.cpp", r"now - effective_ >= (\d+);") // 1000
    zh = suffix == ".zh-CN.md"
    controls = "docs/audio-board" + suffix
    rows = (("| 状态 | 长按 K1 一秒 | 短按 K2 | 短按 K3 |",
             "| 待机 | 拨打 Live | 无动作 | 打开相册 |",
             "| 视频通话 | 挂断 | 本地存一张照片 | 无动作 |") if zh else
            ("| State | Hold K1 for 1 s | Tap K2 | Tap K3 |",
             "| Standby | Start Live | No action | Open album |",
             "| Video call | Hang up | Save one frame locally | No action |"))
    if not all(row in docs.get(controls, "").splitlines() for row in rows):
        errors.append(f"{controls} round-board control table differs from K1 call, K2 photo, K3 album")
    source = (ROOT / "firmware/platform/esp32/main/device_controls.inc").read_text(encoding="utf-8")
    profiles = set(re.findall(r'"(pikoo-k1-(?:qvga|live)-v[0-9]+)"', source))
    if len(profiles) != 2 or not all(p in docs.get("docs/stability" + suffix, "") for p in profiles):
        errors.append(f"docs/stability{suffix} round-board video profiles differ from firmware")
    path = "docs/storage" + suffix
    if "PIKOO4-SHA256" not in docs.get(path, ""):
        errors.append(f"{path} native backup header is missing")
    pattern = (r"自动草稿上限为 (\d+) 条，内容预算为 (\d+) KiB" if zh else
               r"Automatic drafts accept up to (\d+) entries within a (\d+) KiB")
    if re.findall(pattern, docs.get(path, "")) != [(str(count), str(kib))]:
        errors.append(f"{path} queue budget differs from firmware")
    delay_ms = value("plugins/interaction/camera_companion.hpp", r"uint64_t DelayMs = (\d+);")
    opening = f"{delay_ms / 1000:g}"
    checks = [
        ("dualeye", r"DualEye 空闲 (\d+) 秒" if zh else r"DualEye sessions close after (\d+) seconds", dual),
        ("dualeye", r"的 (\d+) 秒空闲计时在共享视频时照常进行" if zh else
         r"the (\d+)-second idle timer runs even while sharing video", quiet),
        ("conversation-lifecycle", r"实际开麦 \| 约 (\d+(?:\.\d+)?) 秒" if zh else
         r"Mic ready \| About (\d+(?:\.\d+)?) s", opening),
        ("camera", r"通话在 (\d+) 秒无交流后道别" if zh else r"Live says goodbye after (\d+) quiet seconds", quiet),
        ("conversation-lifecycle", r"任务结束后计时 (\d+) 秒" if zh else
         r"After speech and work finish, count (\d+) quiet seconds", quiet),
    ]
    for page, pattern, expected in checks:
        path = "docs/" + page + suffix
        if re.findall(pattern, docs.get(path, "")) != [str(expected)]:
            errors.append(f"{path} idle policy differs from firmware ({expected} s)")


def release_guides(docs, pages, errors):
    """Keep the two install guides in sync with the downloadable image."""
    version = (ROOT / "VERSION").read_text(encoding="ascii").strip()
    url = f"https://github.com/skiyo/pikoo/releases/tag/v{version}"
    archive = f"pikoo-waveshare-audio-v1.1-{version}.zip"
    commands = []
    report = (ROOT / "firmware/platform/esp32/main/runtime_report.hpp").read_text(encoding="utf-8")
    names = set(re.findall(r'put\("(?P<name>rtc_[a-z_]+)"', report))
    for path, text in docs.items():
        if path.startswith("docs/") or path.startswith("README"):
            for tag in re.findall(r"(?:/releases/tag/v|pikoo-waveshare-audio-v1\.1-)([0-9]+\.[0-9]+\.[0-9]+(?:-rc\.[0-9]+)?)", text):
                if tag != version:
                    errors.append(f"{path} stale public version {tag}")
    for suffix in SUFFIXES:
        path = "docs/usb" + suffix
        fields = set(re.findall(r"`(rtc_[a-z_]+)`", docs.get(path, "")))
        for key in ("rtc_ticket_ms", "rtc_ready_ms", "rtc_first_audio_ms", "rtc_first_voice_ms",
                    "rtc_handshake_ms", "rtc_close_ms", "rtc_close_ack", "rtc_usage_valid",
                    "rtc_usage_ms", "rtc_usage_final", "rtc_video_unchanged", "rtc_video_refresh",
                    "rtc_video_sample_us", "rtc_video_encode_ms", "rtc_video_encoded"):
            if key not in fields or key not in names:
                errors.append(f"{path} missing Live counter {key}")
        for base in ("README", "docs/README", "docs/release", "docs/quick-install"):
            path = base + suffix
            if f"]({url})" not in docs.get(path, ""):
                errors.append(f"{path} release tag differs from VERSION")
        path = "docs/quick-install" + suffix
        blocks = pages.get(path, ((), (), ()))[2]
        commands.append([s for lang, s in blocks if lang == "sh"])
        if (docs.get(path, "").count(archive) < 2 or
                f"ZIP={archive}" not in "".join(commands[-1]).splitlines()):
            errors.append(f"{path} archive name differs from VERSION")
    if commands[0] != commands[1]:
        errors.append("docs/quick-install bilingual shell instructions differ")


def audit(docs):
    errors = []
    pages = {p: markdown(p, text, errors) for p, text in docs.items()}
    pairs = navigation(pages, errors)
    release_guides(docs, pages, errors)
    interfaces = {s: interface(s) for s in SCRIPTS}
    for base in sorted(pairs):
        operations = [examples(base + s, pages.get(base + s, ((), (), ()))[2], interfaces, errors)
                      for s in SUFFIXES]
        if operations[0] != operations[1]:
            errors.append(f"{base} bilingual example operations or options differ")
    rows = []
    for i, suffix in enumerate(SUFFIXES):
        architecture(docs, suffix, errors)
        runtime_limits(docs, suffix, errors)
        path = "docs/usb" + suffix
        rows.append(usb_reference(path, docs.get(path, ""), interfaces, errors))
        # Check localized warning cues before affected actions. Wording still needs human review.
        for page, action, en, zh in (
            ("quick-install", "tools/device.py configure", "replaces the complete device configuration", "替换全部设备配置"),
            ("quick-install", "tools/device.py install", "Installation replaces", "首装将替换"),
            ("firmware", "tools/local-agent-usb.py --port PORT forget", "Remove credentials only", "仅在需要删除凭证时"),
            ("firmware", "tools/device.py restore", "overwrites all 16 MiB", "此操作覆盖全部 16 MiB"),
            ("usage", "--command 'agent ask ", "may charge", "产生费用"),
            ("usb", "`wake`", "incur charges", "产生费用"),
            ("usb", "`memory forget ID`", "Back up before", "更改记录前先备份"),
            ("usb", "`install --board", "overwrite data", "覆盖数据"),
            ("files", "`files enable`", "Anyone holding the card", "持卡人可以直接读取"),
            ("storage", "tools/device.py migrate-layout", "until physical", "断电验证前"),
        ):
            text = docs.get("docs/" + page + suffix, "")
            # Local preflight is safe. Require the warning before the first actual write.
            if page == "firmware" and action == "tools/device.py restore":
                text = "\n".join(s for s in text.splitlines() if "--dry-run" not in s)
            if not 0 <= text.find((en, zh)[i]) < text.find(action):
                errors.append(f"docs/{page}{suffix} missing prior warning for {action}")
    if rows[0] != rows[1]:
        errors.append("docs/usb bilingual command tables differ")
    diagrams = sum(lang == "mermaid" for _, _, blocks in pages.values() for lang, _ in blocks)
    return errors, f"{len(pages)} pages, {len(pairs)} language pairs, {diagrams} Mermaid blocks"


if __name__ == "__main__":
    issues, summary = audit(tracked())
    for issue in issues:
        print(issue, file=sys.stderr)
    print(f"Documentation: {summary}, {len(issues)} errors")
    sys.exit(bool(issues))

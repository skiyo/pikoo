# 配置参考

[English](configuration.md) | **简体中文** · [文档目录](README.zh-CN.md)

**先分清谁能改什么。** 板型定义编入哪些硬件。USB 配置工具替换私有设定，可导入 [AGENT.md 示例](../examples/AGENT.example.md)。设备开关可覆盖启动选择。[共享记忆](context-memory.zh-CN.md)和 [SD 授权](files.zh-CN.md)各自独立管理。写入前保存完整 JSON 与 Markdown 的私有副本，重启后可能启用联网服务。

## 决定要接入什么

先试 [USB 离线记忆](local-agent.zh-CN.md)。语音使用 Wi-Fi 和 Live，工具任务增加 LLM，联网检索增加 Search。通话前了解[画面共享控制](camera.zh-CN.md)。

板型配置选择硬件，[Skill](../firmware/plugins/README.zh-CN.md) 在能力可用时提示模型如何使用。只有已编入的扩展才能实际启用。修改 `agent.instructions` 无法增加相机，也不能授权上传。

配置是一份完整、有版本号的 JSON，保存在 Git 仓库外，通过 USB 写入设备。从 [device.example.json](../examples/device.example.json) 开始；示例域名和 `YOUR_...` 只是占位内容，不是可直接使用的服务。

板型 JSON 随源码，用于构建；`device.json` 在设备上配置 Agent、网络、服务及已编入的插件。USB `extension` 命令单独保存本机覆盖。三处配置各自生效。

## 配置流程

圆板视频通话建议从[视频示例](../examples/device.video.example.json)开始，也可以运行设置助手，按提示填入 HTTPS CONNECT 代理。代理留空时只使用语音。

私有配置可以从[完整示例](../examples/device.example.json)另存，或用 `tools/configure.py --init` 创建一个新文件。更新服务配置需要完整 JSON，导出家庭数据时会排除服务配置。Wi-Fi、服务端点和模型可以在 USB 配置更新时一起修改。找出对应字段后校验并写入设备。

```sh
python tools/configure.py --config /absolute/private/device.json --dry-run
```

**仅在校验通过后执行。** 以下命令替换私有配置并重启，联网前先核对服务地址。

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json
```

写入后设备重启。校验只检查格式和边界。联网任务另外需要可用的 Wi-Fi、设备时间和服务。最小的离线配置为：

```json
{"version": 1}
```

Live、LLM 和 Search 各自配置 `url`、`model` 和凭证。省略不用的服务段。给 Wi-Fi 插件提供网络凭证时填写 `wifi` 段。详细操作见[快速开始](getting-started.zh-CN.md)。

圆板视频使用 `openai_live`、`gpt-live-1.2` 和支持媒体传输的现有 HTTPS 代理。这条路径接受 `wss://api.openai.com/v1/live/sessions` 或 `wss://api.openai.com/v1/live`。沿用已配置的音色，例如 `marin`。升级时保留私有设置。

普通 `llm` 负责委托推理。Live 镜头无需单独的识图凭证。使用前阅读[K1 共享范围](camera.zh-CN.md)。

<a id="wifi-setup"></a>

## 出门换 Wi-Fi

圆板先通过 USB 完成一次私有配置，日后换网只需要手机和屏幕。使用 2.4 GHz 家用网络或手机热点。酒店网页认证、企业账号认证和仅 5 GHz 的网络不适用。

1. 退出通话、相机和作品库。待机时同时按住 **K1 + K2 三秒**，再松开。屏幕显示临时热点的二维码。此时暂停本地语音唤醒。
2. 用手机扫码加入 `PIKOO-` 开头的 WPA2 热点。手机提示网络无法上网时选择保持连接。也可按屏幕上的名称和两行密码手动加入，两行密码连着输入。
3. 加入后扫描第二个二维码，或用浏览器打开 `http://192.168.4.1/`。选附近的 Wi-Fi 或手动填写完整名称，输入密码，点“验证并保存”。更新密码时填同一个网络名。手机页面也可以移除不再使用的网络。
4. Pikoo 最多用 12 秒验证新网络。连接指定路由器并取得 IP 后才写入。屏幕提示 `SAVED` 后自动关闭热点，回到待机。验证或写入失败时保留原列表。获取 IP 不保证能访问模型服务。

同时按住 K1 + K2 三秒或点手机页面“退出”可提前结束。3 分钟无操作会自动退出，页面自动刷新不延长时间。热点限一台手机，每次生成新密码。请由家长操作，避免让他人看到屏幕。配网期间不发起 Live、识图或校时。外出想用同一部手机分享热点时，可先用另一部手机配网，或提前通过 USB 保存热点信息。

### 已保存的网络

Pikoo 最多保存 10 个网络。每次成功连接，包括自动切换到备用网络，都会把该网络移到列表首位。顺序在重启后保留。列表已满时，手机配网页面会显示即将替换的网络。新网络验证并保存成功后，才自动移除最久没连过的那个。更新同名网络的密码不会挤掉其他网络。取消、超时、验证或写入失败都保留原列表和顺序。

圆板待机关闭无线电，需要联网时先试上次成功的网络，失败后扫描其他已保存的网络，按信号强度尝试。不会自动连接陌生网络或开启配网热点。语音连接仍共用原有 20 秒总预算，列表较长时可能来不及尝试全部网络。

首次启动新版固件时，旧的 `wifi.ssid` 和 `wifi.password` 自动迁移到 `agent_secret` 的独立网络列表。手机修改不触碰服务密钥、代理或家庭数据。所有支持 Wi-Fi 的板型都可以通过 USB 管理网络。以下是私有配置中的一个片段，示例值均为虚构。

```json
{"wifi":{"networks":[{"ssid":"Home-24","password":"example-home"},{"ssid":"Trip-24","password":"example-trip"}]}}
```

**写入前检查覆盖范围。** 传入 `--config` 会替换其他服务配置，请使用完整私有文件。省略 `wifi` 会保留设备上的网络列表。旧式单组写法会新增或更新对应名称并将其放在首位。USB 不验证连接，列表已满时不能用单组写法添加新名称。此时可用手机配网，或明确指定完整列表。`wifi.networks` 数组会替换整个列表，空数组清空所有网络。两种写法不能混用。USB 校验只检查格式，写入前核对密码。手机改动不会同步到电脑上的私有文件。

## 导入私有 AGENT.md

把[中文模板](../examples/AGENT.example.md)复制到 Git 之外，命名为 `AGENT.md`，用 UTF-8 编辑。它由 `--agent-file` 显式导入。仓库开发说明 `AGENTS.md` 不参与此流程。

```markdown
## 基本设置

名称 = Pikoo
读音 = pī kū
英文读音 = PEE-koo
语言 = zh-CN
时区 = Asia/Shanghai
国家 = 中国
城市 =
```

- **名字**写作 Pikoo。普通 Live 对话和推理请求会带上读音提示。中文自称 `pī kū`，两个音节都读第一声，也接受别人叫 `pī kōu`。要换成后一种自称，修改“读音”一行。实际发音取决于语音模型。这个设置不改变作品逐字朗读模式、[本地唤醒模型](../models/hi-pikoo/README.zh-CN.md)或唤醒开关。
- **时区**用于时钟、天气日期和按天查找照片。填写常用城市可以补充当地天气查询。常用地点不表示实时定位，临时出行直接说目的地即可。
- **人格、交流习惯、陪伴规则**合并为 `agent.instructions`。填写其中任意一段就会替换整段角色指令。请勿写入私人信息。
- **家庭成员**每人一行，例如 `- 小林，爱画画`。也支持“家庭资料”或“个人资料”。非空内容替换全部只读 `agent.profile`。设备按问题选取相关资料。语音、工具和自动记忆不能更改这些设定。

用 `- 小林，称谓=姐姐，8岁` 这样的格式可按称谓查询，年龄可省略。问家庭成员时只列称谓，问“姐姐几岁”只取称谓和年龄。问姓名时，对应姓名可能会传给模型。年龄按填写的值使用，需要时手动更新。

在家庭资料中用 `- 仅本机，私密词甲，私密词乙` 标记需要保护的词，使用中文逗号分隔。设备将其保存在私有配置中，排除在家庭问答提示之外，并跳过包含这些词的自动对话摘要。这个设置不会过滤用户主动说出或发送的语音、照片和文本。整机备份仍包含私有配置。

只用模板中支持的二级标题，每行一个 `键 = 值`。未知标题、未知设置、重复键和超限内容都会被拒绝。模板已填入中国和北京时间，导入前按实际情况修改，或留空保留旧值。

**只更新 Agent** 时，已配置的设备需要支持此功能的固件。预检只检查文件，不读取设备。正式写入会进入静音维护并重启，保留服务密钥、代理、Wi-Fi、插件、音量上限和未填写的字段。旧固件会拒绝独立更新。

```sh
python tools/device.py configure --port PORT --agent-file /absolute/private/AGENT.md --dry-run
```

核对设置后再写入。重启后可能启用已配置的服务。

```sh
python tools/device.py configure --port PORT --agent-file /absolute/private/AGENT.md
```

**同时替换服务配置** 时，传入完整私有 JSON。Markdown 的非空设置优先。两份文件都没有提供家庭资料、国家、城市或时区时，新固件保留设备上对应的值。要清除资料或地点，在 JSON 中显式填空字符串，同时把 Markdown 对应项留空。

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json --agent-file /absolute/private/AGENT.md --dry-run
```

**仅在校验通过后执行。** 以下命令替换私有配置并重启，联网前先核对服务地址。

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json --agent-file /absolute/private/AGENT.md
```

以后重新配置时也要传入该文件，或在私有 JSON 中保留对应字段。角色指令每次连接都会提供给服务商。家庭资料按姓名或家庭成员查询提供。避免把个人信息放到角色段落。语音、工具、自动学习无法修改开发者配置。[记忆开关和额外用量](context-memory.zh-CN.md)

## 按任务选择服务

| 目标 | 所需配置 | 首次验证 |
|---|---|---|
| 本地记忆 | `{"version":1}` | [USB 写入与读回](usage.zh-CN.md) |
| USB 文本或时间 | Wi-Fi、校时、`llm` | `agent ask 今天星期几` |
| 语音任务 | 语音板配置 `live` | 圆板接通音后开口，双眼板等问候。 |
| 天气与检索 | 在 LLM 基础上增加 `search` | 指定城市和日期，核对引用 |
| Live 视频 | 圆板、可用镜头、可确认的屏幕、Live 1.2 和代理 | 长按 K1 开始或结束。另行授权 SD 后，短按 K2 可在本地存图。 |

提供 `agent` 时，必须同时提供 `name` 和 `language`。下面的离线示例设置了音量上限和固定时区。联网设备请先合并到私有配置，单独写入会替换全部服务设置。

```json
{"version":1,"agent":{"name":"Pikoo","language":"zh-CN","timezone":"UTC+08:00","max_volume_db":-6}}
```

各服务 URL 最多 2048 字符。必填模型 ID 为 1～128 个 UTF-8 字节。先执行上面的本地校验，再通过实际请求核对对应服务。本地校验未访问网络。

## 字段与限制

普通字符串限制按 UTF-8 字节计算，另行注明的除外；规范化后的完整文档上限 16 KiB。

| 字段 | 含义与限制 |
|---|---|
| `version` | 整数 `1` |
| `wifi.ssid` | 单组网络名，1–32 字节，2.4 GHz |
| `wifi.networks` | 0–10 组名称和密码，每组遵循相同长度限制，名称不可重复 |
| `wifi.password` | 开放网络可为空，否则 8–63 字节 |
| `agent.name` | 1–64 字节；整个 agent 段省略时默认 Pikoo |
| `agent.language` | 1–32 字节；默认 `en`，中文设为 `zh-CN` |
| `agent.pronunciation` · `agent.pronunciation_en` | 可选读音提示，各为单行，最长 64 字节。Pikoo 默认使用 `pī kū` 和 `PEE-koo`。 |
| `agent.country` · `agent.city` | 可选默认国家与城市，单行，分别最多 64 和 96 字节。用于[天气查询](family-tools.zh-CN.md)。 |
| `agent.instructions` | 可选角色指令，最多 2048 字节 |
| `agent.profile` | 可选只读家庭资料，最多 2048 字节，家庭导出不含此字段 |
| `agent.timezone` | 默认 `Asia/Shanghai`。也支持 `UTC` 或 ±14:00 内的固定偏移 `UTC±HH:MM`，不自动调整夏令时。 |
| `agent.max_volume_db` | 整数 −50 至 0，默认 0。限制重启时读回的增益及新的调节请求。应用上限前，圆板新装为 −6 dB，双眼板为 −24 dB。 |
| `live.protocol` | 默认 `openai_live` |
| `live.url` | 完整 WSS 地址，最多 2048 字符 |
| `live.api_key` | 该服务密钥；为空时不发送 Authorization |
| `live.model` | 提供 `live` 段时必填，最多 128 字节 |
| `live.voice` | 音色 ID，默认 `marin`，最多 64 字节 |
| `live.audio_rate` | 整数 `16000` 或 `24000`，默认 16000 |
| `llm.protocol` | 默认 `openai_responses`，也支持 `openai_chat_completions` |
| `llm.url`、`api_key`、`model` | 独立的完整 HTTPS 地址、密钥和模型 |
| `search.url`、`api_key`、`model` | 完整 HTTPS 搜索地址、独立密钥与模型。Responses 需要支持托管 `web_search` 并指定模型。 |
| `search.enabled` | 可选布尔值。填写地址即启用，显式设为 `false` 可暂停调用 |
| `search.protocol` | 默认 `openai_responses`，也支持 `tavily` 和 `deepseek`，后二者无需指定模型。 |
| `search.direct` | 默认 `false`，沿用设备网络配置。只有 DeepSeek 官方搜索接口接受 `true`。 |
| `search.extract_url` | 仅 Tavily 可选，需与搜索地址同主机、同有效端口且使用 HTTPS。启用 `read_webpage`。 |
| `plugins.<id>.enabled` | 可选启动设置，布尔值。见[插件开关的生效顺序](#插件开关的生效顺序) |
| `network.proxy_url` | 可选 HTTPS 代理源地址，不带路径或查询参数 |
| `network.proxy_basic` | 可选 username:password 的 Base64，要求同时配置代理地址 |

API 密钥和代理凭证最多 1024 个非空白可打印 ASCII 字符。URL 不能嵌入用户名、密码或 fragment，也不应在查询参数中填写密钥。不支持自定义鉴权头或自定义 CA。修改字段时建议保留示例中完整的 `agent` 配置段。

### 插件开关的生效顺序

默认构建编入板型 JSON 的 `extensions` 键，值是启动默认值。例如圆板 `"sd": false` 表示已编入但启动关闭。`--no-sd` 会裁去该插件。USB 和 `device.json` 只能停用或恢复已编入的插件。运行时按以下顺序取第一个设置。

1. 通过 USB 保存的开关覆盖，记录在设备的 `extensions` NVS 命名空间。
2. 私有 `device.json` 中的 `plugins.<id>.enabled`。
3. 板型默认值。

```json
{"version":1,"plugins":{"volume":{"enabled":false}}}
```

`plugins` 可省略，最多 16 项。ID 长 1–15 字符，以小写字母开头，可用小写字母、数字、下划线和连字符。每项只有布尔型 `enabled` 字段。重新写入 `device.json` 后，USB 覆盖仍优先。用 `extension <id> default` 清除该插件的 USB 覆盖。操作命令见[使用指南](usage.zh-CN.md#usb-设置与恢复)。

`PIKOO_EXTENSIONS` 中，`absent` 表示未编入，`disabled` 表示自身或依赖的开关已关闭，`ready` 表示驱动已就绪，`unavailable` 表示当前不可用。Wi-Fi 还会报告 `needs_config` 和 `connecting`。插件的驱动就绪状态与服务鉴权分别检查。

`drivers` 列构建时选定的实例，`interaction_preset` 和 `display_view` 列所选交互和画面。运行时开关、就绪状态和服务配置要继续分别核对。

## 协议兼容要求

| 角色 | 协议 | 必须支持的行为 |
|---|---|---|
| 语音 | `openai_live` | WSS、客户端委派、输入输出转写、单声道 PCM16、Decisions 交互事件 |
| 圆板视频 | `openai_live` | WebRTC 承载 PCMU、抽样 H.264 和控制消息 |
| 推理 | `openai_responses` | Responses 请求、函数调用、完成输出、工具结果 |
| 推理 | `openai_chat_completions` | 非流式 Chat Completions、函数工具、工具结果消息 |
| 搜索 | `openai_responses` | 支持托管 `web_search` 的 Responses 和可用引用 |
| 搜索 | `tavily` | 支持结果检索及可选的同源网页提取 |
| 搜索 | `deepseek` | [DeepSeek 文本搜索](https://api-docs.deepseek.com/zh-cn/guides/search/)，保留标题、HTTPS 来源与摘要 |

普通 WebSocket、推理和搜索使用配置的完整地址。圆板视频有专用路径。配置 `openai_live`、`gpt-live-1.2`、媒体代理和 `wss://api.openai.com/v1/live` 或 `wss://api.openai.com/v1/live/sessions` 时，视频通话向 `https://api.openai.com/v1/live/connections` 提交一次建连请求，再通过已批准的代理传输 WebRTC。保持现有服务密钥和音色即可。待机不申请连接。详见[媒体流程](parallel-vision.zh-CN.md)和[开销记录](usb.zh-CN.md#live-receipts)。

[OpenAI Live WebSocket](https://developers.openai.com/api/reference/resources/live/primary-websocket) · [OpenAI Responses](https://developers.openai.com/api/reference/resources/responses/methods/create) · [OpenAI Web Search](https://developers.openai.com/api/docs/guides/tools-web-search?api-mode=responses)

## 推理与搜索示例

以下仅为配置片段，需要替换完整私有 JSON 中对应部分，不能独立用于安装：

```json
{"llm":{"protocol":"openai_chat_completions","url":"https://llm.example.com/v1/chat/completions","api_key":"YOUR_LLM_KEY","model":"YOUR_LLM_MODEL"}}
```

```json
{"search":{"url":"https://search.example.com/v1/responses","api_key":"YOUR_SEARCH_KEY","model":"YOUR_SEARCH_MODEL"}}
```

停用 Search 时，设备不向模型提供 `web_search` 和 `weather_forecast`。已启用的服务仍可能返回 `search_unavailable`。只有同源 Tavily 提取配置会提供 `read_webpage`。[工具参考](family-tools.zh-CN.md)

### 单独使用 DeepSeek 搜索

Pikoo 使用 [Live 客户端委派](https://developers.openai.com/api/docs/guides/live-delegation)，本地 Agent 可另外发起 HTTPS 搜索请求。切换搜索服务时，Live、推理、记忆工具及其网络设置保持原样。

支持该功能的固件可用 `--search-file` 替换整个搜索配置段和密钥。请先私下备份原搜索配置。文件只写下面这层对象，使用单独的 DeepSeek 密钥，放在仓库外。

```json
{"protocol":"deepseek","url":"https://api.deepseek.com/v1/tools/search","direct":true,"api_key":"YOUR_DEEPSEEK_KEY"}
```

下面的命令仅在本机预检。去掉 `--dry-run` 后，设备会进入维护模式、写入搜索配置并重启。请勿同时使用 `--config` 或 `--agent-file`。

```sh
python3 tools/device.py configure --port "$PORT" --search-file "$HOME/.config/pikoo/search.json" --dry-run
```

启用 `direct: true` 后，设备直接与 DeepSeek 建立验证证书的 TLS 连接，跳过配置中的 CONNECT 代理。请求只含搜索词、`count: 3` 和 `need_content: false`。搜索词可能包含个人信息或天气查询地点。推理服务会收到摘要和来源链接。联网调用可能计费。请求失败时保持原路由，不自动改用其他服务。发起搜索后可在 [network stats](usb.zh-CN.md#只读性能计数器) 核对 `search.route` 和 `backend.route`。

DeepSeek 返回的链接可能带页内定位（如 `#:~:text=`）。设备去掉定位后再校验来源，保留页面路径和查询参数。服务地址仍禁止包含 `#`。HTTP 200 只表示请求成功，验收时还应核对答案和来源链接。

## 网络、凭证与语言

默认 `network: {}`，直接建立经过证书验证的 TLS。可选配置标准 HTTPS CONNECT 代理源地址。代理凭证只用于外层连接，服务密钥通过服务 TLS 发送，各请求独立构造鉴权。API 不跟随重定向，避免携带凭证访问其他位置。

`agent.language: zh-CN` 控制中文对话，`en` 为默认英文。设置助手的 `--language` 仅改变交互提示，与设备配置独立。修改名称不会重新训练英文唤醒词；角色指令也不能添加尚未实现的工具或协议。

[快速开始](getting-started.zh-CN.md) · [常见问题](faq.zh-CN.md) · [安全说明](../SECURITY.zh-CN.md)

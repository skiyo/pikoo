# 配置参考

[English](configuration.md) | **简体中文**

配置是一份完整、有版本号的 JSON，保存在 Git 仓库外，通过 USB 写入设备。从 [device.example.json](../examples/device.example.json) 开始；示例域名和 `YOUR_...` 只是占位内容，不是可直接使用的服务。

## 配置流程

1. 复制示例，或执行 `python tools/configure.py --init /absolute/private/device.json --language zh-CN`。
2. 联网任务需要 Wi-Fi 和推理。需要语音时填写 Live，需要搜索时启用对应服务。
3. 执行 `python tools/configure.py --config /absolute/private/device.json --dry-run`。
4. 执行 `python tools/device.py configure --port PORT --config /absolute/private/device.json`。
5. 配置命令写入服务设置后重启。查询状态，使用语音前取消静音。

每次更新提交完整配置，不是局部 JSON 补丁。私密保存源文件，便于轮换密钥或更换网络。校验不调用 API。设备使用可更新的普通 `agent_secret` NVS，家庭数据导出不含这些设置。

Agent 内置 Live、LLM 与 Search。三个服务各自填写 `url`、`model` 和 `api_key`，可使用不同端点和凭证。未配置的服务可以整段省略，离线只用本地记忆时可从 `{"version":1}` 开始。Wi-Fi 由独立插件提供，`wifi` 只在使用该插件时需要配置。板级扩展的 USB 覆盖开关另存于设备。见[板型与外设](hardware-profiles.zh-CN.md)。

## 字段与限制

普通字符串限制按 UTF-8 字节计算，另行注明的除外；规范化后的完整文档上限 16 KiB。

| 字段 | 含义与限制 |
|---|---|
| `version` | 整数 `1` |
| `wifi.ssid` | 配置 Wi-Fi 时必填，1–32 字节，使用 2.4 GHz Wi-Fi |
| `wifi.password` | 开放网络可为空，否则 8–63 字节 |
| `agent.name` | 1–64 字节；整个 agent 段省略时默认 Pikoo |
| `agent.language` | 1–32 字节；默认 `en`，中文设为 `zh-CN` |
| `agent.instructions` | 可选角色指令，最多 2048 字节 |
| `live.protocol` | 默认 `openai_live` |
| `live.url` | 完整 WSS 地址，最多 2048 字符 |
| `live.api_key` | 该服务密钥；为空时不发送 Authorization |
| `live.model` | 提供 `live` 段时必填，最多 128 字节 |
| `live.voice` | 音色 ID，默认 `marin`，最多 64 字节 |
| `live.audio_rate` | 整数 `16000` 或 `24000`，默认 16000 |
| `llm.protocol` | 默认 `openai_responses`，也支持 `openai_chat_completions` |
| `llm.url`、`api_key`、`model` | 独立的完整 HTTPS 地址、密钥和模型 |
| `search.url`、`api_key`、`model` | 支持托管 `web_search` 的完整 Responses HTTPS 地址、独立密钥和模型 |
| `search.enabled` | 可选布尔值。填写地址即启用，显式设为 `false` 可暂停调用 |
| `search.protocol` | 默认 `openai_responses` |
| `plugins.<id>.enabled` | 可选启动设置，布尔值。设备保存的 USB 开关优先，见[插件 SDK](plugin-sdk.zh-CN.md) |
| `network.proxy_url` | 可选 HTTPS 代理源地址，不带路径或查询参数 |
| `network.proxy_basic` | 可选 username:password 的 Base64，要求同时配置代理地址 |

API 密钥和代理凭证最多 1024 个非空白可打印 ASCII 字符。URL 不能嵌入用户名、密码或 fragment，也不应在查询参数中填写密钥。不支持自定义鉴权头或自定义 CA。修改字段时建议保留示例中完整的 `agent` 配置段。

## 协议兼容要求

| 角色 | 协议 | 必须支持的行为 |
|---|---|---|
| 语音 | `openai_live` | WSS、客户端委派、输入输出转写、单声道 PCM16、Decisions 交互事件 |
| 推理 | `openai_responses` | Responses 请求、函数调用、完成输出、工具结果 |
| 推理 | `openai_chat_completions` | 非流式 Chat Completions、函数工具、工具结果消息 |
| 搜索 | `openai_responses` | 支持托管 `web_search` 的 Responses 和可用引用 |

固件使用配置的**完整 endpoint**，不自动添加 `/v1`，不根据域名猜协议，也不跟随 API 重定向。文字聊天服务不能自动替代 Live。模型与音色权限应向对应服务商确认，因此公开示例不固定具体商业模型名称。

[OpenAI Live WebSocket](https://developers.openai.com/api/reference/resources/live/primary-websocket) · [OpenAI Responses](https://developers.openai.com/api/reference/resources/responses/methods/create) · [OpenAI Web Search](https://developers.openai.com/api/docs/guides/tools-web-search?api-mode=responses)

## 推理与搜索示例

以下仅为配置片段，需要替换完整私有 JSON 中对应部分，不能独立用于安装：

```json
{"llm":{"protocol":"openai_chat_completions","url":"https://llm.example.com/v1/chat/completions","api_key":"YOUR_LLM_KEY","model":"YOUR_LLM_MODEL"}}
```

```json
{"search":{"url":"https://search.example.com/v1/responses","api_key":"YOUR_SEARCH_KEY","model":"YOUR_SEARCH_MODEL"}}
```

搜索服务未配置或暂停时，`web_search` 返回不可用。有 Tavily 配置的旧设备仍可读取原设置。旧配置中的 `extract_url` 只对同源 HTTPS 的 Tavily 提取端点有效。

## 网络、凭证与语言

默认 `network: {}`，直接建立经过证书验证的 TLS。可选配置标准 HTTPS CONNECT 代理源地址。代理凭证只用于外层连接，服务密钥通过服务 TLS 发送，各请求独立构造鉴权。API 不跟随重定向，避免携带凭证访问其他位置。

`agent.language: zh-CN` 控制中文对话，`en` 为默认英文。设置助手的 `--language` 仅改变交互提示，与设备配置独立。修改名称不会重新训练英文唤醒词；角色指令也不能添加尚未实现的工具或协议。

[快速开始](getting-started.zh-CN.md) · [常见问题](faq.zh-CN.md) · [安全说明](../SECURITY.zh-CN.md)

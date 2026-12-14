# 上下文、清单与共享记忆

[English](context-memory.md) | **简体中文** · [文档目录](README.zh-CN.md)

刚聊完火箭，孩子追问“它为什么会动？”回答可以用到**近期上下文**。“把硬纸板加入购物清单”会修改**清单**。“记住小林喜欢行星”明确要求保存一条**记忆**，以后可以查找和更正。

同一台设备上的记录由大家共享。做实验时可用虚构名字。家长可以[通过 USB 检查和移除测试记录](usage.zh-CN.md#尝试本地工具)。明确结束对话会清除近期上下文，已保存的记忆和清单仍然保留。[记忆 Skill](../firmware/core/memory/SKILL.md) · [数据流向](../SECURITY.zh-CN.md)

| 内容 | 上限 | 生命周期 |
|---|---|---|
| 购物清单、待办 | 各 32 项 | 按准确文本修改，清空须确认 |
| 结构化记忆 | 128 条，正文最多 512 个 UTF-8 字节 | 持久保存，设备使用者共享 |
| 近期上下文 | 24 个片段，每段最多 512 字节 | 普通空闲休眠保留，显式结束清理 |
| 清单与记忆写回执 | 合计保留最近 32 个调用 ID | 和修改一起保存。重试可能返回 `already_applied`。 |

以上四类数据共用 **48 KiB** 序列化快照。较长记录可能在达到条数上限前用完空间。临时动作和身体回执的[保留时间](family-tools.zh-CN.md)不同。

## 写入与检索

```mermaid
flowchart TD
    Q["最新请求"] --> W{"明确要求修改？"}
    W -->|是| V["核对字段、ID、确认和容量"]
    V --> B["写入另一槽并读回"]
    B -->|校验通过| F["切换当前槽并返回回执"]
    B -->|失败| O["保留原快照"]
    W -->|查询| S["对命中的记录排序"]
    S --> T["最多返回五条参考记录"]
    T --> I["按请求使用 ID 更正或删除"]
    I --> V
```

在[USB 静音待机](firmware.zh-CN.md)下用测试数据尝试以下命令。第一条会写入偏好，后续修改请使用实际返回的 ID。[完整清理练习](usage.zh-CN.md#尝试本地工具)

```text
agent memory {"tool":"memory_save","type":"preference","subject":"Lin","key":"favorite_fruit","value":"apples","tags":["fruit","苹果"]}
agent memory {"tool":"memory_search","query":"苹果"}
agent memory {"tool":"memory_list","type":"preference","offset":0}
```

- 六种类型为 `profile`、`preference`、`relationship`、`fact`、`experience`、`instruction`。保存的指令也只作为参考。记录不能认证说话人或授权操作。
- `subject` 和 `key` 分别最多 96 字节。最多 8 个标签，每个最多 64 字节。`mem_…` 是稳定记录 ID，修改后序号递增。设备未校时时，时间戳可能为空。
- 搜索使用正文、标签、中文相邻字符和英文单词。先用具体关键词检索，再核对归属和 ID。列表每页五条，增大 `offset` 翻页。更正、删除和清空会清理已保存的近期上下文，避免沿用旧答案。
- 遇到相关的个人问题，Agent 可以把命中记录放入 LLM 请求。天气可以使用 `type` 为 `profile`、`key` 为 `default_city` 的记录。保存默认城市前要征得用户明确同意。[隐私说明](../SECURITY.zh-CN.md)

## 存储与恢复

Flash 中的 `agent_data` 包含两个家庭快照槽，`agent_secret` 保存包括网络和服务凭证在内的私有配置，普通 `nvs` 保存设备偏好及 USB 覆盖。以上数据都不在可选存储卡上。复核照片留在内存。

全新存储从空数据开始。继续读取有效的 **v2** 快照，后续写入同时保存代次、长度和校验值。第一次写入后若未能提交指针，仅在只有 A 槽、数据验证通过且符合首次写入条件时恢复。指针冲突或已提交数据损坏时不自动选旧槽。此时 `memory_mode=session_only`，有有效配置的设备仍可语音聊天，持久化工具停用，断开后清理临时上下文。

先[备份完整 Flash](firmware.zh-CN.md)。正常存储可用 `export` 导出快照。仅当存储不可用时，可由设备管理员显式执行 `python tools/local-agent-usb.py --port PORT recover /absolute/private/family.json`，这会将选定的 v2 快照写入设备并切换当前槽。先检查快照中是否有后来删除的内容。看到成功回执后重启，再核对 `memory_mode=persistent`。恢复失败时保留备份，切勿自动擦除分区。

导出文件不含凭证，仍有隐私内容。[导入](firmware.zh-CN.md)会替换目标快照。[记录实现](../firmware/core/memory.inc) · [Flash 存储](../firmware/platform/esp32/main/agent_storage.cpp)

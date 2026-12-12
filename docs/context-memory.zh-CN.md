# 上下文与记忆

[English](context-memory.md) | **简体中文**

所有板型共用板载家庭数据存储。USB 静音待机可操作离线显式记忆，见[临时条目的写入与清理](usage.zh-CN.md#尝试本地工具)。购物清单和待办各最多 32 项，显式记忆最多 128 项，每项最多 512 UTF-8 字节。有界上下文最多 24 个片段，完整快照最多 48 KiB。

板型 JSON 与芯片驱动选择独立于这套数据。更换已有插件组合或更新同板型应用时，离线记忆仍走 `agent_data`。USB 覆盖放在偏好区，写入新的 `device.json` 后继续按优先级生效。 [配置参考](configuration.zh-CN.md#插件开关的生效顺序)

## 区分不同存储

| 位置 | 内容与生命周期 |
|---|---|
| 板载 Flash 的 `agent_data` | 购物清单、待办、显式记忆、写入回执及有界短期上下文 |
| 板载 Flash 的 `agent_secret` | 独立更新的 Wi-Fi、服务配置及插件启动设置 |
| 板载 Flash 的普通 `nvs` | 设备偏好及插件 USB 开关覆盖 |
| Audio Board 的 `/sdcard` | 存储卡插件的挂载目录。Agent 的记忆和配置仍保存于板载 Flash。 |

长久记忆只按明确请求写入。显式结束会话清理短期上下文，普通空闲休眠保留。双槽提交在写入失败时保留前一快照。数据共用快照容量，空间不足时返回错误。家庭导入替换快照，家庭导出排除凭证。见[USB 维护](firmware.zh-CN.md)。

## 持久化的边界

双槽用于抵御不完整的软件提交，不替代私有备份，也不保证覆盖所有 Flash 或断电故障。导入或清空前先导出。完整 Flash 备份含凭证和数据；家庭导出不含凭证，但仍是私有内容。导入为替换而非合并，命令与重启要求见 [USB 维护](firmware.zh-CN.md)。

当前只提供设备共享存储，不提供按说话人授权、自动同步、跨设备冲突解决或环境对话自动学习。

## v2 快照与检索

首次读取 v1 时，将每条文本转成有稳定 ID 的记录，保留原清单、历史和回执。写入另一槽并读回验证后再切换。旧固件不能读取 v2，回退前请保留升级前备份。容量按整个快照计算，写满后拒绝新增，已有长期记忆保持不变。

`memory_save` 仅在明确要求时写入。类型包括 `profile`、`preference`、`relationship`、`fact`、`experience`、`instruction`。时间未同步时留空，以本地序号排序。按需检索中文相邻字符、英文词、标签和结构化字段。`memory_search` 最多返回五条，`memory_list` 支持类型和偏移量。按 ID 调用 `memory_update` 或 `memory_forget`，`memory_clear` 需要明确确认。纠正和删除清除已保存的近期上下文。照片只在内存中复核，识图文字可用于本轮追问。家庭成员归属不清时先询问。

```text
agent memory {"tool":"memory_search","query":"恐龙"}
agent memory {"tool":"memory_list","type":"profile","offset":0}
```

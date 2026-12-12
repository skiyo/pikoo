# 工具

[English](family-tools.md) | **简体中文**

`family_list` 管理 `shopping` 和 `todo`，`family_memory` 管理 `memory`。操作为 `list`、`add`、`remove`、`replace`、`clear`。修改按精确条目文本执行；替换须提供新文本，清空须 `confirmed=true`。提交前校验参数与容量。

所有板型都注册 `web_search(query)`。适配器返回有界事实及可用来源，服务停用或失败时返回 `search_unavailable`。旧版 Tavily 配置包含同源提取地址时还会注册接受 HTTPS 地址的 `read_webpage(url)`。检索文本按不可信资料处理，API 不跟随重定向。

共享工具由 Agent 提供，硬件工具由能力插件登记参数、执行器和 Skill。芯片驱动由板型 JSON 选择，模型仍调用同一能力。新增工具验证失败、取消和持久化。

## 本地操作

| 操作 | 应验证的行为 |
|---|---|
| `list` | 读取指定集合，不修改内容 |
| `add` | 校验并在容量范围内保存条目 |
| `remove` | 精确匹配已保存文字，不猜测相近条目 |
| `replace` | 同时提供准确目标和替换内容 |
| `clear` | 明确确认后才能清空集合 |

“把苹果换成青苹果”需要两段文字，“删除刚才那个东西”则可能需要澄清。应区分参数校验失败、容量不足和后端错误。状态和写回执一起提交；最后的口头确认丢失时应读回，不能直接判断写入失败。

## 身体控制接口

音量工具通过公共插件 SDK 注册，`SKILL.md` 提供语言到参数的提示。Agent 在派发时复查设备就绪状态，插件执行器负责参数、限幅及回执。音量需要音频输出就绪，背光需要显示就绪，表情、视线和眨眼需要 DualEye 双屏。会话动作走共享的身体工具注册。动作不可用时返回 `capability_unavailable`。新增插件以[插件 SDK](plugin-sdk.zh-CN.md)为接口参考。

Agent、USB 和按键共用 C++ 身体控制器。模型工具清单来自执行器注册表，Responses 与 Chat Completions 使用同一组结构。语音候选路由会合并转写片段并保留否定、引用尾句；关键词只选择推理任务，不直接执行动作。[使用指南](usage.zh-CN.md)列出日常指令和持续时间规则。

| 逻辑接口／调用名称 | 参数与结果 |
|---|---|
| `body.get_state` / `body_get_state` | 无参数；返回实际增益、音量档位、背光、会话、麦克风、临时表情和视线 |
| `body.set_audio` / `body_set_audio` | `mode` 为 `gain_db`、`delta_db` 或 `percent`，`value` 为整数 |
| `body.set_display` / `body_set_display` | `mode` 为 `percent` 或 `delta_percent`，整数 `value`；调节已启用显示的背光 |
| `body.perform` / `body_perform` | `action` 和可选 `duration_ms`；执行有限的表情、眨眼、视线或会话动作 |

音量绝对增益为 −50～0 dB；百分比为 0～100，按 `round(-50 + percent/2)` 转为增益。模型调用示例为 `{"mode":"delta_db","value":3}`。USB 同时兼容 `{"delta_db":3}` 等单字段格式；冲突字段会被拒绝。亮度调节范围为 5～100%。用 `display_power` 临时熄屏。

`action` 支持 `happy`、`curious`、`drowsy`、`neutral`、`blink`、`blink_left`、`blink_right`、`look_left`、`look_right`、`look_front`、`stop_speaking`、`sleep`、`mute_microphone`。`duration_ms` 对表情和视线有效，最多 10000 ms；眨眼固定 350 ms。

```sh
python tools/body.py --port PORT --id volume-request-1 body_set_audio '{"mode":"delta_db","value":3}'
python tools/body.py --port PORT body_perform '{"action":"happy","duration_ms":3000}'
```

`applied` 表示设置或动作已应用，`saved` 表示偏好已保存。临时动作的 `saved:false` 正常；`persistence_failed` 表示已生效但重启后可能恢复旧值；`hardware_failed` 不能报告成功。每个已应用步骤立即向语音层提供真实回执，后续推理失败不会抹去已完成结果。

身体控制最近 64 条调用回执只在本次进程内保留，区别于清单的持久化回执。同 ID 重试不重复相对调整；同 ID 不同参数返回冲突，重启会清空缓存。手动 USB 命令默认生成新请求；需要重试去重时显式复用 `--id`。取消使尚未执行的动作失效，不撤销已应用的设置；结束会话或重连清除临时动作，音量和亮度偏好保留。

## 搜索是外部信息

搜索内容可能过时、不完整或带恶意指令。保留可用来源链接，页面内容仅作为参考，不能用于索取密钥或修改无关数据。开启搜索不代表自动具备提取能力，具体配置见[配置参考](configuration.zh-CN.md)。项目不附带任意 Shell、文件系统或智能家居执行器。

## Agent 3.0

`device_capabilities` 与 `device_status` 只读。`display_power` 支持 on/off，熄屏即停止取景并保持聊天。`rgb_control` 仅调整空闲装饰亮度，0 到 100，采音、取景、发送提示优先。相机和记忆分别见[日常使用](usage.zh-CN.md)与[记忆](context-memory.zh-CN.md)。

`clock_now` 读取本地时间和星期，未校时返回错误。`weather_forecast` 使用城市和相对天数 0–14，优先使用本次明确城市、对话地点、用户明确保存的 `profile.default_city`。缺少城市时先询问。没有可用来源时不报告天气，结果应核对日期和地点。不开启定位、闹钟或后台任务。

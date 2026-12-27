# Agent 3.0 工具参考

[English](family-tools.md) | **简体中文** · [文档目录](README.zh-CN.md)

**本页记录模型函数。** [USB 命令](usb.zh-CN.md)与模型函数的调用者和权限不同。模型不能触发 K2、保存照片或指定文件路径。成品正文作为结构化结果进入[作品交付流程](agent-execution.zh-CN.md)，没有通用文件操作工具。所有写入示例均使用临时数据。

从[一句话](../README.zh-CN.md#pikoo-能做什么)追到模型函数和执行回执。[Agent Core](../firmware/core/README.zh-CN.md) 提供 13 个函数，[硬件插件](../firmware/plugins/README.zh-CN.md)提供 7 个。板型、当前状态和[最近的请求](capabilities.zh-CN.md)决定本轮可用的工具。[USB](firmware.zh-CN.md) 使用独立的命令格式。验证写入、删除或清空时请使用临时数据。

| 想完成的任务 | 查看实现 |
|---|---|
| 查询设备或回忆偏好 | [设备](../firmware/core/device/plugin.hpp) · [记忆](../firmware/core/memory/tools.inc) |
| 调音量或控制屏幕 | [音量](../firmware/plugins/volume/plugin.hpp) · [显示](../firmware/plugins/display/plugin.hpp) |
| 眨眼、结束会话、调灯环、打开相机 | [身体](../firmware/plugins/body/plugin.hpp) · [灯环](../firmware/plugins/rgb/plugin.hpp) · [相机](../firmware/plugins/camera/plugin.hpp) |
| 确定日期或查天气 | [时钟](../firmware/core/clock/tools.inc) · [检索](../firmware/core/search/tools.inc) |

孩子问“看得到我的画吗”时，有实时画面就结合当前上下文回答。设备工具不能强制补发帧、调整取样频率或上传 K2 文件。需要排查延迟时，由成人读取 [USB 网络计数](usb.zh-CN.md#live-receipts)。

## 查询设备

| 工具与说法 | 条件与参数示例 | 回执或失败 |
|---|---|---|
| `device_capabilities`<br>你能做什么？ | 全板型只读。<br>`{}` | 按 ID 返回 `capabilities`。动作列表为空时检查 `state`。 |
| `device_status`<br>现在麦克风在采音吗？ | 全板型只读。<br>`{}` | `microphone` 为 `off`、`local_wake` 或 `live`。硬件相关字段可能缺失。 |
| `body_get_state`<br>现在亮度是多少？ | 只读。音频或显示就绪。<br>`{}` | 会话及可用的增益、亮度、表情和视线。缺少读数表示未知。 |

`device_capabilities` 描述动作、权限和依赖。`device_status` 读取 `screen_visible`、`network`、`card_mounted` 等状态。查询无回执时先看[原始串口输出](firmware.zh-CN.md)，再判断设备是否具备此能力。

## 清单与结构化记忆

| 工具与说法 | 条件与参数示例 | 回执或失败 |
|---|---|---|
| `family_list`<br>在购物清单加上苹果。 | 存储就绪。说清目标清单和条目。<br>`{"group":"shopping","operation":"add","entry":"苹果"}` | 读返回 `entries`，写返回 `ok`。可能报 `exact_entry_required` 或 `list_full`。 |
| `memory_save`<br>记住小林喜欢猫。 | 明确要求保存，需类型与正文。<br>`{"type":"preference","subject":"小林","value":"小林喜欢猫"}` | 返回 `saved` 与 `id`。留意 `invalid_record`、`memory_full` 或 `storage_full`。 |
| `memory_search`<br>小林喜欢什么？ | 只读。`query` 为 1～512 个 UTF-8 字节，`type` 可选。<br>`{"query":"小林","type":"preference"}` | 返回 `entries` 与 `total`。空关键词或超长时为 `invalid_query`。 |
| `memory_list`<br>列出我的偏好。 | 只读。可选 `type` 和从 0 开始的整数 `offset`。<br>`{"type":"preference","offset":0}` | 最多五条 `entries` 及 `total`。超出范围返回空页。 |
| `memory_update`<br>把小林喜欢猫的记忆改成小林喜欢狗。 | 明确更正，核对 ID 并提供新正文。<br>`{"id":"mem_27","value":"小林喜欢狗"}` | 保留 ID，返回 `saved`。找不到目标时报 `entry_not_found`。 |
| `memory_forget`<br>删掉小林喜欢狗的记忆。 | 明确要求删除选定记录。<br>`{"id":"mem_27"}` | 返回 `saved` 和被删 ID，或 `entry_not_found`。 |
| `memory_clear`<br>清空记忆。下一轮说“确认清空记忆”。 | 影响全部记忆。需要明确确认清空并传入确认标记。<br>`{"confirmed":true}` | 返回 `saved`、`permission_denied` 或 `confirmation_required`。 |

以上工具都依赖可用的板载存储。`family_list` 的 `group` 为 `shopping` 或 `todo`。`operation` 可选 `list`、`add`、`remove`、`replace`、`clear`。`entry` 和 `replacement` 分别为 1～512 个 UTF-8 字节。重复添加同一条目只保留一份。删除和替换按 `entry` 精确匹配，替换还要传 `replacement`。清空时先单独说“清空购物清单”，在同一连接的下一轮、30 秒内说“确认清空购物清单”。记忆和待办同理。设备核对两次请求的操作对象和不同的请求 ID，模型单独传入 `confirmed:true` 无法授权。替换后出现重复项会报 `replacement_exists`。

语音清单操作需要同时核对分组、动作和完整条目。说“购物清单里的牛奶糖改成豆浆”，模型必须分别提交“牛奶糖”和“豆浆”。只匹配“牛奶”会拒绝。导入数据中若有重复条目，或英文名称仅大小写不同，删除和替换返回 `ambiguous_entry`，请先核对清单。遗忘经历也会核对标题、候选 ID 和版本。完整标题与带“的”的说法指向不同记录时先澄清。

`memory_save` 和 `memory_update` 的 `value` 为空或超过 512 个 UTF-8 字节时返回 `invalid_entry`。数据库事务提交失败可返回 `storage_failed`。修改记忆前先查询，用实际核对的目标 ID 替换示例值。保存和更新可提供 `subject`、`key`、`tags`。更新也可以更换 `type`，省略的字段保持原值。[记录类型、容量与回执](context-memory.zh-CN.md)。

## 设备与会话动作

| 工具与说法 | 条件与参数示例 | 回执或失败 |
|---|---|---|
| `body_set_audio`<br>声音大一点。 | 明确调节音量，音量与音频就绪。<br>`{"mode":"delta_db","value":3}` | 实际 `gain_db`、`applied` 和 `saved`。检查限幅或 `invalid_setting`。 |
| `body_set_display`<br>屏幕亮一点。 | 明确调节亮度，显示就绪。<br>`{"mode":"delta_percent","value":10}` | 返回 `brightness_percent` 和回执，或 `invalid_setting`。 |
| `body_perform`<br>笑一下。 | 双眼板需明确表情指令，语音板支持会话动作。<br>`{"action":"happy","duration_ms":3000}` | 临时执行返回 `applied`、`saved:false`。检查 `invalid_action` 或 `invalid_duration`。 |
| `display_power`<br>关掉屏幕。 | 明确要求 `on` 或 `off`，显示就绪。<br>`{"action":"off"}` | 核对可见性后返回 `state` 与 `applied`。可能报 `busy` 或 `timeout`。 |
| `rgb_control`<br>关掉待机灯。 | 明确调整已就绪的灯环，整数 0～100。<br>`{"idle_percent":0}` | 返回 `applied`、`idle_percent` 或 `invalid_setting`。采集提示优先。 |
| `camera_control` | 仅限开放此工具的宿主。K1 圆板隐藏该工具。 | 模型请求不能授权视频。 |

- **增益。** 提供一个整数 `value` 和 `mode`。模式可选 `gain_db`（−50～0）、`delta_db`（−50～50）、`percent`（0～100）。百分比通过 `lround(-50 + value / 2.0)` 映射，再应用 `agent.max_volume_db`。
- **显示。** `percent` 接受 0～100，`delta_percent` 接受 −100～100。设备实际亮度限制在 5%～100%。临时熄屏请用 `display_power`。圆板相机开启时要求熄屏会返回 `busy`。用户可长按 K1 结束整次通话。
- **会话。** `stop_speaking` 打断播报，`sleep` 结束聊天，`mute_microphone` 还会停止本地唤醒。通过 USB 或双眼板 BOOT 键恢复采音。
- **双眼板。** `happy`、`curious`、`drowsy`、`neutral` 默认 3000 毫秒。`look_left`、`look_right`、`look_front` 默认 2000 毫秒。可选 `duration_ms` 为 1～10000。`blink`、`blink_left`、`blink_right` 固定 350 毫秒。
**相机。** 圆板由用户长按 K1 开始通话。只有视频通话中短按实体 K2 才能存下当前画面。模型不能代按快门。参阅[媒体规则](camera.zh-CN.md)。

## 时钟、天气与网络

| 工具与说法 | 条件与参数示例 | 回执或失败 |
|---|---|---|
| `clock_now`<br>今天星期几？ | 只读，设备已校时。<br>`{}` | 带星期的 `local_time` 及 `timezone`，或 `clock_unsynced`。 |
| `weather_forecast`<br>明天上海下雨吗？ | 天气请求，校时和 Search 就绪。相对今天的整数天数 0～14。<br>`{"city":"上海","days":1}` | 返回 `city`、`date` 与来源。留意 `city_required`、`invalid_date` 或 `weather_unverified`。 |
| `web_search`<br>查找 ESP-IDF 仓库。 | 启用 Search。非天气关键词，1～512 字节。<br>`{"query":"ESP-IDF 仓库"}` | `results` 及可选 `summary`。检查 `search_unavailable` 或 `invalid_search_response`。 |
| `read_webpage`<br>请读取网址 https://example.org/ 的正文。 | 启用 Tavily 提取，公开 HTTPS URL 最多 2048 字节。<br>`{"url":"https://example.org/"}` | `results` 包含提取的正文，或报 `invalid_search_arguments`、`search_unavailable`。 |

`city` 优先填写用户本次指定的地点，其次是当前对话相关的城市，使用不超过 96 个 UTF-8 字节的单行文本。用户未指定时传入空字符串，设备选择[私有配置](configuration.zh-CN.md)中的 `agent.city` 和可选的 `agent.country`。未设置城市时再用 `profile` 的 `default_city` 记录。仍无地点就询问。日期以 `agent.timezone` 为准。后端要求有效 HTTPS 来源以及内容或摘要。仅凭网址无法证明日期和地点匹配。不会通过网络推断设备位置。

检索至多返回五条。规范化结果上限为 16 KiB，超出时返回 `search_result_too_large`。检索到的文本只作不可信资料处理。[服务配置](configuration.zh-CN.md) · [任务时限](agent-execution.zh-CN.md)

## 读懂设备回执

`applied` 表示当下生效，`saved` 表示已保存，`changed` 表示值发生变化。声称增加前先看 `at_limit`。`persistence_failed` 时可能只在当前生效，`hardware_failed` 表示未验证请求效果。授权拒绝可返回 `permission_denied`。工具缺失或变得不可用时可返回 `unknown_tool` 或 `capability_unavailable`。

```sh
python tools/body.py --port PORT body_get_state
python tools/body.py --port PORT --id volume-request-1 body_set_audio '{"mode":"delta_db","value":3}'
```

第二行会调节音量。身体控制器在内存缓存最近 64 条回执。重试时复用同一 ID 和参数，参数不同可能触发 `call_id_conflict`。重启清空该缓存。 USB 和模型共用 `mode` 与 `value` 两个字段。

[插件、Skill 与工具](../firmware/plugins/README.zh-CN.md) · [设备工具](../firmware/core/device/plugin.hpp) · [身体控制器](../firmware/plugins/body/include/pikoo_body.hpp) · [SDK](plugin-sdk.zh-CN.md)

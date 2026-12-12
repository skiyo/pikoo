# Pikoo 插件 SDK v1

[English](plugin-sdk.md) | **简体中文**

ESP32 上的 Agent 管理会话、记忆、工具调度和 Live、LLM、Search。硬件插件由板型选入固件，可以报告状态、接收设备侧开关，也可以向 Agent 提供带 Skill 的工具。以[音量插件](../firmware/plugins/volume/volume_plugin.cpp)为最小实现。

## 注册一个插件

1. 在 `firmware/plugins/<id>/` 放能力接口、按芯片或总线命名的驱动及可选的 `SKILL.md`。驱动使用平台的 I²C 和 GPIO 接口。
2. 在[配置解析器](../tools/hardware_profiles.py)登记驱动和依赖，在[ESP32 构建入口](../firmware/platform/esp32/main/CMakeLists.txt)添加驱动源码，再从板型 JSON 绑定驱动实例。Skill 使用包含插件名的嵌入文件名。
3. 在 ESP 启动代码的 `extensions[]` 登记 `pikoo::Plugin`。固定 ID 由 1–15 个小写字母、数字、下划线或连字符组成，以字母开头，设备内唯一。描述符和它引用的状态应与 Agent 同寿命。
4. 需要供模型调用时，在 `backend.configure(...)` 之后、启动会话任务之前调用 `register_plugin_tool(backend, plugin, tool)`。仅提供板级输入、网络、灯效或存储的插件可以只注册设备侧状态与开关。

[SDK 头文件](../sdk/plugin/include/pikoo_plugin.hpp)使用 C++17，版本常量为 `PluginSdkVersion`。SDK 位于固件目录之外，包含头文件即可使用接口类型。注册由 Agent 内核实现。v1 插件按源码编译并在启动时显式注册。

| SDK 接口 | 插件要提供的内容 |
|---|---|
| `Plugin` | ID、是否编入、启用状态、`probe()` 就绪检查、可选依赖开关检查、可选 `on_change(bool)`、板型启动默认值 |
| `PluginTool` | OpenAI 函数工具的 JSON 定义、执行器、设备单调时钟、可选 Skill 文本和结果观测回调 |
| `PluginCall` | 调用 ID、原始 JSON 参数、进入工具时的毫秒时间 |
| 执行结果 | JSON 对象，写操作报告实际值及 `applied`、`saved`。失败结果带稳定的 `error`，例如 `invalid_setting` 或 `hardware_failed` |

`probe()` 应快速读取驱动状态。USB `status` 报告 `absent`、`disabled`、`needs_config`、`connecting`、`unavailable`、`ready`。工具列表和执行前都会检查插件是否 `ready`，重复工具名注册会被拒绝。开关变更先提交到 NVS，再调用 `on_change`。耗时初始化可像 microSD 一样通知驱动任务并稍后更新状态。

现有音量注册的关键调用如下。应用层把平台时钟和现有身体控制器交给 SDK。

```cpp
pikoo::register_plugin_tool(
    backend, volume_plugin,
    {pikoo::Body::volume_definition(), execute_volume, now, volume_skill});
```

### 增加驱动或复用现有驱动

调整引脚、地址或输入角色时，改[板型 JSON](hardware-profiles.zh-CN.md#新板接入)并运行配置解析器。加入新芯片时，在对应能力目录实现驱动，维护注册、构建依赖和就绪检查，并把其参数绑定到平台总线。`volume` 工具仍在同一 SDK 契约下执行，先检查就绪，再映射到音频驱动，返回实际增益和保存结果；`SKILL.md` 描述模型如何提出请求和解读回执。

检查现有驱动替换方式用[无板回归](development.zh-CN.md#无板模拟硬件配置与快门)。模拟相机可检查注册和就绪。圆板的 `ov5xxx` 驱动运行于独立取帧任务。

## 配置文件与优先级

板型负责选择编入固件的插件。私有 `device.json` 提供启动设置，USB 可以覆盖该设置。完整字段、有效状态和覆盖顺序由[配置参考](configuration.zh-CN.md#插件开关的生效顺序)维护。音量增益等硬件偏好仍由插件保存。

## Skill 与执行契约

`SKILL.md` 是给 LLM 的用法说明。写清楚触发条件、自然语言到参数的映射、需要澄清的情况，以及如何解释设备回执。音量插件用它描述「大一点」对应 +3 dB、「一半」对应 50%，以及如何报告已到上限或保存失败。

注册时把 Skill 附在对应的 OpenAI 工具描述中，每个工具最多 1024 字节的 Skill 文本。SDK 检查参数是 JSON 对象，插件执行器继续负责字段、单位、范围和动作前置条件。Agent 最多接受 2 KiB 工具参数，SDK 最多返回 16 KiB 的 JSON 结果。执行器在会话任务同步运行，应短时完成。需要延迟完成、用户确认或会话绑定的动作由设备工作流管理，例如用户确认照片后才上传。

相对写操作需要在实际执行器按调用 ID 防重。音量沿用身体控制器的回执和去重。模型按真实回执报告结果。Skill 随可信固件构建，运行时由设备代码执行可用性、参数检查和确认条件。

## 已有硬件插件

| 插件 ID | 设备侧功能 | 当前模型入口 |
|---|---|---|
| `wifi` | 连接、断开、状态、设备时间同步 | 为内核服务提供传输 |
| `audio` | 麦克风采集、扬声器播放 | 为 Live 提供音频；会话动作可停止播报或静音 |
| `volume` | 调整增益并保存 | `body_set_audio`，已通过 SDK 注册和加载 Skill |
| `display` | 背光、状态显示，DualEye 双眼表情与视线 | `body_set_display`，DualEye 另有 `body_perform` |
| `button`、`wake` | 按键和本地唤醒输入 | 启动同一个 Agent 会话 |
| `touch`、`rgb` | 触控诊断、会话状态灯 | 设备侧 |
| `sd` | 挂载、卸载和容量诊断 | USB 管理 |
| `camera` | 圆板的 OV5xxx／OV5640驱动。背屏可复核时允许拍摄 | 支持本地语音拍摄，发送必须由按键或触屏确认 |

使用音量插件作为完整的 SDK v1 工具与 Skill 示例。屏幕、双眼和会话动作由现有身体工具注册。各板型的实际能力与使用前提见[板型与外设](hardware-profiles.zh-CN.md)。

[设备配置](configuration.zh-CN.md) · [板型与外设](hardware-profiles.zh-CN.md) · [音量 Skill](../firmware/plugins/volume/SKILL.md)

## Agent 3.0 异步工具

保留 v1 快速同步接口。用 `CapabilityRegistry::register_capability` 注册状态探针、说明、动作、依赖、权限和 Skill。工具表最多 32 个。用 `register_async_tool` 启动慢任务。保留 `ToolTask` 的会话、令牌、调用 ID、任务序号和截止时间，在会话任务中检查 `active`，然后调用 `complete_tool` 或 `cancel_tool`。过期或失效的任务不得操作硬件。拍照时原 Live 会话结束，本机复核画面是 JPEG 成功的凭据。模型没有发送确认工具。见[设备实现](../firmware/platform/esp32/main/agent_tools.inc)。

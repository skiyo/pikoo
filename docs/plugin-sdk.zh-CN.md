# Pikoo 插件 SDK v1

[English](plugin-sdk.md) | **简体中文**

ESP32 上的 Agent 管理会话、记忆、工具调度和 Live、LLM、Search。硬件插件由板型选入固件，可以报告状态、接收设备侧开关，也可以向 Agent 提供带 Skill 的工具。以[音量插件](../firmware/plugins/volume/volume_plugin.cpp)为最小实现。

## 注册一个插件

1. 在 `firmware/plugins/<id>/` 放插件接口、实现和可选的 `SKILL.md`。板型接线和共享 I²C 接口放在 `firmware/boards`，由插件调用。
2. 在 [board-profile.cmake](../firmware/boards/profiles.cmake) 定义构建选项与板型默认值。在 [ESP32 构建入口](../firmware/platform/esp32/main/CMakeLists.txt) 按该选项添加源码，按需把 Skill 作为文本嵌入固件。嵌入时使用带插件名的文件名，避免链接符号冲突。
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

## 配置文件与优先级

板型和构建参数决定插件是否编入。USB 写入的私有 `device.json` 可以指定已编入插件的启动设置。以下文件可用于无模型服务的本地调试。

```json
{
  "version": 1,
  "plugins": {
    "volume": {"enabled": true},
    "sd": {"enabled": false}
  }
}
```

`plugins` 可省略，最多 16 项。每项只接受布尔型 `enabled`。同一份配置可用于多个板型，未编入的插件保持 `absent`。Wi-Fi 凭证仍在 `wifi`，`live`、`llm`、`search` 仍是内核的服务配置。

从高到低的优先级为板型是否编入、USB 持久开关、`device.json` 中的启动设置、板型默认值。USB 命令 `extension volume on` 和 `extension volume off` 保存覆盖值。`extension volume default` 清除该覆盖，让配置文件或板型默认值重新生效。具体硬件偏好由插件保存，例如音量增益继续使用原有 NVS 键。

## Skill 与执行契约

`SKILL.md` 是给 LLM 的用法说明。写清楚触发条件、自然语言到参数的映射、需要澄清的情况，以及如何解释设备回执。音量插件用它描述「大一点」对应 +3 dB、「一半」对应 50%，以及如何报告已到上限或保存失败。

注册时把 Skill 附在对应的 OpenAI 工具描述中，每个工具最多 1024 字节的 Skill 文本。SDK 检查参数是 JSON 对象，插件执行器继续负责字段、单位、范围和动作前置条件。Agent 最多接受 2 KiB 工具参数，SDK 最多返回 16 KiB 的 JSON 结果。执行器在会话任务同步运行，应短时完成。需要延迟完成、用户确认或会话绑定的动作由设备工作流管理，例如用户确认照片后才上传。摄像头流程尚未接入 v1。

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
| `camera` | 预留拍照、预览及确认上传 | 尚未实现 |

所有现有开关通过 SDK 的设备描述符管理。音量是 v1 的工具与 Skill 示例，屏幕及会话动作沿用已有注册路径。

[设备配置](configuration.zh-CN.md) · [板型与外设](hardware-profiles.zh-CN.md) · [音量 Skill](../firmware/plugins/volume/SKILL.md)

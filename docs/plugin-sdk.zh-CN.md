# Agent 3.0 的插件 SDK v1

[English](plugin-sdk.md) | **简体中文** · [文档目录](README.zh-CN.md)

[C++17 头文件](../sdk/plugin/include/pikoo_plugin.hpp)保留 `PluginSdkVersion = 1`。Agent 3.0 在同步 API 上增加能力描述和异步工具。插件随固件编译并在启动时注册。[架构](architecture.zh-CN.md) · [源码示例](../sdk/plugin/README.md)

## 选择扩展位置

| 目标 | 修改位置 |
|---|---|
| 已有芯片更换接线 | [板型 JSON](hardware-profiles.zh-CN.md)，包含总线、引脚、角色和默认值 |
| 为已有能力增加芯片 | 修改 `firmware/plugins` 中的驱动、板型解析器及平台编译清单，沿用工具名称 |
| 报告硬件能力 | 注册 `Plugin` 与 `Capability`，提供快速状态探测 |
| 立即执行的修改 | 用 `register_plugin_tool`，参考[音量](../firmware/plugins/volume/volume_plugin.cpp) |
| 等待设备事件 | 使用 `register_async_tool` 和会话任务持有的 `ToolTask`，参考[相机](../firmware/platform/esp32/main/agent_tools.inc) |

## 1. 注册状态和动作

1. 在[板型解析器](../tools/hardware_profiles.py)和 [ESP32 构建入口](../firmware/platform/esp32/main/CMakeLists.txt)中登记驱动与插件。板型 JSON 绑定设备。硬件地址留在接线配置里。
2. 在[扩展列表](../firmware/platform/esp32/main/main.cpp)登记 `Plugin`。ID 以小写字母开头，共 1～15 位，可含小写字母、数字、下划线或连字符。描述符、启用标记、回调及引用状态与 Agent 同寿命。
3. 指定编入标记、启动默认值、`probe` 及可选的依赖和开关回调。探测应快速完成，慢操作交给工作任务，会话读取其状态。见[开关优先级](configuration.zh-CN.md#插件开关的生效顺序)。
4. `backend.configure` 会重置工具注册表。在它之后、启动会话任务之前登记能力和工具。`CapabilityRegistry::register_capability` 接收 ID、描述、动作与依赖的 JSON 数组、状态探针、可选 Skill、插件指针、版本及权限标签。ID 不能重复。能力表和工具表各最多 32 项。

新增动作要在[授权策略](../firmware/core/include/pikoo_policy.hpp)中分别覆盖工具筛选和具体参数检查。未匹配名称的默认分支可能放行。权限标签和 Skill 本身不能实施授权限制。执行器仍需验证输入并复查硬件。

## 2. 音量 · 同步执行

“大声很多”在[音量 Skill](../firmware/plugins/volume/SKILL.md)中对应 `{"mode":"delta_db","value":6}`。[注册封装](../firmware/plugins/volume/volume_plugin.cpp)提供工具定义、执行器、单调时钟和 Skill。以下调用省略了可选观测回调。

```cpp
pikoo::register_plugin_tool(
    backend, volume_plugin,
    {pikoo::Body::volume_definition(), execute_volume, now, volume_skill});
```

SDK 要求插件已编入，且具备执行器、时钟与工具描述。最多 1024 字节的 Skill 会附加到描述中。需检查注册返回值。选择工具和派发前都会执行就绪检查。`PluginCall` 提供 `id`、`arguments` 和毫秒时间 `now`。需要保留的内容应在返回前复制。

[身体控制器](../firmware/plugins/body/include/pikoo_body.hpp)校验单一模式、范围和调用 ID。[增益驱动](../firmware/plugins/volume/volume_extension.cpp)执行限幅并保存偏好。核对 `gain_db`、`changed`、`applied` 与 `saved`。应用成功但持久化失败时必须报告。测试重复 ID、同 ID 换参数、停用音量和已经达到上限。

## 3. 相机 · 异步执行

在 [ESP32 实现](../firmware/platform/esp32/main/agent_tools.inc)中跟踪 `register_agent_tools` 和 `tick_device_action`。相机通过能力注册 Skill，并使用异步执行器。[相机 Skill](../firmware/plugins/camera/SKILL.md)说明如何请求本地拍摄。[照片状态机](../firmware/plugins/interaction/photo_flow.hpp)控制确认发送的转换。

1. 提供非阻塞可用性检查、正数超时和启动回调。圆板语音开相机需要显示就绪、语音连接和已探测或可按需探测的相机。保存 `ToolTask` 并复制动作字符串。
2. 在会话任务中执行前同时检查 `ticket.active(backend)` **和截止时间**。有效性检查比较会话、令牌、任务序号与取消标志，时间需要单独判断。复查屏幕与网络状态。
3. 看到有效帧后才能完成 `open`。语音快门需等待画面稳定至少 250 毫秒。拍照会结束原 Live 任务，只有 JPEG 上屏复核才能证明拍摄成功。模型没有发送图片的工具。[复核流程](camera.zh-CN.md)
4. 常规完成时调用一次 `complete_tool`，或在票据仍有效时调用 `cancel_tool`。丢弃旧会话结果。票据仍有效但已过期时，完成结果变为 `timeout`。测试取消、重复完成和跨会话迟到回调。

## 4. 启用前验证

函数定义最多 4096 字节，后端工具参数最多 2 KiB，身体控制器参数最多 512 字节。返回最多 16 KiB 的 JSON 对象。将 Skill 放入对应的嵌入文件。中英文分别测试肯定、否定、条件和引用请求。验证迟到回调与重试不会造成重复执行。

[SDK 实现](../firmware/core/pikoo_plugin.cpp) · [主机测试](../firmware/tests/agent_v3_test.cpp) · [构建与模拟](development.zh-CN.md) · [工具目录](family-tools.zh-CN.md)

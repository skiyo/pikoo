# Agent 3.0 插件开发

[English](plugin-sdk.md) | **简体中文** · [能力与 Skill 清单](../firmware/plugins/README.zh-CN.md) · [可运行样例](../examples/README.zh-CN.md) · [文档目录](README.zh-CN.md)

## 注册与交付

```mermaid
flowchart TD
    J["板型与构建选项"] --> C["编译目录"]
    M["plugin.json + SKILL.md"] --> C
    C --> R["会话注册 SDK v1 描述符"]
    R --> P{"已启用且依赖就绪？"}
    P -->|否| H["隐藏不可用能力"]
    P -->|是| U["按本轮意图筛选工具和 Skill"]
    U --> A["派发时复查权限和状态"]
    A --> V["音量立即返回回执"]
    A --> D["相机异步令牌"] --> F["只完成或取消一次"]
```

只提供状态的插件可以不注册模型函数。例如 SD 就绪状态可以驱动界面，[文件授权](files.zh-CN.md)仍由设备管理。模型参数中不要放硬件路径或原始凭证。

一个插件目录包含 `plugin.json`、`SKILL.md` 和按需提供的 `plugin.hpp`。同一组源码生成固件和主机使用的能力表。Agent 3.0 是运行架构，`PluginSdkVersion = 1` 是 [C++17 接口版本](../sdk/plugin/include/pikoo_plugin.hpp)。设备配置中的 `version: 1` 只描述配置格式。

## 从两个样例开始

从一个具体请求决定要实现什么。“声音大一点”由[音量 Skill](../firmware/plugins/volume/SKILL.md)建议步长，[策略](../firmware/core/include/pikoo_policy.hpp)核对意图，插件调用板卡。“读一下这个词”要等相机在后续时刻完成工作。提交照片还需要单独的本机确认。两个插件共用 [Agent Core](../firmware/core/README.zh-CN.md)。

准备好 C++17 和 ESP-IDF 的 cJSON 后，在仓库根目录运行。无需联网、API 密钥或硬件。

```sh
bash tools/test-local-agent.sh --examples
```

第一条回执把音量从 −6 dB 调到样例上限 −4 dB，显示 `applied`、`saved` 和 `at_limit`。第二条回执在模拟预览就绪后才返回。最后检查否定、取消和超时。缺 cJSON 时检查 `IDF_PATH` 或 `CJSON_SRC_DIR`，详见[样例说明](../examples/README.zh-CN.md)。

## 1. 声明能力

以[音量目录](../firmware/plugins/volume)为例。新增硬件插件时，在 `firmware/plugins/<目录>/` 建立以下文件。核心服务使用 `firmware/core/<目录>/`。

| 文件 | 职责 |
|---|---|
| [plugin.json](../firmware/plugins/volume/plugin.json) | 唯一 `id`、正整数 `version`、`description`、`actions`、`dependencies`、`permission`、`tools`。每个工具只能有一个所有者。 |
| [SKILL.md](../firmware/plugins/volume/SKILL.md) | 写清适用请求、参数、禁止行为与回执。按板型替换 `@PIKOO_DEFAULT_GAIN_DB@` 后，UTF-8 内容须非空、无 NUL 且不超过 1024 字节。 |
| [plugin.hpp](../firmware/plugins/volume/plugin.hpp) | 在 `pikoo::plugins` 中实现 `install_<id>(PluginRuntime &, const PluginManifest &)` 并返回注册结果。连字符映射为下划线。仅报告状态的已知硬件扩展可省略此文件。 |

ID 用小写字母开头，共 1 至 15 位，可含数字、下划线和连字符。[构建器](../tools/plugin_catalog.py)发现一级子目录，按依赖顺序生成 `pikoo_catalog.hpp`。重复 ID、工具冲突、缺少依赖、依赖环、缺失或超限的 Skill 会让构建失败。只收录受信的源码。设备不会从 SD 卡、USB 配置或网络加载插件。

## 2. 接入硬件和授权

1. 新芯片在[板型解析器](../tools/hardware_profiles.py)、[板型 JSON](hardware-profiles.zh-CN.md)及 [ESP32 构建](../firmware/platform/esp32/main/CMakeLists.txt)中声明。芯片驱动负责总线和寄存器。共享 I/O 扩展器位于平台层。
2. 需要独立启动开关时，在 [extensions](../firmware/platform/esp32/main/main.cpp) 提供 `Plugin`、启用标志、快速探针和依赖检查，并在[模拟器](../firmware/simulator/plugin_host.hpp)中提供对应状态。慢操作交给工作任务。检查[开关优先级](configuration.zh-CN.md#插件开关的生效顺序)。
3. 在[授权策略](../firmware/core/include/pikoo_policy.hpp)中明确新工具何时可选、具体参数何时允许。未匹配的工具默认拒绝。Skill 和权限标签负责说明，实际权限由本轮策略和执行器落实。执行前复查设备、范围和用户确认。
4. [PluginRuntime](../firmware/core/include/pikoo_runtime.hpp) 先配置后端，再安装目录并绑定 Live 摘要和每轮 Skill。检查安装结果。描述符、探针、Skill 字符串和钩子必须与会话同寿命。工具定义最多 4096 字节，参数最多 2 KiB，身体控制参数最多 512 字节，返回最多 16 KiB 的 JSON 对象。能力与工具各最多 32 项。

## 3. 同步音量

[正式插件](../firmware/plugins/volume/plugin.hpp)调用 `r.add` 绑定能力和 Skill，再用 `register_plugin_tool` 注册 `body_set_audio`。`PluginCall` 提供调用 ID、参数和单调毫秒时间。执行器校验 `mode` 与 `value`，驱动按配置限幅并保存。[样例](../examples/plugins/volume/plugin.hpp)用内存替身验证限幅。

“调大很多”对应 `{"mode":"delta_db","value":6}`。恢复默认增益时 DualEye 使用 −24 dB，Audio Board 使用 −6 dB。检查 `gain_db`、`changed`、`applied` 和 `saved`，单独说明已生效但保存失败的情况。目录已经注入 Skill，避免再次填入 `PluginTool.skill`。

## 4. 异步相机

[正式插件](../firmware/plugins/camera/plugin.hpp)调用 `r.action` 注册 `camera_control`，共享实现使用 `register_async_tool`。摄像头允许按需探测，语音操作还要求屏幕、相机工作任务和语音连接可用。[样例](../examples/plugins/camera/plugin.hpp)只演示打开和关闭。

1. 启动回调复制动作并保存 `ToolTask`。会话任务在执行前检查 `active`、截止时间、依赖和当前交互状态。本地动作期限为 6500 ms，受整轮任务期限约束。
2. [设备适配](../firmware/platform/esp32/main/agent_tools.inc)要等到真实帧才返回打开成功。语音拍摄还需稳定至少 250 ms。拍摄保留 Live 连接，复核 JPEG 上屏后才返回成功。只有实体键或触控能确认发送。[照片流程](camera.zh-CN.md)
3. 常规完成调用一次 `complete_tool`，取消使用 `cancel_tool`。旧会话回执丢弃。仍有效但已到期的票据返回 `timeout`。

根据[设备回执](../firmware/platform/esp32/main/agent_tools.inc)决定下一步。`open` 成功时应看到 `state=preview` 和 `frame_ready=true`。`capture` 在对应照片渲染完成后返回 `state=review`，此时 `frame_ready=false` 指实时取景已结束。图片仍在本机。[从实体确认到语音交付](parallel-vision.zh-CN.md)

[显示 Skill](../firmware/plugins/display/SKILL.md) 仍写着熄屏会结束取景。当前圆板适配器在相机打开时会返回 `busy`，请以回执为准。修改打包进固件的 Skill 会改变模型输入，需要另做固件回归。

## 5. 验证

```sh
bash tools/test-local-agent.sh --services
PIKOO_SIM_BOARD=waveshare-dualeye-1.28 bash tools/test-local-agent.sh --services
PIKOO_SIM_BOARD=esp32s3-core bash tools/test-local-agent.sh --services
```

默认运行 Audio Board 的服务测试和三板型目录检查。单选 Core 时只测目录和插件停用，因为该板型没有 Wi-Fi 或音频外设。检查两个推理协议实际收到的 Skill、板型差异、停用后工具消失和双语调用回执。模拟服务不拍摄或上传照片。继续做[实机验证](development.zh-CN.md)时，分别记录硬件读数、保存结果、取消和复核。

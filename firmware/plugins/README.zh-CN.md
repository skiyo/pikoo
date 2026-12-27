# 硬件插件与 Skill

[English](README.md) | **简体中文** · [文档目录](../../docs/README.zh-CN.md)

[Agent Core](../core/README.zh-CN.md) · [开发插件](../../docs/plugin-sdk.zh-CN.md) · [离线样例](../../examples/README.zh-CN.md)

以“声音大一点”为例。打开 [`volume`](volume/plugin.json) 可以看到它声明的动作。[Skill](volume/SKILL.md) 建议增加 3 dB，[当轮策略](../core/include/pikoo_policy.hpp)核对请求，[执行器](volume/plugin.hpp)把调节交给板卡，随后报告实际增益和保存结果。Skill 描述用法，只有执行器能改变硬件。

相机和屏幕提供本机取景。[传输层](../../docs/parallel-vision.zh-CN.md#frame-selection)为正在通话的设备选择共享画面。K2 留图走 SD 文件路径。插件和 Skill 不能强制追加上传，也不能在取得文件回执前声称已经保存。

## 13 个硬件与交互插件

点击 ID 查看声明，点击 **Skill** 查看模型使用说明，点击 **C++** 查看安装入口。工具列的横线表示该插件只报告状态、处理实体输入或共用其他插件的工具。板型以[标准配置](../../docs/hardware-profiles.zh-CN.md)为准。

| 源码 | 实际用途 | 对应板型 | 在此注册的工具 |
|---|---|---|---|
| [`audio`](../plugins/audio/plugin.json) · [Skill](../plugins/audio/SKILL.md) | 麦克风收音、扬声器播放。用 `device_status` 查看麦克风当前用途。 | 两块语音板 | — |
| [`wake`](../plugins/wake/plugin.json) · [Skill](../plugins/wake/SKILL.md) | 音频可用且未静音时，在本机检测唤醒词。 | 两块语音板 | — |
| [`volume`](../plugins/volume/plugin.json) · [Skill](../plugins/volume/SKILL.md) · [C++](../plugins/volume/plugin.hpp) | 按增益或百分比调节，限幅并报告保存结果。 | 两块语音板 | `body_set_audio` |
| [`button`](../plugins/button/plugin.json) · [Skill](../plugins/button/SKILL.md) | 用 BOOT 或 K1、K2、K3 处理实体按键手势。模型不能代替按键。 | 两块语音板 | — |
| [`session`](../plugins/interaction/plugin.json) · [Skill](../plugins/interaction/SKILL.md) · [C++](../plugins/interaction/plugin.hpp) | 通过 `body_perform` 结束对话、打断或静音。 | 两块语音板 | — |
| [`display`](../plugins/display/plugin.json) · [Skill](../plugins/display/SKILL.md) · [C++](../plugins/display/plugin.hpp) | 调节背光或开关屏幕。圆板相机开启时，熄屏请求返回 `busy`。 | 两块语音板 | `display_power` · `body_set_display` |
| [`eyes`](../plugins/eyes/plugin.json) · [Skill](../plugins/eyes/SKILL.md) · [C++](../plugins/eyes/plugin.hpp) | 通过 `body_perform` 眨眼、改变视线和表情。 | DualEye | — |
| [`camera`](../plugins/camera/plugin.json) · [Skill](../plugins/camera/SKILL.md) · [C++](../plugins/camera/plugin.hpp) | K1 开启视频通话，短按 K2 可在本地存图。此预设隐藏目录中的相机工具。 | 圆板 | `camera_control` |
| [`touch`](../plugins/touch/plugin.json) · [Skill](../plugins/touch/SKILL.md) | 浏览文件并操作维护界面。 | 圆板 | — |
| [`rgb`](../plugins/rgb/plugin.json) · [Skill](../plugins/rgb/SKILL.md) · [C++](../plugins/rgb/plugin.hpp) | 调整待机灯效，工作中的状态指示优先。 | 圆板 | `rgb_control` |
| [`sd`](../plugins/sd/plugin.json) · [Skill](../plugins/sd/SKILL.md) | 保存和浏览签名照片并[授权保存作品](../../docs/files.zh-CN.md)。默认关闭。 | 圆板 | — |
| [`wifi`](../plugins/wifi/plugin.json) · [Skill](../plugins/wifi/SKILL.md) | 连接服务并报告网络状态。 | 两块语音板，最小板可选 | — |
| [`body`](../plugins/body/plugin.json) · [Skill](../plugins/body/SKILL.md) · [C++](../plugins/body/plugin.hpp) | 读取当前设置，按可用的显示与音频能力提供动作。 | 两块语音板 | `body_get_state` · `body_perform` |

## 三板共用的四个核心服务

实现位于 [`firmware/core`](../core/README.zh-CN.md)。实际可用性取决于存储、时钟、网络和服务配置。17 个模块合计定义了 [20 个工具](../../docs/family-tools.zh-CN.md)。

| 源码 | 实际用途 | 在此注册的工具 |
|---|---|---|
| [`device`](../core/device/plugin.json) · [Skill](../core/device/SKILL.md) · [C++](../core/device/plugin.hpp) | 发现能力，查询测量值和麦克风当前状态。 | `device_capabilities` · `device_status` |
| [`memory`](../core/memory/plugin.json) · [Skill](../core/memory/SKILL.md) · [C++](../core/memory/plugin.hpp) | 管理共享结构化记忆、购物清单和待办。 | `memory_save` · `memory_search` · `memory_list` · `memory_update` · `memory_forget` · `memory_clear` · `family_list` |
| [`clock`](../core/clock/plugin.json) · [Skill](../core/clock/SKILL.md) · [C++](../core/clock/plugin.hpp) | 按配置的时区读取校准后的本地时间。 | `clock_now` |
| [`search`](../core/search/plugin.json) · [Skill](../core/search/SKILL.md) · [C++](../core/search/plugin.hpp) | 查询来源和天气，按配置提取公开网页。 | `web_search` · `weather_forecast` · `read_webpage` |

## 在板子上检查一个插件

1. 查看对应的[板型 JSON](../boards/)。`extensions` 选择物理外设，`eyes` 等能力还取决于显示模式。`session` 的实现放在 [`interaction/`](interaction/)。
2. 在静音待机时，通过 [USB](../../docs/firmware.zh-CN.md) 依次查看 `status`、`agent capabilities` 和 `agent state`。相机可能等待首次探测。挂载存储卡也不会开放读文件的权限。
3. 缺少某项动作时，检查[开关](../../docs/configuration.zh-CN.md#插件开关的生效顺序)、依赖和[授权](../../docs/capabilities.zh-CN.md)。[目录生成器](../../tools/plugin_catalog.py)在构建时将受信源码编入固件。修改 Skill 后需要重新构建。

[设备回调](../platform/esp32/main/agent_tools.inc) · [模拟外设](../simulator/plugin_host.hpp) · [共享驱动](../platform/esp32/drivers/)

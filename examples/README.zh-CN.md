# Pikoo 示例

[English](README.md) | **简体中文** · [插件开发指南](../docs/plugin-sdk.zh-CN.md) · [正式插件和 Skill](../firmware/plugins/README.zh-CN.md) · [文档目录](../docs/README.zh-CN.md)

[虚构的 AGENT.md](AGENT.example.md) 演示只读家庭设定。个人副本放在仓库外，写入前先[离线检查](../docs/configuration.zh-CN.md)。两个插件示例均不需要凭证。

想在电脑上验证画面发送逻辑，可用 `bash tools/test-core.sh` 运行[取样测试](../firmware/tests/live_frames_test.cpp)。在无干扰的模拟通话中，对同一画面提供九次机会，应提交四次、主动跳过五次，本地无丢弃。实机另有[诊断步骤](../docs/stability.zh-CN.md#sample-check)。

## 选择起点

| 样例 | 可以学到什么 | 运行位置 |
|---|---|---|
| [音量](plugins/volume/) | “声音大一点”如何变成一次经过校验的调节和保存回执。 | 主机同步执行。 |
| [相机](plugins/camera/) | “打开相机”如何等待预览就绪，如何处理取消。 | 主机异步执行。 |
| [设备配置](device.example.json) | 家庭可以选择接入哪些服务。替换实际使用的占位值。 | 用 USB 写入私有副本。 |

主机样例在 [Agent Core](../firmware/core/README.zh-CN.md) 中使用独立的双工具目录。接入真实硬件请从[正式插件](../firmware/plugins/README.zh-CN.md)开始。

## 离线运行两个 Agent 插件

需要验证新动作如何得到授权和回执时，用[示例程序](plugins/run.cpp)驱动真实的 Agent 后端。模拟设备和模型响应在内存中运行。无需联网、密钥或开发板。

1. 准备 Bash、Python 3.11、C/C++17 编译器和 cJSON。设置 `IDF_PATH` 指向带子模块的 ESP-IDF 5.5 源码，或设置 `CJSON_SRC_DIR` 指向包含 `cJSON.c` 和 `cJSON.h` 的目录。
2. 在仓库根目录运行以下命令。构建器单独读取 `examples/plugins/`，不会把样例编入正式固件。

```sh
bash tools/test-local-agent.sh --examples
```

| 样例 | 文件 | 预期回执 |
|---|---|---|
| 音量 | [声明](plugins/volume/plugin.json) · [Skill](plugins/volume/SKILL.md) · [实现](plugins/volume/plugin.hpp) | “大声一点”请求增加 3 dB。从 −6 dB 调到**样例上限** −4 dB，`applied`、`saved` 和 `at_limit` 为真。 |
| 相机 | [声明](plugins/camera/plugin.json) · [Skill](plugins/camera/SKILL.md) · [实现](plugins/camera/plugin.hpp) | “Open the camera”在模拟预览就绪后返回 `state=preview`。本例只支持开关取景，不采集或发送图片。 |

最后应看到 `PASS: authorization, cancellation and timeout`。程序还会检查“不要打开相机”被拒绝、取消后无迟到回执、超时返回 `timeout`。若构建失败，先检查 cJSON 路径和目录内三份文件是否齐全。若运行失败，按断言定位到请求、策略或回执，再对照[正式工具](../docs/family-tools.zh-CN.md)。

## 配置真实设备

按[首次使用指南](../docs/getting-started.zh-CN.md)把 [device.example.json](device.example.json) 复制到仓库之外。配置格式为 `version: 1`。替换占位值，并移除未使用的服务段。把私有配置写入设备后，用设备状态核对连接。若未就绪，检查[配置字段与插件开关](../docs/configuration.zh-CN.md)。不要提交个人配置、凭证或设备备份。

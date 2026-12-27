# 贡献指南

[English](CONTRIBUTING.md) | **简体中文** · [文档目录](docs/README.zh-CN.md)

中英文手册放在同一项改动里。新增工具前先检查现有请求流程能否满足新目标。同步更新两种语言的[文档目录](docs/README.zh-CN.md)，保留原有链接并运行 `python tools/check_docs.py`。分别记录主机模拟、板型构建和实机结果。参见[发布条件](docs/release.zh-CN.md)。

Pikoo 是为儿童设计的实时硬件 Agent。请从一个家庭可以体验、开发者能够复现的场景出发。例如，“眨一下左眼”需要双眼屏、获准的动作和能看见的结果。换成单块状态屏时，也要能说明为什么无法完成这个动作。

[Agent Core](firmware/core/README.zh-CN.md) · [硬件插件与 Skill](firmware/plugins/README.zh-CN.md) · [运行样例](examples/README.zh-CN.md)

修改媒体链路时，附上[静音检查](docs/stability.zh-CN.md#sample-check)的计数，注明板型、应用摘要、输入来源、主动跳过次数、本地丢弃及最后一份接收报告。单独说明是否经真人听测。不要把完整 USB 日志或服务商报文放进拉取请求。

## 修改 Agent 能力时

选一个具体请求，对照[目录注册](firmware/core/include/pikoo_runtime.hpp)、[本轮授权](firmware/core/include/pikoo_policy.hpp)、[工具参考](docs/family-tools.zh-CN.md)与[主机测试](firmware/tests/agent_v3_test.cpp)。中英文都要覆盖获准和被拒绝或不可用的情况。涉及设备动作时，检查取消或保存失败后的状态。保持板型、Skill 与执行器一致。

## 准备聚焦的修改

先阅读[架构](docs/architecture.zh-CN.md)与[开发指南](docs/development.zh-CN.md)。新增协议或工具前说明用户可见的问题和预期行为。板级代码放在共享核心之外，使用明确协议名称和有界数据结构。

## 验证受影响层

在文档环境中执行 `bash tools/check.sh`；修改网络或适配器时运行对应网络夹具，修改固件时交叉编译。记录受影响板型及其构建结果。硬件结论以对应实物修订版和固件的测量为准。普通检查不得采集家庭音频或调用付费服务。报告实际结果、限制和跳过的测试。

文档修改同步中英文，命令与 `--help` 对照，校验 JSON 示例、检查链接并说明预期输出。示例不包含真实私人主机、密钥、录音或用户数据。翻译说明时不要改写版权或第三方许可条款。

## 提交与评审

PR 应说明触发条件、修改后的行为、实现边界和验证。界面/双眼修改提供安全预览；性能修改给出负载、单位和环境。模拟器数据不能当作板上证据，无关格式和依赖升级单独处理。

保留依赖锁与声明。修改模型需同时提供策略、哈希、来源及发布权限，源码许可不覆盖模型和数据条款。见[构建规则](docs/release.zh-CN.md)和[公开检查](docs/public-audit.zh-CN.md)。

请在 PR 里列出受影响的板型 JSON、驱动或能力、交互预设、插件开关和测试环境。记录源码提交或镜像哈希，区分静默软件测试、模拟服务、Core 与无唤醒圆板 ZIP、离线实机与真实服务。配置和驱动变更参阅[开发指南](docs/development.zh-CN.md)。


语音板只提交源码与测试结果。通过发布工具单独生成无唤醒圆板包。请勿附加带有权重的固件、个人设备快照或未经授权的语料。家庭存储修改应覆盖损坏输入被拒绝后原数据保持不变的情况。

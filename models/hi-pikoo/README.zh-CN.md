# Hi Pikoo · 本地唤醒

[English](README.md) | **简体中文** · [文档目录](../../docs/README.zh-CN.md)

遇到意外拨号时先保留[会话证据](../../docs/stability.zh-CN.md)，再评估是否调整阈值。关键词事件只能标明检测路径。本地诊断、回放试验和儿童实机测试覆盖的条件不同。解释结果前请阅读[模型卡](MODEL_CARD.zh-CN.md)。

请连贯地说 **“Hi, Pikoo”**，支持 Piku 和 Piko 两种读音。启用[唤醒插件](../../firmware/plugins/wake/)的[双眼板](../../docs/dualeye.zh-CN.md)会在未静音待机时检测。[圆板](../../docs/audio-board.zh-CN.md)用 K1 拨号，仅在明确开启的本地测试阶段检测唤醒词。最小板不编入模型。

[圆板公开包](../../docs/quick-install.zh-CN.md)通过 `--no-wake` 构建，不包含本检测器及其运行插件。该包的媒体测试不能用来评估唤醒率。测量关键词识别效果时请参阅[训练指南](../../training/README.zh-CN.md)。

## 从声音到对话

1. 麦克风提供 16 kHz 单声道音频。特征提取器每次将 30 ms 的音频窗口向前移动 10 ms。
2. 流式 INT8 [检测器](hi_pikoo.tflite)每 30 ms 处理 3 帧特征，每帧 40 维。[策略](wake-policy.json)将最近三次输出的平均得分与 `679/768` 比较。
3. 双眼板命中时可发起[语音会话](../../docs/conversation-lifecycle.zh-CN.md)。圆板测试只在本机报告命中。模型不转写内容，也无法识别说话人。

双眼板可用 BOOT 手动唤醒。圆板长按 K1 一秒可能开启计费的视频通话。合成测试无法代表儿童实机召回率。[模型卡](MODEL_CARD.zh-CN.md)

## 构建与核对

模型文件与策略成对检查。模型校验和标识具体权重，策略提供前端参数、滑动窗口与触发阈值。

激活 ESP-IDF 5.5.5，在仓库根目录按硬件选择对应板型执行。

```sh
(cd models/hi-pikoo && shasum -a 256 -c SHA256SUMS)
bash tools/build-device.sh --board waveshare-audio-v1.1
python tools/wake_distribution.py --board waveshare-audio-v1.1 --build firmware/build-audio
bash tools/build-device.sh --board waveshare-dualeye-1.28
python tools/wake_distribution.py --board waveshare-dualeye-1.28 --build firmware/build-dualeye
```

将输出的 `model_sha256` 和 `policy_sha256` 与 USB `status` 的 `wake_model_sha`、`wake_policy_sha` 对照。文件缺失、阈值不正确或哈希不符会阻止构建，请从同一源码提交取回配对文件。[安装与测试](../../docs/getting-started.zh-CN.md)

## 使用自有检测器

将有权使用、输入输出兼容的 INT8 模型和配套 `wake-policy.json` 放在私有目录，构建命令的最后一个参数传入模型绝对路径。策略另存时可指定 `PIKOO_WAKE_POLICY`。自有权重须匹配 SHA256、冻结目标和前端指纹，并通过开发集评估。烧录前核查[校验器](../../tools/check_wake_policy.py)、[训练流程](../../training/README.zh-CN.md)和板载内存预算。

```sh
PIKOO_BUILD_DIR=build-custom bash tools/build-device.sh --board waveshare-audio-v1.1 /absolute/private/detector.tflite
```

内置权重**仅供非商业使用**，不附带训练检查点和语料。CI 编译并检查两块语音板，不公开分发内嵌权重的固件。

[模型卡](MODEL_CARD.zh-CN.md) · [条款](LICENSE.md) · [来源](ATTRIBUTION.md) · [授权记录](PERMISSION.md) · [校验和](SHA256SUMS)

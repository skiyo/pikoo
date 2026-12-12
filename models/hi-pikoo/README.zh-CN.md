# Hi Pikoo · 本地唤醒

[English](README.md) | **简体中文**

请连贯地说 **“Hi, Pikoo”**。支持 Piku 和 Piko 两种读音。圆板和双眼板在本地运行检测器，最小板不编入。

## 构建与核对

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

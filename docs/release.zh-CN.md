# 构建、验证与分发

[English](release.md) | **简体中文** · [文档目录](README.zh-CN.md)

[VERSION](../VERSION) 规定默认版本 `3.0.0-dev`。安装程序与构建使用同一提交。当前为 Agent 3.0、设备配置 v1、插件 SDK v1、Flash SQLite schema v4。原生备份用家庭数据 `restore`。旧 v2 快照用于迁移和有条件的兼容交换。

**实机验收前仅运行迁移预检。** 分开记录[软件检查](development.zh-CN.md)、三个板型的构建尺寸、[存储读回与断电](development.zh-CN.md#备用板存储验收)、[会话与外设](stability.zh-CN.md)证据。任一实机结果缺失时保留开发状态。发布前核实[分发权限](public-audit.zh-CN.md)。

## 检查构建

激活 ESP-IDF 5.5.5，从仓库根目录选择[板型和对应输出目录](hardware-profiles.zh-CN.md)。以下示例检查圆板，不访问 USB。

```sh
BOARD=waveshare-audio-v1.1
BUILD=firmware/build-audio
git rev-parse HEAD
bash tools/build-device.sh --board "$BOARD"
python tools/wake_distribution.py --board "$BOARD" --build "$BUILD"
python tools/device.py upgrade --port /dev/unused --board "$BOARD" --build "$BUILD" --dry-run
```

默认构建从对应的[板型锁文件](../firmware/boards)读取依赖。验证工具会核对构建目录中 `pikoo-dependencies.lock` 的组件清单、版本、哈希和目标芯片。自定义功能组合可能使用不同的依赖。

核对板型、版本、应用哈希和 6 MiB 应用分区的剩余容量。语音板还需检查权重字节、两个 SHA256 及音量 Skill 的默认增益。检查失败时停止安装。首装见[快速开始](getting-started.zh-CN.md)。

## 分发规则

源码树包含 [Agent Core](../firmware/core/README.zh-CN.md)、[硬件插件与 Skill](../firmware/plugins/README.zh-CN.md)、样例和[非商业唤醒权重](../models/hi-pikoo/LICENSE.md)。板型配置决定镜像实际嵌入的内容。按构建内容选择分发方式。

| 目标 | CI 检查 | 公开产物 |
|---|---|---|
| `esp32s3-core` | 默认编译、镜像布局、不含唤醒模型 | 含构建信息、校验和与许可的 Core ZIP |
| `waveshare-dualeye-1.28` | 默认编译、布局、Hi Pikoo、−24 dB | 仅源码与权重 |
| `waveshare-audio-v1.1` | 默认编译、布局、Hi Pikoo、−6 dB | 仅源码与权重 |

最小板可从成功的[主干工作流](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain)下载，解开外层产物和内部 ZIP 后在其中运行 `shasum -a 256 -c SHA256SUMS`。用 `release-manifest.json` 中的 `source_commit` 匹配安装工具源码，用 `board` 核对硬件。该清单仅用于识别 CI 构建。正式分发需要单独审查。[权重授权](../models/hi-pikoo/PERMISSION.md) · [依赖](../THIRD_PARTY.zh-CN.md)

### 相机和语音验收记录

圆板候选版本要记录实际刷入的固件提交与二进制哈希，文档修订另记。分开保存[主机夹具](development.zh-CN.md#相机和语音的静默回归)、三板构建和[同板测量](stability.zh-CN.md)结果。对照基线比较首帧、传屏帧率中位数、语音连续性、识图与播报时延和内存余量。记录 Live 采用了复用还是预连接。未测组合标为待验证，对外仅分享脱敏计数。

## 验证范围

- [软件测试](development.zh-CN.md)覆盖 400 条双语授权用例、模拟服务、100 轮本地网络和加速 PCM，验证受控输入下的软件行为。
- [主机模型检查](../training/README.zh-CN.md)核查 INT8 算子并回放特征。[模型卡](../models/hi-pikoo/MODEL_CARD.zh-CN.md)说明评估样本与局限。
- 实机需记录板卡修订、源码提交、固件哈希、内存余量、唤醒耗时、播放、相机确认和长期稳定性。真实服务另用已授权凭证与无敏感信息的输入验证。未测组合标记为待验证。

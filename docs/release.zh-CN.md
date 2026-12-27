# 构建、验证与分发

[English](release.md) | **简体中文** · [文档目录](README.zh-CN.md)

**[3.0 RC 2](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)** · [圆板免编译安装](quick-install.zh-CN.md) · [备份与恢复](firmware.zh-CN.md)

[VERSION](../VERSION) 规定默认版本 `3.0.0-rc.2`。安装程序与构建使用同一提交。候选版采用 Agent 3.0、设备配置 v1、插件 SDK v1、Flash SQLite schema v4。原生备份用家庭数据 `restore`。旧 v2 快照用于迁移和有条件的兼容交换。

**实机验收前仅运行迁移预检。** 分开记录[软件检查](development.zh-CN.md)、三个板型的构建尺寸、[存储读回与断电](development.zh-CN.md#备用板存储验收)、[会话与外设](stability.zh-CN.md)证据。实机验收未完成时保留预发布标记。发布前核实[分发权限](public-audit.zh-CN.md)。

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
| `waveshare-audio-v1.1` | 默认构建和无唤醒构建，均为 −6 dB | 仅分发 `--no-wake` 的 K1 视频 ZIP |

最小板可从成功的[主干工作流](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain)下载，解开外层产物和内部 ZIP 后在其中运行 `shasum -a 256 -c SHA256SUMS`。用 `release-manifest.json` 中的 `source_commit` 匹配安装工具源码，用 `board` 核对硬件。该清单仅用于识别 CI 构建。正式分发需要单独审查。[权重授权](../models/hi-pikoo/PERMISSION.md) · [依赖](../THIRD_PARTY.zh-CN.md)

### 重建圆板公开 ZIP

从发行标签的干净检出开始，使用新的构建目录。该构建不编入唤醒检测器和权重，保留正常语音、视频和实体按键。仅在运行时关闭唤醒的默认固件仍嵌有权重，不得作为此安装包发布。

```sh
BOARD=waveshare-audio-v1.1
BUILD="$PWD/firmware/build-rc"
PIKOO_BUILD_DIR="$BUILD" bash tools/build-device.sh --board "$BOARD" --no-wake
python tools/wake_distribution.py --board "$BOARD" --build "$BUILD" --no-wake
python tools/package-target.py --board "$BOARD" --build "$BUILD" --no-wake --output dist
python tools/check-package.py "dist/pikoo-$BOARD-$(cat VERSION).zip"
```

核对应用描述、依赖锁、硬件配置、允许写入的地址、空语音模型表、许可和包内文件摘要。仅把通过校验的 ZIP 加到发布页。发布页的 `SHA256SUMS` 覆盖自行提供的下载包，GitHub 自动生成的源代码归档另计。

### 相机和语音验收记录

圆板候选版本要记录实际刷入的固件提交与二进制哈希，文档修订另记。分开保存[主机夹具](development.zh-CN.md#相机和语音的静默回归)、三板构建和[同板测量](stability.zh-CN.md)结果。对照基线比较首帧、传屏帧率中位数、语音连续性、播报时延、K2 存图回执和内存余量。分别记录本机出图、媒体提交及远端接收。未测组合标为待验证，对外仅分享脱敏计数。

## 验证范围

- [软件测试](development.zh-CN.md)覆盖 400 条双语授权用例、模拟服务、100 轮本地网络和加速 PCM，验证受控输入下的软件行为。
- [主机模型检查](../training/README.zh-CN.md)核查 INT8 算子并回放特征。[模型卡](../models/hi-pikoo/MODEL_CARD.zh-CN.md)说明评估样本与局限。
- 实机需记录板卡修订、源码提交、固件哈希、内存余量、适用板型的唤醒耗时、播放、K1 视频与 K2 存图和长期稳定性。真实服务另用已授权凭证与无敏感信息的输入验证。未测组合标记为待验证。

<a id="media-changes"></a>

## 本次候选版本的变化

- **画面共享。** 长按 K1 仍可开始和结束通话。[取样器](parallel-vision.zh-CN.md#frame-selection)减少静止场景的重复编码并定期刷新。K2 保存按下时的本机画面，挂断后用 K3 浏览。
- **声音。** 接收队列在 PSRAM 中保留有界的 PCMU 音频包。播放格式、所选音色、音量、开场方式及 20 秒空闲规则保持不变。进入媒体握手前先释放 HTTP 请求对象。
- **诊断。** [USB 时延与用量](usb.zh-CN.md#live-receipts)将服务端用量和建连耗时分开。会话关闭时仍可能没有最终用量。
- **升级。** 已有布局 2 的设备先做私有备份，再按[应用升级](quick-install.zh-CN.md)操作。本次无需更换代理、注册新账号、另装 SDK、修改分区、迁移数据库或重写配置。

[静音检查](stability.zh-CN.md#sample-check)用合成图形核对媒体链路。发布附件提供对应固件的实测结果。儿童语音、真实声学、移动取景与长期电池使用仍需另行验收。

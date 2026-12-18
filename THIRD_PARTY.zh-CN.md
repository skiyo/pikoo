# 第三方来源与许可

[English and dependency inventory](THIRD_PARTY.md) | **简体中文** · [文档目录](docs/README.zh-CN.md)

## 不同构建包含什么

[Agent Core](firmware/core/README.zh-CN.md) 和[硬件插件](firmware/plugins/README.zh-CN.md)使用所选板型对应的依赖。Core 包内附相应的组件许可。两块语音板默认嵌入 [Hi Pikoo](models/hi-pikoo/LICENSE.md)。复用权重前请查看独立的非商业条款与[来源声明](models/hi-pikoo/ATTRIBUTION.md)。[分发规则](docs/release.zh-CN.md)

原创源码、眼睛图形和项目文档适用 [Apache-2.0](LICENSE)。请保留 [NOTICE](NOTICE) 和所用第三方依赖的原始许可。完整版本、来源链接和许可见[依赖表](THIRD_PARTY.md#software-inventory)。

## 固件与开发工具

按[板型](docs/hardware-profiles.zh-CN.md)核对驱动和依赖。[板型锁文件](firmware/boards)列出各自的组件版本和哈希。ESP-IDF 5.5.5 提供平台，ESP-SR 2.5.3 负责语音前端。语音板使用 ESP-TFLite-Micro 1.4.1、ESP-NN 1.6.0 和 ESP-DL 3.3.16。微雪的双眼板和音频板资料用于硬件适配，JD9853 初始化表保留来源署名。照片字体、KissFFT 和特征提取代码保留各自许可。外壳装配指南测试使用 Node.js 24+ 内置测试模块。训练依赖由[清单](training/requirements.txt)固定，离线转写复核使用独立的 [MLX 环境](training/requirements-local-audio.txt)。外部服务的访问和费用由各提供方约定。

### 唤醒特征前端的构建边界

[上游来源和版本](firmware/plugins/wake/features/NOTICE)与许可随源码保留。语音板使用 [ESP-IDF 组件清单](firmware/plugins/wake/features/CMakeLists.txt)构建 TensorFlow microfrontend 和定点 KissFFT。清单排除了上游测试、独立程序入口和 memmap 辅助工具。KissFFT 只编译 `kiss_fft.cc` 与 `tools/kiss_fftr.cc`。上游 `tools/Makefile` 依赖另一种源码布局和 `.c` 后缀，保留它方便核对来源。请按[开发指南](docs/development.zh-CN.md)构建固件。

## 唤醒模型

[Hi Pikoo 权重](models/hi-pikoo/README.zh-CN.md)单独适用[非商业条款](models/hi-pikoo/LICENSE.md)。[来源清单](models/hi-pikoo/ATTRIBUTION.md)列出 OpenAI API 合成数据、Kokoro、Piper、FLEURS、LibriSpeech 和 MUSAN。分发权重副本时须随附模型卡、许可、来源和授权记录。

[授权记录](models/hi-pikoo/PERMISSION.md)仅覆盖指定哈希的权重。语音固件仅做编译验证，CI 仅分发不含模型的 Core 固件。训练语音、家庭录音和检查点不在公开仓库内。

Flash 存储组件 [chunlinboss/esp_sqlite3 0.3.3](https://components.espressif.com/components/chunlinboss/esp_sqlite3/versions/0.3.3) · MIT · SQLite 3.54.1 (public domain) · shox96 (Apache-2.0). `LICENSES.md` 随 Core 归档分发。

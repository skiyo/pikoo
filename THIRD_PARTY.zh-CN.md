# 第三方来源与许可

[English](THIRD_PARTY.md) | **简体中文**

核对 Agent 3.0 产物时，请确认[板型](docs/hardware-profiles.zh-CN.md)与构建清单中的模型哈希。[常规模型](models/hi-pikoo/README.zh-CN.md) · [可选试验](models/hi-pikoo-20261211/MODEL_CARD.zh-CN.md) · [公开检查](docs/public-audit.zh-CN.md)

板级集成参考微雪 DualEye 与 Audio Board 文档。JD9853 屏幕初始化表保留来源署名与 Apache-2.0 声明。各固件只使用所选板型和扩展需要的驱动。[第三方来源与依赖详情](THIRD_PARTY.md)

圆板相机使用 [esp32-camera](https://github.com/espressif/esp32-camera) 2.2.0。识图短答使用 GNU Unifont 16.0.04 的位图子集，按照 [SIL OFL 1.1](firmware/plugins/display/fonts/LICENSE-OFL.txt) 分发，保留[来源与署名](firmware/plugins/display/fonts/NOTICE.txt)。

原创代码、图形和文档采用 Apache-2.0，上游软件、模型和数据保留各自条款。[英文依赖表](THIRD_PARTY.md)列出固定版本、用途、官方来源与许可；[NOTICE](NOTICE)保留复制源码声明，二进制包随附实际依赖许可正文。

Muse 仅参考视觉节奏与模拟器组织，未复制 Muse 代码或 Jollybot 素材。微雪文档和示例用于硬件集成参考，保留供应商权利。

外部语音、推理与搜索 API 由使用者配置，其访问权限、费用与条款独立于源码许可证。

当前权重公开下载，附[非商业模型条款](models/hi-pikoo/LICENSE.md)、[模型卡](models/hi-pikoo/MODEL_CARD.zh-CN.md)及[完整数据来源](models/hi-pikoo/ATTRIBUTION.md)。训练涉及 ChildMandarin、LibriSpeech、ESC-50、已审核公开讲话及合成音频，不分发原始音频。ChildMandarin 的访问条款未单列训练权重；署名不表述为已获得所有额外授权。家庭录音不参与训练、增强、校准和选模。

维护者已确认模型发布许可，见 models/hi-pikoo/PERMISSION.md；非商业模型条款和来源要求继续适用。

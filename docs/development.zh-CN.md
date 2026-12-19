# 开发与测试

[English](development.md) | **简体中文** · [文档目录](README.zh-CN.md)

## 选择开发任务

先从想看到的效果选入口。让另一种双屏硬件眨眼，先看显示驱动和板型。如果要改模型何时能选择眨眼，查看[双眼 Skill](../firmware/plugins/eyes/SKILL.md)、[动作定义](../firmware/plugins/body/plugin.hpp)和[授权策略](../firmware/core/include/pikoo_policy.hpp)。修改任务排队或取消方式时，从 [Agent Core](../firmware/core/README.zh-CN.md) 开始。

| 目标 | 实现路径 | 先验证 |
|---|---|---|
| 改接线 | [板型 JSON](hardware-profiles.zh-CN.md) → 解析器 → 生成板型定义 | 解析下方真实和模拟板型 |
| 添加快速工具 | [音量插件](../firmware/plugins/volume/plugin.hpp) → [本轮授权](../firmware/core/include/pikoo_policy.hpp) → 执行器 | `bash tools/test-body.sh` |
| 等待硬件 | [相机注册](../firmware/plugins/camera/plugin.hpp) → [异步 SDK](plugin-sdk.zh-CN.md) → 交互状态 | 身体与内核测试，覆盖取消 |
| 接入新服务 | [配置](configuration.zh-CN.md) → [请求与结果处理](../firmware/core/pikoo_backend.cpp) | 模拟服务和网络测试 |

## 准备适当的环境

固件构建需要 ESP-IDF 5.5.5 和 ESP32-S3 工具链。主机测试使用 C++17、Python 3、OpenSSL 和 SQLite 开发库。激活 ESP-IDF 后，脚本通过 `IDF_PATH` 定位 cJSON。外壳装配指南测试使用 Node.js 24+ 的内置测试模块，无需安装额外的 JavaScript 依赖。

macOS 按需将 `OPENSSL_PREFIX` 指向 OpenSSL 安装目录。Ubuntu 可安装 `libssl-dev` 和 `libsqlite3-dev`。训练依赖另行管理，普通开发无需 TensorFlow 或服务密钥。

## 目录职责

| 目录 | 适合修改的内容 |
|---|---|
| `firmware/core` | 配置、协议标准化、会话和工具行为 |
| `firmware/plugins` | 能力接口、芯片或总线驱动与交互预设 |
| `firmware/boards` | 纯 JSON，描述板型接线、实例、交互与默认启用值 |
| `firmware/platform/esp32` | ESP-IDF 启动、任务、USB、传输、存储及共享总线 |
| `sdk/plugin` | 公共 C++ 插件接口与注册 API |
| `firmware/simulator` | 原生模拟驱动、Agent 和快门回归、双眼渲染测试 |
| `tools` | 安装、配置、打包与检查 |
| `examples` | 公开配置模板与[可运行插件样例](../examples/README.zh-CN.md) |
| `models/hi-pikoo` | 已审核的模型、策略及元数据 |
| `training` | 语料校验、训练与评估 |
| `hardware/enclosure` | 可打印零件和双语装配说明 |

## 执行静默检查

```sh
bash tools/check.sh
PIKOO_SANITIZE=1 bash tools/test-local-agent.sh --services
bash tools/test-local-agent.sh --network --cycles 100
bash tools/test-local-agent.sh 28800
```

`check.sh` 覆盖公开内容与链接、原生身体控制/推理重试/音频/会话/双眼、静态图导出和装配指南、生成规划器、启用 sanitizer 的服务测试及 Python 工具。单独服务命令适合开发时定向验证，完整检查通过且没有修改后无需重复运行。网络夹具使用假凭证和本地 TLS。最后一条加速处理 28,800 秒合成 PCM，不代表真实耗时八小时的板上运行。这些测试不打开麦克风或扬声器。

按[双眼板指南](dualeye.zh-CN.md#启动预览)离线生成单帧。修改绘制器后，可在安装 Pillow 的环境中运行 `python3 tools/render-eyes.py`，重新生成 `docs/images/dualeye` 下的静态图。提交前核对图片变化。

### 相机和语音的静默回归

局部修改可以从下列命令中选取相关检查。上面的完整套件已包含这些项目。夹具使用模拟时间、合成数据和本地测试传输，无需开发板、音频设备、服务密钥或真实照片。

```sh
bash tools/test-body.sh
bash tools/test-body-http.sh
bash tools/test-core.sh
python3 -m unittest discover -s tools -p 'test_stability.py'
```

| 验证依据 | 能验证什么 |
|---|---|
| [会话控制器](../firmware/tests/parallel_vision_test.cpp) | 模拟取景和复核各 30 分钟、同一通话中拍摄 100 次、取消后收到 100 次迟到结果、两种返回顺序、实体确认和挂断 |
| [HTTP 传输](../firmware/tests/body_http_test.cpp) | 普通推理与最大尺寸合成 JPEG 并发请求 100 轮，含 50 次取消 |
| 核心与[采样审计测试](../tools/test_stability.py) | 按键和显示行为、样本有效性、计数器变化和异常轨迹拒绝 |

实际帧率、板上双层 TLS 内存需求、听感和服务端延迟需要按[同板验收流程](stability.zh-CN.md)另行记录。

### 离线检查屏幕

可选的[界面模拟器](../firmware/simulator/photo-screen.cpp)使用合成图片和固件的 RGB565 绘制代码。安装 Cairo 和 pkg-config 后，在仓库根目录运行以下命令。生成的十二个界面可用于检查布局和颜色。触控安装方向、实际帧率和电流需要在实机上测量。

```sh
c++ -std=c++17 -O2 -Ifirmware/plugins/display firmware/simulator/photo-screen.cpp \
  $(pkg-config --cflags --libs cairo) -o /tmp/pikoo-screen
/tmp/pikoo-screen /tmp/pikoo-screens.png
/tmp/pikoo-screen /tmp/pikoo-progress.png --progress
```

## 定向验证与真实语音

`bash tools/test-body.sh` 同时运行身体控制器和 [Agent 3.0 测试](../firmware/tests/agent_v3_test.cpp)。400 条用例由 25 组意图 × 2 种语言 × 8 种表达组成，使用已给定的参数检查授权。该测试还覆盖快照转换、存储写满、任务取消和天气来源缺失。模型选择工具、语音识别和实机动作需要独立验证。

根据改动选择最小相关检查，复用已通过且未受影响的结果。身体控制用 `bash tools/test-body.sh`，传输重试用 `bash tools/test-body-http.sh`，安装方向和绘制用 `bash tools/test-eyes.sh`。完整软件检查通过后不重复运行相同子集。代码或出现的新失败确实影响多个模块时，再扩大回归范围。

真实语音测试会通过 Mac 扬声器发声并调用已配置服务，只在明确允许时执行；不会随静默检查自动运行：

```sh
python tools/generate-body-voice.py --cases testdata/body_voice_cases.json --out /tmp/pikoo-voice-fixtures
python tools/test-body-voice.py --port PORT --cases testdata/body_voice_cases.json --audio-dir /tmp/pikoo-voice-fixtures --out /absolute/private/voice-results.json
```

需要 Tingting、Samantha 系统语音、已解除静音的系统输出和清晰收音。判定检查实际结果、写入次数与回执；否定/引用用例还要求识别判定证据及会话未被误关闭。正常批次保持会话；`--snapshot-every N` 单独用于静音/导出/恢复的重连压力测试，默认关闭。经历和测试数据必须留在私有目录，检查原生备份未包含转写，兼容导出的 `history` 为空。

组合用例使用 `testdata/body_voice_compound_cases.json`。可按改动创建仅包含相关条目的私有用例文件，先生成对应语音再执行。如需测试真实模型的动作选择，先用 `bash tools/build-body-host.sh` 编译本地执行器。以下操作调用付费推理服务。`python3 tools/test-body-semantics.py --config /absolute/private/device.json --out /absolute/private/semantic-results.json` 仅发送合成指令，在电脑上验证工具选择和执行结果。真实麦克风、声学和长稳验收需要另行测试。证据范围与实际记录见[验证与发布](release.zh-CN.md)。

## 扩展适配器或工具

服务协议适配放在 `firmware/core/`，网络传输和存储接入放在 ESP32 平台。更新协议时对齐 C++ 与 Python 配置校验，核查参数、认证、取消、错误映射和持久化。用模拟服务测试成功、畸形数据和迟到结果。供应商协议和任务超时定义集中在[架构](architecture.zh-CN.md)及[配置参考](configuration.zh-CN.md)。

接入新推理协议时，同步更新 [Python](../tools/configure.py) 与[固件](../firmware/core/pikoo_config.cpp)校验。映射服务商回复时保留调用 ID，按相同协议回传结果，遵守[任务时限](agent-execution.zh-CN.md)。测试正常读取、畸形参数、令牌过期，以及写入提交后服务失败。夹具中不要包含真实凭证。

## 添加或修改板型

1. 核对 ESP32-S3 的 Flash、Octal PSRAM、原生 USB、PCB 修订、外围控制器和引脚。兼容接线和外设可复用已有板型。
2. 在 `firmware/boards/` 添加同名 JSON，填写实例、引脚、共享总线、逻辑角色和默认扩展。可用 `python3 tools/hardware_profiles.py --board <id>` 检查配线和依赖。更换芯片时先注册相应驱动，再在 JSON 中选用。
3. 构建目标板型，检查产物清单和 USB 离线记忆，并记录需要的外设和服务证据。板型选择与命令见[板型与外设](hardware-profiles.zh-CN.md)。

### 增加或修改插件

在 `firmware/plugins/` 按能力增加实现和驱动。公开类型来自 `sdk/plugin/`。设备侧登记插件及依赖，按[插件 SDK](plugin-sdk.zh-CN.md)定义模型工具、Skill、参数校验和回执。对选配插件分别验证未编入、停用和已就绪，也要验证调用前停用或执行失败时的回执。

### 无板模拟硬件配置与快门

从源码根目录运行：

```sh
python3 tools/hardware_profiles.py --board waveshare-audio-v1.1
python3 tools/hardware_profiles.py --simulate --profiles firmware/simulator/profiles --board simulator-gpio-shutter
bash tools/test-core.sh
```

回归用真实圆板配置和[模拟板型](../firmware/simulator/profiles/simulator-gpio-shutter.json)运行同一套 C++ 状态机。模拟板型把直连 GPIO4 设为快门，复用 GPIO38 上的七灯 WS2812 配置，OV5640 由假驱动提供注册和就绪测试。通过时两套配置分别输出 `PASS: … shutter, ringback, greeting gate, inactivity and camera readiness`。测试覆盖回铃和问候期间零音频上传、20 秒建连上限、20 秒空闲道别、照片重拍、单次确认和迟到结果丢弃。HTTP 请求格式、识图回执和板载记忆隔离由 `tools/test-body.sh` 检查。[视觉并发测试](../firmware/tests/parallel_vision_test.cpp)用虚拟时钟和模拟输入输出运行会话控制器。`tools/test-body-http.sh` 检查并发传输，`tools/test-eyes.sh` 检查双眼渲染。

要将同一思路用于新板，从出货板型 JSON 派生一个文件，修改唯一的 `id` 和 `build_name`，核对 GPIO、总线、地址和角色，再用 `python3 tools/hardware_profiles.py --board <id>` 和 `bash tools/build-device.sh --board <id>` 校验和构建。生产配置使用已支持的芯片实例，模拟的 OV5640 只放在模拟板型。台架安装预检始终显式指定 `--board` 和 `--build`。

## 验证固件修改

用 `tools/build-device.sh` 构建受影响的[板型](hardware-profiles.zh-CN.md)。Software checks 流水线编译Core 最小板、DualEye 与 Audio Board。对同一目标在本地构建，记录镜像大小、分区余量和静态内存。板上在语音与后端并发时测量堆低水位、最大连续块、栈余量、队列峰值和 I²S 错误，使用临时数据验证重启读回与取消。声学、断电和长稳必须有实机证据，应报告时长与负载而不是笼统写“通过”。

圆板的内存回归要使用新的空构建目录。已有构建目录里的 `sdkconfig` 会保留旧的传感器选项。核对只启用 OV5640，并查看 `pikoo.map` 中 JPEG 转换暂存区和注意力查找表的位置。[链接配置](../firmware/platform/esp32/main/round_memory.lf)仅把这两个库对象的 BSS 分配到 PSRAM。音频任务栈、Flash 任务栈和 LCD DMA 缓冲区保留在片内。SD 任务优先使用 PSRAM，挂卡时由内部栈上的 Flash 任务处理 NVS。Flash 任务不可用或外部栈申请失败时，SD 任务改用内部栈。

复测时分别记录无通话取景、边说边取景、重开、识图后重拍。按相同取景窗口计算已显示帧的增量与时间之比，并单列传感器回退。比较 `heap status` 的实时采样和启动以来的历史低水位，读取 `perf status` 的最近会话循环 P99，用 `audio stats` 复核供给间隔、解码、队列和 I²S 错误。画面吞吐量提升时仍需保持 900 毫秒语音起播缓冲。

如要包含训练测试，请先[准备训练环境并设置两个上游源码路径](../training/README.zh-CN.md)，再使用该 Python 解释器运行 `PIKOO_CHECK_TRAINING=1 bash tools/check.sh`。检查是否有跳过项。语料下载和付费音频生成需要单独执行。

[架构](architecture.zh-CN.md) · [构建验证](release.zh-CN.md) · [贡献指南](../CONTRIBUTING.zh-CN.md)

## 备用板存储验收

**批量迁移前请先完成以下备用板验收。** 在 ESP-IDF 5.5.5、FatFS、安全模式 512 字节扇区下，六种模拟布局的非对齐读回各出现一个不一致页。随后在 ESP32-S3 Audio Board v1.1 上对比数据库启动期间的 27 次跨页读取，其中 3 次与分段读取结果不同，起点均为逻辑扇区 165。按页拆读后，数据库完整性检查通过。

[Flash 适配层](../firmware/platform/esp32/main/flash_memory.cpp)在每个 4 KiB 磨损均衡页边界拆分读写，覆盖首次挂载和日志恢复。[主机回归](../tools/test-storage.sh)覆盖物理页不连续、边界长度和读写错误。仍需完成实机断电和长时间运行测试。

1. 记录板型、构建提交、分区表、文件系统参数和对齐方式。用合成数据逐字节比较顺序读及跨一页或多页的非对齐读。重新挂载、重启后复测。出现差异立即保留偏移和校验值。
2. 在真实库执行写入、检索、更新、遗忘、备份和恢复。用独立提交日志核对 ID、修订号、条数和内容。在专用测试板的 100 次写入中随机断电。已确认提交必须保留，每笔事务必须完整。发现差异即停止。
3. 在当前 32 KiB 缓存目标下，用同组查询报告冷读和热读延迟的 p50、p95、p99。写入及移卡时记录剩余堆、音频丢帧与任务进度。更大缓存、PSRAM 搜索文本和压缩仍待评估，保留当前参数作对照。
4. 附[实机矩阵](stability.zh-CN.md)、私有备份校验结果及[迁移预检](storage.zh-CN.md)。用无卡、满卡和换卡场景跑完[文件流程](files.zh-CN.md)。用虚构内容检查拍摄本身不写文件，两种确认方式都只发送一张图片，识图成功后才自动存卡。

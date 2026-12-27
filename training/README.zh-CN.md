# 训练与评估 Hi Pikoo

[English](README.md) | **简体中文** · [文档目录](../docs/README.zh-CN.md)

先查[模型卡](../models/hi-pikoo/MODEL_CARD.zh-CN.md)，记录数据划分、检测器版本、阈值、每小时误触和漏唤醒。当前圆板用 K1 拨号。检测器测试仅在本机执行。判断误唤醒前先核对[事件来源](../docs/stability.zh-CN.md)。

比较唤醒率前先记录板型和构建方式。[公开圆板 ZIP](../docs/quick-install.zh-CN.md)未编入唤醒检测器。K1 视频取样和 USB 静音测试卡不会产生可用于唤醒训练的麦克风样本，也无法测量误唤醒率。

## 先确定实验目标

| 想回答的问题 | 使用什么 | 保留的证据 |
|---|---|---|
| 这块板能运行内置模型吗？ | [板型构建与模型身份检查](../models/hi-pikoo/README.zh-CN.md) | 模型和策略哈希、该板上的内存分配与耗时。 |
| 能否稳定检测唤醒词？ | 冻结权重、未参与训练的说话人、连续负样本音频 | 分组召回率、每小时误触发次数、延迟和各组样本数。 |
| 怎样训练兼容的检测器？ | 已获授权的私有数据与下方训练流程 | 训练、开发、测试说话人隔离，来源记录、INT8 导出与匹配策略。 |

儿童真实语音仍是[待验收项](../models/hi-pikoo/MODEL_CARD.zh-CN.md)。家庭录音、身份信息和授权记录留在仓库外。报告汇总指标，合成样本与真人样本分开统计。

[内置检测器](../models/hi-pikoo/README.zh-CN.md)可直接本地构建。仓库不含训练检查点和原始录音。请用自有且已授权的材料训练兼容模型，或评估冻结的内置模型。重新训练无法逐字节复现内置权重。

## 环境

使用独立的 Python 3.11 环境，从仓库根目录运行。CMake 需要先[编译语音板](../docs/getting-started.zh-CN.md)获取组件。所有数据和输出都放在新的私有目录。

```sh
python3.11 -m venv .venv
. .venv/bin/activate
python -m pip install -r training/requirements.txt
python -m unittest discover -s training -p 'test_*.py'
WORK="$HOME/.config/pikoo/lab"
mkdir -p "$WORK"
chmod 700 "$WORK"
MODEL=models/hi-pikoo/hi_pikoo.tflite
python training/check_esp32_model.py --model "$MODEL" --output "$WORK/static.json"
cmake -S training/micro_check -B "$WORK/micro"
cmake --build "$WORK/micro" -j 2
MICRO="$WORK/micro/pikoo_micro_check"
"$MICRO" "$MODEL"
```

静态检查覆盖模型体积、张量和算子。主机 Micro 运行时分配 256 KiB 张量区并检查状态复位。失败时先核对权重、组件和运行时版本。ESP32-S3 内存与耗时需要上板测量。

## 评估内置检测器

准备数组格式的 `test.json`，各条音频不得重复。每条写入单声道 16 或 24 kHz PCM16 WAV 的相对 `path`、文件 `sha256`、取值 `test` 的 `split` 和数值 `label`（1 或 0）。目标句需标注从录音开头算起的 `completion_ms`，可选填 `cohort`，如 `piku`。负样本包含残句、近音、普通语音和环境音。禁止用测试集调参。

```sh
python training/evaluate.py --manifest "$WORK/test.json" --micro-check "$MICRO" --output "$WORK/metrics.json"
```

评估器使用冻结的三步平均和精确阈值，比较三次复位后的输出序列，报告各组命中、出现误触发的负样本条数、提前触发次数和 p95 延迟。报告留在私有目录。主机样本通过不代表总体召回或实机验收通过。[已知局限](../models/hi-pikoo/MODEL_CARD.zh-CN.md)

## 使用准入数据训练

1. 记录来源、同意、保留期限和用途。训练、验证和测试按说话人与音频哈希隔离。家庭录音、仅供评估和受保护样本禁止进入训练。[隔离检查](wake_test_isolation.py) · [复核](hi_pikoo_review.py) · [准入](hi_pikoo_admit.py)
2. 标注前将下方契约保存为 `target.json`。Apple Silicon 离线转写复核使用[独立依赖](requirements-local-audio.txt)与本地转写模型。另行确认发音，先检查隔离结果再继续。

```json
{"target":"hi-piku-piko-v2","accepted_names":["piku","piko"],"declared_before_corpus_training":true}
```

3. 使用准入工具生成 `admitted.json`，准备合规背景音元数据 `background.json` 和含 `audio_sha256` 登记表的 `protected.json`。文件路径相对各清单解析。使用下方固定提交的干净 microWakeWord 源码。

```sh
git clone https://github.com/OHF-Voice/micro-wake-word.git "$WORK/upstream"
git -C "$WORK/upstream" checkout 4665173cd35f1cff9a61e06fc427f124766c488e
python training/hi_pikoo_admit.py --help
python training/hi_pikoo_train.py --manifest "$WORK/admitted.json" --background-manifest "$WORK/background.json" \
  --protected-hashes "$WORK/protected.json" --target-contract "$WORK/target.json" \
  --upstream "$WORK/upstream" --output "$WORK/comparison"
python training/hi_pikoo_verify.py --comparison "$WORK/comparison" --micro-check "$MICRO" --freeze-output "$WORK/frozen"
```

4. 训练会核查来源隔离、导出有状态 INT8 并比较序列与流式结果。验证使用训练夹具和开发集。没有合格模型时，查看比较报告，保持测试集封闭。独立测试先做[复核](hi_pikoo_sealed_review.py)，再[评分](hi_pikoo_sealed_score.py)，保留使用记录。

## 板级检查

在 ESP-IDF 终端用 `bash tools/build-device.sh --board waveshare-dualeye-1.28 --wake-benchmark` 生成独立合成诊断镜像，位于 `firmware/build-wake-benchmark`。它运行屏幕并关闭麦克风、功放和网络。记录 `wake_bench` 分配状态、张量区用量、600 步测量的 p99、最大值及超出 30 ms 的次数。各板型还需使用常规固件验证采音、播放、环境误唤醒和插件并发。[真人诊断工具](../tools/wake-trials.py) · [USB 控制](../docs/firmware.zh-CN.md)

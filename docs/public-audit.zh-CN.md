# 公开提交检查

[English](public-audit.md) | **简体中文** · [文档目录](README.zh-CN.md)

[圆板免编译安装](quick-install.zh-CN.md) · [备份与恢复](firmware.zh-CN.md)

文档改动先把新增页面加入 Git 索引，在仓库根目录运行 `python tools/check_docs.py`。它离线读取受跟踪的 Markdown、本地声明、分区表和命令定义，不会执行文档中的命令。另行核对警告位置、翻译和 Mermaid 实际渲染。截图和示例回执使用虚构数据。

推送前审查所有跟踪变更，特别是生成文件和二进制资源。按[开发环境](development.zh-CN.md)准备依赖，在仓库根目录运行。

```sh
git status --short
git diff --cached --check
python tools/check-public-repo.py
(cd models/hi-pikoo && shasum -a 256 -c SHA256SUMS)
(cd hardware/enclosure && shasum -a 256 -c checksums.sha256)
(cd hardware/audio-board-enclosure && shasum -a 256 -c checksums.sha256)
bash tools/check.sh
```

## 分模块审查

从[首页示例](../README.zh-CN.md#pikoo-能做什么)选一个请求，找到对应的[插件和 Skill](../firmware/plugins/README.zh-CN.md)，核对所需的硬件、在线服务和实体确认。描述儿童使用效果时需要对应人群的验证证据。合成唤醒样本与成功编译只能说明各自的测试结果。

| 改动 | 核查内容 |
|---|---|
| 固件与插件 | 板型、能力就绪条件、当轮授权、取消和回执。检查[三板编译](release.zh-CN.md)。 |
| 文档 | 双语一致性、相对链接、图片、锚点、Mermaid、命令参数和示例占位符。 |
| 检测器 | 唯一权重、匹配策略、完整校验和、授权记录和[模型卡](../models/hi-pikoo/MODEL_CARD.zh-CN.md)。检查点与训练数据不公开。 |
| 资源与依赖 | 核查依赖锁、来源、许可原文、提示音哈希、字体和外壳文件。[清单](../THIRD_PARTY.zh-CN.md) |

[检查器](../tools/check-public-repo.py)读取 Git 跟踪文件。CI 另用 Gitleaks 扫描可达提交历史并脱敏输出。请在本地定位失败原因。录音、个人路径、设备标识、备份、私人服务地址和日志都留在仓库外。凭证泄露时按[安全指南](../SECURITY.zh-CN.md)处置。

发布前逐一核对[候选版本](release.zh-CN.md#media-changes)、官网下载、应用包和源码树。重新下载并校验摘要。完整 Flash 备份、SQLite 导出、服务商报文和原始串口日志均需保密。公开媒体验收报告只需要结果和无法定位个人的计数。

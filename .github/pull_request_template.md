## Problem and change / 问题与改动

Describe a request or activity, the board it runs on, and what a family can observe. For documentation, name the guide and the steps you checked. Use fictional examples. / 描述一个具体请求或活动、对应板型和使用者能观察到的结果。文档改动请注明核对过的指南和步骤。示例使用虚构数据。

## Verification / 验证

List affected board profiles, chip drivers or capabilities, interaction presets, plugin options, source commit or image hash, commands and results. Identify host/simulator, CI artifacts, offline hardware and real-provider evidence separately. / 列出受影响板型、芯片驱动或能力、交互预设、插件选项、源码提交或镜像哈希、命令及结果。区分主机模拟、CI 产物、离线实机和真实服务证据。

## Contribution checklist / 提交检查

- [ ] English and Chinese guides, examples and anchors match. / 已核对中英文指南、示例与章节锚点。
- [ ] Plugin changes include the manifest, Skill, implementation where needed and tests for availability, authorization and receipts. / 插件改动包含声明、Skill、必要实现以及可用性、授权与回执测试。
- [ ] Examples exclude children's voices, faces and identifying details. / 样例中没有儿童原声、人脸或可识别身份的细节。
- [ ] No credentials, household information, raw audio/conversations or restricted weights included.
- [ ] New dependencies/references have documented licenses and provenance.
- [ ] Media changes distinguish local preview, skipped samples, submissions, receiver coverage and model answers. / 涉及媒体时分别报告本机取景、主动跳过、提交、接收范围和模型回答。
- [ ] Appropriate checks completed with hardware and model limitations stated accurately.
- [ ] Only Core and verified Audio Board `--no-wake` ZIPs may be uploaded. / 仅允许上传 Core 与已验证的圆板 `--no-wake` 固件包。

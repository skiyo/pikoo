# 一张照片如何加入对话

[English](parallel-vision.md) · **简体中文** · [文档目录](README.zh-CN.md) · [相机操作](camera.zh-CN.md)

**长按 K1 控制语音，长按 K2 控制相机，短按 K3 拍照。** 复核后点 ✓ 或再短按 K3 授权发送一张 JPEG。取景视频留在本机。

> **开发版。** 控制器测试使用虚拟时间、模拟传输和模拟音频。麦克风标志、播报时机、服务响应和内存余量仍需[上板验收](stability.zh-CN.md#同板相机与语音验收)。

## 已经在聊天

对准一片树叶，问“这是什么树？”拍好后先检查背景。确认发送后，可以接着问“秋天树叶为什么会变黄？”第一张照片还在识别时，Pikoo 可以继续回答第二个问题。

```mermaid
sequenceDiagram
    participant U as 家人
    participant P as Pikoo
    participant V as 视觉服务
    participant L as Live
    U->>P: 拍摄并在本机复核
    U->>P: 确认发送这一张
    par 一次识图请求
        P->>V: JPEG 和相关问题
        V-->>P: 简短讲解与详细观察
    and 继续原来的通话
        U->>P: 问另一个问题
        P->>L: 继续传输麦克风音频
        L-->>P: 语音回答
    end
    P->>P: 等对话出现空隙
    P->>L: 提交一次引用形式的识图文字
    L-->>P: 接收回执及随后可能生成的音频
```

板载 Agent 会检查最近的说话声、待处理的回复、提示音和后台任务，再决定何时播报。等待期间可以先看屏幕。已有通话无需重新问候，**麦克风仍在收音**。长按 K1 挂断后，已经确认的识图仍可完成，屏幕仍保留照片，不会自动重拨。

## 从待机开始

长按 K2 本地取景，短按 K3 拍照，复核后点 ✓ 或再短按 K3 发送。发送前可以长按 K1 主动开始对话。下图展示未操作 K1 的流程。

```mermaid
sequenceDiagram
    participant U as 家人
    participant P as Pikoo
    participant V as 视觉服务
    participant L as Live
    U->>P: 取景、拍摄、复核
    U->>P: 确认识图
    P->>P: 连接 Wi-Fi 并校时
    par 独立识图
        P->>V: 一张已复核的 JPEG
        V-->>P: 结构化观察，保留照片画面
    and 语音可用时预连接
        P->>L: 建立连接，跳过问候
        L-->>P: 会话就绪
        P->>L: 发送合成静音
    end
    P->>L: 提交一次识图结果
    L-->>P: 匹配的回执和播报音频
    P->>P: 播放结束并排空
    P->>L: 开始上传真实麦克风音频
```

两项服务均可能计费。屏幕先保留照片，Live 先就绪则发送合成静音等待，直到结果播报排空后才开麦。预连接中长按 K1 会取消语音，已确认的识图继续。

| 发生的事 | 相机与识图 | 语音 |
|---|---|---|
| 识图失败或手动停止识图 | 屏幕正常时回到复核。重试需重新确认。 | 释放本次识图专用预连接，保留主动发起的通话。 |
| Live 中断，Wi-Fi 仍正常 | 已确认的请求可以继续，照片保留在屏幕上。 | 不自动重拨。 |
| 结果回来前长按 K1 | 保留照片和正在处理的请求。 | 保持挂断。只有主动再开语音，才允许播报尚未提交的答案。 |
| 已提交播报后，在同一结果页用 K1 或 USB `wake` 重新通话 | 保留本次识图文字，不重传图片。关闭或重拍后失效。 | 进入对话时用 `session.thinking.append` 提交一次引用文字，方便追问。不会要求重读。 |
| Wi-Fi 断开 | 本地取景可用，发送中的照片回到复核。 | 原通话可能中断。 |
| 关相机或重拍 | 丢弃过期结果，已保存文件保留。 | 普通通话的 20 秒计时独立继续。 |

## 各环节如何交接

| 负责模块 | 做什么，如何判断完成 |
|---|---|
| [相机和显示](../firmware/platform/esp32/main/visual_workers.inc) | 本机显示取景画面。确认时核对照片编号、屏幕可用性和完整传屏，完整显示 600 毫秒后才接受新手势。 |
| [会话任务](../firmware/platform/esp32/main/photo_controller.inc) | 构图期间保留相关视觉问题。发送前复查模组，接收结果时核对 `camera_session`、`photo_id` 和 `request_id`。 |
| [视觉任务](../firmware/platform/esp32/main/vision_worker.inc) | 用独立 HTTPS 客户端流式发送一张只读 JPEG。与普通推理共用 `llm` 服务配置，分别管理取消和时限。 |
| [普通推理](../firmware/platform/esp32/main/backend_worker.inc) | 处理委派任务与搜索。识图期间暂缓自动记忆整理。[资源紧张](architecture.zh-CN.md#圆板的视觉并发)时可让 HTTP 请求依次执行。 |
| [Live Agent](../firmware/core/pikoo_agent.cpp) | 通过 `session.commentary.append` 提交长度受限的引用文字。用原事件编号核对 `session.commentary.appended`。相机工具的拍摄回执本身没有发送权限。 |
| [播放任务](../firmware/platform/esp32/main/audio_pipeline.inc) | 跟踪播放代次和首次有效语音写入。连续音频流无法证明家人听到了哪些具体字句。 |

视觉请求一次最多输出 1,024 tokens。Live 先接收简短讲解，确认回执后再通过 `session.thinking.append` 逐段发送详细观察，每段内容含引用和指令不超过 500 字节。切图会作废未发送的片段。已发给服务商的数据无法撤回。结果页保留解码画面，文件任务完成后释放 JPEG。详见[隐私](../SECURITY.zh-CN.md)、[USB 证据](usb.zh-CN.md#相机与语音诊断)和[故障定位](troubleshooting.zh-CN.md#照片和语音分别排查)。

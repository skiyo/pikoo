# 取景画面怎样进入 Live

[English](parallel-vision.md) · **简体中文** · [文档目录](README.zh-CN.md) · [相机操作](camera.zh-CN.md)

使用[按键](audio-board.zh-CN.md)前请确认镜头内没有私人物品。通话可能产生费用。

## 从待机开始

```mermaid
sequenceDiagram
  participant K as K1
  participant S as Session
  participant D as LCD
  participant L as Live
  K->>S: 1 s
  par 本机
    S->>D: Preview
  and 网络
    S->>L: Connect
  end
  L-->>S: Ready
  S->>S: 接通音结束后检查麦克风
  S->>L: Audio
  opt 新视图已验证
    D-->>S: 已显示画面
    S->>L: 抽样 H.264
  end
  opt 安静约 1.5 秒
    S->>L: 可选问候一次
  end
  K->>S: 1 s
  S->>S: 撤销音视频授权
  S->>L: Close
```

## 已经在聊天

控制消息、PCMU 语音和 H.264 视频共用一个对等连接。接通音结束后才开麦。只有进入对话且屏幕可见时才能共享新画面。短按 K2 的保存请求交给 SD 任务，不补拍、不调用额外服务、不切换传感器模式。负载恢复后，新一代镜头必须等到新帧显示完成。

## 各环节如何交接

- [按键](../firmware/plugins/button/include/pikoo_live_keys.hpp)按首次按下时的状态识别意图。挂断过程中发生掉线，按住的手指不会开启下一通。
- [取景](../firmware/platform/esp32/main/preview_controller.inc)在本地启动。[镜头控制](../firmware/platform/esp32/main/video_lens.inc)在条件满足后才批准本次画面。
- [编码队列](../firmware/platform/esp32/main/live_frames.inc)只有一个槽位，输入是 224 × 168 或回退时 320 × 240 的大端 RGB565 画面。跳过超过 500 毫秒的输入。提交时先核对授权，目标是从取帧到提交低于 750 毫秒。达到 1,200 毫秒或已撤销授权的帧直接丢弃。槽位忙就跳过，每帧都能独立解码。
- [发送端](../firmware/platform/esp32/main/rtc_sender.inc)优先处理每批 40 毫秒的声音。每批生成两个独立的 20 毫秒 PCMU 音频包，RTP 时间戳相隔 160 个采样点。两个包各自进行媒体保护和长度封装，尽量合并成一次代理写入。同一批次内就完成发送，只在有余量时提交视频。画面不经过拍照任务、SD 归档或视觉摘要。
- [视频分包](../firmware/platform/esp32/main/video_output.hpp)由固定版本 esp_peer 1.5.8 处理 H.264 大单元的分片。在编码器的 1,300 字节预算内预留 128 字节，把 12 字节的 RTP 头复制到空隙末端，原样转发有效载荷。序号、时间戳和帧末标记由编码器生成。此适配仅用于 H.264。升级依赖前需重新运行 `video check` 和[线上传输测试](usb.zh-CN.md)。
- 如果静音或挂断取消了第二个包，发送端也会丢弃还没写入代理的第一个包，已经分配的序号和时间戳不再复用。接收报告可能在挂断时出现缺包。排查漏字时，先核对缺包和说话的时间是否重合。
- 编码任务对私有副本做 2 × 2 像素平均，缩成 128 × 96，减少细碎纹理带来的编码和发包开销。本机屏幕仍显示原始取景。成功提交耗时超过 40 毫秒或帧龄达到 750 毫秒时，远端抽帧间隔暂时延长到 1.5 秒，连续两帧按时提交后恢复。连续三帧过期后，暂停显示共享标记，每两秒尝试一帧，保留本地取景和通话。授权仍有效且重新提交新画面后恢复标记，不占用重连机会。
- [诊断](stability.zh-CN.md)分别看本机显示、提交给传输层和模型理解。网络送达与服务回答需要实机验证。

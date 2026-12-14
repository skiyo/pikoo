# 相机与视觉 · 圆板

[English](camera.md) | **简体中文** · [文档目录](README.zh-CN.md)

**先练习丢弃照片。** 选一张只写了一个词、没有个人信息的卡片。从待机长按 K1，看到活动画面后短按 K1 拍摄。和孩子一起检查整张照片，再短按 K2 丢弃。取景画面只在本机显示。[硬件要求](audio-board.zh-CN.md)

语音提问需配置 Live 和[支持识图的 Responses 端点](configuration.zh-CN.md#按任务选择服务)。[相机 Skill](../firmware/plugins/camera/SKILL.md) 指导取景和拍摄。照片是否发出，由用户在设备的复核界面决定。

## 从提问到回答

1. 聊天时说“打开摄像头”进入取景，或说“读一下这页书”请求拍摄。语音快门会等待有效画面稳定。拍照时结束原 Live 会话并关闭麦克风。
2. 核对照片。画面完整显示 600 毫秒后，重新短按 K1 或点击绿色对钩。**语音、模型调用和 USB 都不能替你确认上传。**
3. 查看屏幕答案。配置了 Live 时，新语音会话可以播报结果并接续追问。图片交给配置的图像模型，Live 收到识图文字。

```mermaid
stateDiagram-v2
    state "空闲" as Idle
    state "取景" as Preview
    state "拍摄" as Capture
    state "复核" as Review
    state "本地保存中" as Saving
    state "发送中" as Sending
    state "识图结果" as Answer
    [*] --> Idle
    Idle --> Preview : 长按 K1 或请求取景
    Preview --> Capture : 有效帧和快门
    Capture --> Review : JPEG 上屏
    Review --> Preview : 重拍
    Review --> Saving : 新手势确认本地保存
    Saving --> Review : 核对结果后仍可单独识图
    Review --> Sending : 重新按 K1 或触屏确认
    Sending --> Review : 请求失败或超时
    Sending --> Answer : 识图成功
    Review --> Idle : 取消或超时
    Preview --> Idle : 关闭或超时
    Answer --> Idle : 关闭相机
```

## 按键、触屏与时限

长按约 1 秒，短按松手生效。聊天时相机默认关闭。

| 状态 | 短按 K1 | 长按 K1 | 短按 K2 |
|---|---|---|---|
| 待机或聊天 | 开启 SD 后待机进入作品库，否则显示相机提示 | 打开取景 | 待机唤醒，连接时取消，播报时打断，收听时刷新计时 |
| 取景 | 首帧上屏后拍摄 | 关闭取景 | 独立取景时加入语音 |
| 复核 | 确认发送 | 回取景重拍 | 取消 |
| 识图中 | 取消 | 退出相机 | 取消 |
| 结果播报 | 回取景 | 关闭相机，保留对话 | 打断播报继续聊 |

1.47 寸横屏右上角固定显示名称、网络和 USB 数据连接状态。聊天时声波居中，收听和播报时随音量起伏。取景和照片复核时，左侧保留完整画面，右侧 92 像素放置操作按钮。点击照片区域不会触发操作。识图答案显示在状态区下方。

取景时点右侧白色快门拍摄，点 × 关闭。复核时右侧 × 取消，回转箭头重拍，保存图标只写卡，绿色对钩确认发送。对钩下方的时钟显示剩余秒数。照片完整上屏 600 毫秒后再重新按下 K1。双键同时按下禁止发送。长按 K2 全局退出。取景和复核各 30 秒超时。独立拍照取消后回待机，聊天中拍照取消后恢复对话。识图超时 25 秒，失败保留照片，需再次确认。

取景使用 320 × 240 画面，目标上限约为每秒 15 帧。界面不变时只刷新图像区域。实际帧率受曝光、解码和屏幕传输速度影响。拍照先尝试 1024 × 768，必要时在进入复核前降至 640 × 480。复核与发送使用同一份 JPEG，上限 256 KiB。未经保存的照片仅留在内存，缺卡也能拍和识图。拍照前识别到与画面有关的最近一个问题时，Pikoo 用它提问，否则请模型简短描述画面。发送需要 Wi-Fi，以及 `llm` 中支持图像输入的 Responses 模型。

设备在第一次拍照或取景时探测相机。USB `status` 可以查看 `photo_stage`、`camera_error` 和拍摄、确认请求的计数。取景稳定后，用两次 `camera_display_frames` 的差值除以间隔秒数，得到实际完成传屏的帧率。对照 `camera_preview_frames`（已解码帧数）、`camera_decode_us`（最近一次解码耗时，微秒）和 `camera_preview_latency_ms`（解码结束到传屏完成的耗时，毫秒）定位瓶颈。用 `extension camera off` 停用已编入的相机，`default` 恢复配置的启动选项。 [会话时序](conversation-lifecycle.zh-CN.md)

## 结果异常时

`not_probed` 表示可以尝试打开相机。只有看到有效帧才能确认取景成功。快门会结束原工具任务，复核照片就是拍摄成功的依据。发送失败后需要重新实体确认。取消会停止后续处理，已发出的字节无法撤回。

[排查屏幕与相机](troubleshooting.zh-CN.md) · [照片状态机](../firmware/plugins/interaction/photo_flow.hpp) · [数据去向](../SECURITY.zh-CN.md)

[相册与作品库](files.zh-CN.md)

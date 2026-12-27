# DualEye 1.28 · BOOT 按键与表情

[English](dualeye.md) | **简体中文** · [文档目录](README.zh-CN.md)

双眼板与圆板共享[板载记忆机制](context-memory.zh-CN.md)、清单和服务接口。用 BOOT 和眼睛动画验证对话。默认板型没有相机、背部触屏或 SD 作品库。可以保留简短进度，完整作品需要支持文件的板型。

想让 Pikoo 做表情，可以选非触摸版双眼板。请它“眨一下左眼”，让孩子面对屏幕，观察自己左侧的眼睛。[`eyes` Skill](../firmware/plugins/eyes/SKILL.md) 描述表情，[身体插件](../firmware/plugins/body/plugin.hpp)提供动作，[显示插件](../firmware/plugins/display/)驱动屏幕。[打印外壳](../hardware/enclosure/README.zh-CN.md)可以选装。拍照实验请用[圆板](audio-board.zh-CN.md)。

双眼板有两块 240 × 240 圆屏。会话状态和音量驱动表情，板上显示和电脑生成的静态图共用 `firmware/plugins/eyes` 中的 C++ 绘制器。

DualEye 的 JSON 选择两块 GC9A01、`display_view: eyes` 和 `interaction: companion`。前者接入面板，视图选择双眼绘制，交互预设提供 BOOT 与待机行为。调整支持的接线或默认方向时先改板型 JSON。 [板型与外设](hardware-profiles.zh-CN.md)

下面是四种常见状态。修改表情后可以[离线生成对照图](#启动预览)，无需连接设备或模型服务。

| 倾听 | 思考 | 说话 | 已静音 |
|:---:|:---:|:---:|:---:|
| ![倾听](images/dualeye/listening.png) | ![思考](images/dualeye/thinking.png) | ![说话](images/dualeye/speaking.png) | ![已静音](images/dualeye/muted.png) |

## DualEye 唤醒与 BOOT 按键

配置有效且设备未静音时，说出完整的 **“Hi, Pikoo”**。唤醒检测在本地执行，听到问候后再提问。网络与服务商响应速度会影响就绪时间。默认对话语言是英文，设置 `agent.language: "zh-CN"` 即可使用中文，唤醒词不变。

| 操作 | 效果 |
|---|---|
| 短按 BOOT | 待机时唤醒；回答中停止当前回答 |
| 双击 BOOT | 结束对话并清除短期上下文 |
| 长按 BOOT | 切换麦克风静音 |
| RESET | 重启，保留已保存的配置与数据 |
| 语音插话 | 识别后取消当前任务和排队语音 |
| 说再见 | 播完告别语后回到本地待机 |

自然语言识别可能出错。需要明确停止时，使用 BOOT 或 USB 的 `stop`、`end` 命令。静音会清空播放并关闭会话。DualEye 空闲 60 秒后关闭会话。[圆板](conversation-lifecycle.zh-CN.md)的 20 秒空闲计时在共享视频时照常进行。明确结束会清除短期上下文，普通空闲休眠时在 RAM 最多保留 5 分钟。

**试一个动作。** 问候后说“眨左眼”或“看右边”。左右按面对屏幕的人定义。眨眼持续 350 毫秒，表情和视线可以指定最长 10 秒。双眼是显示屏，不具备摄像功能。效果异常时先和下方离线预览对照。

双眼只负责显示，眼神变化不传输摄像头数据。静默检查可对照下方的参考图。圆板的[视频诊断](usb.zh-CN.md#live-receipts)不适用于双眼板。

## 启动预览

```sh
bash tools/build-eyes.sh
firmware/build-host/pikoo-eyes --snapshot 3 1000 firmware/build-host/listening.ppm
```

在仓库根目录运行上面的命令，需要 C++17 编译器。`--snapshot` 依次接收状态编号、时间（毫秒）和输出路径。例子生成一张 480 × 240 的 PPM 图，展示第 1 秒的倾听表情。在[状态定义](../firmware/plugins/eyes/include/pikoo_eyes.hpp)中，编号从 0 开始，倾听为 3、思考为 4、说话为 5、静音为 6。

## 表情、视线与安装映射

会话状态提供自然表情，身体控制器单独安排临时表情、眨眼和视线；动作到期恢复当前会话表现。显式单眼眨眼覆盖自动双眼眨眼，麦克风关闭等必要状态仍优先显示。左右方向按面对屏幕的人定义；板级 `mounted_pose` 反转水平视线并交换单眼选择，以对应当前接线与安装，通用渲染器保留逻辑坐标。

两块背光使用同步的 20 kHz PWM。设备上的 `body_set_display` 把亮度限制在 5%～100% 并保存偏好。对话中临时熄屏使用 `display_power`。[操作与恢复](usage.zh-CN.md)

执行 `bash tools/test-eyes.sh` 检查两种绘制实现和屏幕安装方向映射。执行 `bash tools/test-body.sh` 验证眨眼、视线与动作到期后的恢复。开发环境见[开发与测试](development.zh-CN.md)。

双眼插件使用板型提供的显示接线与安装映射。要改 GPIO 或方向，先看[硬件](hardware.zh-CN.md#dualeye-板卡与接线)。要改表情，更新双眼插件共享绘制器。

## 修改表情

将姿态和状态映射与服务商消息分离。装饰性表情不能证明网络就绪或工具保存成功。检查双屏、圆形边界裁切和不同强度间的过渡，继续使用共享渲染器避免平台偏差。

实机播放音频时检查亮度、安装方向和 SPI 时序，测量面板帧率、堆内存和队列占用。通过 USB 的 `rotate 90` 或 `rotate 270` 设置方向，重启后确认设置保留。

![双眼状态图](images/dualeye/states.png)

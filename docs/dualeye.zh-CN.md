# DualEye 1.28 · BOOT 按键与表情

[English](dualeye.md) | **简体中文** · [文档目录](README.zh-CN.md)

双眼板与圆板共享[板载记忆机制](context-memory.zh-CN.md)、清单和服务接口。用 BOOT 和眼睛动画验证对话。默认板型没有相机、背部触屏或 SD 作品库。可以保留简短进度，完整作品需要支持文件的板型。

想让 Pikoo 做表情，可以选非触摸版双眼板。请它“眨一下左眼”，让孩子面对屏幕，观察自己左侧的眼睛。[`eyes` Skill](../firmware/plugins/eyes/SKILL.md) 描述表情，[身体插件](../firmware/plugins/body/plugin.hpp)提供动作，[显示插件](../firmware/plugins/display/)驱动屏幕。[打印外壳](../hardware/enclosure/README.zh-CN.md)可以选装。拍照实验请用[圆板](audio-board.zh-CN.md)。

两块 240 × 240 圆屏共用 `firmware/plugins/eyes` 的 C++ 绘制器，ESP 与桌面使用同一姿态和像素绘制代码。设备生命周期与输出电平驱动表情；纯预览姿态不改变 Agent 状态。

DualEye 的 JSON 选择两块 GC9A01、`display_view: eyes` 和 `interaction: companion`。前者接入面板，视图选择双眼绘制，交互预设提供 BOOT 与待机行为。调整支持的接线或默认方向时先改板型 JSON。 [板型与外设](hardware-profiles.zh-CN.md)

运行[离线双眼预览](#启动预览)，不采音、不连接模型。慢浏览器只接收最新姿态，避免无界帧积压。硬件帧率与传输耗时须在目标板测量。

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

自然语言识别可能出错。需要明确停止时，使用 BOOT 或 USB 的 `stop`、`end` 命令。静音会清空播放并关闭会话。DualEye 空闲 60 秒后关闭会话。圆板空闲 45 秒后开始道别。明确结束会清除短期上下文，普通空闲休眠时在 RAM 最多保留 5 分钟。

**试一个动作。** 问候后说“眨左眼”或“看右边”。左右按面对屏幕的人定义。眨眼持续 350 毫秒，表情和视线可以指定最长 10 秒。双眼是显示屏，不具备摄像功能。效果异常时先和下方离线预览对照。

## 启动预览

```sh
(cd firmware/simulator && npm ci --ignore-scripts)
bash tools/start-dualeye.sh
```

打开 `http://127.0.0.1:8793/dualeye`，通过状态和表情控件比较待机、倾听、思考与说话效果。界面默认英文，可切换中文。Ctrl+C 或 `bash tools/stop-dualeye.sh` 停止。预览只在本地运行，不使用麦克风、扬声器或模型密钥。

## 表情、视线与安装映射

会话状态提供自然表情，身体控制器单独安排临时表情、眨眼和视线；动作到期恢复当前会话表现。显式单眼眨眼覆盖自动双眼眨眼，麦克风关闭等必要状态仍优先显示。左右方向按面对屏幕的人定义；板级 `mounted_pose` 反转水平视线并交换单眼选择，以对应当前接线与安装，通用渲染器保留逻辑坐标。

两块背光使用同步的 20 kHz PWM。设备上的 `body_set_display` 把亮度限制在 5%～100% 并保存偏好。对话中临时熄屏使用 `display_power`。[操作与恢复](usage.zh-CN.md)

身体动作离线预览使用同一 C++ 控制器和绘制器：

```sh
bash tools/build-body-host.sh
python tools/body-preview.py --out /tmp/pikoo-body-preview
```

打开输出目录的 `index.html`，比较单眼眨眼、视线和到期恢复。预览不验证实际安装方向、背光、声学或硬件延迟。

双眼插件使用板型提供的显示接线与安装映射。要改 GPIO 或方向，先看[硬件](hardware.zh-CN.md#dualeye-板卡与接线)。要改表情，更新双眼插件共享绘制器。

## 修改表情

将姿态和状态映射与服务商消息分离。装饰性表情不能证明网络就绪或工具保存成功。检查双屏、圆形边界裁切和不同强度间的过渡，继续使用共享渲染器避免平台偏差。

实机同时运行音频时，检查亮度、方向和 SPI 时序。通过 USB 的 `rotate 90` / `rotate 270` 设置方向，重启验证持久化。浏览器流畅不能证明面板帧率，需单独采集板上时序、堆和队列数据。


![双眼状态图](images/dualeye/states.png)

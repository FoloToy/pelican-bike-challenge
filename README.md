# 鹈鹕骑自行车

为 FoloToy AI Passport 制作的离线骑行动画。启动即沿海岸骑行。车轮按路面位移滚动，脚蹼跟随曲柄，围巾随风速摆动。灯塔、帆船、海面和路边的花草以不同速度向后移动。

| 按键 | 骑行中 | 暂停中 |
| --- | --- | --- |
| 上 | 提高一档，平滑加速 | 预选更高档 |
| 下 | 降低一档，平滑减速 | 预选更低档 |
| 确定 | 定格当前画面 | 从该位置继续 |

左上角显示 1 至 5 档，开机默认为 3 档。右上角仅在电量计有有效读数时显示电池。无需联网、配对或声音。重启后恢复初始状态。

## 构建与预览

在仓库根目录执行以下命令。构建脚本会使用已激活的 ESP-IDF v5.5.3 或加载 `$HOME/esp/esp-idf-v5.5.3/export.sh`。其他安装位置可用 `AI_PASSPORT_IDF_ROOT` 指定。环境只对脚本进程生效。

```sh
./tools/build_ride.sh
./tools/preview_ride.sh
./tools/stress_ride.sh
```

- 第一条命令运行项目的 [完整验证流程](docs/development/engineering/build-and-test.zh_CN.md)，生成 `build/FoloToy-AI-Passport-full.bin` 和 `build/firmware/<SHA-256>/` 下配套的 ELF、MAP 与清单。合并镜像供 8 MB ESP32-C3 AI Passport 从 `0x0` 写入。刷写会替换当前固件，可能重置设置或记录。详见[数据影响](docs/development/engineering/firmware-layout.zh_CN.md)。
- 第二条命令用主机 C 编译器和 FFmpeg 输出 `build/pelican-ride.mp4`，演示加减速、暂停和继续。预览采用模拟电量，播放帧率由编码参数指定。
- 第三条命令使用支持 ASan 和 UBSan 的 C 编译器对比 7,000 帧局部更新与整屏重画的结果。前 5,000 帧按五档车速分别统计平均更新面积，其余 2,000 帧改变时间间隔、分块高度和电量读数。

## 运行方式

- [主循环](main/main.c) 使用 BSP 初始化面板和按键，直接调用 `esp_lcd_panel_draw_bitmap`。固件的组件依赖和编译列表已移除 LVGL、图形移植层、音频与无线演示。仓库保留上游示例文件和回归测试。
- [运动模型](main/ride.c) 使用单调时间和整数运算。标称调度周期为 20 ms，暂停后等待按键或电量变化。暂停时不累计位移。
- [绘制代码](main/scene.c) 按变化范围合成高字节在前的 RGB565 数据。两块 240 × 16 像素的 DMA 缓冲区共 15 KiB。当前缓冲区传输时准备下一块，确认完成后再复用。动画循环无需逐帧申请堆内存。
- [插画源文件](assets/images/pelican/ride.svg) 按部件分层。修改插画后运行 `python3 tools/pack_ride.py` 重新生成 `main/ride_art.inc`，需要 rsvg-convert 和 FFmpeg。常规固件构建直接使用已生成的数据。

## 真机验收

确认开机直接进入骑行画面、颜色和方向正确、四角没有残影。依次试五档变速、暂停选档和恢复，观察高速时的轮辐、脚蹼和围巾。运行时 USB 日志每约 10 秒报告实际帧率、超时数、最小可用堆及最大连续内存块。长时间试跑需检查是否有撕裂、重启或内存持续下降。

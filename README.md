# 鹈鹕蹬自行车大挑战

<a href="https://folotoy.github.io/pelican-bike-challenge/"><img align="right" width="178" src="assets/images/pelican/codex.gif" alt="一只系红围巾的白鹈鹕沿着海岸骑车，主机渲染预览"></a>

**同一块小屏幕，同一道题。哪个模型和编程工具的组合，能让鹈鹕骑得又稳又省？**

从 [AI Passport 初始工程](https://github.com/FoloToy/ai-passport/tree/c1edee11d69904eb9ff5040f368ad4980f40eeb5) 出发，在没有 PSRAM 的 ESP32-C3 上做一段可以变速、暂停的骑行动画。屏幕只有 240 × 320 像素，要求用 RGB565 直绘。

[**查看互动榜单 ↗**](https://folotoy.github.io/pelican-bike-challenge/)　·　[统一题目](docs/benchmark/prompt.txt)　·　[如何提交](#参加挑战)

右图是首个作品的主机预览。帧率来自设备串口，预览动图的播放速度不参与计分。

<br clear="right">

## 真机榜单

<!-- BEGIN RIDE RESULTS -->

| 序位 | 模型 | Harness | 中位 FPS ↓ | FPS 范围 | 最小可用堆 | 合并固件 | 证据 |
| ---: | --- | --- | ---: | ---: | ---: | ---: | --- |
| 1 | GPT-6 | Codex · 基线 | **47.6** | 47.3–48.2 | 279.9 KiB | 420.6 KiB | [动画](assets/images/pelican/codex.gif) · [源码](https://github.com/FoloToy/pelican-bike-challenge/tree/4cca698b350a6da70b019fff2fc519e9ecaf1ab8) · [样本](docs/benchmark/results/codex.json) |

待测 Harness 为 Claude Code、Gemini CLI。具体模型与版本在开跑时登记，待测项不参与排序。

<!-- END RIDE RESULTS -->

每行代表一次提交。Harness 指模型用来读写项目、执行命令和验证结果的编程工具。按一次开机后最早三个约 10 秒窗口的帧率中位数降序排列，同值并列。最小可用堆越大，运行期间保留的内存余量越多。固件列使用从 `0x0` 写入的合并镜像大小。

**首测说明**　[首个源码快照](https://github.com/FoloToy/pelican-bike-challenge/tree/4cca698b350a6da70b019fff2fc519e9ecaf1ab8) 来自本次挑战的原型，早于统一题目，未记录模型快照、工具构建号和独立重复试验。47.6、48.2、47.3 FPS 来自同一次开机，累计 409 次超过 20 ms 调度期限。画面和按键尚待人工确认。单次试跑只说明该作品的表现，不能推断不同模型的优劣。

## 参加挑战

1. 获取[固定起点](https://github.com/FoloToy/ai-passport/tree/c1edee11d69904eb9ff5040f368ad4980f40eeb5)，给一个模型和 Harness 组合发送[统一题目](docs/benchmark/prompt.txt)。每次用独立的干净目录，不向模型提供本仓库的实现。记录实际模型 ID、工具版本、资源预算、重试次数和人工操作。
2. 保持 ESP-IDF 5.5.3、8 MB Flash、无 PSRAM、默认分区和 BSP 屏幕时钟不变。通过项目验证，确认固件不链接 LVGL。用同一台 AI Passport 在默认档冷启动，不操作按键，保留至少 31 秒日志。按成功完成 LCD 传输的动画帧计数，记录超时次数。人工检查踏板接触、轮子与地面同步、变速和暂停，单独标示通过、未通过或待确认。
3. 在自己的固件目录验证归档，再用本仓库的脚本提取脱敏样本。脚本核对启动 ELF 标识、时间窗及重启异常。请勿上传原始串口日志、设备标识、密钥或调试包。

```sh
python3 tools/archive_firmware.py verify "$ARCHIVE"
python3 tools/collect_ride.py "$LOG" "$ARCHIVE/manifest.json" > build/observed.json
```

4. 参照 [codex.json](docs/benchmark/results/codex.json) 创建 `docs/benchmark/results/<id>.json`。新提交填 `protocol=v1`、`snapshot`、`harness_version` 和固定源码提交链接。使用提取结果中的哈希、大小和全部三个窗口。人工验收字段取 `pass`、`fail` 或 `pending`。将同名 GIF 和 PNG 预览放进 `assets/images/pelican/`。已经实测的工具从 [待测清单](docs/benchmark/pending.json) 移除。
5. 执行以下命令并提交 Pull Request，正文列明实测环境、时间与费用预算、尝试次数和失败原因。没有真机数据时可以先发作品与构建结果，留在待测区。相同固件只登记一次。评审时核对源码、计时位置和作品效果，拒绝空刷新、固定帧冒充动画和挑选最快窗口的结果。

```sh
python3 tools/leaderboard.py
./tools/validate.sh --static
```

## 设计参考

[Simon Willison 的鹈鹕骑车作品集](https://github.com/simonw/pelican-bicycle) 启发了固定题目与作品展示。[Terminal-Bench](https://www.tbench.ai/?version=2.0) 将模型和智能体分别列出。[SWE-bench 的结果清单](https://github.com/SWE-bench/experiments/blob/main/checklist.md) 提供了公开实验依据的参考。本项目只比较这道嵌入式动画题。

## 在 AI Passport 上运行首个作品

为 FoloToy AI Passport 制作的离线骑行动画。启动即沿海岸骑行。车轮按路面位移滚动，脚蹼跟随曲柄，围巾随风速摆动。灯塔、帆船、海面和路边的花草以不同速度向后移动。

| 按键 | 骑行中 | 暂停中 |
| --- | --- | --- |
| 上 | 提高一档，平滑加速 | 预选更高档 |
| 短按下键 | 降低一档，平滑减速 | 预选更低档 |
| 确定 | 定格当前画面 | 从该位置继续 |

左上角显示 1 至 5 档，开机默认为 3 档。右上角仅在电量计有有效读数时显示电池。无需联网或配对。切换档位、暂停或继续时有短提示音，重启后骑行档位复位。

## 游戏设置

骑行或暂停时**长按下键约半秒**打开设置。短按确定切换项目，按上键增加、下键减少。**长按确定**保存并返回，重启后沿用已保存的设置。

- 屏幕亮度可调至 10%–100%，默认 80%，调整时即时预览。
- 游戏音量可调至 0%–100%，默认 70%，调整时会试听。选 0% 静音。
- 无操作 15 秒、30 秒、1 分钟、2 分钟或 5 分钟后自动息屏，默认 1 分钟，也可选常亮。想持续看骑行动画，可以把自动息屏设为常亮。

息屏后按上、下或确定键唤醒，第一次按键只负责亮屏。保存失败时可再次长按确定重试。如果仍然失败，将返回游戏，本次更改仅在当前运行期间生效。

运行 `./tools/preview_settings.sh` 可用 C 编译器和 FFmpeg 在 `build/settings/` 生成设置页预览。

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

### 构建英文版

默认构建使用中文设置页。海外版使用相同的骑行动画和操作，设置页、开机提示和串口日志使用英文。以下命令导出当前提交，并在临时目录初始化独立的 Git 仓库，供验证脚本列出源文件。英文补丁和构建只作用于临时目录，原目录中的中文固件保持不变。

```sh
english_dir="$(mktemp -d)"
git archive HEAD | tar -x -C "$english_dir"
(
    cd "$english_dir" &&
    git init -q &&
    git apply tools/pelican-settings-en.patch &&
    ./tools/build_ride.sh
)
```

英文完整固件位于 `$english_dir/build/FoloToy-AI-Passport-full.bin`。如需保留产物，请在清理临时目录前一并保存 `build/firmware/` 下的配套调试文件。

## 运行方式

- [主循环](main/main.c) 使用 BSP 初始化面板和按键，直接调用 `esp_lcd_panel_draw_bitmap`。固件不链接 LVGL、图形移植层和无线演示。扬声器仅播放合成短音。仓库保留上游示例文件和回归测试。
- [运动模型](main/ride.c) 使用单调时间和整数运算。标称调度周期为 20 ms，暂停后等待按键或电量变化。暂停时不累计位移。
- [绘制代码](main/scene.c) 按变化范围合成高字节在前的 RGB565 数据。两块 240 × 16 像素的 DMA 缓冲区共 15 KiB。当前缓冲区传输时准备下一块，确认完成后再复用。动画循环无需逐帧申请堆内存。
- [插画源文件](assets/images/pelican/ride.svg) 按部件分层。修改插画后运行 `python3 tools/pack_ride.py` 重新生成 `main/ride_art.inc`，需要 rsvg-convert 和 FFmpeg。常规固件构建直接使用已生成的数据。

## 真机验收

确认开机直接进入骑行画面、颜色和方向正确、四角没有残影。依次试五档变速、暂停选档和恢复，观察高速时的轮辐、脚蹼和围巾。运行时 USB 日志每约 10 秒报告实际帧率、超时数、最小可用堆及最大连续内存块。长时间试跑需检查是否有撕裂、重启或内存持续下降。

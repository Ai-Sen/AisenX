# AisenX

AisenX 是一个面向 Windows 的桌面自动化工具：用脚本驱动键盘、鼠标和视觉/音频检测，输入通过 STM32 USB HID/CDC 复合设备发送。本仓库是**源码公开快照**（非 OSI 开源许可），只包含桌面应用、固件工程、少量第三方库和模型加解密工具。

> **公开范围**：本快照不包含网站、后台、支付接入、账号系统、模型权重、脚本样例、客户数据或历史提交。公开版本没有内置服务器地址和凭证，也不会自动联网更新或上报反馈。

## 文档导航

- [功能概览](docs/features.md) — 核心功能与使用场景
- [脚本编写指南](docs/script-guide.md) — JSON 结构、字段、变量与完整示例
- [动作速查](docs/actions.md) — 键鼠、变量、视觉、流程控制等动作与参数
- [自动化功能](docs/automation.md) — 自动捕捉、自动清盒等流程与参数
- [模型训练教程](docs/model-training.md) — 截图、标注、训练与导出
- [跑图协助配置](docs/assist.md) — Launch/Throw/Mount/Recall 参数
- [常见问题](docs/faq.md) — 故障排查与使用技巧

> `docs/` 下的详细文档整理自原项目说明，已去除私有地址和本机路径示例；其中的默认值、动作列表和旧界面说明可能与当前源码有差异，**以 `src/` 源码与实际界面为准**。提示中的 NapCat 服务地址需由使用者自行填写。

## 仓库内容

| 路径 | 内容 |
|---|---|
| `src/` | C++17 桌面应用，Qt 6 界面与核心引擎 |
| `composite_hid_cdc-main/` | STM32F103 固件、Keil 工程与串口示例 `Hand/` |
| `libs/` | miniz、nlohmann/json、minimp3、stb_vorbis 依赖库（各文件自带版权/许可声明） |
| `tools/encrypt_model.py` | `.onnx` ↔ `.aism` 模型格式的本地加解密工具，仅依赖 Python 标准库 |
| `LICENSE`、`NOTICE` | AisenX 自有代码的项目许可证及版权通知（PolyForm Noncommercial 1.0.0） |
| `LICENSES/`、`THIRD_PARTY_NOTICES.md` | 第三方许可证原文及软件/固件许可说明；**不是项目自身许可证** |
| `CMakeLists.txt` 等 | 桌面端构建脚本、资源文件和版本信息 |
| `docs/` | 详细文档：功能概览、脚本编写、动作速查、自动化、模型训练、跑图协助与 FAQ |

## 桌面端构建（Windows / MinGW-w64）

本项目按 Qt 6.8.3 **MinGW 64 位静态版**编写，使用 CMake（要求 ≥ 3.20）和 Ninja。**Qt、OpenCV 4.10.0、ONNX Runtime 1.26.x 的 SDK 不随仓库分发**，请自行从官方渠道下载二进制包。

把依赖放在同一个目录（下称 `<DEPS>`，可以就是本仓库根目录；否则用 `-DAISENX_DEPS_DIR=<绝对路径>` 指定）：

```text
<DEPS>/
├── QT/6.8.3/mingw_64_static/        # 带 CMake 配置的静态 Qt；需 Widgets、Concurrent、Network
├── opencv_install/
│   ├── include/opencv2/...
│   └── x64/mingw/staticlib/         # opencv_*4100 静态库与 zlib
└── onnxruntime/
    ├── include/onnxruntime_c_api.h
    ├── lib/onnxruntime.dll           # 运行时的动态库，不是 SDK 自带的普通 DLL 路径
    └── lib/libonnxruntime.a          # 构建目前只需头文件，可选保留
```

CMakeLists 会按上述路径查找 SDK。OpenCV 当前链接 `features2d / calib3d / flann / imgproc / core` 与 `zlib` 的 MinGW 静态库。`onnxruntime` 由程序在运行时从 **exe 同目录** 动态加载，因此构建完成后，请把 `onnxruntime.dll`（以及随包所需的 `onnxruntime_providers_shared.dll`）复制到 exe 旁边。

请使用 MinGW 终端（不要用 Visual Studio 的 x64 Native Tools），并保证 `g++`、`cmake`、`ninja`、`windres` 在 `PATH` 中：

```powershell
# 在仓库根目录执行；路径按自己机器修改
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release `
  -DAISENX_DEPS_DIR="<DEPS>"
cmake --build build
```

成功时生成 `build/AisenX.exe`。程序入口要求管理员权限（`AisenX.exe.manifest`），首次运行会在 exe 所在目录生成 `config.ini` 和 `scripts/`。如果 CMake 的 Qt 自带静态插件需要额外的系统库，请按 CMake 的报错把 Qt 与 MinGW 的版本统一。

> 本快照发布前未完成完整链接与运行测试；请在自己机器上完整构建并手动冒烟测试。若遇到环境问题，请以 CMake 和编译器的报错为准。

## 运行前准备

- **硬件**：需要 STM32F103C8T6 的 USB HID/CDC 固件设备或兼容硬件；USB 描述符、控制指令和波特率以 `composite_hid_cdc-main/` 为准。软件启动时会弹窗检查硬件；关闭弹窗可退出程序。
- **自动操作**：在“脚本”页新建/编辑动作并保存；没有随附脚本样本。脚本的常见字段有 `name`、`hotkey`、`triggerMode`、`recordW`、`recordH`、`actions` 等，动作以 `type` 区分（如 `keyTap`、`delay`、`mouseMoveTo`、`if`/`endif`）。所有坐标和快捷键以你的实际显示器与游戏窗口为准。
- **视觉/音频**：
  - YOLO 模型放到 exe 同目录的 `auto/models/`（部分内置功能还使用 `auto/Icon/`）；模型旁的 `.txt` 是类名文件。
  - 脚本的模板图片放在 `scripts/templates/`，音频放 `scripts/audios/`，可被 `varImage`/`audioDetect` 选用。
  - 可用 `python tools/encrypt_model.py model.onnx` 转为 `.aism`，或用 `python tools/encrypt_model.py model.aism` 还原为 `.onnx`。加密密钥是公开源码中的简单混淆方案，**不要拿它保护商业秘密或作为版权保护**。
- **地图/导航**：部分界面会引用 `navigate/` 下的地图、路线和特征文件；仓库不含这些文件。没有素材时相关页面无法导航，这是预期行为。

## 配置说明

- 配置保存在 exe 目录的 `config.ini`，全局/模型/快捷键/自动功能设置主要在“设置”和“自动化”页面配置。不要提交自己生成的配置。
- `src/core/config.cpp` 中 `DebugLog` 默认落盘到 exe 目录的 `debug.log`；`features.cpp` 的调试输出只在“调试模式”开启时写入。截图等输出路径由动作参数决定，通常位于 exe 目录下。分享日志前请检查是否含本机路径、账号或截图。
- **在线能力**：公开版本没有更新服务器和反馈后端；相关入口已移除或停用。`notify` 动作支持本地弹窗，也可调用你自己部署的 NapCat HTTP API：在动作编辑器的“QQ提醒”中填写本地服务地址、群号和 @QQ，默认留空，不会连接任何作者的服务器。
- `src/core/script_engine.cpp` 的 HTTP 请求不内置认证令牌。若你的 NapCat 启用了访问令牌，请在可信的反向代理或本机配置层处理，不要把 token 硬编码回源码。

## 固件（`composite_hid_cdc-main/`）

- 主控目标：STM32F103C8T6（工程器件 `STM32F103C8`，HAL 目标 `STM32F103xB`）。Keil 工程路径为 `composite_hid_cdc-main/Composite_CDC_HID/MDK-ARM/Composite_CDC_HID.uvprojx`。原工程以 Keil MDK ARMCC 5.06 配置；本机若没有该编译器，请在 Keil 中切换到你拥有的 ARMCC/ARMClang、更新 DFP/CMSIS 包后重新构建，不能直接把 ARMCC 对象文件当源码使用（仓库不含这些对象）。
- CMSIS、STM32 HAL 与 USB Device 库的许可证/版权声明在对应子目录 (`LICENSE`、文件头)；请保留它们。不要给厂商文件套用自己的许可证。
- `composite_hid_cdc-main/Hand/` 是串口示例，需要 `pip install pyserial`。运行前请打开 `hand.py`，把 `COM10` 和 `baudrate` 改成你自己的串口和波特率：

```powershell
cd composite_hid_cdc-main\Hand
python hand.py
```

示例会发送 HID 测试报告并模拟按键/鼠标；请在确认没有快捷键冲突、且固件已烧录后运行。固件需自行用 ST-Link/Keil 等方式烧录，仓库不含 `.hex`/`.bin` 固件包。

## 许可证与贡献

- **AisenX 自有代码采用 [PolyForm Noncommercial 1.0.0](LICENSE)**（见根目录 `LICENSE`，版权通知见 `NOTICE`）。这是源码公开的非商业许可，不是 OSI 开源许可：允许修改、闭源再分发等非商业用途；**禁止商业使用**，如需商用须另行取得作者书面授权。分发时随附 `LICENSE` 或其中的许可证 URL，以及 `NOTICE` 中的 `Required Notice:` 行。
- 项目许可证只约束 AisenX 有权许可的自有代码，不覆盖第三方组件。第三方组件仍各自适用原许可证：Qt（commercial / LGPLv3 / GPLv2 / GPLv3 等多选一）、OpenCV 4.10.0（Apache-2.0）、ONNX Runtime 1.26（MIT）、nlohmann/json（MIT）、miniz（Unlicense/公有领域）、minimp3（CC0）、stb_vorbis（MIT 或公有领域）。保留各源文件中的版权声明；许可证原文和第三方声明收集在 `LICENSES/`。
- **发布 exe 前单独注意 Qt**：桌面端将 Qt 6.8.3 静态链接进单一 exe。项目改为非商业使用限制不等于获得 Qt 商业许可；**对外发布二进制前**，需要先购买 Qt 商业许可，或调整链接方式和分发材料以满足 Qt LGPLv3 的重新链接/源码等义务。只发布源码不受这条二进制分发注意点影响。详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- 固件来源说明：`composite_hid_cdc-main/` 上游是 [cnxft/composite_hid_cdc](https://github.com/cnxft/composite_hid_cdc)，上游未声明项目级 LICENSE；本快照保留固件一并发布。固件内 CMSIS 为 Apache-2.0、STM32F1xx HAL 为 BSD-3-Clause（见各自 `LICENSE.txt`），ST USB Device Library 文件头为 ST **SLA0044 / Ultimate Liberty** 条款；这些厂商组件保留各自版权与许可声明。
- 欢迎在原始私有仓库维护，再把可以公开的通用修复同步到这个快照；公开副本不包含私有后端和历史提交。提交前不要带入 `.env`、`.pem`、`.key`、客户表格、账号导出、调试日志、截图或 `build/` 目录。
- 如果发现暴露的疏忽，请不要在公开 issue 中贴出个人信息或凭证；先私下联系维护者撤回并轮换。

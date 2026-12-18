# 第三方软件与许可说明

本文件记录 **软件端** 的许可核对结果（固件厂商组件另见 `composite_hid_cdc-main/` 内的 LICENSE 与文件头）。
它是核对记录，不替代律师意见，也不是 AisenX 自有代码的项目许可证。AisenX 自有代码的许可证见根目录 [LICENSE](LICENSE)，版权通知见 [NOTICE](NOTICE)。

## 结论：项目许可证与 Qt 注意点

> 作者的决定：**允许他人修改并闭源再分发，但不允许商业使用；其他不额外限制**。项目自有代码采用 **PolyForm Noncommercial 1.0.0**，属于“源码公开（source-available）”许可，**不是 OSI 开源许可**。GPL-3.0 允许商业使用，因此不用于 AisenX 自有代码。

1. **自有代码许可证：PolyForm Noncommercial 1.0.0**（全文见根目录 [LICENSE](LICENSE)，许可证主页：<https://polyformproject.org/licenses/noncommercial/1.0.0>）。它允许为任何非商业目的使用、修改、创建衍生作品和分发副本，**不要求公开修改后的源码**，也不要求衍生作品采用同样许可证（可闭源）。分发时须附上许可证条款或 URL，以及 `NOTICE` 中 `Required Notice:` 行；商业使用不在许可范围内。注意它对“非商业组织”（慈善、教育、公共研究、公共安全/医疗、环保、政府机构）有专门允许条款，且不限于资助来源；如果希望比这更严格，需要另行设计/请律师审阅，不要直接假定它等同于“任何机构都不得使用”。
2. **Qt 是发布二进制前的关键限制**：当前 CMake 把 Qt 6.8.3 静态链接入 `AisenX.exe`。Qt 的开源选项是 GPLv2/GPLv3 或 LGPLv3：GPL 选项要求整体按 GPL 发布且允许商业使用，不能叠加“禁止商用”；LGPLv3 选项可能允许自有应用代码另用许可，但静态链接必须提供可重新链接的应用代码/Qt 源码、安装信息，并不得限制接收者的 LGPL 权利。当前快照没有这些配套材料。**若保留现有 Qt 静态链接并发布 exe，最稳妥的路线是购买 Qt 商业许可。** 不购买 Qt 商业许可时，不要直接发布静态链接的 exe；可以先只发布源码，或在改动为满足 LGPLv3 的分发方式后再评估。
3. 第三方组件（OpenCV/ONNX Runtime/nlohmann 等）仍按它们自己的宽松许可证；你的非商业限制只覆盖你有权许可的自有代码，不应改写第三方文件的版权/许可声明。
4. **NOTICE** 里的 `Required Notice: Copyright (c) 2024-2026 AisenX Tools.` 是自述版权行；若版权归属另有人/实体，请在发布前改为准确名称。

> 本结论基于 Qt 官方 [Qt Licensing](https://doc.qt.io/qt-6.8/licensing.html)、[LGPLv3 文本](https://www.gnu.org/licenses/lgpl-3.0.html)、[Qt 开源义务说明](https://www.qt.io/development/open-source-lgpl-obligations)、本机 Qt 6.8.3 SBOM（实际链接的 Qt 模块/插件均标为 `LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only`）与 [PolyForm Noncommercial 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0) 正文核对。该记录不构成法律意见。

## 软件端第三方组件

| 组件 | 版本 / 用途 | 许可证及义务 | 本快照中的处理 |
|---|---|---|---|
| Qt（Core、Gui、Widgets、Network、Concurrent、OpenGL、EntryPoint；Windows/JPEG/GIF/ICO/ModernWindowsStyle 插件；Qt 自带的 FreeType、HarfBuzz、libjpeg、libpng、PCRE2、zlib 等） | 6.8.3，MinGW 64 位**静态**链接；CMake 通过 `find_package(Qt6 ...)` 与 `qt_import_plugins` 引入 | Qt 模块：Commercial 或 LGPL-3.0-only 或 GPL-2.0-only 或 GPL-3.0-only；Qt 内第三方组件另有许可（如 Freetype FTL/GPLv2、libjpeg IJG、libpng、MIT、BSD、zlib 等），必须保留其须保留的通知 | 仓库**不分发 Qt SDK 源码或库**；`LICENSES/LGPL-3.0.txt`、`LICENSES/GPL-3.0.txt` 供遵守 Qt 许可时使用。二进制分发时需附实际用到的 Qt 许可证、版权/第三方声明及对应源码提供方式 |
| OpenCV | 4.10.0，静态链接 `features2d / calib3d / flann / imgproc / core` + `zlib` | Apache-2.0；部分旧头文件同时带 BSD 风格旧声明（例如 `opencv2/core/cvdef.h`）；随版本附带的第三方组件 notices 也要保留 | 在 `LICENSES/OpenCV-LICENSE.txt` 保存了 SDK 的 LICENSE 原文；`LICENSES/OpenCV-third-party/` 保存了 SDK `etc/licenses` 中的 protobuf、flatbuffers、SoftFloat、zlib 等声明。仓库不包含 OpenCV 库二进制 |
| ONNX Runtime | 1.26.0（本地 DLL 文件版本 `1.26.20260508.3.8c546c3`，对应 commit `8c546c37...`）；运行时动态加载 `onnxruntime.dll` | MIT；其第三方组件的声明以微软 `ThirdPartyNotices.txt` 为准 | `LICENSES/MIT-ONNX-Runtime.txt`、`LICENSES/ONNX-Runtime-ThirdPartyNotices.txt`（来自该版本对应 commit）。仓库不包含 ORT 的 DLL/静态库 |
| nlohmann/json | 3.12.0（`libs/nlohmann/json.hpp`） | MIT；源文件内带 SPDX 与版权声明 | `LICENSES/MIT-nlohmann-json.txt` 另存一份 MIT 文本；保留原文件中的版权/许可注释 |
| miniz | 3.0.0（`libs/miniz*.c/.h`） | Public Domain / Unlicense（`libs/miniz.c` 内有完整声明） | 保留原文；未单独复制许可证文本 |
| minimp3 | `libs/minimp3/minimp3.h` | CC0-1.0 / public domain dedication（文件内声明） | `LICENSES/CC0-1.0-minimp3.txt`；保留原文件声明 |
| stb_vorbis | v1.22（`libs/stb_vorbis/stb_vorbis.c`） | MIT 或 Public Domain（二选一，全文在源文件末尾） | 保留原文件声明。选择 MIT 时需保留其版权/许可通知 |
| GCC / MinGW-w64 | 编译器与静态运行时（`-static-libgcc -static-libstdc++`） | GCC 运行时适用 GPL-3.0 及 GCC Runtime Library Exception；MinGW-w64 运行时/winpthread 另有各自许可 | 仅作为构建工具链，不入库；发布 exe 时需保留工具链运行时要求的声明/源码提供方式 |
| Windows 系统库 | `user32`、`gdi32`、`wininet`、`hid` 等 | 由 Windows 提供，不由本项目重新分发 | 无额外源码许可证要求 |

说明：AisenX 自有代码现在的许可证见根目录 `LICENSE`/`NOTICE`（PolyForm Noncommercial 1.0.0）。本次扫描未发现桌面端 `src/`、`tools/` 里抄入的其他开源项目代码或版权头。**“未找到第三方声明”不等于自动拥有无限制分发权**；如果日后加入代码或素材，应更新本表。

## 固件上游与厂商组件（仅作记录）

- `composite_hid_cdc-main/` 的上游是 [cnxft/composite_hid_cdc](https://github.com/cnxft/composite_hid_cdc)。已核对 `README.md`、`Hand/hand.py`、`Hand/hand_config.py`、`Hand/hand.md` 与上游 blob 哈希一致，本快照包含在其基础上的修改。上游仓库未声明项目级 LICENSE/COPYING。
- CMSIS：Apache-2.0（`Drivers/CMSIS/LICENSE.txt`）。
- STM32F1xx HAL Driver：BSD-3-Clause（`Drivers/STM32F1xx_HAL_Driver/LICENSE.txt`）。
- ST STM32 USB Device Library：文件头为 **SLA0044 / Ultimate Liberty** 条款（`Middlewares/ST/...` 各文件头；`www.st.com/SLA0044`），不是 OSI 开源许可证；保留该声明不代表项目作者可以对它重新许可。
- `composite_hid_cdc-main/Hand/` 的 Python 示例需要 `pyserial`（运行时由使用者安装，不属于快照）。

## 提交前检查

- 不应提交：`.env`、`.pem`、`.key`、客户收件表格、日志/截图、网站/支付/账号源码、模型权重、构建产物。
- 不要删除第三方文件里的版权、许可与免责声明；改动第三方源码时保留标记并在需要时说明修改。
- 若修改了许可证选择或依赖版本，请同步更新本文件、`LICENSES/` 和根目录 `LICENSE`。许可证选择建议咨询专业法律人士；以上是工程侧核对，不构成法律意见。

# 功能概览

> 整理自旧 README 的功能章节；已删除网站、付费、更新等已移除内容。当前版本功能以实际界面和源码为准。

## 简介

AisenX 是一款基于 AI 视觉识别的智能自动化工具，集成了 YOLO 目标检测、ORB 特征匹配、音频频谱分析等多种 AI 能力，配合强大的脚本引擎和 STM32 硬件输入设备，实现精准、高效的游戏自动化操作。

### 亮点特性

- 🎯 **AI 视觉识别** — YOLO11n 实时目标检测 + ORB 模板匹配
- 🎵 **音频感知** — WASAPI 音频回环 + FFT 频谱匹配
- ⚡ **45 个动作/流程标记** — 涵盖键鼠、延时、变量、视觉、流程控制

---

## 核心功能

### 🎮 脚本引擎

45 个动作/流程标记，分为 7 大类：

| 分类 | 动作 | 说明 |
|------|------|------|
| **键盘** | `keyTap` `keyDown` `keyUp` `comboKey` | 单键、组合键 |
| **鼠标** | `mouseClick` `mouseDblClick` `mouseDown` `mouseUp` `mouseWheel` `mouseMove` `mouseMoveTo` `mouseClickAt` | 点击、滚轮、移动（4种移动模式） |
| **延时** | `delay` | 等待指定毫秒 |
| **变量** | `varSet` `varCalc` `varInc` `varDec` `varRandom` `varInput` | 变量赋值、算术、随机、用户输入 |
| **视觉** | `setDetectArea` `varImage` `yoloDetect` `audioDetect` | 检测区域设置、图像匹配、YOLO 推理、音频检测 |
| **流程控制** | `if/else/endif` `while/endwhile/break/continue` `switch/case/default/endswitch` | 条件、循环、分支 |
| **其他** | `bringToFront` `runScript` `stopScript` `randomRunScript` `notify` `screenshot` `typeText` `clipboard` | 窗口切换、脚本调用、通知、截图等 |

#### 高级特性

- **表达式解析器** — 支持算术运算（`+` `-` `*` `/` `%`）、括号、函数（`max` `min` `abs` `clamp`）
- **内置变量** — `$mouseX` `$mouseY` `$screenW` `$screenH` `$random`
- **条件运算** — `==` `!=` `>` `<` `>=` `<=` + 字符串 `eq` `ne` `contains`
- **复合条件** — AND / OR / NOT
- **坐标缩放** — 录制分辨率 → 运行分辨率自动适配（全屏 / 窗口化）
- **鼠标移动模式** — 线性(0) / 抖动(1) / 平滑(2) / 平滑+抖动(3)
- **触发模式** — `Toggle`（无限循环）/ `Hold`（按住执行）/ `Once`（单次）/ `LoopCount`（指定次数）

### 🤖 AI 视觉识别

| 能力 | 技术 | 说明 |
|------|------|------|
| 目标检测 | YOLO11n 960×960 | ONNX Runtime CPU 推理，支持 `.onnx` 和 `.aism`（加密）格式 |
| 图像匹配 | ORB 特征匹配 | OpenCV 4.1.0，模板匹配 + 特征点描述子 |
| 音频检测 | WASAPI Loopback + FFT | 系统音频回环捕获 + 频谱分析匹配 |
| 检测区域 | 4 种模式 | 全屏 / 窗口 / 框选 / 多区域 |

### 🎯 自动捕捉 (AutoCapture)

YOLO 模型持续检测 → 战斗退出 → 精灵搜索 → 鼠标对准 → E键 + 左键捕捉

- 模型：`Fighting.onnx`（战斗检测）+ 精灵模型（用户自选，`auto/models/`）
- 支持 `.onnx` 和 `.aism`（加密）两种格式

### 📦 自动清盒 (AutoClearBox)

多模型协作：战斗检测 → 盒子识别 → 异色检测 → 技能释放 → 巡航搜索

- 模型：`auto/Icon/` 下的 `Fighting.onnx` + `Box.onnx` + `Yise.onnx`

### 🔴 自动丢球 (AutoThrowBall)

自动投掷咕噜球，支持 WASD 移动调整

---

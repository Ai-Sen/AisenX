# AisenX 自定义脚本编写指南（AI 专用）

> 文档来源：原项目 `server/docs` 下的说明文档。已移除私有地址/本机路径示例；脚本参数、动作类型与当前源码以 `src/` 为准，旧文档中部分功能可能已变更。


本文档供 AI 理解和生成 AisenX 自定义脚本使用。脚本格式为 JSON，支持键盘/鼠标操作、条件判断、循环、变量、视觉检测等能力。

---

## 一、脚本文件结构

```json
{
  "name": "脚本名称",
  "hotkey": "F10",
  "triggerMode": 0,
  "active": 1,
  "randRange": 10,
  "loopCount": 0,
  "group": "分组名",
  "variables": [],
  "actions": []
}
```

### 字段说明

| 字段 | 类型 | 说明 |
|------|------|------|
| `name` | string | 脚本显示名称，用户可见 |
| `hotkey` | string | 触发热键，如 `"F10"`、`"XButton1"`、`"Up"`、`"Ctrl+F1"` |
| `triggerMode` | int | **0**=切换模式（按一次开/再按关，无限循环）<br>**1**=按住模式（按住时执行，松手停止）<br>**2**=单次模式（按一次执行一轮）<br>**3**=循环次数模式（按一次执行 loopCount 次） |
| `active` | int | **1**=启用，**0**=禁用 |
| `randRange` | int | 全局随机延迟范围(ms)，仅作用于 `delay` 动作，给延时值叠加 ±randRange 偏移 |
| `loopCount` | int | 仅 triggerMode=3 时有效，执行次数 |
| `group` | string | 分组名称，用于脚本列表分组展示 |
| `variables` | array | 脚本变量定义，支持 int 和 string 两种类型，可在动作中引用 |
| `actions` | array | **动作列表**，按顺序执行 |
| `triggerType` | int | **0**=热键触发（默认），**1**=定时触发 |
| `timerInterval` | int | 定时触发间隔(ms)，仅 `triggerType=1` 时有效，默认 1000 |
| `timerRepeat` | int | **1**=定时重复执行，**0**=只执行一次。仅 `triggerType=1` 时有效 |

### 模型文件格式说明

YOLO 目标检测同时支持两种模型文件格式：

| 后缀 | 说明 |
|------|------|
| `.onnx` | 原始 ONNX 模型（明文） |
| `.aism` | 加密模型文件，运行时自动解密加载 |

在 `yoloModel` 字段中填写完整文件名（含后缀），系统会根据后缀自动选择加载方式。对应类名文件为 `<模型名>.txt`，可选。

### 热键命名

| 类型 | 命名示例 |
|------|---------|
| 字母数字 | `"A"`、`"B"`、`"1"`、`"9"` |
| 功能键 | `"F1"` ~ `"F12"` |
| 方向键 | `"Up"`、`"Down"`、`"Left"`、`"Right"` |
| 鼠标 | `"XButton1"`（下侧键）、`"XButton2"`（上侧键）、`"MButton"`（中键）、`"LButton"`、`"RButton"` |
| 滚轮 | `"WheelUp"`、`"WheelDown"` |
| 修饰符组合 | `"Ctrl+F1"`、`"Alt+Shift+X"` |
| 其他 | `"Esc"`、`"Tab"`、`"Space"`、`"Enter"`、`"CapsLock"`、`"Delete"`、`"Home"`、`"End"` |
| 小键盘 | `"Num0"`~`"Num9"`、`"Num+"`、`"Num*"` |

---

## 二、动作类型详解

### 2.0 通用动作字段

所有动作都支持以下可选字段：

| 字段 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `randDelay` | int | 5 | 随机延迟(ms)。该动作执行完后，随机等待 0~randDelay 毫秒。设为 0 则不等待。仅对 `delay` 类型的动作无效 |

示例：
```json
{"type": "keyTap", "key": "E", "holdMs": 40, "randDelay": 10}
```

> `randDelay`（动作级）与 `randRange`（脚本级）互相独立：
> - `randDelay`：每个动作执行完后插入 0~N ms 随机停顿，适用于所有动作（除 delay）
> - `randRange`：仅对 `delay` 动作生效，给延时值叠加 ±N ms 随机偏移

---

### 2.1 变量机制

脚本支持 **int 整数型** 和 **string 字符串型** 两种变量。目标检测、模板匹配等动作会自动填充变量，动作间通过 `$变量名` 引用。

#### 变量定义格式

在脚本顶层 `variables` 数组中定义变量：

```json
"variables": [
  {"name": "counter", "type": 0, "defaultVal": "0"},
  {"name": "targetName", "type": 1, "defaultVal": ""}
]
```

| 字段 | 类型 | 说明 |
|------|------|------|
| `name` | string | 变量名（只能包含字母、数字、下划线） |
| `type` | int | **0**=int 整数型，**1**=string 字符串型 |
| `defaultVal` | string | 默认值（int 型填数字字符串，string 型填文本） |

#### 变量引用语法

- **在动作参数中引用**：使用 `$变量名` 格式，如 `"x": "$pkm_x"`
- **在条件判断中引用**：使用 `$变量名` 作为 condLeft/condRight
- **表达式引用**：数值字段（如 `varValue`、`x`、`y`）支持完整表达式（见下方表达式解析器）

#### 字符串变量（重要）

变量分两套名字空间：`intVars`（整数）和 `strVars`（字符串）。`varSet` 时，若变量名已存在于 `intVars` 或不在任何空间中，写入 `intVars`（按整数解析）；若仅存在于 `strVars`，则写入 `strVars`（按字符串解析）。

- **`key` 字段**（keyTap/keyDown/keyUp/comboKey）通过字符串解析器解析，可使用 `$变量名` 引用字符串变量
- **数值字段**（如 `x`/`y`/`varValue`）通过整数表达式解析器解析，支持算术运算和函数调用

#### 表达式解析器

所有数值字段（如 `varCalc` 的 `varValue`、`mouseMove` 的 `x/y` 等）支持以下表达式语法：

| 元素 | 示例 | 说明 |
|------|------|------|
| 整数常量 | `100`、`-50` | 支持十进制整数 |
| 变量引用 | `$pkm_x`、`$screenW` | 从 intVars 读取 |
| 运算符 | `+`、`-`、`*`、`/`、`%` | 标准整数算术，按优先级计算 |
| 括号 | `(100 + $pkm_x) * 2` | 改变优先级 |

支持 **4 个内置函数**：

| 函数 | 等价代码 | 说明 |
|------|----------|------|
| `max(a, b)` | `std::max(a, b)` | 返回较大值 |
| `min(a, b)` | `std::min(a, b)` | 返回较小值 |
| `abs(a)` | `std::abs(a)` | 返回绝对值 |
| `clamp(val, min, max)` | `std::max(min, std::min(max, val))` | 将 val 限制在 [min, max] 范围内 |

#### 内置只读变量

以下变量由系统自动提供，无需声明：

| 变量名 | 类型 | 说明 |
|--------|------|------|
| `$mouseX` | int | 当前鼠标光标 X 坐标（屏幕绝对坐标） |
| `$mouseY` | int | 当前鼠标光标 Y 坐标 |
| `$screenW` | int | 屏幕宽度（像素） |
| `$screenH` | int | 屏幕高度（像素） |
| `$random` | int | 0 ~ 32767 之间的随机整数 |

**表达式示例：**

```json
{"type": "varCalc", "varName": "centerX", "varOp": "=", "varValue": "$winX + $winW / 2"}
{"type": "varCalc", "varName": "dist", "varOp": "=", "varValue": "abs($pkm_near_x - $mouseX)"}
{"type": "mouseMoveTo", "x": "clamp($pkm_near_x, 100, $screenW - 100)", "y": "$pkm_near_y", "moveMode": 3}
```

#### 目标检测自动生成的变量

目标检测动作执行后，会根据 `varName`（如 `"pkm"`）自动创建以下变量：

| 变量名 | 类型 | 说明 |
|--------|------|------|
| `$pkm_found` | int | **1**=检测到目标，**0**=未检测到 |
| `$pkm_x` | int | 第一个检测到的目标中心 X 坐标（屏幕绝对坐标） |
| `$pkm_y` | int | 第一个检测到的目标中心 Y 坐标 |
| `$pkm_w` | int | 检测框宽度（像素） |
| `$pkm_h` | int | 检测框高度（像素） |
| `$pkm_conf` | int | 置信度百分比（0-100） |
| `$pkm_count` | int | 检测到的目标总数 |
| `$pkm_near_x` | int | **策略选中的目标**中心 X（见 targetStrategy） |
| `$pkm_near_y` | int | 策略选中的目标中心 Y |
| `$pkm_near_w` | int | 策略选中的目标框宽 |
| `$pkm_near_h` | int | 策略选中的目标框高 |
| `$pkm_near_idx` | int | 策略选中的目标在所有检测结果中的索引 |
| `$screenW` | int | 检测区域的宽度（第一次 yoloDetect 时设置） |
| `$screenH` | int | 检测区域的高度 |
| `$winX` | int | 检测区域左上角 X（窗口/框选模式下有效） |
| `$winY` | int | 检测区域左上角 Y |
| `$winW` | int | 检测区域宽度 |
| `$winH` | int | 检测区域高度 |

> 提示：`$pkm_x/y` 取的是**第一个**检测到的目标（按置信度排序），而 `$pkm_near_x/y` 取的是**按策略选中**的目标。通常情况下脚本应该使用 `$pkm_near_x/y`。

---

### 2.2 键盘操作

#### `keyTap` — 按键敲击

按下并释放一个键。

```json
{"type": "keyTap", "key": "E", "holdMs": 40}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `key` | string | — | **必填**。键名（见热键命名） |
| `holdMs` | int | 40 | 按住时长(ms) |

#### `keyDown` / `keyUp` — 按键按下/释放

```json
{"type": "keyDown", "key": "W"}
{"type": "delay", "delay": 3000}
{"type": "keyUp", "key": "W"}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `key` | string | 键名 |

> 用于长按操作。keyDown 后必须对应 keyUp，否则键会被一直按住。

#### `comboKey` — 组合键

```json
{"type": "comboKey", "comboKeys": ["Ctrl", "A"], "holdMs": 40}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `comboKeys` | array | 修饰键数组（如 `["Ctrl"]`、`["Ctrl","Shift"]`），会依次按下 |
| `key` | string | 主键名（可选）。**有 key 时**：按下并释放 key 作为主键；**无 key 时**：只按下 comboKeys 全部元素后释放 |
| `holdMs` | int | 主键按住时长(ms)，默认 40 |

> 执行顺序（有 key）：按下 comboKeys[0] → 按下 comboKeys[1] → ... → 按下 key → 延时 holdMs → 释放 key → 延时 50ms → 反向释放 comboKeys（从最后一个元素开始）。
>
> 执行顺序（无 key）：按下 comboKeys[0] → ... → 按下最后元素 → 延时 50ms → 反向释放。

**示例：**

```json
{"type": "comboKey", "comboKeys": ["Ctrl"], "key": "A", "holdMs": 40}
// 效果：Ctrl+A 全选

{"type": "comboKey", "comboKeys": ["Ctrl", "Shift"], "key": "Esc", "holdMs": 40}
// 效果：Ctrl+Shift+Esc 打开任务管理器
```

---

### 2.3 鼠标操作

#### 鼠标按钮标识 (`mouseFlags`)

| 值 | 含义 | mouseData |
|:--:|------|-----------|
| 2 | 左键 | 0 |
| 4 | 右键 | 0 |
| 8 | 中键 | 0 |
| 16 | 侧键1 (XButton1) | XBUTTON1=1 |
| 32 | 侧键2 (XButton2) | XBUTTON2=2 |

> ⚠️ 使用侧键（XButton1/XButton2）时，`mouseFlags` 设为 16 或 32，同时 `mouseData` 必须设为对应的按钮值（1 或 2）。

#### 鼠标移动模式 (`moveMode`)

| 值 | 名称 | 说明 | 可配置参数 |
|:--:|:----:|------|-----------|
| 0 | 线性 | 瞬间跳转到目标位置 | — |
| 1 | 抖动 | 直线移动 + 随机偏移 | `jitterAmplitude` |
| 2 | 平滑 | ease-in-out 缓动曲线 | `moveDuration` |
| **3** | **平滑+抖动** | 缓动曲线 + 随机偏移（最推荐） | `moveDuration` + `jitterAmplitude` |

#### `mouseClick` — 鼠标点击

```json
{"type": "mouseClick", "holdMs": 200, "mouseFlags": 2}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `mouseFlags` | int | — | 按钮标识（见 mouseFlags 表） |
| `mouseData` | int | 0 | 附加数据。侧键 XButton1/XButton2 时需设置（见 mouseFlags 表） |
| `holdMs` | int | 40 | 按住时长(ms) |

#### `mouseDown` / `mouseUp` — 鼠标按下/释放

```json
{"type": "mouseDown", "mouseFlags": 2}
{"type": "mouseUp", "mouseFlags": 2}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `mouseFlags` | int | — | 按钮标识 |
| `mouseData` | int | 0 | 附加数据（侧键时需要） |

#### `mouseDblClick` — 鼠标双击

```json
{"type": "mouseDblClick", "mouseFlags": 2}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `mouseFlags` | int | — | 按钮标识 |
| `mouseData` | int | 0 | 附加数据（侧键时需要） |

#### `mouseWheel` — 滚轮

```json
{"type": "mouseWheel", "wheelDelta": 120}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `wheelDelta` | int | **120**=向上滚一格，**-120**=向下滚一格 |

#### `mouseMove` — 相对移动

从当前鼠标位置移动指定的偏移量。

```json
{"type": "mouseMove", "x": "-200", "y": "100", "moveMode": 3, "jitterAmplitude": 2, "moveDuration": 50}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `x` | string | `"0"` | 水平偏移量（像素，可用 `$变量`） |
| `y` | string | `"0"` | 垂直偏移量 |
| `moveMode` | int | 3 | 移动模式：0线性、1抖动、2平滑、3平滑+抖动 |
| `jitterAmplitude` | int | 2 | 抖动幅度（仅 mode=1/3 时有效） |
| `moveDuration` | int | 50 | 平滑移动耗时 ms（仅 mode=2/3 时有效） |

#### `mouseMoveTo` — 移动到绝对坐标

```json
{"type": "mouseMoveTo", "x": "960", "y": "540", "moveMode": 3, "jitterAmplitude": 2, "moveDuration": 50}
```

参数同 `mouseMove`，但 x/y 为屏幕绝对坐标。

#### `mouseClickAt` — 移动到坐标并点击

结合了 mouseMoveTo 和 mouseClick 的快捷操作。

```json
{"type": "mouseClickAt", "x": "$pkm_near_x", "y": "$pkm_near_y", "mouseFlags": 2, "mouseData": 0, "moveMode": 3, "jitterAmplitude": 2, "moveDuration": 50}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `x` | string | `"0"` | 目标 X 坐标（支持 `$变量`） |
| `y` | string | `"0"` | 目标 Y 坐标（支持 `$变量`） |
| `mouseFlags` | int | 2 | 按钮标识 |
| `mouseData` | int | 0 | 附加数据（侧键时需要） |
| `moveMode` | int | 3 | 移动模式 |
| `jitterAmplitude` | int | 2 | 抖动幅度 |
| `moveDuration` | int | 50 | 平滑移动耗时 ms |

---

### 2.4 延迟

#### `delay` — 延时

```json
{"type": "delay", "delay": 100}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `delay` | int | 等待时间(ms) |

> 如果脚本设置了 `randRange`，每次执行 delay 时会自动叠加 ±randRange 的随机偏移。

#### ⚠️ 延迟使用建议（重要）

**脚本中的操作需要在游戏中触发，如果步骤之间衔接太快，游戏可能无法响应。** 因此生成脚本时必须注意：

- **每个关键操作步骤之间都应添加 `delay` 动作**，建议范围 **20~80ms**
- 轻量操作（如单次按键、鼠标点击）：`20~40ms`
- 中等操作（如切换界面、打开菜单）：`40~60ms`
- 重量操作（如场景切换、等待动画）：`60~80ms` 或更长
- 可同时使用 `randDelay`（动作级随机延迟）让操作间隔更自然

**示例——正确的延迟使用**：
```json
{"type": "keyTap", "key": "E", "holdMs": 40, "randDelay": 10},
{"type": "delay", "delay": 30},
{"type": "keyTap", "key": "1", "holdMs": 40, "randDelay": 10},
{"type": "delay", "delay": 30},
{"type": "mouseClick", "holdMs": 40, "mouseFlags": 2, "randDelay": 10}
```

> 💡 **不要省略 delay！** 没有延迟的操作序列在游戏中几乎不会生效，因为游戏的输入处理有帧率限制（通常 16~33ms 一帧），太快的输入会被丢弃。

#### 🎲 随机延迟技巧（模拟真人操作）

为了模拟真人操作的不规律性，可以使用以下两种方式：

**方式1：varRandom 随机延迟（推荐）**

使用 `varRandom` 生成随机数，配合 `delay` 实现随机等待时间：

```json
{"type": "varRandom", "varName": "randDelay", "varMin": 1000, "varMax": 3000},
{"type": "delay", "delay": "$randDelay"}
```

效果：每次都会延迟，但时间随机在 1000~3000ms 之间。

**方式2：probability 概率触发**

使用 `probability` 字段设置动作执行概率（0-100）：

```json
{"type": "delay", "delay": 5000, "probability": 30}
```

效果：30% 概率执行 5000ms 延迟，70% 概率跳过。

**对比：**

| 方式 | 特点 | 适用场景 |
|------|------|----------|
| varRandom | 每次都延迟，时间随机 | 模拟真人等待时间不固定 |
| probability | 要么不延迟，要么固定延迟 | 模拟偶尔停顿的操作 |

**最佳实践——组合使用**：
```json
{"type": "varRandom", "varName": "wait", "varMin": 500, "varMax": 2000},
{"type": "delay", "delay": "$wait", "probability": 70}
```

效果：70% 概率执行 500~2000ms 随机延迟，30% 概率直接跳过。

---

### 2.5 变量操作

#### `varCalc` — 变量计算

```json
{"type": "varCalc", "varName": "dx", "varOp": "-", "varValue": "960"}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `varName` | string | 变量名（不要加 `$` 前缀） |
| `varOp` | string | 运算符：`=` 赋值、`+` 加、`-` 减、`*` 乘、`/` 除、`%` 取模 |
| `varValue` | string | 操作数（支持 `$变量` 引用） |

**典型用法——计算偏移量**：
```json
{"type": "varCalc", "varName": "dx", "varOp": "=", "varValue": "$pkm_near_x"},
{"type": "varCalc", "varName": "dx", "varOp": "-", "varValue": "960"},
{"type": "varCalc", "varName": "dy", "varOp": "=", "varValue": "$pkm_near_y"},
{"type": "varCalc", "varName": "dy", "varOp": "-", "varValue": "540"},
{"type": "mouseMove", "x": "$dx", "y": "$dy", "moveMode": 3}
```

**计算绝对值**：
```json
{"type": "varCalc", "varName": "adx", "varOp": "=", "varValue": "$dx"},
{"type": "if", "condLeft": "$adx", "condOp": "<", "condRight": "0"},
{"type": "varCalc", "varName": "adx", "varOp": "*", "varValue": "-1"},
{"type": "endif"}
```

#### `varSet` — 设置变量

```json
{"type": "varSet", "varName": "myVar", "varValue": "10"}
```

#### `varInc` / `varDec` — 递增/递减

```json
{"type": "varInc", "varName": "counter"}
{"type": "varDec", "varName": "counter", "varValue": "5"}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `varName` | string | — | **必填**。变量名（不要加 `$` 前缀） |
| `varValue` | string | `"1"` | 步长（支持 `$变量` 引用）。为空时默认 +1/-1 |

#### `varRandom` — 随机变量

```json
{"type": "varRandom", "varName": "rand", "varMin": 1, "varMax": 100}
```

#### `varInput` — 用户输入

```json
{"type": "varInput", "varName": "target", "varPrompt": "请输入目标数量"}
```

执行时弹出输入框，用户输入的值存入变量。

---

### 2.6 设置检测区域

#### `setDetectArea` — 设置检测区域

设置后续图像识别/目标检测使用的检测区域。可输出区域坐标到自定义变量。

```json
{"type": "setDetectArea", "detectAreaMode": 1, "windowTitle": "Game.exe", "varName": "area"}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `detectAreaMode` | int | 0 | **0**=全屏，**1**=按窗口，**2**=按框选区域，**3**=多区域 |
| `windowTitle` | string | — | 窗口模式下有效，填写进程名 |
| `searchX/Y/W/H` | int | 0 | 框选区域模式下有效 |
| `varName` | string | `"area"` | 输出变量前缀 |
| `regions` | array | — | 多区域模式（mode=3）下的区域列表，每个元素为 `{x, y, w, h, exclude}` |

#### 多区域模式（detectAreaMode=3）

可定义多个矩形区域，系统计算**所有非排除区域**的**包围盒**作为整体检测区域。`regions` 数组格式：

```json
"regions": [
  {"x": 100, "y": 200, "w": 800, "h": 500, "exclude": false},
  {"x": 400, "y": 300, "w": 100, "h": 100, "exclude": true}
]
```

| 字段 | 说明 |
|------|------|
| `x`, `y` | 区域左上角屏幕坐标 |
| `w`, `h` | 区域宽度和高度 |
| `exclude` | `true`=排除区域，`false`=正常检测区域 |

包围盒计算：取所有 `exclude=false` 且 `w>0` 且 `h>0` 的区域的最小/最大坐标，形成一个覆盖所有检测子区域的大矩形。

#### 输出变量

| 变量名 | 说明 |
|--------|------|
| `$前缀X` | 区域左上角 X |
| `$前缀Y` | 区域左上角 Y |
| `$前缀W` | 区域宽度 |
| `$前缀H` | 区域高度 |

例：`varName` 为 `"area"` → 输出 `$areaX`、`$areaY`、`$areaW`、`$areaH`

---

### 2.7 目标检测

这是最核心的视觉检测动作。使用 AI 模型在屏幕指定区域检测目标。

```json
{
  "type": "yoloDetect",
  "varName": "pkm",
  "yoloModel": "gongpingge.aism",
  "yoloConfThreshold": 0.45,
  "yoloNmsThreshold": 0.40,
  "detectAreaMode": 1,
  "windowTitle": "Game.exe",
  "targetStrategy": 0
}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `varName` | string | — | **必填**。结果变量前缀（会自动创建 `$前缀_found`、`_x`、`_y` 等） |
| `yoloModel` | string | — | **必填**。模型文件名，位于 `scripts\models/` 目录下（支持 `.onnx` 和 `.aism`） |
| `yoloConfThreshold` | float | 0.50 | 置信度阈值，低于此值的结果被过滤（0.10~1.00） |
| `yoloNmsThreshold` | float | 0.40 | NMS 重叠过滤阈值（0.10~1.00） |
| `detectAreaMode` | int | 0 | **0**=全屏检测，**1**=按窗口检测，**2**=按框选区域检测，**3**=多区域检测 |
| `windowTitle` | string | — | 窗口模式下有效，填写游戏进程名如 `"Game.exe"` |
| `searchX/Y/W/H` | int | 0 | 框选区域模式下有效，指定检测区域坐标 |
| `regions` | array | — | 多区域模式（mode=3）下的区域列表，见下方多区域模式说明 |
| `targetStrategy` | int | 0 | **0**=距离最近，**1**=距离最远，**2**=面积最大，**3**=面积最小，**4**=最高置信度 |
| `yoloTargetClass` | string | — | 指定要检测的类别名，为空时检测所有类别 |

#### detectAreaMode 说明

| 值 | 模式 | 瞄准中心计算 | 执行方式 |
|:--:|------|-------------|---------|
| 0 | 全屏 | 屏幕正中央 = `(screenW/2, screenH/2)` | 对整屏截图做一次检测 |
| 1 | 窗口 | 窗口客户区中心 = `(winX + winW/2, winY + winH/2)` | EnumWindows 查找进程名匹配的窗口并截客户区 |
| 2 | 框选区域 | 框选区域中心 = `(searchX + searchW/2, searchY + searchH/2)` | 对指定矩形截图做一次检测 |
| 3 | 多区域 | 屏幕正中央 = `(screenW/2, screenH/2)` | **对每个非排除区域分别截图并独立检测**，合并结果后过滤排除区域内的目标 |

> **mode=3 多区域检测的特殊行为**：
> - 对 `regions` 数组中每个 `exclude=false` 且 `w>0` 且 `h>0` 的区域**分别截图、分别推理**
> - 所有区域的检测结果**合并后统一排序**（按 `targetStrategy`）
> - `$winX=0, $winY=0, $winW=screenW, $winH=screenH`（使用屏幕作为参照）
> - 排除区域（`exclude=true`）**不会被截图推理**，仅作为结果过滤器：如果某检测结果的中心落在排除区域内，则该结果被移除

#### targetStrategy 说明

| 值 | 策略 | `$pkm_near_x/y` 选取规则 |
|:--:|------|-------------------------|
| 0 | 距离最近 | 选距离检测区域中心最近的目标 |
| 1 | 距离最远 | 选距离中心最远的目标 |
| 2 | 面积最大 | 选检测框面积最大的目标 |
| 3 | 面积最小 | 选检测框面积最小的目标 |
| 4 | 最高置信度 | 选置信度最高的目标 |

---

### 2.8 图像模板匹配

使用预设的模板图片在屏幕上匹配。支持全屏、窗口、框选、多区域四种检测区域模式。

```json
{"type": "varImage", "varName": "img", "templatePath": "目标.png", "matchMode": 0, "matchThreshold": 0.80, "detectAreaMode": 1, "windowTitle": "Game.exe", "matchXVar": "img_x", "matchYVar": "img_y"}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `varName` | string | — | **必填**。匹配成功时 `$varName=1`，失败时 `$varName=0` |
| `templatePath` | string | — | **必填**。模板图片文件名（位于 `templates/` 目录） |
| `matchMode` | int | 0 | **0**=NCC多尺度模板匹配（归一化互相关），**1**=ORB特征匹配（尺度不变） |
| `matchThreshold` | float | 0.80 | 匹配阈值(0.50~1.00) |
| `detectAreaMode` | int | 0 | **0**=全屏，**1**=按窗口，**2**=按框选区域，**3**=多区域 |
| `windowTitle` | string | — | 窗口模式下有效，填写进程名（如 `"Game.exe"`） |
| `searchX/Y/W/H` | int | 0 | 框选区域模式下有效，指定搜索区域 |
| `regions` | array | — | 多区域模式下的区域列表（格式同 yoloDetect） |
| `matchXVar` | string | — | 匹配成功时，输出中心 X 坐标到此变量名 |
| `matchYVar` | string | — | 匹配成功时，输出中心 Y 坐标到此变量名 |
| `matchTolerance` | int | 40 | 像素容差（仅像素匹配模式） |

> **多区域模板匹配（mode=3）**：遍历 `regions` 中每个非排除区域，对每个区域独立做模板匹配。**任意一个区域匹配成功即整体成功**，匹配到的坐标换算为屏幕绝对坐标后写入 `matchXVar`/`matchYVar`。

---

### 2.9 条件判断

条件判断使用 `ScriptCondition` 结构，支持嵌套 AND/OR。

#### if / else / endif

```json
{"type": "if", "condLeft": "$pkm_found", "condOp": "==", "condRight": "1"},
{"type": "...（条件为真时执行的动作）..."},
{"type": "else"},
{"type": "...（条件为假时执行的动作）..."},
{"type": "endif"}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `condLeft` | string | 左值，可以是 `$变量名` 或数字 |
| `condOp` | string | 比较运算符：`==`、`!=`、`>`、`<`、`>=`、`<=` |
| `condRight` | string | 右值 |
| `condNot` | bool | 设为 `true` 时取反条件结果（默认 `false`） |
| `combineOp` | string | 多个条件的连接方式：`AND` 或 `OR` |
| `conditions` | array | 子条件数组（用于嵌套 AND/OR） |

#### 多条件嵌套示例

```json
{"type": "if", "condLeft": "$adx", "condOp": "<", "condRight": "25", "combineOp": "AND", "conditions": [
  {"left": "$ady", "op": "<", "right": "25"}
]},
{"type": "keyTap", "key": "E", "holdMs": 40},
{"type": "endif"}
```

**⚠️ 注意**：嵌套多层的 conditions 可能解析不完整。建议先用变量手动计算绝对值，再做单层条件判断。例如：
```json
{"type": "varCalc", "varName": "adx", "varOp": "=", "varValue": "$dx"},
{"type": "if", "condLeft": "$adx", "condOp": "<", "condRight": "0"},
{"type": "varCalc", "varName": "adx", "varOp": "*", "varValue": "-1"},
{"type": "endif"},
{"type": "if", "condLeft": "$adx", "condOp": "<", "condRight": "25", "combineOp": "AND", "conditions": [
  {"left": "$ady", "op": "<", "right": "25"}
]},
{"type": "break"},
{"type": "endif"}
```

---

### 2.10 循环

#### while / endwhile

```json
{"type": "while", "condLeft": "$iter", "condOp": "<", "condRight": "10"},
{"type": "...循环体内的动作..."},
{"type": "varCalc", "varName": "iter", "varOp": "+", "varValue": "1"},
{"type": "endwhile"}
```

#### break / continue

```json
{"type": "while", ...},
{"type": "if", "condLeft": "$pkm_found", "condOp": "==", "condRight": "0"},
{"type": "break"},     ← 条件满足时跳出循环
{"type": "endif"},
{"type": "endwhile"}
```

---

### 2.11 分支

#### switch / switchCase / switchDefault / endswitch

```json
{"type": "switch", "varName": "mode"},
{"type": "switchCase", "caseValue": "1"},
{"type": "keyTap", "key": "E", "holdMs": 40},
{"type": "switchCase", "caseValue": "2"},
{"type": "keyTap", "key": "R", "holdMs": 40},
{"type": "switchDefault"},
{"type": "keyTap", "key": "F", "holdMs": 40},
{"type": "endswitch"}
```

---

### 2.12 弹窗提示

#### `msgBox` — 显示消息框

弹出 Windows 消息框，用户点击"确定"后脚本继续执行。可用于调试输出、脚本暂停等待用户确认等场景。

```json
{"type": "msgBox", "msgContent": "检测完成，共发现 $pkm_count 个目标"}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `msgContent` | string | `"提示"` | 弹窗显示的文本内容（支持 `$变量` 引用） |

> ⚠️ 此动作会**阻塞脚本执行**，直到用户点击"确定"。不适合在需要持续运行的循环中使用。

---

### 2.13 截图

截取屏幕或窗口图片并保存到文件。

```json
{"type": "screenshot", "savePath": "output/screenshots", "filename": "capture_$timestamp", "captureMode": 0}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `savePath` | string | `""` | 保存目录（支持 `$变量`，相对路径基于软件目录） |
| `filename` | string | `""` | 文件名（不含扩展名，支持 `$变量`，为空时自动使用序号） |
| `captureMode` | int | 0 | **0**=游戏窗口截图，**1**=全屏截图 |

> 💡 支持 `$timestamp` 内置变量，自动替换为时间戳。文件格式为 PNG。

---

### 2.14 脚本调用

```json
{"type": "runScript", "targetScript": "自动瞄准投掷咕噜球.json"}
{"type": "stopScript", "targetScript": "_self_"}
{"type": "randomRunScript", "scripts": ["脚本A.json", "脚本B.json", "脚本C.json"]}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `targetScript` | string | 目标脚本文件名。`"_self_"` 表示停止自身 |
| `scripts` | array | 随机脚本列表（仅 randomRunScript 使用） |

> 💡 `randomRunScript` 会从列表中随机选择一个脚本执行，适合实现随机行为模式。

---

### 2.15 文本输入

#### `typeText` — 输入文本

模拟键盘输入文本字符串（支持中文）。

```json
{"type": "typeText", "text": "Hello World", "holdMs": 50}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `text` | string | `""` | 要输入的文本（支持 `$变量` 引用） |
| `holdMs` | int | 50 | 每个字符的按键时长(ms) |

---

### 2.16 剪贴板操作

#### `clipboard` — 剪贴板

复制或粘贴剪贴板内容。

```json
{"type": "clipboard", "varOp": "copy", "varName": "clipData"}
{"type": "clipboard", "varOp": "paste"}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `varOp` | string | `"copy"`=复制到变量，`"paste"`=粘贴剪贴板内容 |
| `varName` | string | 复制时存储内容的变量名 |

---

### 2.17 鼠标拖拽

#### `mouseDrag` — 鼠标拖拽

从当前位置拖拽到目标位置。

```json
{"type": "mouseDrag", "dragEndX": "500", "dragEndY": "300", "mouseFlags": 2, "moveDuration": 100}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `dragEndX` | string | `"0"` | 拖拽终点 X 坐标 |
| `dragEndY` | string | `"0"` | 拖拽终点 Y 坐标 |
| `mouseFlags` | int | 2 | 鼠标按钮标识 |
| `moveDuration` | int | 50 | 拖拽耗时(ms) |

---

### 2.18 QQ提醒

向QQ群发送消息通知，需要配置 NapCat API 服务器地址。

```json
{"type": "notify", "notifyType": 0, "msgContent": "检测完成！"}
{"type": "notify", "notifyType": 1, "notifyGroupId": "123456", "notifyAtUser": "789012", "msgContent": "检测到目标！"}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `notifyType` | int | 0 | **0**=弹窗提醒（默认），**1**=QQ群消息 |
| `notifyServer` | string | 你自行填写的服务地址 | NapCat API 服务器地址（仅 notifyType=1 时需要） |
| `notifyGroupId` | string | `""` | QQ群号（仅 notifyType=1 时需要） |
| `notifyAtUser` | string | `""` | @的QQ号（可为空） |
| `msgContent` | string | `""` | 消息内容（支持 `$变量` 引用） |

> 💡 **弹窗提醒**（notifyType=0）会显示 Windows 弹窗，**QQ提醒**（notifyType=1）会发送到QQ群。两者可以同时使用。

---

### 2.19 切换目标窗口

将指定游戏窗口置于前台，同时切换后续鼠标动作的坐标缩放目标。适用于多窗口操作场景。

```json
{"type": "bringToFront", "windowTitle": "12345678:游戏标题 (game.exe) [0,0]"}
```

| 参数 | 类型 | 说明 |
|------|------|------|
| `windowTitle` | string | 目标窗口标识（格式：`hwnd:显示文本`，通过UI选择器自动生成） |

> 💡 此动作在脚本编辑器中通过窗口下拉框选择，存储窗口句柄 + 显示信息。窗口移动后不会失效。

---

### 2.20 音频识别

通过系统音频输出（WASAPI Loopback）检测指定音频是否存在。支持 WAV、MP3、OGG 格式。音频文件放在 `scripts\audios\` 目录下。

```json
{"type": "audioDetect", "audioFile": "battle_bgm.wav", "audioThreshold": 0.60, "audioListenMs": 3000, "audioVar": "audioResult"}
```

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `audioFile` | string | `""` | 音频文件名（`scripts\audios\` 下） |
| `audioThreshold` | float | `0.60` | 匹配阈值 0~1，越高越严格 |
| `audioListenMs` | int | `3000` | 监听时长（ms），匹配到立即结束 |
| `audioVar` | string | `"audioResult"` | 结果变量名 |

#### 输出变量

| 变量名 | 值 | 说明 |
|--------|------|------|
| `$audioResult` | 1 | 检测到匹配音频 |
| `$audioResult` | 0 | 未检测到 |

#### 检测原理

1. 加载音频文件 → 全文分成多帧频谱（FFT分析）
2. 录制系统音频输出 → 实时重采样到 16kHz
3. 滑动窗口多帧匹配 → 平均余弦相似度 ≥ 阈值即为检测到

#### 使用建议

- **适合**：游戏BGM、持续性音效（战斗开始、倒计时等）
- **不适合**：短促点击音效、多个相似声音区分
- **监听时长**：建议设为音频文件时长 + 1~2 秒
- 音频文件支持 WAV、MP3、OGG 格式

---

### 2.21 脚本编写基准分辨率

脚本编辑器顶部可设置**脚本编写基准分辨率**和**分辨率适配模式**，用于跨分辨率自动缩放坐标。

| 设置 | 说明 |
|------|------|
| 脚本编写基准分辨率 | 脚本编写时的屏幕分辨率（默认 1920x1080） |
| 分辨率适配 | **全屏**（按屏幕分辨率缩放）或**窗口化**（按游戏窗口大小缩放，需选择进程） |

#### 工作原理

- `mouseMoveTo` 和 `点击坐标` 的坐标会自动按比例缩放
- 基于 1920x1080 编写的脚本，在 2560x1440 等 16:9 分辨率下自动适配
- 窗口模式下按游戏窗口实际大小和位置计算坐标

#### 示例

脚本基准分辨率 1920x1080，点击坐标 (960, 540)：
- 在 1920x1080 下 → 点击 (960, 540)
- 在 2560x1440 下 → 自动缩放为 (1280, 720)
- 在 1280x720 下 → 自动缩放为 (640, 360)

---

## 三、完整脚本示例

### 示例 1：自动瞄准投掷（含迭代逼近 + 环绕搜索）

```json
{
  "name": "自动瞄准投掷咕噜球",
  "hotkey": "Up",
  "triggerMode": 0,
  "active": 1,
  "randRange": 0,
  "loopCount": 0,
  "group": "精灵捕捉",
  "actions": [
    {"type": "yoloDetect", "varName": "pkm", "yoloModel": "gongpingge.onnx", "yoloConfThreshold": 0.45, "detectAreaMode": 1, "windowTitle": "Game.exe", "targetStrategy": 0},
    {"type": "if", "condLeft": "$pkm_found", "condOp": "==", "condRight": "0"},
    {"type": "mouseMove", "x": "-15", "y": "0", "moveMode": 0},
    {"type": "delay", "delay": 60},
    {"type": "else"},

    {"type": "varCalc", "varName": "cx", "varOp": "=", "varValue": "$winW"},
    {"type": "varCalc", "varName": "cx", "varOp": "/", "varValue": "2"},
    {"type": "varCalc", "varName": "cx", "varOp": "+", "varValue": "$winX"},
    {"type": "varCalc", "varName": "cy", "varOp": "=", "varValue": "$winH"},
    {"type": "varCalc", "varName": "cy", "varOp": "/", "varValue": "2"},
    {"type": "varCalc", "varName": "cy", "varOp": "+", "varValue": "$winY"},
    {"type": "varCalc", "varName": "iter", "varOp": "=", "varValue": "0"},
    {"type": "while", "condLeft": "$iter", "condOp": "<", "condRight": "8"},
    {"type": "varCalc", "varName": "dx", "varOp": "=", "varValue": "$pkm_near_x"},
    {"type": "varCalc", "varName": "dx", "varOp": "-", "varValue": "$cx"},
    {"type": "varCalc", "varName": "dy", "varOp": "=", "varValue": "$pkm_near_y"},
    {"type": "varCalc", "varName": "dy", "varOp": "-", "varValue": "$cy"},
    {"type": "mouseMove", "x": "$dx", "y": "$dy", "moveMode": 3, "jitterAmplitude": 2, "moveDuration": 50},
    {"type": "delay", "delay": 100},
    {"type": "yoloDetect", "varName": "pkm", "yoloModel": "gongpingge.onnx", "yoloConfThreshold": 0.45},
    {"type": "if", "condLeft": "$pkm_found", "condOp": "==", "condRight": "0"},
    {"type": "break"},
    {"type": "endif"},
    {"type": "varCalc", "varName": "iter", "varOp": "+", "varValue": "1"},
    {"type": "endwhile"},

    {"type": "delay", "delay": 20},
    {"type": "keyTap", "key": "E", "holdMs": 40},
    {"type": "delay", "delay": 20},
    {"type": "mouseClick", "holdMs": 200, "mouseFlags": 2},
    {"type": "endif"}
  ]
}
```

### 示例 2：循环按键 + 随机延迟

```json
{
  "name": "循环按键",
  "hotkey": "F4",
  "triggerMode": 0,
  "active": 1,
  "randRange": 5,
  "actions": [
    {"type": "keyTap", "key": "1", "holdMs": 40},
    {"type": "delay", "delay": 200},
    {"type": "keyTap", "key": "2", "holdMs": 40},
    {"type": "delay", "delay": 200}
  ]
}
```

### 示例 3：检测+瞄准（固定目标，不迭代）

```json
{
  "name": "检测并瞄准",
  "hotkey": "F5",
  "triggerMode": 2,
  "active": 1,
  "actions": [
    {"type": "yoloDetect", "varName": "enemy", "yoloModel": "gongpingge.onnx", "yoloConfThreshold": 0.50, "targetStrategy": 0},
    {"type": "if", "condLeft": "$enemy_found", "condOp": "==", "condRight": "1"},
    {"type": "mouseClickAt", "x": "$enemy_near_x", "y": "$enemy_near_y", "mouseFlags": 2, "moveMode": 3},
    {"type": "endif"}
  ]
}
```

### 示例 4：while 循环 + 偏移计算

```json
{
  "name": "迭代瞄准",
  "hotkey": "F6",
  "triggerMode": 2,
  "active": 1,
  "actions": [
    {"type": "yoloDetect", "varName": "t", "yoloModel": "gongpingge.onnx", "yoloConfThreshold": 0.45},
    {"type": "varCalc", "varName": "i", "varOp": "=", "varValue": "0"},
    {"type": "while", "condLeft": "$i", "condOp": "<", "condRight": "5"},
    {"type": "varCalc", "varName": "dx", "varOp": "=", "varValue": "$t_near_x"},
    {"type": "varCalc", "varName": "dx", "varOp": "-", "varValue": "$winX"},
    {"type": "varCalc", "varName": "dx", "varOp": "-", "varValue": "$winW"},
    {"type": "varCalc", "varName": "dx", "varOp": "/", "varValue": "2"},
    {"type": "varCalc", "varName": "dy", "varOp": "=", "varValue": "$t_near_y"},
    {"type": "varCalc", "varName": "dy", "varOp": "-", "varValue": "$winY"},
    {"type": "varCalc", "varName": "dy", "varOp": "-", "varValue": "$winH"},
    {"type": "varCalc", "varName": "dy", "varOp": "/", "varValue": "2"},
    {"type": "mouseMove", "x": "$dx", "y": "$dy", "moveMode": 3},
    {"type": "delay", "delay": 100},
    {"type": "yoloDetect", "varName": "t", "yoloModel": "gongpingge.onnx", "yoloConfThreshold": 0.45},
    {"type": "varCalc", "varName": "i", "varOp": "+", "varValue": "1"},
    {"type": "endwhile"}
  ]
}
```

### 示例 5：随机延迟（模拟真人操作）

```json
{
  "name": "模拟真人操作",
  "hotkey": "F7",
  "triggerMode": 0,
  "active": 1,
  "actions": [
    {"type": "keyTap", "key": "W", "holdMs": 100},
    {"type": "varRandom", "varName": "wait", "varMin": 800, "varMax": 2000},
    {"type": "delay", "delay": "$wait"},
    {"type": "keyTap", "key": "E", "holdMs": 40},
    {"type": "delay", "delay": 500, "probability": 30},
    {"type": "mouseClick", "mouseFlags": 2, "holdMs": 40},
    {"type": "varRandom", "varName": "pause", "varMin": 1500, "varMax": 4000},
    {"type": "delay", "delay": "$pause"}
  ]
}
```

> 💡 此示例展示了如何组合使用 `varRandom` 和 `probability` 来模拟真人操作的随机性。

---

## 四、常见脚本模式

### 模式 A：切换模式 + 无限循环

`triggerMode: 0` 时，脚本引擎会无限循环执行 actions。适合持续搜索+捕捉的脚本。

特点：
- 按热键启动，再按停止
- actions 执行完毕后自动回到第一行继续
- 配合 `yoloDetect` + `if` 做条件分支

### 模式 B：单次执行

`triggerMode: 2` 时，脚本执行一轮就停。适合一次性的操作。

### 模式 C：循环次数

`triggerMode: 3` + `loopCount: N`，执行 N 轮后自动停止。

### 瞄准流程模板

```
yoloDetect → if found
  计算偏移量 (pkm_near_x - cx, pkm_near_y - cy)
  while 迭代:
    mouseMove(偏移)
    delay
    yoloDetect 重检测
    if 丢失 → break
  endwhile
  delay → keyTap E → delay → mouseClick (抛球)
endif
else (没发现目标)
  mouseMove(环绕)
  delay
```

---

## 五、脚本创建方法

1. 在软件"高级脚本"页面中，点击"新建脚本"
2. 使用内置**动作编辑器**（图形界面）添加和调整动作
3. 也可以手动编写 JSON 文件放入 `scripts/` 目录
4. 导入：点击"导入脚本"按钮选择 `.json` 文件

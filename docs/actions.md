# 软件-脚本

> 文档来源：原项目 `server/docs` 下的说明文档。已移除私有地址/本机路径示例；脚本参数、动作类型与当前源码以 `src/` 为准，旧文档中部分功能可能已变更。


自定义脚本功能允许你创建复杂的自动化操作序列，支持 45 个动作/流程标记（按当前 `src/` 编辑器与引擎中的 `type` 合并统计；含 `else`、`endif` 等流程标记）。

## 快速开始

### 脚本结构

```json
{
  "name": "我的脚本",
  "hotkey": "F10",
  "triggerMode": 0,
  "active": 1,
  "randRange": 10,
  "actions": [
    {"type": "keyTap", "key": "E", "holdMs": 40},
    {"type": "delay", "delay": 100},
    {"type": "mouseClick", "mouseFlags": 2, "holdMs": 40}
  ]
}
```

### 触发模式

| 模式 | 值 | 说明 |
|------|:--:|------|
| 切换 | 0 | 按热键开启循环执行，再按停止（**最常用**） |
| 按住 | 1 | 按住热键持续执行，松开停止 |
| 单次 | 2 | 按一次执行一轮动作 |
| 循环次数 | 3 | 按一次执行指定次数后自动停止 |

---

## 键盘操作 (4种)

### keyTap — 按键敲击

按下并释放一个键。

```json
{"type": "keyTap", "key": "E", "holdMs": 40}
{"type": "keyTap", "key": "Space", "holdMs": 100}
{"type": "keyTap", "key": "F1", "holdMs": 40}
```

| 参数 | 默认值 | 说明 |
|------|--------|------|
| key | — | **必填**。键名（A-Z, 0-9, F1-F12, Space, Esc 等） |
| holdMs | 40 | 按住时长(ms) |

### keyDown / keyUp — 按键按下/释放

长按操作，keyDown 后必须对应 keyUp。

```json
{"type": "keyDown", "key": "W"},
{"type": "delay", "delay": 3000},
{"type": "keyUp", "key": "W"}
```

### comboKey — 组合键

同时按下多个键。

```json
// Ctrl+A 全选
{"type": "comboKey", "comboKeys": ["Ctrl"], "key": "A", "holdMs": 40}

// Ctrl+Shift+Esc 打开任务管理器
{"type": "comboKey", "comboKeys": ["Ctrl", "Shift"], "key": "Esc", "holdMs": 40}
```

| 参数 | 说明 |
|------|------|
| comboKeys | 修饰键数组（如 `["Ctrl"]`、`["Ctrl","Shift"]`） |
| key | 主键名（可选） |
| holdMs | 主键按住时长(ms)，默认 40 |

---

## 鼠标操作 (9种)

### 鼠标按钮标识 (mouseFlags)

| 值 | 含义 |
|:--:|------|
| 2 | 左键 |
| 4 | 右键 |
| 8 | 中键 |
| 16 | 侧键1 (XButton1) |
| 32 | 侧键2 (XButton2) |

### mouseClick — 鼠标点击

```json
{"type": "mouseClick", "mouseFlags": 2, "holdMs": 40}
{"type": "mouseClick", "mouseFlags": 4, "holdMs": 40}  // 右键
```

### mouseDblClick — 鼠标双击

```json
{"type": "mouseDblClick", "mouseFlags": 2}
```

### mouseDown / mouseUp — 鼠标按下/释放

```json
{"type": "mouseDown", "mouseFlags": 2},
{"type": "delay", "delay": 500},
{"type": "mouseUp", "mouseFlags": 2}
```

### mouseWheel — 滚轮

```json
{"type": "mouseWheel", "wheelDelta": 120}   // 向上滚一格
{"type": "mouseWheel", "wheelDelta": -120}  // 向下滚一格
```

### mouseMove — 相对移动

从当前位置移动指定偏移量。

```json
{"type": "mouseMove", "x": "-200", "y": "100", "moveMode": 3}
```

### mouseMoveTo — 移动到绝对坐标

```json
{"type": "mouseMoveTo", "x": "960", "y": "540", "moveMode": 3}
```

### mouseClickAt — 移动到坐标并点击

```json
{"type": "mouseClickAt", "x": "500", "y": "300", "mouseFlags": 2, "moveMode": 3}
{"type": "mouseClickAt", "x": "$target_x", "y": "$target_y", "mouseFlags": 2}  // 使用变量
```

### mouseDrag — 鼠标拖拽

```json
{"type": "mouseDrag", "dragEndX": "500", "dragEndY": "300", "mouseFlags": 2, "moveDuration": 100}
```

### 鼠标移动模式 (moveMode)

| 值 | 名称 | 说明 |
|:--:|:----:|------|
| 0 | 线性 | 瞬间跳转 |
| 1 | 抖动 | 直线+随机偏移 |
| 2 | 平滑 | 缓动曲线 |
| 3 | 平滑+抖动 | **推荐**，最自然 |

---

## 延时 (1种)

### delay — 延时

```json
{"type": "delay", "delay": 100}
{"type": "delay", "delay": "$randDelay"}      // 使用变量
{"type": "delay", "delay": 5000, "probability": 30}  // 30%概率执行
```

### 随机延迟技巧

**方式1：varRandom 生成随机延迟（推荐）**
```json
{"type": "varRandom", "varName": "wait", "varMin": 1000, "varMax": 3000},
{"type": "delay", "delay": "$wait"}
```

**方式2：probability 概率触发**
```json
{"type": "delay", "delay": 5000, "probability": 30}  // 30%概率延迟5秒
```

---

## 变量操作 (6种)

### varSet — 设置变量

```json
{"type": "varSet", "varName": "counter", "varValue": "0"}
{"type": "varSet", "varName": "name", "varValue": "hello"}  // 字符串
```

### varCalc — 变量计算

```json
{"type": "varCalc", "varName": "dx", "varOp": "=", "varValue": "$target_x"},
{"type": "varCalc", "varName": "dx", "varOp": "-", "varValue": "960"},
{"type": "varCalc", "varName": "dx", "varOp": "*", "varValue": "2"}
```

运算符：`=`赋值, `+`加, `-`减, `*`乘, `/`除, `%`取模

### varInc / varDec — 递增/递减

```json
{"type": "varInc", "varName": "counter"}        // counter += 1
{"type": "varDec", "varName": "counter", "varValue": "5"}  // counter -= 5
```

### varRandom — 随机变量

```json
{"type": "varRandom", "varName": "rand", "varMin": 1, "varMax": 100}
```

### varInput — 用户输入

```json
{"type": "varInput", "varName": "pages", "varPrompt": "请输入页数"}
```

### 变量引用

在动作参数中使用 `$变量名` 引用变量值：

```json
{"type": "mouseClickAt", "x": "$target_x", "y": "$target_y", "mouseFlags": 2}
{"type": "delay", "delay": "$wait_time"}
```

### 内置变量

| 变量名 | 说明 |
|--------|------|
| `$mouseX` / `$mouseY` | 当前鼠标坐标 |
| `$screenW` / `$screenH` | 屏幕分辨率 |
| `$random` | 0~32767 随机数 |

---

## 目标检测 (1种)

### yoloDetect — AI 目标检测

```json
{
  "type": "yoloDetect",
  "varName": "pkm",
  "yoloModel": "gongpingge.onnx",
  "yoloConfThreshold": 0.45,
  "detectAreaMode": 1,
  "windowTitle": "Game.exe",
  "targetStrategy": 0
}
```

| 参数 | 默认值 | 说明 |
|------|--------|------|
| varName | — | **必填**。结果变量前缀 |
| yoloModel | — | **必填**。模型文件名 |
| yoloConfThreshold | 0.50 | 置信度阈值(0.10~1.00) |
| detectAreaMode | 0 | 0=全屏, 1=窗口, 2=框选, 3=多区域 |
| windowTitle | — | 窗口进程名（mode=1时） |
| targetStrategy | 0 | 0=最近, 1=最远, 2=面积最大, 3=面积最小, 4=最高置信度 |

**自动生成的变量**：

```json
{"type": "if", "condLeft": "$pkm_found", "condOp": "==", "condRight": "1"},
{"type": "mouseClickAt", "x": "$pkm_near_x", "y": "$pkm_near_y", "mouseFlags": 2},
{"type": "endif"}
```

| 变量名 | 说明 |
|--------|------|
| `$pkm_found` | 1=找到, 0=没找到 |
| `$pkm_near_x` / `$pkm_near_y` | 策略选中的目标坐标 |
| `$pkm_count` | 检测到的目标总数 |
| `$winX` / `$winY` / `$winW` / `$winH` | 检测区域 |

---

## 图像识别 (1种)

### varImage — 模板匹配

```json
{
  "type": "varImage",
  "varName": "btn",
  "templatePath": "button.png",
  "matchMode": 0,
  "matchThreshold": 0.80,
  "matchXVar": "btn_x",
  "matchYVar": "btn_y"
}
```

| 参数 | 默认值 | 说明 |
|------|--------|------|
| varName | — | **必填**。结果变量（1=匹配成功, 0=失败） |
| templatePath | — | **必填**。模板图片文件名 |
| matchMode | 0 | **0**=NCC多尺度模板匹配, **1**=ORB特征匹配 |
| matchThreshold | 0.80 | 匹配阈值(0.50~1.00) |
| matchXVar / matchYVar | — | 输出匹配坐标的变量名 |

```json
// 使用示例：检测到按钮后点击
{"type": "varImage", "varName": "ok", "templatePath": "ok_btn.png", "matchXVar": "ok_x", "matchYVar": "ok_y"},
{"type": "if", "condLeft": "$ok", "condOp": "==", "condRight": "1"},
{"type": "mouseClickAt", "x": "$ok_x", "y": "$ok_y", "mouseFlags": 2},
{"type": "endif"}
```

---

## 音频检测 (1种)

### audioDetect — 音频检测

```json
{
  "type": "audioDetect",
  "audioFile": "battle_bgm.wav",
  "audioThreshold": 0.60,
  "audioListenMs": 3000,
  "audioVar": "isBattle"
}
```

| 参数 | 默认值 | 说明 |
|------|--------|------|
| audioFile | — | 音频文件名（`scripts/audios/` 下） |
| audioThreshold | 0.60 | 匹配阈值(0~1) |
| audioListenMs | 3000 | 监听时长(ms) |
| audioVar | audioResult | 结果变量名（1=检测到, 0=未检测到） |

---

## 流程控制 (11种)

### if / else / endif — 条件判断

```json
{"type": "if", "condLeft": "$found", "condOp": "==", "condRight": "1"},
{"type": "keyTap", "key": "E", "holdMs": 40},
{"type": "else"},
{"type": "mouseMove", "x": "100", "y": "0", "moveMode": 0},
{"type": "endif"}
```

条件运算符：`==`, `!=`, `>`, `<`, `>=`, `<=`

### while / endwhile — 循环

```json
{"type": "varSet", "varName": "i", "varValue": "0"},
{"type": "while", "condLeft": "$i", "condOp": "<", "condRight": "10"},
{"type": "keyTap", "key": "E", "holdMs": 40},
{"type": "delay", "delay": 100},
{"type": "varInc", "varName": "i"},
{"type": "endwhile"}
```

### break / continue

```json
{"type": "while", "condLeft": "$running", "condOp": "==", "condRight": "1"},
{"type": "if", "condLeft": "$stop", "condOp": "==", "condRight": "1"},
{"type": "break"},        // 跳出循环
{"type": "endif"},
{"type": "continue"},     // 跳过本次循环
{"type": "endwhile"}
```

### switch / switchCase — 分支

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

## 其他动作 (9种)

### screenshot — 截图

```json
{"type": "screenshot", "savePath": "output/screenshots", "filename": "capture_$timestamp", "captureMode": 0}
```

### typeText — 输入文本

```json
{"type": "typeText", "text": "Hello World", "holdMs": 50}
{"type": "typeText", "text": "$userInput"}  // 使用变量
```

### clipboard — 剪贴板

```json
{"type": "clipboard", "varOp": "copy", "varName": "clipData"}  // 复制到变量
{"type": "clipboard", "varOp": "paste"}  // 粘贴
```

### notify — 提醒通知

```json
// 弹窗提醒
{"type": "notify", "notifyType": 0, "msgContent": "任务完成！"}

// QQ群消息
{"type": "notify", "notifyType": 1, "notifyGroupId": "123456", "msgContent": "检测到目标！"}
```

### runScript / stopScript — 脚本调用

```json
{"type": "runScript", "targetScript": "其他脚本.json"}
{"type": "stopScript", "targetScript": "_self_"}  // 停止自身
{"type": "randomRunScript", "scripts": ["A.json", "B.json"]}  // 随机执行一个
```

### bringToFront — 切换窗口

```json
{"type": "bringToFront", "windowTitle": "Game.exe"}
```

### msgBox — 消息框

```json
{"type": "msgBox", "msgContent": "检测完成，共 $count 个目标"}
```

---

## 完整示例

### 示例1：循环按键

```json
{
  "name": "循环按键",
  "hotkey": "F4",
  "triggerMode": 0,
  "active": 1,
  "actions": [
    {"type": "keyTap", "key": "1", "holdMs": 40},
    {"type": "delay", "delay": 200},
    {"type": "keyTap", "key": "2", "holdMs": 40},
    {"type": "delay", "delay": 200}
  ]
}
```

### 示例2：检测+瞄准

```json
{
  "name": "检测并瞄准",
  "hotkey": "F5",
  "triggerMode": 2,
  "active": 1,
  "actions": [
    {"type": "yoloDetect", "varName": "enemy", "yoloModel": "gongpingge.onnx", "yoloConfThreshold": 0.50},
    {"type": "if", "condLeft": "$enemy_found", "condOp": "==", "condRight": "1"},
    {"type": "mouseClickAt", "x": "$enemy_near_x", "y": "$enemy_near_y", "mouseFlags": 2, "moveMode": 3},
    {"type": "endif"}
  ]
}
```

### 示例3：随机延迟（模拟真人）

```json
{
  "name": "模拟真人操作",
  "hotkey": "F6",
  "triggerMode": 0,
  "active": 1,
  "actions": [
    {"type": "keyTap", "key": "W", "holdMs": 100},
    {"type": "varRandom", "varName": "wait", "varMin": 800, "varMax": 2000},
    {"type": "delay", "delay": "$wait"},
    {"type": "keyTap", "key": "E", "holdMs": 40},
    {"type": "delay", "delay": 500, "probability": 30}
  ]
}
```

---

## AI 辅助生成脚本

软件提供了一份详细的 **[AI脚本编写文档](AisenX_Ai_Script_Guide.md)**，包含完整的 JSON 格式说明。

**使用方法**：
1. 打开 AI脚本编写文档，将内容复制给 AI
2. 描述你想要的自动化操作
3. AI 会返回一个 JSON 格式的脚本文件
4. 将 JSON 保存为 `.json` 文件，放入 `scripts/` 目录


> 注：`msgBox` 是旧版兼容写法，新脚本请用 `notify`（`notifyType` 为 0 时弹窗）；具体字段以当前源码为准。

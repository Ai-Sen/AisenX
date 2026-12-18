# AisenX 自定义 ONNX 模型训练教程（零基础版）

> 文档来源：原项目 `server/docs` 下的说明文档。已移除私有地址/本机路径示例；脚本参数、动作类型与当前源码以 `src/` 为准，旧文档中部分功能可能已变更。


> 本教程面向无编程经验的用户，手把手教你从零训练自己的 YOLO 模型，并在 AisenX 中使用。
> 整个过程在你自己电脑上完成，不需要联网使用第三方平台。

---

## 目录

1. [整体流程概览](#1-整体流程概览)
2. [第一步：截图采集](#2-第一步截图采集)
3. [第二步：标注图片（MakeSense.AI）](#3-第二步标注图片makesenseai)
4. [第三步：安装 Python 环境](#4-第三步安装-python-环境)
5. [第四步：安装训练依赖](#5-第四步安装训练依赖)
6. [第五步：整理数据集并训练](#6-第五步整理数据集并训练)
7. [第六步：验证效果](#7-第六步验证效果)
8. [第七步：导出并放入 AisenX](#8-第七步导出并放入-aisenx)
9. [第八步：在脚本中使用自定义模型](#9-第八步在脚本中使用自定义模型)
10. [常见问题](#10-常见问题)
11. [AisenX 模型规格参考](#11-aisenx-模型规格参考)

---

## 1. 整体流程概览

```
截图采集 → 标注图片 → 安装环境 → 整理数据 → 训练模型 → 导出 ONNX → 放入 AisenX
```

| 步骤 | 工具 | 难度 | 耗时 |
|---|---|---|---|
| 截图采集 | AisenX / 游戏截图 | 简单 | 30-60分钟 |
| 标注图片 | MakeSense.AI（网页版） | 简单 | 1-3小时 |
| 安装 Python | 本教程引导 | 简单 | 5-10分钟 |
| 安装依赖 | pip 命令 | 简单 | 3-10分钟 |
| 整理数据+训练 | 本教程提供的脚本 | 简单 | 30分钟-2小时 |
| 导出使用 | AisenX | 简单 | 5分钟 |

---

## 2. 第一步：截图采集

### 2.1 什么是好的截图？

你需要截取**包含目标物体的游戏画面**。比如你想让 AisenX 识别精灵，就截取精灵出现在画面中的截图。

### 2.2 截图数量要求

| 目标复杂度 | 最少数量 | 建议数量 | 说明 |
|---|---|---|---|
| 简单（1种类别，目标明显） | 100张 | 300-500张 | 如检测"战斗状态" |
| 中等（1-3种类别） | 每种150张 | 每种300张 | 如区分几种精灵 |
| 复杂（3种类别以上） | 每种100张 | 每种200张以上 | 如识别多种不同精灵 |

### 2.3 截图技巧（很重要！）

**多样性是关键**，以下情况都要截图：

- **不同场景**：草地、洞穴、水域、城镇……同一个精灵在不同地方出现都要拍
- **不同位置**：目标在画面中间、角落、边缘都要有
- **不同大小**：目标远（小）和近（大）都要有
- **不同状态**：目标被部分遮挡、有特效覆盖时也要拍
- **负样本**：拍一些**没有目标物体**的纯背景画面（占总数 10-20%）

### 2.4 截图方法（推荐：录屏后截帧）

**推荐使用录屏后自动截帧**，效率最高、截图最均匀。

#### 方法一：OBS 录屏 + 自动截帧脚本（推荐）

**第 1 步：录制游戏画面**

1. 下载安装 [OBS](https://obsproject.com/)（免费）
2. 打开 OBS，添加"游戏捕获"或"窗口捕获"源，选中你的游戏窗口
3. 点击"开始录制"，正常游玩 10-30 分钟（让精灵在各种场景中出现）
4. 录制完成后点击"停止录制"，得到一个 `.mp4` 文件

**第 2 步：运行截帧脚本**

下载 `extract_frames.py` 脚本（和 `train.py` 放在同一个文件夹），然后运行：

```bash
# 基本用法：每 30 帧截一张
python extract_frames.py 录屏.mp4

# 每 10 帧截一张（截图更多更密集）
python extract_frames.py 录屏.mp4 -i 10

# 每 60 帧截一张（截图更少，避免重复）
python extract_frames.py 录屏.mp4 -i 60

# 指定输出目录和文件名前缀
python extract_frames.py 录屏.mp4 -i 15 -o "training\frames" -p 精灵

# 只截取第 30 秒到 120 秒的部分
python extract_frames.py 录屏.mp4 -i 10 -s 30 -e 120

# JPG 格式（文件更小），缩小到一半分辨率
python extract_frames.py 录屏.mp4 -i 20 -f jpg -q 90 -r 0.5

# 按视频时间位置命名（方便定位）
python extract_frames.py 录屏.mp4 -i 15 --name-rule time
```

**全部参数说明**：

| 参数 | 默认值 | 说明 |
|---|---|---|
| `-i` / `--interval` | 30 | 每隔多少帧截一张。帧率 30fps 时：10=每0.3秒，30=每1秒，60=每2秒 |
| `-o` / `--output` | 视频同目录/截图/ | 输出文件夹路径 |
| `-p` / `--prefix` | 视频文件名 | 文件名前缀 |
| `-f` / `--format` | png | 图片格式：`png`（质量好）或 `jpg`（体积小） |
| `-q` / `--quality` | 95 | JPG 质量 1-100，仅 jpg 有效 |
| `-s` / `--start` | 0 | 从第几秒开始截取 |
| `-e` / `--end` | 视频结尾 | 截取到第几秒 |
| `-r` / `--resize` | 1.0 | 缩放比例，如 `0.5` 缩小一半 |
| `--name-rule` | index | 命名规则，见下方 |

**命名规则说明**：

| 规则 | 文件名示例 | 适用场景 |
|---|---|---|
| `index`（默认） | 截图_000001.png | 通用，简洁有序 |
| `time` | 精灵_00m35s_000001.png | 需要知道截图在视频的哪个时间点 |
| `frame` | frame_00001050.png | 需要知道原始帧号 |
| `date` | 20260717_143025_000001.png | 按日期时间命名 |

**间隔选择建议**：

| 视频帧率 | 推荐间隔 | 效果 |
|---|---|---|
| 30 FPS | 30（每秒1张） | 适合一般场景，截图数量适中 |
| 30 FPS | 10（每0.3秒1张） | 截图密集，适合精灵出现时间短的场景 |
| 30 FPS | 60（每2秒1张） | 截图稀疏，适合精灵长时间停留的场景 |
| 60 FPS | 60（每秒1张） | 60fps 视频建议 60 间隔 |
| 60 FPS | 20（每0.3秒1张） | 密集截取 |

> **提示**：录屏 10 分钟、30fps、每秒截 1 张 = 约 600 张截图，数量足够开始训练了。

#### 方法二：Windows 自带截图

按 `Win + Shift + S`，框选游戏窗口区域，截图会自动复制到剪贴板，打开画图软件粘贴保存为 PNG。

适合临时补几张截图，不建议用来批量采集。

#### 方法三：其他录屏软件

任何能录出 `.mp4` / `.avi` / `.mkv` 视频的软件都可以，录完用上面的截帧脚本处理即可。

### 2.5 截图保存规范

- **格式**：PNG 或 JPG 均可，PNG 质量更好
- **命名**：不要有中文、空格、括号等特殊字符（脚本自动处理）
- **存放**：全部放在一个文件夹中，例如 `training\frames\`

---

## 3. 第二步：标注图片（MakeSense.AI）

标注就是在每张图上**框出目标物体的位置**，告诉电脑"这个东西在这里"。

### 3.1 打开 MakeSense.AI

1. 打开浏览器，访问：**[https://www.makesense.ai/](https://www.makesense.ai/)**
2. 不需要注册账号，直接使用

### 3.2 上传图片

1. 点击页面中间的 **"Get Started"** 按钮
2. 点击 **"Drop images"** 区域，选择你截图文件夹中的**所有图片**（`Ctrl + A` 全选）
3. 等待上传完成（图片多的话需要等一会儿）

### 3.3 选择标注类型

上传完成后会弹出选项：

1. 在 **"Project Type"** 中选择 **"Object Detection"**（目标检测）
2. 点击 **"Start project"**

### 3.4 创建类别标签

1. 在右侧面板中，点击 **"Labels"** 区域的 **"+"** 按钮
2. 输入类别名称，例如 `Spirit`（精灵）
3. 如果有多个类别，继续添加，例如 `Fighting`、`Box` 等

> **类别命名建议**：
> - 使用英文，不要用中文（训练时更稳定）
> - 名字简短有意义，例如 `Spirit`、`Enemy`、`Box`
> - 你之后在 AisenX 中看到的检测结果就显示这个名字

### 3.5 开始标注

1. **画框**：在图片上按住鼠标左键拖动，框住目标物体
2. **选择类别**：框画完后，右侧面板会弹出类别选择，点击对应类别
3. **调整框**：拖动框的边缘可以调整大小，拖动框内部可以移动位置
4. **下一张**：点击右上角的 **">"** 箭头进入下一张图片，继续标注

**标注原则**：

- 框要紧贴目标物体的**外轮廓**，不要留太多空白
- 也不要太小，把目标的一部分切掉
- 每个目标都要标，画面中有3个精灵就标3个框
- 如果图片中**没有目标物体**，直接跳过（不画框），这会自动作为负样本

### 3.6 快捷键

| 快捷键 | 功能 |
|---|---|
| 鼠标拖动 | 画标注框 |
| `W` | 切换到画框模式 |
| `E` | 切换到编辑模式（移动/调整框） |
| `Ctrl + Z` | 撤销 |
| `Delete` | 删除选中的框 |
| `←` `→` | 切换上一张/下一张图片 |

### 3.7 导出标注文件

全部标完后：

1. 点击左上角菜单 **"Actions"**
2. 选择 **"Export Annotations"**
3. 格式选择 **"YOLO"**
4. 浏览器会自动下载一个 **`zip` 压缩包**

> **重要**：这个 zip 里面包含所有图片的标注 `.txt` 文件，每个图片对应一个同名 `.txt`。

### 3.8 解压标注文件

将下载的 zip 解压到一个文件夹，例如 `training\labels\`。

你会看到类似这样的文件：

```
training\labels\
├── 001.txt        # 对应 001.png 的标注
├── 002.txt        # 对应 002.png 的标注
├── 003.txt        # 对应 003.png 的标注
└── ...
```

每个 `.txt` 文件的内容类似：

```
0 0.512 0.345 0.082 0.124
0 0.723 0.567 0.045 0.068
```

含义：`类别编号 中心X 中心Y 宽度 高度`（数值都是 0-1 之间的小数）

---

## 4. 第三步：安装 Python 环境

### 4.1 检查是否已安装 Python

按 `Win + R`，输入 `cmd`，回车打开命令提示符，输入：

```
python --version
```

如果显示 `Python 3.10.x` 或 `Python 3.11.x`，说明已经安装，跳到 [第5步](#5-第四步安装训练依赖)。

如果提示"不是内部或外部命令"，说明没有安装，继续下面的步骤。

### 4.2 下载 Python

1. 打开浏览器，访问：**[https://www.python.org/downloads/](https://www.python.org/downloads/)**
2. 点击页面上最大的黄色按钮 **"Download Python 3.x.x"** 下载最新版
3. 下载完成后双击运行安装程序

### 4.3 安装 Python（关键步骤）

**安装时一定要注意：**

1. **勾选底部的 "Add python.exe to PATH"**（非常重要！不勾选后面命令无法使用）
2. 点击 **"Install Now"**（默认安装即可）
3. 等待安装完成
4. 看到 **"Setup was successful"** 表示安装成功

### 4.4 验证安装

重新打开命令提示符（`Win + R` → `cmd`），输入：

```
python --version
```

显示 `Python 3.x.x` 就说明安装成功了。

再输入：

```
pip --version
```

显示 `pip xx.x.x` 说明 pip 也正常。

---

## 5. 第四步：安装训练依赖

### 5.1 检查是否有 NVIDIA 显卡

训练可以用 **GPU（快）** 或 **CPU（慢）**。检查你是否有 NVIDIA 显卡：

1. 右键桌面空白处
2. 如果看到 **"NVIDIA 控制面板"**，说明有 NVIDIA 显卡 → 用 GPU 训练
3. 如果没有，只有 Intel/AMD → 只能用 CPU 训练

> **有 NVIDIA 显卡**：训练速度快 10-20 倍，强烈推荐
> **只有 CPU**：也能训练，只是慢很多（300张图约需 2-4 小时）

### 5.2 安装依赖（有 NVIDIA 显卡）

打开命令提示符（`Win + R` → `cmd`），依次输入以下命令，每输入一行按一次回车：

```
pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121
```

```
pip install ultralytics onnxruntime opencv-python
```

等待安装完成（可能需要 5-10 分钟，取决于网速）。

> **注意**：如果你的显卡比较老（GTX 10系列以下），把上面的 `cu121` 改成 `cu118` 试试。

### 5.3 安装依赖（没有 NVIDIA 显卡 / 使用 CPU）

打开命令提示符，依次输入：

```
pip install torch torchvision --index-url https://download.pytorch.org/whl/cpu
```

```
pip install ultralytics onnxruntime opencv-python
```

### 5.4 验证安装

在命令提示符中输入 `python`，进入 Python 交互环境，然后输入：

```python
import torch
import ultralytics
print(f"PyTorch: {torch.__version__}")
print(f"GPU 可用: {torch.cuda.is_available()}")
if torch.cuda.is_available():
    print(f"显卡: {torch.cuda.get_device_name(0)}")
print(f"Ultralytics: {ultralytics.__version__}")
exit()
```

**期望输出**：

- 有 GPU：`GPU 可用: True` + 你的显卡名称
- 无 GPU：`GPU 可用: False`（正常，只是训练会慢）

如果都没有报错，说明环境安装成功！

---

## 6. 第五步：整理数据集并训练

### 6.1 准备工作目录

在电脑上创建一个工作文件夹，例如 `training\`。

下载两个脚本文件放到这个文件夹中：
- `train.py` — 训练脚本（见下方代码）
- `extract_frames.py` — 视频截帧脚本（见[第2步截图方法](#24-截图方法推荐录屏后截帧)）

然后把截图和标注文件也放进来：

```
training\
├── train.py             ← 训练脚本
├── extract_frames.py    ← 视频截帧脚本（如果用录屏方式采集截图）
├── 图片\                ← 你的截图（第1步的截图）
│   ├── 001.png
│   ├── 002.png
│   └── ...
└── 标注\                ← 你的标注文件（第2步解压后的 txt）
    ├── 001.txt
    ├── 002.txt
    └── ...
```

> **重要**：图片文件名和对应的标注 `.txt` 文件名必须一致（除了后缀）。例如 `001.png` 对应 `001.txt`。

### 6.2 下载截帧脚本

如果你用录屏方式采集截图，将下面的代码保存为 `extract_frames.py`，放到 `training\` 目录下。

**保存方法**：
1. 新建一个文本文档（右键 → 新建 → 文本文档）
2. 打开后将下面的代码**全部复制粘贴**进去
3. 点击 文件 → 另存为
4. 文件名输入 `extract_frames.py`
5. 保存位置选择 `training\`
6. 编码选择 **UTF-8**

```python
"""
视频截帧工具 — 从录屏视频中自动提取截图
使用方法：python extract_frames.py 视频文件.mp4

可选参数：
  -i, --interval    每隔多少帧截一张（默认 30）
  -o, --output      输出目录（默认在视频同目录下创建"截图"文件夹）
  -p, --prefix      文件名前缀（默认使用视频文件名）
  -f, --format      图片格式 png/jpg（默认 png）
  -q, --quality     JPG 质量 1-100（默认 95，仅 jpg 有效）
  -s, --start       从第几秒开始截取（默认 0）
  -e, --end         截取到第几秒（默认到视频结尾）
  -r, --resize      缩放比例，如 0.5 表示缩小一半（默认 1.0 不缩放）
  --name-rule       命名规则：index/date/time/frame（默认 index）

示例：
  python extract_frames.py 录屏.mp4
  python extract_frames.py 录屏.mp4 -i 60 -f jpg -q 90
  python extract_frames.py 录屏.mp4 -i 10 -p 精灵截图 --name-rule time
  python extract_frames.py 录屏.mp4 -s 30 -e 120 -i 15
"""

import os
import sys
import argparse
import time
from datetime import datetime


def extract_frames(video_path, interval=30, output_dir=None, prefix=None,
                   img_format="png", quality=95, start_sec=0, end_sec=None,
                   resize=1.0, name_rule="index"):
    try:
        import cv2
    except ImportError:
        print("错误: 缺少 opencv-python，请运行以下命令安装：")
        print("  pip install opencv-python")
        input("\n按回车键退出...")
        return

    if not os.path.exists(video_path):
        print(f"错误: 视频文件不存在: {video_path}")
        input("\n按回车键退出...")
        return

    # 输出目录
    if output_dir is None:
        video_dir = os.path.dirname(os.path.abspath(video_path))
        output_dir = os.path.join(video_dir, "截图")
    os.makedirs(output_dir, exist_ok=True)

    # 文件名前缀
    if prefix is None:
        prefix = os.path.splitext(os.path.basename(video_path))[0]
        for ch in r'<>:"/\|?*':
            prefix = prefix.replace(ch, '_')

    # 打开视频
    cap = cv2.VideoCapture(video_path)
    if not cap.isOpened():
        print(f"错误: 无法打开视频文件: {video_path}")
        input("\n按回车键退出...")
        return

    # 视频信息
    fps = cap.get(cv2.CAP_PROP_FPS)
    total_frames = int(cap.get(cv2.CAP_PROP_FRAME_COUNT))
    width = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
    height = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    duration = total_frames / fps if fps > 0 else 0

    print()
    print("=" * 60)
    print("  视频截帧工具")
    print("=" * 60)
    print(f"  视频文件: {os.path.basename(video_path)}")
    print(f"  视频时长: {int(duration//60)}分{int(duration%60)}秒")
    print(f"  分辨率:   {width} x {height}")
    print(f"  帧率:     {fps:.1f} FPS")
    print(f"  总帧数:   {total_frames}")
    print("-" * 60)
    print(f"  截取间隔: 每 {interval} 帧截一张")
    print(f"  截取范围: {start_sec}秒 ~ {end_sec if end_sec else '结尾'}秒")
    print(f"  输出目录: {output_dir}")
    print(f"  文件格式: {img_format.upper()}")
    print(f"  命名规则: {name_rule}")
    if resize != 1.0:
        new_w = int(width * resize)
        new_h = int(height * resize)
        print(f"  缩放:     {resize} ({width}x{height} -> {new_w}x{new_h})")
    print("=" * 60)
    print()

    # 计算起止帧
    start_frame = int(start_sec * fps)
    end_frame = int(end_sec * fps) if end_sec else total_frames
    end_frame = min(end_frame, total_frames)

    if start_frame > 0:
        cap.set(cv2.CAP_PROP_POS_FRAMES, start_frame)

    frames_to_cover = end_frame - start_frame
    estimated_count = frames_to_cover // interval
    print(f"  预计截图: ~{estimated_count} 张")
    print()

    # 开始截帧
    saved_count = 0
    current_frame = start_frame
    start_time = time.time()
    video_datetime = datetime.now()

    while current_frame < end_frame:
        ret, frame = cap.read()
        if not ret:
            break

        if (current_frame - start_frame) % interval == 0:
            # 缩放
            if resize != 1.0:
                new_w = int(frame.shape[1] * resize)
                new_h = int(frame.shape[0] * resize)
                frame = cv2.resize(frame, (new_w, new_h), interpolation=cv2.INTER_AREA)

            saved_count += 1
            if name_rule == "index":
                filename = f"{prefix}_{saved_count:06d}.{img_format}"
            elif name_rule == "frame":
                filename = f"frame_{current_frame:08d}.{img_format}"
            elif name_rule == "time":
                t = current_frame / fps
                minutes = int(t // 60)
                seconds = int(t % 60)
                filename = f"{prefix}_{minutes:03d}m{seconds:02d}s_{saved_count:06d}.{img_format}"
            elif name_rule == "date":
                ts = video_datetime.strftime("%Y%m%d_%H%M%S")
                filename = f"{ts}_{saved_count:06d}.{img_format}"
            else:
                filename = f"{prefix}_{saved_count:06d}.{img_format}"

            filepath = os.path.join(output_dir, filename)

            # 保存（用 imencode + 原生写入，兼容中文路径）
            if img_format.lower() in ("jpg", "jpeg"):
                ok, buf = cv2.imencode(".jpg", frame, [cv2.IMWRITE_JPEG_QUALITY, quality])
            else:
                ok, buf = cv2.imencode(".png", frame)

            if ok:
                with open(filepath, 'wb') as f:
                    f.write(buf.tobytes())

            progress = (current_frame - start_frame) / frames_to_cover * 100
            elapsed = time.time() - start_time
            fps_speed = (current_frame - start_frame) / elapsed if elapsed > 0 else 0
            eta = (end_frame - current_frame) / fps_speed if fps_speed > 0 else 0
            print(f"\r  进度: {progress:5.1f}%  已保存: {saved_count} 张  "
                  f"速度: {fps_speed:.0f} 帧/秒  剩余: {int(eta)}秒   ", end="", flush=True)

        current_frame += 1

    cap.release()
    elapsed = time.time() - start_time

    print()
    print()
    print("=" * 60)
    print("  截帧完成！")
    print(f"  共保存 {saved_count} 张截图")
    print(f"  保存位置: {output_dir}")
    print(f"  耗时: {elapsed:.1f} 秒")
    print("=" * 60)

    input("\n按回车键退出...")


def main():
    parser = argparse.ArgumentParser(
        description="视频截帧工具 — 从录屏视频中自动提取截图",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("video", help="视频文件路径")
    parser.add_argument("-i", "--interval", type=int, default=30,
                        help="每隔多少帧截一张（默认 30）")
    parser.add_argument("-o", "--output", default=None,
                        help="输出目录（默认: 视频同目录/截图/）")
    parser.add_argument("-p", "--prefix", default=None,
                        help="文件名前缀（默认: 视频文件名）")
    parser.add_argument("-f", "--format", default="png", choices=["png", "jpg"],
                        help="图片格式（默认 png）")
    parser.add_argument("-q", "--quality", type=int, default=95,
                        help="JPG 质量 1-100（默认 95）")
    parser.add_argument("-s", "--start", type=float, default=0,
                        help="从第几秒开始（默认 0）")
    parser.add_argument("-e", "--end", type=float, default=None,
                        help="截取到第几秒（默认到结尾）")
    parser.add_argument("-r", "--resize", type=float, default=1.0,
                        help="缩放比例（默认 1.0 不缩放）")
    parser.add_argument("--name-rule", default="index",
                        choices=["index", "date", "time", "frame"],
                        help="命名规则（默认 index）")
    args = parser.parse_args()

    extract_frames(
        video_path=args.video,
        interval=args.interval,
        output_dir=args.output,
        prefix=args.prefix,
        img_format=args.format,
        quality=args.quality,
        start_sec=args.start,
        end_sec=args.end,
        resize=args.resize,
        name_rule=args.name_rule,
    )

if __name__ == "__main__":
    main()
```

### 6.3 下载训练脚本

将下面的代码保存为 `train.py` 文件，放到 `training\` 目录下。

**保存方法**：
1. 新建一个文本文档（右键 → 新建 → 文本文档）
2. 打开后将下面的代码**全部复制粘贴**进去
3. 点击 文件 → 另存为
4. 文件名输入 `train.py`（注意后缀是 `.py` 不是 `.txt`）
5. 保存位置选择 `training\`
6. 编码选择 **UTF-8**

```python
"""
AisenX 自定义模型训练脚本
使用方法：在命令提示符中进入此文件所在目录，运行 python train.py
"""

import os
import sys
import random
import shutil
import zipfile
import glob
from pathlib import Path

# ========== 在这里修改配置 ==========

# 类别名称列表（必须和标注时使用的类别顺序一致）
# 单类别示例: ["Spirit"]
# 多类别示例: ["Spirit", "Fighting", "Box"]
CLASS_NAMES = ["Spirit"]

# 训练轮数（数据少就多训，数据多可以少训）
#   < 100张图: 建议 300
#   100-500张: 建议 200
#   > 500张:   建议 150
EPOCHS = 200

# 批次大小（显存不够就改小）
#   8GB 显存: batch=8
#   4GB 显存: batch=4
#   CPU 训练: batch=4
BATCH_SIZE = 8

# 输入尺寸（不要改，必须 960）
IMG_SIZE = 960

# 基础预训练模型（推荐 yolo11n，速度最快）
MODEL_BASE = "yolo11n.pt"

# ===================================


def find_data_folders():
    """自动查找图片和标注文件夹"""
    script_dir = os.path.dirname(os.path.abspath(__file__))

    # 常见的文件夹名称
    image_names = ["图片", "images", "img", "截图", "screenshots", "pic", "pics"]
    label_names = ["标注", "labels", "label", "txt", "annotations"]

    image_dir = None
    label_dir = None

    # 先找子文件夹
    for name in image_names:
        path = os.path.join(script_dir, name)
        if os.path.isdir(path):
            image_dir = path
            break

    for name in label_names:
        path = os.path.join(script_dir, name)
        if os.path.isdir(path):
            label_dir = path
            break

    # 如果没找到子文件夹，就在脚本目录下直接找
    if image_dir is None:
        image_dir = script_dir
    if label_dir is None:
        label_dir = script_dir

    return image_dir, label_dir


def collect_pairs(image_dir, label_dir):
    """配对图片和标注文件"""
    image_exts = {'.png', '.jpg', '.jpeg', '.bmp', '.webp'}

    # 收集图片
    images = {}
    search_dirs = [image_dir]
    if image_dir != label_dir:
        search_dirs.append(label_dir)

    for d in search_dirs:
        for root, _, files in os.walk(d):
            for f in files:
                ext = os.path.splitext(f)[1].lower()
                full = os.path.join(root, f)
                if ext in image_exts:
                    name = os.path.splitext(f)[0]
                    images[name] = full

    # 收集标注
    labels = {}
    for d in search_dirs:
        for root, _, files in os.walk(d):
            for f in files:
                if f.lower().endswith('.txt') and f.lower() != 'data.yaml':
                    name = os.path.splitext(f)[0]
                    full = os.path.join(root, f)
                    labels[name] = full

    # 配对
    paired = []
    no_label = []
    for name, img_path in sorted(images.items()):
        if name in labels:
            paired.append((img_path, labels[name]))
        else:
            no_label.append(os.path.basename(img_path))

    return paired, no_label


def prepare_dataset(paired):
    """整理数据集目录结构"""
    dataset_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "my_dataset")

    # 清理旧数据
    if os.path.exists(dataset_dir):
        shutil.rmtree(dataset_dir)

    # 创建目录
    for sub in ["images/train", "images/val", "labels/train", "labels/val"]:
        os.makedirs(os.path.join(dataset_dir, sub))

    # 打乱并划分（80% 训练，20% 验证）
    random.seed(42)
    random.shuffle(paired)
    split_idx = max(1, int(len(paired) * 0.8))
    train_pairs = paired[:split_idx]
    val_pairs = paired[split_idx:]

    for pairs, split_name in [(train_pairs, "train"), (val_pairs, "val")]:
        for img_path, lbl_path in pairs:
            fname = os.path.basename(img_path)
            fname_no_ext = os.path.splitext(fname)[0]

            shutil.copy2(img_path, os.path.join(dataset_dir, "images", split_name, fname))
            shutil.copy2(lbl_path, os.path.join(dataset_dir, "labels", split_name, fname_no_ext + ".txt"))

    # 生成 data.yaml
    yaml_path = os.path.join(dataset_dir, "data.yaml")
    with open(yaml_path, 'w', encoding='utf-8') as f:
        f.write(f"path: {dataset_dir}\n")
        f.write("train: images/train\n")
        f.write("val: images/val\n")
        f.write(f"nc: {len(CLASS_NAMES)}\n")
        f.write("names:\n")
        for i, name in enumerate(CLASS_NAMES):
            f.write(f"  {i}: {name}\n")

    return dataset_dir, len(train_pairs), len(val_pairs)


def train(dataset_dir):
    """训练模型"""
    from ultralytics import YOLO
    import torch

    # 显示设备信息
    print()
    print("=" * 60)
    if torch.cuda.is_available():
        print(f"  训练设备: GPU - {torch.cuda.get_device_name(0)}")
        print(f"  显存: {torch.cuda.get_device_properties(0).total_mem / 1024**3:.1f} GB")
        device = 0
    else:
        print("  训练设备: CPU（训练速度较慢，请耐心等待）")
        device = "cpu"
    print(f"  训练轮数: {EPOCHS}")
    print(f"  批次大小: {BATCH_SIZE}")
    print(f"  输入尺寸: {IMG_SIZE}")
    print(f"  类别: {CLASS_NAMES}")
    print("=" * 60)
    print()

    model = YOLO(MODEL_BASE)

    results = model.train(
        data=os.path.join(dataset_dir, "data.yaml"),
        epochs=EPOCHS,
        imgsz=IMG_SIZE,
        batch=BATCH_SIZE,
        device=device,
        workers=2,
        patience=50,
        project=os.path.join(os.path.dirname(os.path.abspath(__file__)), "runs"),
        name="my_model",
        augment=True,
        hsv_h=0.015,
        hsv_s=0.7,
        hsv_v=0.4,
        flipud=0.1,
        fliplr=0.5,
        mosaic=1.0,
    )

    return model


def export_onnx(model):
    """导出 ONNX 文件"""
    best_pt = os.path.join(os.path.dirname(os.path.abspath(__file__)), "runs", "my_model", "weights", "best.pt")
    output_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "output")

    if os.path.exists(output_dir):
        shutil.rmtree(output_dir)
    os.makedirs(output_dir)

    model = YOLO(best_pt)

    # 导出 ONNX
    model.export(
        format="onnx",
        imgsz=IMG_SIZE,
        simplify=True,
        opset=13,
        nms=False,
        batch=1,
    )

    # 复制到 output 目录
    onnx_src = best_pt.replace(".pt", ".onnx")
    onnx_dst = os.path.join(output_dir, "model.onnx")
    shutil.copy2(onnx_src, onnx_dst)

    # 创建类别文件
    txt_dst = os.path.join(output_dir, "model.txt")
    with open(txt_dst, 'w', encoding='utf-8') as f:
        for name in CLASS_NAMES:
            f.write(name + '\n')

    return onnx_dst, txt_dst


def validate_model(dataset_dir):
    """评估模型指标"""
    from ultralytics import YOLO

    best_pt = os.path.join(os.path.dirname(os.path.abspath(__file__)), "runs", "my_model", "weights", "best.pt")
    if not os.path.exists(best_pt):
        print("未找到训练好的模型，跳过验证")
        return

    model = YOLO(best_pt)
    metrics = model.val(data=os.path.join(dataset_dir, "data.yaml"), imgsz=IMG_SIZE)

    print()
    print("=" * 60)
    print("  模型评估结果")
    print(f"  mAP50:    {metrics.box.map50:.4f}  {'(好)' if metrics.box.map50 > 0.85 else '(一般)' if metrics.box.map50 > 0.6 else '(较差)'}")
    print(f"  mAP50-95: {metrics.box.map:.4f}  {'(好)' if metrics.box.map > 0.6 else '(一般)' if metrics.box.map > 0.4 else '(较差)'}")
    print(f"  精确率:    {metrics.box.mp:.4f}")
    print(f"  召回率:    {metrics.box.mr:.4f}")
    print("=" * 60)

    if metrics.box.map50 < 0.5:
        print()
        print("  提示: mAP50 低于 0.5，建议：")
        print("  1. 检查标注质量（框是否准确）")
        print("  2. 增加截图数量（建议 300 张以上）")
        print("  3. 增加截图多样性（不同场景、位置）")
        print("  4. 增加训练轮数（修改脚本中的 EPOCHS）")


def main():
    print()
    print("=" * 60)
    print("  AisenX 自定义模型训练")
    print("=" * 60)
    print()

    # 检查 PyTorch
    try:
        import torch
        import ultralytics
    except ImportError:
        print("错误: 缺少依赖，请先运行以下命令安装：")
        print()
        print("  pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121")
        print("  pip install ultralytics onnxruntime opencv-python")
        print()
        input("按回车键退出...")
        return

    # 查找数据
    image_dir, label_dir = find_data_folders()
    print(f"  查找图片目录: {image_dir}")
    print(f"  查找标注目录: {label_dir}")

    paired, no_label = collect_pairs(image_dir, label_dir)

    print(f"  找到 {len(paired)} 对有效数据（图片+标注）")
    if no_label:
        print(f"  有 {len(no_label)} 张图片没有对应标注（将作为负样本）")

    if len(paired) < 10:
        print()
        print(f"错误: 有效数据太少（当前 {len(paired)} 对，至少需要 10 对）")
        print("请检查：")
        print("  1. 图片和标注文件名是否对应（如 001.png 对应 001.txt）")
        print("  2. 文件名不要有中文或特殊字符")
        input("\n按回车键退出...")
        return

    # 整理数据集
    print()
    print("  正在整理数据集...")
    dataset_dir, train_count, val_count = prepare_dataset(paired)
    print(f"  训练集: {train_count} 张, 验证集: {val_count} 张")
    print(f"  数据集目录: {dataset_dir}")

    # 开始训练
    print()
    print("  开始训练...")
    print()

    model = train(dataset_dir)

    # 评估
    validate_model(dataset_dir)

    # 导出
    print()
    print("  正在导出 ONNX 模型...")
    onnx_path, txt_path = export_onnx(model)

    print()
    print("=" * 60)
    print("  训练完成！")
    print()
    print(f"  模型文件: {onnx_path}")
    print(f"  类别文件: {txt_path}")
    print()
    print("  下一步：")
    print("  1. 在 output 文件夹中找到 model.onnx 和 model.txt")
    print("  2. 将它们重命名为你想要的名字（如 Spirit.onnx 和 Spirit.txt）")
    print("  3. 复制到 AisenX 的 scripts/models/ 目录下")
    print("  4. 重启 AisenX 即可使用")
    print("=" * 60)

    input("\n按回车键退出...")


if __name__ == "__main__":
    main()
```

### 6.4 运行训练

1. 确认 `training\` 目录下有：
   - `train.py`（训练脚本）
   - `图片\` 文件夹（放截图）
   - `标注\` 文件夹（放标注 txt）

2. 打开命令提示符（`Win + R` → `cmd`）

3. 输入以下命令进入训练目录：

```
cd training
```

4. 运行训练脚本：

```
python train.py
```

5. 等待训练完成

**训练过程中你会看到**：

```
============================================================
  训练设备: GPU - NVIDIA GeForce RTX 3060
  训练轮数: 200
  批次大小: 8
  输入尺寸: 960
  类别: ['Spirit']
============================================================

Epoch    GPU_mem   box_loss   cls_loss   dfl_loss  Instances       Size
  1/200    2.1G      1.234      0.856      0.987         12        960: 100%|██████████|
  ...
  200/200   2.1G      0.234      0.056      0.487          8        960: 100%|██████████|
```

`box_loss` 和 `cls_loss` 的值应该**逐渐下降**，这是正常的。

训练完成后会自动导出 ONNX 文件，并显示评估结果。

### 6.5 训练完成后

训练完成后，`training\` 目录下会多出以下内容：

```
training\
├── train.py
├── 图片\
├── 标注\
├── my_dataset\         ← 自动整理的数据集
├── runs\               ← 训练过程文件（包含训练曲线图）
│   └── my_model\
│       ├── results.png  ← 训练曲线图（可以打开查看）
│       └── weights\
│           ├── best.pt  ← 最佳模型（PyTorch格式）
│           └── last.pt  ← 最后一轮模型
└── output\             ← 最终输出（这个最重要）
    ├── model.onnx      ← ONNX 模型文件
    └── model.txt       ← 类别名称文件
```

---

## 7. 第六步：验证效果

### 7.1 查看训练曲线

打开 `training\runs\my_model\results.png`，你会看到一张训练曲线图。

关注：
- **box_loss** 和 **cls_loss** 是否在下降（越低越好）
- **maps/mAP50** 是否在上升（越高越好）

### 7.2 用图片测试

如果想用几张新截图测试效果，创建一个 `test.py` 文件：

```python
from ultralytics import YOLO
import glob

model = YOLO("runs/my_model/weights/best.pt")

results = model.predict(
    source="测试图片.png",   # 改成你的测试图片路径，也可以是文件夹
    imgsz=960,
    conf=0.5,
    save=True,
    project="runs",
    name="test",
)

print("检测结果已保存到 runs/test/ 目录")
input("按回车键退出...")
```

运行：`python test.py`

检测结果图片会保存在 `training\runs\test\` 目录下，框上会显示类别名和置信度。

### 7.3 评估指标参考

训练脚本运行结束后会显示 mAP50 指标：

| mAP50 | 效果 | 建议 |
|---|---|---|
| < 0.5 | 差 | 增加数据量、检查标注质量 |
| 0.5 - 0.7 | 一般 | 继续训练或增加数据 |
| 0.7 - 0.85 | 尚可 | 可以使用，但可能有漏检 |
| 0.85 - 0.95 | 好 | 推荐使用 |
| > 0.95 | 很好 | 效果优秀 |

---

## 8. 第七步：导出并放入 AisenX

### 8.1 找到输出文件

打开 `training\output\` 文件夹，里面有：

- `model.onnx` — ONNX 模型文件
- `model.txt` — 类别名称文件

### 8.2 重命名

将文件重命名为你想要的名字，例如：

- `model.onnx` → `Spirit.onnx`
- `model.txt` → `Spirit.txt`

> **重要**：两个文件的名字必须一致（除了后缀），`.txt` 文件名必须和 `.onnx` 文件名相同。

### 8.3 放入 AisenX

将这两个文件复制到 AisenX 安装目录下的 `scripts\models\` 文件夹中：

```
AisenX安装目录\
└── scripts\
    └── models\
        ├── Spirit.onnx    ← 你的模型
        ├── Spirit.txt     ← 类别文件
        ├── Wolf.aism      （原有模型）
        ├── Fighting.aism  （原有模型）
        └── ...
```

也可以放在子目录中：

```
scripts\models\
└── my_models\
    ├── Spirit.onnx
    └── Spirit.txt
```

### 8.4 重启 AisenX

重启 AisenX，模型会自动被扫描到。

---

## 9. 第八步：在脚本中使用自定义模型

### 9.1 通过 UI 使用

1. 打开 AisenX → **脚本编辑器**
2. 添加 **"AI 目标检测"** 动作
3. 在模型选择中找到你的模型（如 `Spirit.onnx`）
4. 设置置信度阈值（建议从 0.5 开始，根据效果调整）

### 9.2 通过脚本 JSON 使用

```json
{
  "actions": [
    {
      "type": "yoloDetect",
      "yoloModel": "scripts/models/Spirit.onnx",
      "yoloTargetClass": "Spirit",
      "yoloConfThreshold": 0.5,
      "yoloNmsThreshold": 0.4,
      "varName": "result"
    }
  ]
}
```

### 9.3 检测结果变量

执行后会自动设置以下变量（以 `varName` 为 `"result"` 为例）：

| 变量 | 说明 |
|---|---|
| `$result_found` | 是否检测到目标（1=找到，0=未找到） |
| `$result_x` | 检测框左上角 X 坐标 |
| `$result_y` | 检测框左上角 Y 坐标 |
| `$result_w` | 检测框宽度 |
| `$result_h` | 检测框高度 |
| `$result_conf` | 置信度（0-1） |
| `$result_count` | 检测到的目标数量 |
| `$result_near_x` | 最近目标的 X |
| `$result_near_y` | 最近目标的 Y |

### 9.4 参数调优建议

| 参数 | 偏低效果 | 偏高效果 | 建议 |
|---|---|---|---|
| 置信度阈值 | 检测多但有误报 | 检测少但准确 | 先 0.5，漏检就降低，误报就升高 |
| NMS 阈值 | 保留更多重叠框 | 合并更多重叠框 | 一般 0.4 就够 |

---

## 10. 常见问题

### Q: 训练需要多长时间？

| 硬件 | 300张图 200轮 | 1000张图 200轮 |
|---|---|---|
| NVIDIA RTX 3060 | 5-10 分钟 | 15-30 分钟 |
| NVIDIA GTX 1660 | 10-20 分钟 | 30-60 分钟 |
| NVIDIA GTX 1050 | 20-40 分钟 | 1-2 小时 |
| CPU（无显卡） | 2-4 小时 | 8-16 小时 |

### Q: 运行 python train.py 报错"python不是内部或外部命令"

说明 Python 没有加入系统 PATH。解决方法：

1. 卸载 Python（控制面板 → 程序和功能）
2. 重新安装，**一定要勾选 "Add python.exe to PATH"**

或者手动找到 Python 安装路径，用完整路径运行：

```
python.exe train.py
```

### Q: pip install 报错网络超时

使用国内镜像源，在命令后面加上 `-i` 参数：

```
pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121 -i https://pypi.tuna.tsinghua.edu.cn/simple
pip install ultralytics onnxruntime opencv-python -i https://pypi.tuna.tsinghua.edu.cn/simple
```

### Q: GPU 显存不足 (CUDA out of memory)

将 `train.py` 中的 `BATCH_SIZE` 改小，例如从 `8` 改为 `4` 或 `2`。

### Q: 提示"CUDA is not available"

说明 PyTorch 没有安装 GPU 版本。解决方法：

1. 确认有 NVIDIA 显卡
2. 卸载重装 PyTorch：

```
pip uninstall torch torchvision -y
pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121
```

### Q: 模型在 AisenX 中加载失败

- 确认 `.onnx` 和 `.txt` 文件名一致（除了后缀）
- 确认文件在 `scripts\models\` 目录下
- 确认输出形状是 `[1, 4+C, 8400]` 而不是 `[1, 8400, 4+C]`

### Q: 检测不到目标 / 误检太多

| 问题 | 可能原因 | 解决方法 |
|---|---|---|
| 完全检测不到 | 置信度阈值太高 | 降低 `yoloConfThreshold` 到 0.3 |
| 完全检测不到 | 标注质量差 | 重新检查标注，框是否准确 |
| 完全检测不到 | 训练不充分 | 增加 EPOCHS，查看 loss 是否还在下降 |
| 误检太多 | 置信度阈值太低 | 提高 `yoloConfThreshold` 到 0.6-0.7 |
| 误检太多 | 负样本不够 | 增加不含目标的背景图片 |
| 检测位置偏移 | 标注框不准确 | 重新标注，框要紧贴目标轮廓 |

### Q: 训练后 mAP 很低（< 0.5）

可能原因和解决方法：

1. **标注质量差**：框画得不准确 → 重新标注
2. **数据量太少**：少于 100 张 → 补充截图
3. **类别不均衡**：某类样本太少 → 补充少量类别的数据
4. **数据太单一**：所有截图都是同一场景 → 增加多样性

### Q: 一个模型能识别几种东西？

理论上不限。但类别越多需要的数据量越大，建议：

- 1-3 种类别：每种 200-300 张
- 3-10 种类别：每种 300-500 张
- 10 种以上：每种 500 张以上

### Q: CPU 推理太慢怎么办？

960x960 在 CPU 上约 200-500ms/帧，可以：

- 训练时使用 `IMG_SIZE = 640`（更快但精度略低）
- 只用 `yolo11n`（最小最快的模型）
- 在脚本中缩小检测区域（用 `setDetectArea` 只检测感兴趣区域）

### Q: 如何加密模型（.aism 格式）？

如果你不想让别人直接使用你的模型文件，可以用 AisenX 的模型加密工具将 `.onnx` 转换为 `.aism`。加密后功能完全相同，但无法被其他软件直接加载。

---

## 11. AisenX 模型规格参考

如果你需要自行调整训练参数或使用其他训练工具，请确保模型符合以下规格：

| 项目 | 要求 |
|---|---|
| 框架 | Ultralytics YOLO（推荐 YOLO11n） |
| 输入形状 | `[1, 3, H, W]`，H=W，推荐 `960x960` |
| 输入类型 | `float32`，像素值归一化到 `[0, 1]`（÷255） |
| 通道顺序 | RGB（软件自动从 RGBA 截图转换） |
| 输出形状 | `[1, 4+C, N]` — C=类别数，N=锚点数 |
| 输出格式 | 前 4 行为 `cx, cy, w, h`，后 C 行为各类别置信度 |
| 文件格式 | `.onnx`（标准格式）或 `.aism`（加密格式） |
| 类别文件 | 同名 `.txt` 文件，每行一个类别名 |
| 后处理 | 软件内置 NMS，不需要模型内置 |

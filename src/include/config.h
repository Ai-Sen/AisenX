#pragma once
#include <string>
#include <vector>
#include <map>

struct Hotkey {
    enum Type { None, Keyboard, Mouse, WheelUp, WheelDown };
    Type type = None;
    unsigned int scanCode = 0;
    unsigned int mouseMessage = 0;
    std::string name;
    std::vector<std::string> modifiers;
};

struct FeatureConfig {
    bool enabled = true;
    Hotkey hotkey;
};

struct LaunchConfig : FeatureConfig {
    int click = 1;
    std::vector<std::string> loopKeys = {"1","3","5","2","4","6"};
    int delay1 = 200;
    int delay2 = 80;
    int releaseDelay = 80;
    int randRange = 30;
    int pressEBeforeDelay = 60;
    int pressEHoldMs = 60;
    int pressEAfterDelay = 60;
    bool pressE = false;
};

struct ThrowConfig : FeatureConfig {
    int delay1 = 40;
    int delay2 = 40;
    int delay3 = 40;
    int delay4 = 40;
    int randRange = 15;
    int delayBeforeClick = 25;
};

struct MountConfig : FeatureConfig {
    int order = 1;                  // 1=滚轮先下后上, 2=滚轮先上后下
    std::string slotKey = "1";      // 同乘位按键
    int delay1 = 150;               // Ctrl+滚轮后延时
    int delay2 = 150;               // slotKey后延时
    int delay3 = 150;               // R键后延时
    int ctrlBeforeDelay = 100;      // 按下Ctrl后等待
    int wheelAfterDelay = 100;      // 滚轮后等待
    int ctrlAfterDelay = 100;       // 松开Ctrl后等待
    int slotKeyHoldMs = 50;         // slotKey按住时间
    int rKeyHoldMs = 50;            // R键按住时间
    int endDelay = 100;             // 结束前按1的延时
    int randRange = 50;
};

struct RecallConfig : FeatureConfig {
    int mode = 1;
    std::string key = "k";
    std::string endKey = "Esc";
    std::vector<std::string> loopKeys = {"1","2","3","4","5","6"};
    int delay1 = 0;
    int delay2 = 50;
    int delay3 = 500;
    int delay4 = 50;
    int delay5 = 50;
    int delay6 = 50;
    int delay7 = 300;
    int delay8 = 300;
    int randRange = 10;
};

struct AutoCaptureConfig : FeatureConfig {
    std::string spiritModel = "Wolf.aism";
    int resolution = 0;  // 0=1920x1080, 1=2560x1440, 2=1600x900
    float fightConfThreshold = 0.56f;
    float fightNmsThreshold = 0.30f;
    float spiritConfThreshold = 0.50f;
    float spiritNmsThreshold = 0.52f;
    float searchConfThreshold = 0.53f;
    float searchNmsThreshold = 0.51f;
    int searchOffset = 150;
    // 1k基准坐标，运行时按分辨率缩放
    int fightClick1X = 918, fightClick1Y = 540;
    int fightClick2X = 1104, fightClick2Y = 900;
    int alignThresholdX = 24, alignThresholdY = 30;
    int nearHeightThreshold = 54;
    int maxAlignIter = 15;
    int maxApproachIter = 5;
    int maxSearchIter = 4;
    int walkDuration = 1000;
    int moveDuration = 20;  // 平滑移动耗时ms
    // 屏蔽区域(1k基准，相对窗口检测区域原点)
    int blockX1 = 700, blockY1 = 710;
    int blockX2 = 900, blockY2 = 890;
};

struct AutoClearBoxConfig : FeatureConfig {
    int resolution = 0;  // 0=1920x1080, 1=2560x1440, 2=1600x900
    int clickX1 = 918, clickY1 = 540;  // 异色点击1(1k基准)
    int clickX2 = 1104, clickY2 = 900;  // 异色点击2(1k基准)

    int alignThreshold = 30;
    int maxAlignIter = 15;
    int maxCruiseIter = 4;
    int maxExecCount = 10;
    int maxWalkCount = 4;
    int walkDuration = 3000;
    int cruiseOffset = 80;
    int moveDuration = 20;
    int skillSlot = 3;    // 技能位 1-4
    int spiritSlot = 1;   // 精灵位 1-6
    bool juNeng = false;  // 聚能开关
    int skillWaitMs = 12000;   // 技能后等待 (ms)
    int captureWaitMs = 15000; // 捕捉后等待 (ms)
    int alignRecoverIter = 5;    // 对准丢失后继续沿原方向移动的次数 (0=禁用恢复)
    int alignRecoverStepMul = 1; // 丢失后步幅倍率 (1=保持原步幅, 2=双倍步幅)
    int rotateAngle = 0;         // 巡航旋转角度(鼠标单位), 0=自动按屏幕宽度算
    bool useGpu = true;          // 优先使用GPU推理(onnxruntime_gpu.dll), 失败自动降级CPU
    int nearHeightThreshold = 54; // 精灵框高度达到此值认为已靠近(1k基准)
    int maxApproachIter = 5;      // 靠近最大迭代次数
};

struct AutoRunMapConfig : FeatureConfig {
    // === 基础路径 (统一在 navigate/ 目录下) ===
    std::string basePath = "navigate";
    std::string logicMapPath = "navigate\\rocom_poi_overlay.png";
    std::string displayMapPath = "navigate\\rocom_caiji_overlay.png";
    std::string anchorsPath = "navigate\\sift_anchors.bin";
    std::string routeJsonPath = "navigate\\rocom_caiji_points.json";

    // === LoFTR ===
    std::string loftrModelPath = "navigate\\loftr_model.onnx";
    bool useLoftr = true;
    int loftrLocalWindowSize = 400;

    // 小地图区域 (屏幕坐标, 通过框选获取)
    int minimapX = 1853, minimapY = 292;
    int minimapW = 150, minimapH = 150;

    // SIFT 参数
    int siftNFeatures = 360;
    int mapNFeatures = 120000;
    float matchRatio = 0.86f;
    int minMatchCount = 6;
    float ransacThreshold = 8.0f;
    int localSearchRadius = 400;
    int forceRelocAfterLost = 10;
    float claheLimit = 3.0f;
    int queryMaxEdge = 224;

    // 导航参数
    int waypointReachRadius = 30;
    int moveIntervalMs = 50;
    bool enableMouseRotation = false;
    int mouseRotationSensitivity = 5;

    // 路线参数
    int selectedMarkType = 0;
    bool loopRoute = true;

    // === 小地图自动检测 ===
    bool autoDetectMinimap = true;
    int minimapRadiusMin = 40;
    int minimapRadiusMax = 130;

    // === 箭头朝向 ===
    bool enableArrowHeading = true;
    int arrowCropSize = 40;

    // === 自动采矿 ===
    bool enableMining = false;
    std::string miningModelPath = "";
    float miningConfidence = 0.3f;
    int mineHoldMs = 2000;
    int mineWaitMs = 6000;
    int mineMaxPerRoute = 5;
    float turnScale = 0.65f;
    float turnDecay = 150.0f;
    float turnCap = 120.0f;

    // === 战斗逃跑 ===
    bool enableBattleEscape = true;
    int battleWaitMs = 9000;
    std::string escapePosPath = "navigate\\escape_positions.json";

    // === 卡住恢复 ===
    bool enableStuckRecovery = true;
    int stuckThreshold = 20;

    // === 路径跳过 ===
    bool enableWaypointSkip = true;
    int skipLookahead = 5;
};

struct ScriptVariable {
    std::string name;
    enum Type { Int, String };
    Type type = Int;
    std::string defaultVal;
};

struct ScriptCondition {
    std::string left;
    std::string op = "==";
    std::string right;
    
    std::string combineOp = "";
    std::string joinOp = "";
    std::vector<ScriptCondition> conditions;
    bool not_ = false;
    
    std::string toExpression() const {
        std::string expr = left + " " + op + " " + right;
        if (!conditions.empty()) {
            for (const auto& cond : conditions) {
                std::string subExpr;
                if (!cond.conditions.empty()) {
                    subExpr = "(" + cond.toExpression() + ")";
                } else {
                    subExpr = cond.left + " " + cond.op + " " + cond.right;
                }
                if (cond.not_) subExpr = "NOT(" + subExpr + ")";
                std::string link = cond.joinOp.empty() ? combineOp : cond.joinOp;
                if (!link.empty()) expr += " " + link + " " + subExpr;
            }
        }
        if (not_) expr = "NOT(" + expr + ")";
        return expr;
    }
};

struct ScriptTrigger {
    enum Type { Hotkey, Timer };
    Type type = Hotkey;
    int timerInterval = 1000;
    bool timerRepeat = true;
};

struct DetectRegion {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool exclude = false;
};

struct ScriptAction {
    std::string type;
    std::string key;
    std::string comment;  // 动作注释
    bool enabled = true;  // 是否启用
    int holdMs = 40;
    int delay = 0;
    unsigned long mouseFlags = 0;
    unsigned long mouseData = 0;
    int wheelDelta = 0;
    std::string x;
    std::string y;
    int moveMode = 2;
    int jitterAmplitude = 2;
    int pixelJitter = 10;
    int moveDuration = 50;
    int randDelay = 5;
    std::vector<std::string> comboKeys;

    std::string varName;
    std::string varOp;
    std::string varValue;
    int varMin = 0;
    int varMax = 100;
    std::string varPrompt;

    ScriptCondition condition;

    std::string caseValue;

    std::string targetScript;

    int loopCount = 0;               // loop动作: 循环次数
    int probability = 100;           // 动作触发概率: 0-100, 默认100=必定执行

    std::string dragEndX;            // mouseDrag: 拖拽终点X
    std::string dragEndY;            // mouseDrag: 拖拽终点Y

    std::vector<std::string> scripts; // randomRunScript: 随机脚本名列表
    int syncMode = 0;                // randomRunScript: 0=同步等待, 1=并行
    int noOffset = 0;                // mouseClickAt/mouseMoveTo: 1=跳过坐标偏移和抖动

    std::string text;                // typeText: 要输入的文本

    std::string msgContent;

    int notifyType = 0;         // 提醒类型：0=弹窗提醒，1=QQ提醒
    std::string notifyServer;   // QQ提醒：NapCat API地址
    std::string notifyGroupId;  // QQ提醒：群号
    std::string notifyAtUser;   // QQ提醒：@的QQ号

    std::string templatePath;
    int matchMode = 0;
    float matchThreshold = 0.80f;  // NCC: 匹配分数阈值 0~1
    int searchX = 0;
    int searchY = 0;
    int searchW = 0;
    int searchH = 0;
    std::string matchXVar;
    std::string matchYVar;
    int matchTolerance = 40;

    std::string yoloModel;
    std::string yoloTargetClass;
    float yoloConfThreshold = 0.5f;
    float yoloNmsThreshold = 0.4f;
    int detectAreaMode = 0;          // 0=全屏, 1=窗口, 2=框选, 3=多区域
    std::string windowTitle;         // 进程名 (detectAreaMode==1时使用，如"game.exe")
    int targetStrategy = 0;          // 0=最近, 1=最远, 2=面积最大, 3=面积最小, 4=最高置信度
    std::vector<DetectRegion> regions; // 多区域检测 (detectAreaMode==3时使用)

    std::string audioFile;             // 音频文件名 (scripts/audios/ 下)
    float audioThreshold = 0.60f;      // 音频匹配阈值
    int audioListenMs = 3000;          // 监听时长(ms)
    std::string audioVar;              // 结果变量名

    std::string savePath;              // screenshot: 保存目录（支持$变量）
    std::string filename;              // screenshot: 文件名不含扩展名（支持$变量）
    int captureMode = 0;               // screenshot: 0=游戏窗口, 1=全屏
};

struct ScriptConfig {
    std::string filename;
    std::string displayName;
    Hotkey hotkey;
    enum TriggerMode { Toggle = 0, Hold = 1, Once = 2, LoopCount = 3 };
    TriggerMode triggerMode = Hold;
    int randRange = 0;
    int loopCount = 0;
    bool active = false;
    std::vector<ScriptAction> actions;

    std::string group;
    std::vector<ScriptVariable> variables;
    ScriptTrigger trigger;

    int recordW = 1920;                // 录制时的屏幕宽度
    int recordH = 1080;                // 录制时的屏幕高度
    int coordMode = 0;                 // 坐标模式: 0=全屏, 1=窗口
    std::string coordProcess;          // 窗口模式下的游戏进程名
};

struct AppConfig {
    Hotkey globalToggleHotkey;
    bool globalEnabled = true;
    bool disableSTM32 = false;
    bool autoStart = true;
    bool openDocOnStart = false;
    bool debugMode = false;
    int notifyMode = 1;              // 通知方式: 0=不通知, 1=悬浮窗, 2=气泡通知
    int notifyDuration = 1500;       // 气泡通知留存时间(ms)
    int notifyX = -1;                // 通知位置X (-1=居中)
    int notifyY = -1;                // 通知位置Y (-1=居中)
    bool autoCheckUpdate = false;
    int runningOverlayX = 1600;       // 运行悬浮窗位置 X
    int runningOverlayY = 100;        // 运行悬浮窗位置 Y
    int runningOverlayWidth = 280;    // 运行悬浮窗宽度
    int overlayFontSize = 24;         // 悬浮窗字体大小
    Hotkey overlayLockHotkey;         // 悬浮窗锁定/解锁热键
    LaunchConfig launch;
    ThrowConfig throwCfg;
    MountConfig mount;
    MountConfig mount2;
    RecallConfig recall;
    AutoCaptureConfig autoCapture;
    AutoClearBoxConfig autoClearBox;
    AutoRunMapConfig autoRunMap;
    std::vector<ScriptConfig> scripts;
    std::vector<std::string> groupOrder;
    std::vector<std::string> scriptOrder;
    std::vector<std::string> collapsedGroups;   // 折叠的分组名列表
    int recordOverlayX = -1;
    int recordOverlayY = -1;
};

void LoadConfig(AppConfig& cfg);
void SaveConfig(const AppConfig& cfg);
void EnsureDefaultConfig();
void ResetToDefaultConfig();
std::string GetConfigPath();
std::string GetScriptsPath();
std::vector<std::string> SplitString(const std::string& s, char delim);
void LoadScripts(AppConfig& cfg);
void DebugLog(const std::string& msg);
std::string ReadFileContent(const std::string& path);
std::string ReadFileContentW(const std::wstring& wpath);
void WriteFileContentW(const std::wstring& wpath, const std::string& content);
std::string ParseJsonString(const std::string& json, const std::string& key);
int ParseJsonInt(const std::string& json, const std::string& key, int defVal = 0);
std::vector<ScriptAction> ParseActions(const std::string& json);
void WriteScriptFullJson(const std::string& filename, const std::string& name, const std::string& hotkey, int triggerMode, int randRange, bool active, int loopCount, const std::vector<ScriptAction>& actions, const std::string& group = "", const std::vector<ScriptVariable>& variables = {}, const ScriptTrigger& trigger = ScriptTrigger(), int recordW = 1920, int recordH = 1080, int coordMode = 0, const std::string& coordProcess = "");

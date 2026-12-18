#include <chrono>
#include <algorithm>
#include <thread>
#include "globals.h"
#include <wininet.h>
#include "input_sim.h"
#include "image_match.h"
#include "yolo_detect.h"
#include "audio_detect.h"
#include "features.h"
#include <QImage>
#include <QString>

static HWND FindGameWindow();  // 前向声明

// 宽字符版进程名匹配，支持中文路径下的进程
static bool MatchProcessName(HANDLE hProcess, const std::string& targetName) {
    wchar_t wpname[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    if (!QueryFullProcessImageNameW(hProcess, 0, wpname, &sz)) return false;
    const wchar_t* bn = wcsrchr(wpname, L'\\');
    if (!bn) bn = wpname; else bn++;
    // 目标名转宽字符比较
    int wlen = MultiByteToWideChar(CP_UTF8, 0, targetName.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return false;
    std::wstring wtarget(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, targetName.c_str(), -1, &wtarget[0], wlen);
    return _wcsicmp(bn, wtarget.c_str()) == 0;
}

static bool HttpPostJson(const std::string& url, const std::string& jsonBody, std::string& response) {
    URL_COMPONENTSA uc = {};
    uc.dwStructSize = sizeof(uc);
    char host[256] = {}, path[512] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 512;
    if (!InternetCrackUrlA(url.c_str(), (DWORD)url.length(), 0, &uc)) {
        WriteLog("[HttpPost] InternetCrackUrl failed, url=" + url);
        return false;
    }
    HINTERNET hInternet = InternetOpenA("AisenX", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!hInternet) { WriteLog("[HttpPost] InternetOpen failed"); return false; }

    // 设置超时：连接10秒，读取10秒
    DWORD timeout = 10000;
    InternetSetOptionA(hInternet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hInternet, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));

    HINTERNET hConnect = InternetConnectA(hInternet, host, uc.nPort, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0);
    if (!hConnect) { WriteLog("[HttpPost] InternetConnect failed, host=" + std::string(host)); InternetCloseHandle(hInternet); return false; }
    HINTERNET hRequest = HttpOpenRequestA(hConnect, "POST", path, nullptr, nullptr, nullptr, INTERNET_FLAG_RELOAD, 0);
    if (!hRequest) { WriteLog("[HttpPost] HttpOpenRequest failed"); InternetCloseHandle(hConnect); InternetCloseHandle(hInternet); return false; }

    // NapCat 若启用了访问令牌，请在本机反向代理层配置，不要把令牌写入源码。
    const char* headers = "Content-Type: application/json\r\n";
    BOOL sent = HttpSendRequestA(hRequest, headers, (DWORD)strlen(headers), (LPVOID)jsonBody.c_str(), (DWORD)jsonBody.size());
    if (!sent) {
        DWORD err = GetLastError();
        WriteLog("[HttpPost] HttpSendRequest failed, error=" + std::to_string(err));
        InternetCloseHandle(hRequest); InternetCloseHandle(hConnect); InternetCloseHandle(hInternet); return false;
    }
    char buf[4096] = {};
    DWORD bytesRead = 0;
    while (InternetReadFile(hRequest, buf, sizeof(buf) - 1, &bytesRead) && bytesRead > 0) {
        buf[bytesRead] = '\0';
        response += buf;
    }
    InternetCloseHandle(hRequest);
    InternetCloseHandle(hConnect);
    InternetCloseHandle(hInternet);
    WriteLog("[HttpPost] response=" + response);
    return true;
}

static bool s_MsgBoxBtnHover = false;

static void DrawRoundRect(HDC hdc, int x, int y, int w, int h, int r, HBRUSH brush) {
    HRGN hRgn = CreateRoundRectRgn(x, y, x + w, y + h, r * 2, r * 2);
    FillRgn(hdc, hRgn, brush);
    DeleteObject(hRgn);
}

// 绘制支持 #RRGGBB 颜色 #恢复 默认颜色 的文字
// 语法: #FF0000红色文字#恢复默认
void DrawColorText(HDC hdc, const std::wstring& text, RECT* rc, DWORD flags, COLORREF defaultColor) {
    auto hexVal = [](wchar_t c) -> int {
        if (c >= L'0' && c <= L'9') return c - L'0';
        if (c >= L'A' && c <= L'F') return c - L'A' + 10;
        if (c >= L'a' && c <= L'f') return c - L'a' + 10;
        return -1;
    };
    auto isColorCode = [&](size_t i) -> bool {
        if (text[i] != L'#' || i + 7 >= text.size()) return false;
        for (int j = 1; j <= 6; j++) if (hexVal(text[i+j]) < 0) return false;
        return true;
    };
    // 去除颜色标签，得到纯文本
    std::wstring clean;
    clean.reserve(text.size());
    for (size_t i = 0; i < text.size(); i++) {
        if (isColorCode(i)) { i += 6; }
        else if (text[i] == L'#' && (i + 1 >= text.size() || hexVal(text[i+1]) < 0)) { }
        else { clean += text[i]; }
    }
    // 测量尺寸
    RECT measureRc = *rc;
    DrawTextW(hdc, clean.c_str(), -1, &measureRc, flags | DT_CALCRECT);
    int totalW = measureRc.right - measureRc.left;
    int totalH = measureRc.bottom - measureRc.top;
    int startX = rc->left;
    if (flags & DT_CENTER) startX = rc->left + ((rc->right - rc->left) - totalW) / 2;
    int startY = rc->top;
    if (flags & DT_VCENTER) startY = rc->top + ((rc->bottom - rc->top) - totalH) / 2;
    // 分段绘制
    COLORREF curColor = defaultColor;
    int x = startX;
    size_t segStart = 0;
    auto flushSeg = [&](size_t end) {
        if (end <= segStart) return;
        std::wstring seg = text.substr(segStart, end - segStart);
        SetTextColor(hdc, curColor);
        RECT segRc = {x, startY, x + totalW, startY + totalH};
        DrawTextW(hdc, seg.c_str(), -1, &segRc, flags);
        SIZE sz; GetTextExtentPoint32W(hdc, seg.c_str(), (int)seg.size(), &sz);
        x += sz.cx;
    };
    for (size_t i = 0; i < text.size(); i++) {
        if (isColorCode(i)) {
            flushSeg(i);
            int rv = hexVal(text[i+1]) * 16 + hexVal(text[i+2]);
            int gv = hexVal(text[i+3]) * 16 + hexVal(text[i+4]);
            int bv = hexVal(text[i+5]) * 16 + hexVal(text[i+6]);
            curColor = RGB(rv, gv, bv);
            i += 6; segStart = i + 1;
        } else if (text[i] == L'#' && (i + 1 >= text.size() || hexVal(text[i+1]) < 0)) {
            flushSeg(i);
            curColor = defaultColor;
            segStart = i + 1;
        }
    }
    flushSeg(text.size());
}

static LRESULT CALLBACK TopmostMsgBoxProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCT* cs = (CREATESTRUCT*)lParam;
        std::wstring* pMsg = (std::wstring*)cs->lpCreateParams;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pMsg);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);
        int W = rc.right, H = rc.bottom;

        // 双缓冲
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBM = CreateCompatibleBitmap(hdc, W, H);
        SelectObject(memDC, memBM);

        // 背景
        HBRUSH bgBrush = CreateSolidBrush(RGB(33, 33, 38));
        RECT bgRc = {0, 0, W, H};
        FillRect(memDC, &bgRc, bgBrush);
        DeleteObject(bgBrush);

        SetBkMode(memDC, TRANSPARENT);

        // 标题
        HFONT hTitle = CreateFontW(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
        HFONT hOld = (HFONT)SelectObject(memDC, hTitle);
        SetTextColor(memDC, RGB(220, 225, 235));
        RECT titleRc = {24, 16, W - 24, 52};
        DrawTextW(memDC, L"AisenX", -1, &titleRc, DT_LEFT | DT_VCENTER);
        SelectObject(memDC, hOld);
        DeleteObject(hTitle);

        // 分隔线
        HPEN sepPen = CreatePen(PS_SOLID, 1, RGB(55, 60, 68));
        HPEN oldPen = (HPEN)SelectObject(memDC, sepPen);
        MoveToEx(memDC, 20, 56, nullptr);
        LineTo(memDC, W - 20, 56);
        SelectObject(memDC, oldPen);
        DeleteObject(sepPen);

        // 消息文本（居中 + 颜色代码支持）
        std::wstring* pMsg = (std::wstring*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
        if (pMsg) {
            HFONT hMsg = CreateFontW(24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
            hOld = (HFONT)SelectObject(memDC, hMsg);
            RECT msgRc = {24, 66, W - 24, H - 64};
            DrawColorText(memDC, *pMsg, &msgRc, DT_CENTER | DT_WORDBREAK, RGB(180, 185, 195));
            SelectObject(memDC, hOld);
            DeleteObject(hMsg);
        }

        // 确定按钮（避开圆角裁剪区域）
        int btnW = 140, btnH = 42;
        int btnX = (W - btnW) / 2;
        int btnY = H - btnH - 36;
        HBRUSH btnBrush = CreateSolidBrush(s_MsgBoxBtnHover ? RGB(60, 220, 80) : RGB(46, 180, 64));
        DrawRoundRect(memDC, btnX, btnY, btnW, btnH, 10, btnBrush);
        DeleteObject(btnBrush);

        HFONT hBtn = CreateFontW(18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
        hOld = (HFONT)SelectObject(memDC, hBtn);
        SetTextColor(memDC, RGB(255, 255, 255));
        SIZE btnTxtSize;
        GetTextExtentPoint32W(memDC, L"确定", 2, &btnTxtSize);
        int txtX = btnX + (btnW - btnTxtSize.cx) / 2;
        int txtY = btnY + (btnH - btnTxtSize.cy) / 2;
        RECT btnRc = {txtX, txtY, txtX + btnTxtSize.cx, txtY + btnTxtSize.cy};
        DrawTextW(memDC, L"确定", -1, &btnRc, DT_LEFT | DT_TOP);
        SelectObject(memDC, hOld);
        DeleteObject(hBtn);

        BitBlt(hdc, 0, 0, W, H, memDC, 0, 0, SRCCOPY);
        DeleteObject(memBM);
        DeleteDC(memDC);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int mx = LOWORD(lParam), my = HIWORD(lParam);
        RECT rc; GetClientRect(hWnd, &rc);
        int btnW = 140, btnH = 42;
        int btnX = (rc.right - btnW) / 2;
        int btnY = rc.bottom - btnH - 36;
        if (mx >= btnX && mx <= btnX + btnW && my >= btnY && my <= btnY + btnH) {
            DestroyWindow(hWnd);
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        int mx = LOWORD(lParam), my = HIWORD(lParam);
        RECT rc; GetClientRect(hWnd, &rc);
        int btnW = 140, btnH = 42;
        int btnX = (rc.right - btnW) / 2;
        int btnY = rc.bottom - btnH - 36;
        bool hover = (mx >= btnX && mx <= btnX + btnW && my >= btnY && my <= btnY + btnH);
        if (hover != s_MsgBoxBtnHover) {
            s_MsgBoxBtnHover = hover;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void ShowTopmostMsgBox(const std::wstring& msg) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TopmostMsgBoxProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = L"AisenXMsgBox";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassExW(&wc);
        registered = true;
    }

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int w = 560, h = 300;
    int x = (screenW - w) / 2, y = (screenH - h) / 2;

    HWND hMsgBox = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
        L"AisenXMsgBox", L"AisenX",
        WS_POPUP,
        x, y, w, h, nullptr, nullptr, GetModuleHandle(nullptr), (LPVOID)&msg);

    if (!hMsgBox) return;

    SetLayeredWindowAttributes(hMsgBox, 0, 245, LWA_ALPHA);
    SetWindowPos(hMsgBox, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(hMsgBox);
    BringWindowToTop(hMsgBox);
    ShowWindow(hMsgBox, SW_SHOW);
    UpdateWindow(hMsgBox);

    MSG m;
    while (GetMessage(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
}

static std::map<std::string, int> g_ScriptIntVars;
static std::map<std::string, std::string> g_ScriptStrVars;

static int ParseExpression(const std::string& expr, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars, size_t& pos);

static int ParseFunction(const std::string& funcName, const std::string& args, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars) {
    if (funcName == "max") {
        size_t p = 0;
        int a = ParseExpression(args, intVars, strVars, p);
        while (p < args.size() && (args[p] == ',' || args[p] == ' ')) p++;
        int b = ParseExpression(args, intVars, strVars, p);
        return std::max(a, b);
    } else if (funcName == "min") {
        size_t p = 0;
        int a = ParseExpression(args, intVars, strVars, p);
        while (p < args.size() && (args[p] == ',' || args[p] == ' ')) p++;
        int b = ParseExpression(args, intVars, strVars, p);
        return std::min(a, b);
    } else if (funcName == "abs") {
        size_t p = 0;
        return std::abs(ParseExpression(args, intVars, strVars, p));
    } else if (funcName == "clamp") {
        size_t p = 0;
        int val = ParseExpression(args, intVars, strVars, p);
        while (p < args.size() && (args[p] == ',' || args[p] == ' ')) p++;
        int minVal = ParseExpression(args, intVars, strVars, p);
        while (p < args.size() && (args[p] == ',' || args[p] == ' ')) p++;
        int maxVal = ParseExpression(args, intVars, strVars, p);
        return std::max(minVal, std::min(maxVal, val));
    }
    return 0;
}

static int ParsePrimary(const std::string& expr, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars, size_t& pos) {
    while (pos < expr.size() && expr[pos] == ' ') pos++;
    if (pos >= expr.size()) return 0;
    
    if (expr[pos] == '(') {
        pos++;
        int val = ParseExpression(expr, intVars, strVars, pos);
        if (pos < expr.size() && expr[pos] == ')') pos++;
        return val;
    }
    
    if (isdigit(expr[pos]) || (expr[pos] == '-' && pos + 1 < expr.size() && isdigit(expr[pos + 1]))) {
        size_t start = pos;
        if (expr[pos] == '-') pos++;
        while (pos < expr.size() && isdigit(expr[pos])) pos++;
        if (pos < expr.size() && expr[pos] == '.') {
            pos++;
            while (pos < expr.size() && isdigit(expr[pos])) pos++;
        }
        return std::stoi(expr.substr(start, pos - start));
    }
    
    if (expr[pos] == '$') {
        pos++;
        size_t varStart = pos;
        while (pos < expr.size() && (isalnum(expr[pos]) || expr[pos] == '_')) pos++;
        std::string varName = expr.substr(varStart, pos - varStart);
        
        auto it = intVars.find(varName);
        if (it != intVars.end()) return it->second;
        if (varName == "mouseX") { POINT pt; GetCursorPos(&pt); return pt.x; }
        if (varName == "mouseY") { POINT pt; GetCursorPos(&pt); return pt.y; }
        if (varName == "screenW") return GetSystemMetrics(SM_CXSCREEN);
        if (varName == "screenH") return GetSystemMetrics(SM_CYSCREEN);
        if (varName == "random") return rand() % 32768;
        return 0;
    }
    
    if (isalpha(expr[pos])) {
        size_t funcStart = pos;
        while (pos < expr.size() && isalpha(expr[pos])) pos++;
        std::string funcName = expr.substr(funcStart, pos - funcStart);
        
        if (pos < expr.size() && expr[pos] == '(') {
            pos++;
            size_t argStart = pos;
            int parenDepth = 1;
            while (pos < expr.size() && parenDepth > 0) {
                if (expr[pos] == '(') parenDepth++;
                else if (expr[pos] == ')') parenDepth--;
                if (parenDepth > 0) pos++;
            }
            std::string args = expr.substr(argStart, pos - argStart);
            if (pos < expr.size() && expr[pos] == ')') pos++;
            return ParseFunction(funcName, args, intVars, strVars);
        }
    }
    
    return 0;
}

static int ParseTerm(const std::string& expr, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars, size_t& pos) {
    int result = ParsePrimary(expr, intVars, strVars, pos);
    while (pos < expr.size()) {
        while (pos < expr.size() && expr[pos] == ' ') pos++;
        if (pos >= expr.size()) break;
        
        if (expr[pos] == '*') {
            pos++;
            result *= ParsePrimary(expr, intVars, strVars, pos);
        } else if (expr[pos] == '/') {
            pos++;
            int divisor = ParsePrimary(expr, intVars, strVars, pos);
            result = (divisor != 0) ? result / divisor : 0;
        } else if (expr[pos] == '%') {
            pos++;
            int divisor = ParsePrimary(expr, intVars, strVars, pos);
            result = (divisor != 0) ? result % divisor : 0;
        } else {
            break;
        }
    }
    return result;
}

static int ParseExpression(const std::string& expr, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars, size_t& pos) {
    int result = ParseTerm(expr, intVars, strVars, pos);
    while (pos < expr.size()) {
        while (pos < expr.size() && expr[pos] == ' ') pos++;
        if (pos >= expr.size()) break;
        
        if (expr[pos] == '+') {
            pos++;
            result += ParseTerm(expr, intVars, strVars, pos);
        } else if (expr[pos] == '-') {
            pos++;
            result -= ParseTerm(expr, intVars, strVars, pos);
        } else {
            break;
        }
    }
    return result;
}

static int ResolveIntVal(const std::string& val, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars) {
    if (val.empty()) return 0;
    
    size_t pos = 0;
    int result = ParseExpression(val, intVars, strVars, pos);
    
    if (g_Config.debugMode && !val.empty()) {
        WriteLog("ResolveIntVal: " + val + " = " + std::to_string(result));
    }
    
    return result;
}

static std::string ResolveStrVal(const std::string& val, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars) {
    if (val.size() > 0 && val[0] == '$') {
        std::string varName = val.substr(1);
        auto it = strVars.find(varName);
        if (it != strVars.end()) return it->second;
        auto iti = intVars.find(varName);
        if (iti != intVars.end()) return std::to_string(iti->second);
        if (varName == "mouseX") { POINT pt; GetCursorPos(&pt); return std::to_string(pt.x); }
        if (varName == "mouseY") { POINT pt; GetCursorPos(&pt); return std::to_string(pt.y); }
        if (varName == "screenW") return std::to_string(GetSystemMetrics(SM_CXSCREEN));
        if (varName == "screenH") return std::to_string(GetSystemMetrics(SM_CYSCREEN));
        return "";
    }
    return val;
}

static bool EvalSingleCondition(const ScriptCondition& cond, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars) {
    int lv, rv;
    std::string left, right;

    // 解析左值
    if (!cond.left.empty() && cond.left[0] == '$') {
        left = cond.left;
        lv = ResolveIntVal(left, intVars, strVars);
    } else {
        // 尝试解析为数字
        try {
            lv = std::stoi(cond.left);
        } catch (...) {
            // 不是数字，当作变量名
            left = "$" + cond.left;
            lv = ResolveIntVal(left, intVars, strVars);
        }
    }

    // 解析右值
    if (!cond.right.empty() && cond.right[0] == '$') {
        right = cond.right;
        rv = ResolveIntVal(right, intVars, strVars);
    } else {
        try {
            rv = std::stoi(cond.right);
        } catch (...) {
            right = "$" + cond.right;
            rv = ResolveIntVal(right, intVars, strVars);
        }
    }
    
    bool result = false;
    if (cond.op == "==") result = (lv == rv);
    else if (cond.op == "!=") result = (lv != rv);
    else if (cond.op == ">")  result = (lv > rv);
    else if (cond.op == "<")  result = (lv < rv);
    else if (cond.op == ">=") result = (lv >= rv);
    else if (cond.op == "<=") result = (lv <= rv);
    else {
        std::string ls = ResolveStrVal(left, intVars, strVars);
        std::string rs = ResolveStrVal(right, intVars, strVars);
        if (cond.op == "eq") result = (ls == rs);
        else if (cond.op == "ne") result = (ls != rs);
        else if (cond.op == "contains") result = (ls.find(rs) != std::string::npos);
        else result = false;
    }
    if (cond.not_) result = !result;
    return result;
}

static bool EvalCondition(const ScriptCondition& cond, const std::map<std::string, int>& intVars, const std::map<std::string, std::string>& strVars) {
    if (g_Config.debugMode) {
        WriteLog("EvalCondition: 条件=" + cond.toExpression());
    }
    
    bool result = false;
    
    if (!cond.left.empty()) {
        result = EvalSingleCondition(cond, intVars, strVars);
    }
    
    if (!cond.conditions.empty()) {
        bool first = cond.left.empty();
        for (const auto& subCond : cond.conditions) {
            bool subResult = EvalCondition(subCond, intVars, strVars);
            std::string link = subCond.joinOp.empty() ? cond.combineOp : subCond.joinOp;
            if (first) {
                result = subResult;
                first = false;
            } else if (link == "AND") {
                result = result && subResult;
            } else if (link == "OR") {
                result = result || subResult;
            }
        }
    }
    
    if (cond.not_) result = !result;
    
    if (g_Config.debugMode) {
        WriteLog("EvalCondition: 结果=" + std::string(result ? "true" : "false"));
    }
    
    return result;
}

static std::map<int, int> BuildJumpTable(const std::vector<ScriptAction>& actions) {
    std::map<int, int> table;
    std::vector<int> ifStack;
    std::vector<int> whileStack;
    std::vector<int> loopStack;
    std::vector<int> switchStack;
    std::vector<std::vector<int>> switchCasesStack;

    for (int i = 0; i < (int)actions.size(); i++) {
        const auto& act = actions[i];
        if (act.type == "if") {
            ifStack.push_back(i);
        } else if (act.type == "else") {
            if (!ifStack.empty()) {
                int ifIdx = ifStack.back();
                table[ifIdx] = i;
                ifStack.pop_back();
                ifStack.push_back(i);
            }
        } else if (act.type == "endif") {
            if (!ifStack.empty()) {
                int prevIdx = ifStack.back();
                table[prevIdx] = i;
                ifStack.pop_back();
            }
        } else if (act.type == "while") {
            whileStack.push_back(i);
        } else if (act.type == "endwhile") {
            if (!whileStack.empty()) {
                int whileIdx = whileStack.back();
                table[i] = whileIdx;
                table[whileIdx] = i;
                whileStack.pop_back();
            }
        } else if (act.type == "loop") {
            loopStack.push_back(i);
        } else if (act.type == "endloop") {
            if (!loopStack.empty()) {
                int loopIdx = loopStack.back();
                table[i] = loopIdx;
                table[loopIdx] = i;
                loopStack.pop_back();
            }
        } else if (act.type == "switch") {
            switchStack.push_back(i);
            switchCasesStack.push_back({});
        } else if (act.type == "switchCase" || act.type == "switchDefault") {
            if (!switchCasesStack.empty()) {
                switchCasesStack.back().push_back(i);
            }
        } else if (act.type == "endswitch") {
            if (!switchStack.empty()) {
                int switchIdx = switchStack.back();
                table[switchIdx] = i;
                for (int caseIdx : switchCasesStack.back()) {
                    table[caseIdx] = i;
                }
                switchStack.pop_back();
                switchCasesStack.pop_back();
            }
        } else if (act.type == "break") {
            if (!whileStack.empty()) {
                table[i] = whileStack.back();
            } else if (!loopStack.empty()) {
                table[i] = loopStack.back();
            }
        } else if (act.type == "continue") {
            if (!whileStack.empty()) {
                table[i] = whileStack.back();
            } else if (!loopStack.empty()) {
                table[i] = loopStack.back();
            }
        }
    }
    return table;
}

INT_PTR CALLBACK InputBoxDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_INITDIALOG: {
        InputBoxData* data = (InputBoxData*)lParam;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, lParam);
        SetWindowTextW(hDlg, L"\x53D8\x91CF\x8F93\x5165");
        SetWindowTextW(GetDlgItem(hDlg, 1001), data->prompt);
        SetWindowTextW(GetDlgItem(hDlg, 1002), data->buffer);
        SetWindowTextW(GetDlgItem(hDlg, IDOK), L"\x786E\x5B9A");
        SetWindowTextW(GetDlgItem(hDlg, IDCANCEL), L"\x53D6\x6D88");
        SendMessageW(GetDlgItem(hDlg, 1002), EM_SETSEL, 0, -1);
        RECT rc;
        GetWindowRect(hDlg, &rc);
        int dlgW = rc.right - rc.left;
        int dlgH = rc.bottom - rc.top;
        int scrW = GetSystemMetrics(SM_CXSCREEN);
        int scrH = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(hDlg, HWND_TOPMOST, (scrW - dlgW) / 2, (scrH - dlgH) / 2, 0, 0, SWP_NOSIZE);
        // 强制置顶：附加到前台线程后设置前台
        DWORD fgTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD myTid = GetCurrentThreadId();
        if (fgTid != myTid) AttachThreadInput(myTid, fgTid, TRUE);
        SetForegroundWindow(hDlg);
        BringWindowToTop(hDlg);
        if (fgTid != myTid) AttachThreadInput(myTid, fgTid, FALSE);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            InputBoxData* data = (InputBoxData*)GetWindowLongPtrW(hDlg, GWLP_USERDATA);
            if (data) GetWindowTextW(GetDlgItem(hDlg, 1002), data->buffer, data->bufSize);
            EndDialog(hDlg, TRUE);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(hDlg, FALSE);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void ExecuteScriptActions(const std::vector<ScriptAction>& actions, int randRange, const std::string& scriptKey, bool runOnce, int loopCount, const std::vector<ScriptVariable>* variables, int recordW, int recordH, int coordMode, const std::string& coordProcess) {
    srand((unsigned)time(NULL) ^ (unsigned)GetTickCount());
    struct RunningGuard {
        const std::string& key;
        ~RunningGuard() { g_ScriptIsRunning[key] = false; g_CurrentScriptKey.clear(); }
    } runningGuard{scriptKey};

    if (!(GetKeyState(VK_NUMLOCK) & 1)) {
        SendKeyName("NumLock", true);
        Sleep(20);
        SendKeyName("NumLock", false);
        Sleep(50);
    }
    std::vector<std::string> heldKeys;
    unsigned long heldMouseFlags = 0;
    unsigned long heldMouseData = 0;

    auto releaseAll = [&]() {
        for (const auto& k : heldKeys) {
            SendKeyName(k, false);
        }
        heldKeys.clear();
        if (heldMouseFlags) {
            unsigned long upFlags = 0;
            if (heldMouseFlags & MOUSEEVENTF_LEFTDOWN) upFlags |= MOUSEEVENTF_LEFTUP;
            if (heldMouseFlags & MOUSEEVENTF_RIGHTDOWN) upFlags |= MOUSEEVENTF_RIGHTUP;
            if (heldMouseFlags & MOUSEEVENTF_MIDDLEDOWN) upFlags |= MOUSEEVENTF_MIDDLEUP;
            if (heldMouseFlags & MOUSEEVENTF_XDOWN) upFlags |= MOUSEEVENTF_XUP;
            if (upFlags) SendMouse(upFlags, heldMouseData);
            heldMouseFlags = 0;
            heldMouseData = 0;
        }
    };

    // 坐标缩放：根据录制分辨率和当前游戏窗口/屏幕分辨率，将坐标映射到实际位置
    int coordOffX = 0, coordOffY = 0, coordBaseW = 0, coordBaseH = 0;
    bool coordScaled = (recordW > 0 && recordH > 0);
    if (coordScaled) {
        if (coordMode == 1 && !coordProcess.empty()) {
            // 窗口模式：通过进程名查找游戏窗口，多个同名窗口时优先前台窗口
            std::string targetProc = coordProcess;
            struct FindCoordCtx { std::string proc; std::vector<HWND> results; };
            FindCoordCtx fctx = { targetProc, {} };
            EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                auto* c = (FindCoordCtx*)lp;
                if (!IsWindowVisible(hwnd)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                if (hp) {
                    if (MatchProcessName(hp, c->proc)) {
                        c->results.push_back(hwnd);
                    }
                    CloseHandle(hp);
                }
                return TRUE;
            }, (LPARAM)&fctx);
            HWND hGame = nullptr;
            if (fctx.results.size() == 1) {
                hGame = fctx.results[0];
            } else if (fctx.results.size() > 1) {
                // 多个同名窗口，优先前台窗口
                HWND hFg = GetForegroundWindow();
                for (auto h : fctx.results) {
                    if (h == hFg) { hGame = h; break; }
                }
                if (!hGame) hGame = fctx.results[0];
            }
            if (hGame) {
                RECT rc;
                GetClientRect(hGame, &rc);
                POINT pt = {0, 0};
                ClientToScreen(hGame, &pt);
                coordOffX = pt.x;
                coordOffY = pt.y;
                coordBaseW = rc.right - rc.left;
                coordBaseH = rc.bottom - rc.top;
            } else {
                // 窗口未找到，降级为全屏
                coordBaseW = GetSystemMetrics(SM_CXSCREEN);
                coordBaseH = GetSystemMetrics(SM_CYSCREEN);
            }
        } else {
            // 全屏模式
            coordBaseW = GetSystemMetrics(SM_CXSCREEN);
            coordBaseH = GetSystemMetrics(SM_CYSCREEN);
        }
    }
    auto scaleCoordX = [&](int rawX) -> int {
        if (!coordScaled || coordBaseW == 0) return rawX;
        if (coordBaseW == recordW) return rawX + coordOffX;  // 不缩放，但仍加窗口偏移
        return rawX * coordBaseW / recordW + coordOffX;
    };
    auto scaleCoordY = [&](int rawY) -> int {
        if (!coordScaled || coordBaseH == 0) return rawY;
        if (coordBaseH == recordH) return rawY + coordOffY;
        return rawY * coordBaseH / recordH + coordOffY;
    };
    auto scaleW = [&](int rawW) -> int {
        if (!coordScaled || coordBaseW == 0 || coordBaseW == recordW) return rawW;
        return rawW * coordBaseW / recordW;
    };
    auto scaleH = [&](int rawH) -> int {
        if (!coordScaled || coordBaseH == 0 || coordBaseH == recordH) return rawH;
        return rawH * coordBaseH / recordH;
    };
    // 屏幕坐标 → 基准分辨率坐标（供mouseMoveTo/mouseClickAt的scaleCoordX/Y使用）
    auto toBaseX = [&](int screenX) -> int {
        if (!coordScaled || coordBaseW == 0) return screenX;
        if (coordBaseW == recordW) return screenX - coordOffX;
        return (screenX - coordOffX) * recordW / coordBaseW;
    };
    auto toBaseY = [&](int screenY) -> int {
        if (!coordScaled || coordBaseH == 0) return screenY;
        if (coordBaseH == recordH) return screenY - coordOffY;
        return (screenY - coordOffY) * recordH / coordBaseH;
    };
    // 圆形随机偏移（防检测）
    auto applyJitter = [&](int& px, int& py, int amplitude) {
        if (amplitude <= 0) return;
        double angle = (rand() / (double)RAND_MAX) * 6.283185307;
        double dist = sqrt(rand() / (double)RAND_MAX) * amplitude;
        px += (int)(cos(angle) * dist);
        py += (int)(sin(angle) * dist);
    };

    std::map<std::string, int> intVars;
    std::map<std::string, std::string> strVars;
    if (variables) {
        for (const auto& v : *variables) {
            if (v.type == ScriptVariable::Int) {
                try { intVars[v.name] = std::stoi(v.defaultVal); } catch (...) { intVars[v.name] = 0; }
            } else {
                strVars[v.name] = v.defaultVal;
            }
        }
    }
    g_ScriptIntVars = intVars;
    g_ScriptStrVars = strVars;

    // 内置变量：时间戳、脚本名、截图序号
    {
        time_t now = time(nullptr);
        struct tm* t = localtime(&now);
        char tsBuf[32];
        strftime(tsBuf, sizeof(tsBuf), "%Y%m%d_%H%M%S", t);
        strVars["timestamp"] = tsBuf;
        strVars["scriptName"] = scriptKey;
        intVars["screenshotNum"] = 0;
    }

    auto jumpTable = BuildJumpTable(actions);

    auto resolveX = [&](int rawVal, const std::string& varRef) -> int {
        if (!varRef.empty() && varRef[0] == '$') return ResolveIntVal(varRef, intVars, strVars);
        return rawVal;
    };

    int completedLoops = 0;
    int loopIndex = 0;
    int pc = 0;
    std::vector<int> whileStack;
    struct LoopState { int pc; int target; int current; };
    std::vector<LoopState> loopStack;
    g_CurrentScriptKey = scriptKey;

    while (g_ScriptShouldRun[scriptKey].load()) {
        if (pc >= (int)actions.size()) {
            completedLoops++;
            if (runOnce) break;
            if (loopCount > 0 && completedLoops >= loopCount) break;
            pc = 0;
            loopIndex = completedLoops;
            intVars["loopIndex"] = loopIndex;
            continue;
        }

        const auto& act = actions[pc];
        bool advance = true;

        // 跳过禁用的动作
        if (!act.enabled) {
            pc++;
            continue;
        }

        // 概率触发判断
        if (act.probability >= 0 && act.probability < 100) {
            if ((rand() % 100) >= act.probability) {
                ShowDebugNotify("概率跳过: " + act.type + " (概率" + std::to_string(act.probability) + "%)");
                pc++;
                continue;
            }
        }

        if (act.type == "if") {
            ShowDebugNotify("if条件: " + act.condition.left + " " + act.condition.op + " " + act.condition.right);
            auto itImg1 = intVars.find("img1");
            auto itPosX = intVars.find("posX");
            auto itPosY = intVars.find("posY");
            if (itImg1 != intVars.end()) ShowDebugNotify("  img1=" + std::to_string(itImg1->second));
            if (itPosX != intVars.end()) ShowDebugNotify("  posX=" + std::to_string(itPosX->second));
            if (itPosY != intVars.end()) ShowDebugNotify("  posY=" + std::to_string(itPosY->second));
            if (!EvalCondition(act.condition, intVars, strVars)) {
                ShowDebugNotify("  条件不满足，跳过if块");
                auto it = jumpTable.find(pc);
                if (it != jumpTable.end()) {
                    pc = it->second + 1;
                    advance = false;
                }
            } else {
                ShowDebugNotify("  条件满足，执行if块");
            }
        } else if (act.type == "else") {
            auto it = jumpTable.find(pc);
            if (it != jumpTable.end()) {
                pc = it->second + 1;
                advance = false;
            }
        } else if (act.type == "endif") {
        } else if (act.type == "while") {
            if (!EvalCondition(act.condition, intVars, strVars)) {
                auto it = jumpTable.find(pc);
                if (it != jumpTable.end()) {
                    pc = it->second + 1;
                    advance = false;
                }
            } else {
                whileStack.push_back(pc);
            }
        } else if (act.type == "endwhile") {
            if (!whileStack.empty()) {
                pc = whileStack.back();
                whileStack.pop_back();
                advance = false;
            }
        } else if (act.type == "break") {
            if (!whileStack.empty()) {
                int whilePc = whileStack.back();
                whileStack.pop_back();
                auto it = jumpTable.find(whilePc);
                if (it != jumpTable.end()) {
                    pc = it->second + 1;
                    advance = false;
                }
            } else if (!loopStack.empty()) {
                int loopPc = loopStack.back().pc;
                loopStack.pop_back();
                auto it = jumpTable.find(loopPc);
                if (it != jumpTable.end()) {
                    pc = it->second + 1;
                    advance = false;
                }
            }
        } else if (act.type == "continue") {
            if (!whileStack.empty()) {
                pc = whileStack.back();
                whileStack.pop_back();
                advance = false;
            } else if (!loopStack.empty()) {
                pc = loopStack.back().pc;
                advance = false;
            }
        } else if (act.type == "loop") {
            int lc = act.loopCount;
            if (lc > 0) {
                loopStack.push_back({pc, lc, 0});
                ShowDebugNotify("循环开始: " + std::to_string(lc) + "次 层级=" + std::to_string(loopStack.size()));
            } else {
                auto it = jumpTable.find(pc);
                if (it != jumpTable.end()) { pc = it->second + 1; advance = false; }
                ShowDebugNotify("循环跳过: 次数为0");
            }
        } else if (act.type == "endloop") {
            if (!loopStack.empty()) {
                auto& top = loopStack.back();
                top.current++;
                if (top.current < top.target) {
                    pc = top.pc;
                    advance = false;
                    ShowDebugNotify("循环迭代: " + std::to_string(top.current) + "/" + std::to_string(top.target) + " 层级=" + std::to_string(loopStack.size()));
                } else {
                    ShowDebugNotify("循环结束: 共" + std::to_string(top.target) + "次 层级=" + std::to_string(loopStack.size()));
                    loopStack.pop_back();
                }
            }
        } else if (act.type == "switch") {
            std::string val = ResolveStrVal("$" + act.varName, intVars, strVars);
            if (val.empty()) val = ResolveStrVal(act.varName, intVars, strVars);
            int targetPc = -1;
            int defaultPc = -1;
            auto endIt = jumpTable.find(pc);
            int endswitchPc = (endIt != jumpTable.end()) ? endIt->second : pc;
            for (int k = pc + 1; k <= endswitchPc; k++) {
                if (k >= (int)actions.size()) break;
                if (actions[k].type == "switchCase") {
                    if (actions[k].caseValue == val) { targetPc = k + 1; break; }
                } else if (actions[k].type == "switchDefault") {
                    defaultPc = k + 1;
                } else if (actions[k].type == "endswitch") {
                    break;
                }
            }
            if (targetPc >= 0) { pc = targetPc; advance = false; }
            else if (defaultPc >= 0) { pc = defaultPc; advance = false; }
            else { pc = endswitchPc + 1; advance = false; }
        } else if (act.type == "switchCase" || act.type == "switchDefault") {
            auto it = jumpTable.find(pc);
            if (it != jumpTable.end()) {
                pc = it->second + 1;
                advance = false;
            }
        } else if (act.type == "endswitch") {
        } else if (act.type == "varSet") {
            if (!act.varName.empty()) {
                auto iti = intVars.find(act.varName);
                auto its = strVars.find(act.varName);
                if (iti != intVars.end() || (its == strVars.end())) {
                    intVars[act.varName] = ResolveIntVal(act.varValue, intVars, strVars);
                } else {
                    strVars[act.varName] = ResolveStrVal(act.varValue, intVars, strVars);
                }
                ShowDebugNotify("变量设置: " + act.varName + " = " + act.varValue);
            }
        } else if (act.type == "varCalc") {
            if (!act.varName.empty()) {
                int cur = ResolveIntVal("$" + act.varName, intVars, strVars);
                int val = ResolveIntVal(act.varValue, intVars, strVars);
                if (act.varOp == "+") intVars[act.varName] = cur + val;
                else if (act.varOp == "-") intVars[act.varName] = cur - val;
                else if (act.varOp == "*") intVars[act.varName] = cur * val;
                else if (act.varOp == "/") intVars[act.varName] = (val != 0) ? cur / val : 0;
                else if (act.varOp == "%") intVars[act.varName] = (val != 0) ? cur % val : 0;
                else if (act.varOp == "=") intVars[act.varName] = val;
                ShowDebugNotify("变量运算: " + act.varName + " " + act.varOp + " " + act.varValue + " = " + std::to_string(intVars[act.varName]));
            }
        } else if (act.type == "varInc") {
            if (!act.varName.empty()) {
                int step = ResolveIntVal(act.varValue, intVars, strVars);
                if (step == 0) step = 1;
                intVars[act.varName] = ResolveIntVal("$" + act.varName, intVars, strVars) + step;
                ShowDebugNotify("变量自增: " + act.varName + " += " + std::to_string(step) + " = " + std::to_string(intVars[act.varName]));
            }
        } else if (act.type == "varDec") {
            if (!act.varName.empty()) {
                int step = ResolveIntVal(act.varValue, intVars, strVars);
                if (step == 0) step = 1;
                intVars[act.varName] = ResolveIntVal("$" + act.varName, intVars, strVars) - step;
                ShowDebugNotify("变量自减: " + act.varName + " -= " + std::to_string(step) + " = " + std::to_string(intVars[act.varName]));
            }
        } else if (act.type == "varRandom") {
            if (!act.varName.empty()) {
                int lo = ResolveIntVal(std::to_string(act.varMin), intVars, strVars);
                int hi = ResolveIntVal(std::to_string(act.varMax), intVars, strVars);
                if (lo > hi) std::swap(lo, hi);
                intVars[act.varName] = lo + (rand() % (hi - lo + 1));
                ShowDebugNotify("变量随机: " + act.varName + " = " + std::to_string(intVars[act.varName]) + " [" + std::to_string(lo) + "," + std::to_string(hi) + "]");
            }
        } else if (act.type == "varInput") {
            if (!act.varName.empty()) {
                std::string prompt = act.varPrompt.empty() ? ("输入变量 " + act.varName + " 的值") : act.varPrompt;
                int wLen = MultiByteToWideChar(CP_UTF8, 0, prompt.c_str(), -1, nullptr, 0);
                std::wstring wPrompt(wLen > 0 ? wLen - 1 : 0, L'\0');
                if (wLen > 0) MultiByteToWideChar(CP_UTF8, 0, prompt.c_str(), -1, &wPrompt[0], wLen);
                std::wstring wDefault;
                auto iti2 = intVars.find(act.varName);
                if (iti2 != intVars.end()) wDefault = std::to_wstring(iti2->second);
                else { auto its2 = strVars.find(act.varName); if (its2 != strVars.end()) wDefault = std::wstring(its2->second.begin(), its2->second.end()); }
                WCHAR buf[256] = {};
                wcsncpy(buf, wDefault.c_str(), 255);
                InputBoxData ibData = { wPrompt.c_str(), buf, 256 };
                bool ok = false;
                if (true) {
                    ok = (bool)DialogBoxParamW(GetModuleHandle(nullptr), L"INPUTBOX", nullptr, InputBoxDialogProc, (LPARAM)&ibData);
                }
                if (ok) {
                    int vLen = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
                    std::string val(vLen > 0 ? vLen - 1 : 0, '\0');
                    if (vLen > 0) WideCharToMultiByte(CP_UTF8, 0, buf, -1, &val[0], vLen, nullptr, nullptr);
                    // 始终存入 intVars（数值），兼容 while/if 条件的 $varName 解析
                    try { intVars[act.varName] = std::stoi(val); } catch (...) { intVars[act.varName] = 0; }
                    WriteLog("varInput: " + act.varName + " = " + std::to_string(intVars[act.varName]) + " (输入: \"" + val + "\")");
                } else {
                    WriteLog("varInput: " + act.varName + " 用户取消输入, 停止脚本");
                    g_ScriptShouldRun[scriptKey] = false;
                    ShowDebugNotify("输入已取消，脚本停止");
                }
                ShowDebugNotify("变量输入: " + act.varName + " prompt=" + prompt);
            }
        } else if (act.type == "clipboard") {
            if (act.varOp == "copy") {
                // 读取剪贴板内容到变量
                if (OpenClipboard(NULL)) {
                    HANDLE h = GetClipboardData(CF_UNICODETEXT);
                    if (h) {
                        wchar_t* p = (wchar_t*)GlobalLock(h);
                        if (p) {
                            int len = WideCharToMultiByte(CP_UTF8, 0, p, -1, NULL, 0, NULL, NULL);
                            if (len > 1) {
                                std::string utf8(len - 1, '\0');
                                WideCharToMultiByte(CP_UTF8, 0, p, -1, &utf8[0], len, NULL, NULL);
                                strVars[act.varName] = utf8;
                                intVars.erase(act.varName);
                            }
                            GlobalUnlock(h);
                        }
                    }
                    CloseClipboard();
                    ShowDebugNotify("剪贴板读取 → $" + act.varName + " = \"" + strVars[act.varName] + "\"");
                } else {
                    ShowDebugNotify("剪贴板读取失败: 无法打开剪贴板");
                }
            } else if (act.varOp == "paste") {
                // 写入文本到剪贴板
                std::string text = ResolveStrVal(act.varValue, intVars, strVars);
                if (text.empty()) text = act.varValue;
                if (OpenClipboard(NULL)) {
                    EmptyClipboard();
                    int wlen = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, NULL, 0);
                    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, wlen * sizeof(wchar_t));
                    if (hMem) {
                        wchar_t* p = (wchar_t*)GlobalLock(hMem);
                        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, p, wlen);
                        GlobalUnlock(hMem);
                        SetClipboardData(CF_UNICODETEXT, hMem);
                    }
                    CloseClipboard();
                    ShowDebugNotify("剪贴板写入: \"" + text + "\"");
                } else {
                    ShowDebugNotify("剪贴板写入失败: 无法打开剪贴板");
                }
            }
        } else if (act.type == "varImage") {
            if (!act.templatePath.empty() && !act.varName.empty()) {
                std::string fullPath = GetTemplatesPath() + act.templatePath;
                ShowDebugNotify("识别模板: " + act.templatePath);
                ShowDebugNotify("完整路径: " + fullPath);
                ImageData tmpl = LoadPNG(fullPath);
                ShowDebugNotify("模板尺寸: " + std::to_string(tmpl.width) + "x" + std::to_string(tmpl.height));
                if (tmpl.width > 0 && tmpl.height > 0) {
                    int sx = 0, sy = 0, sw = 0, sh = 0;
                    if (act.detectAreaMode == 1 && !act.windowTitle.empty()) {
                        std::string targetProc = act.windowTitle;
                        HWND hGame = nullptr;
                        struct FindCtx { std::string proc; HWND result; };
                        FindCtx ctx = { targetProc, nullptr };
                        EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                            auto* c = (FindCtx*)lp;
                            if (!IsWindowVisible(hwnd)) return TRUE;
                            DWORD pid = 0;
                            GetWindowThreadProcessId(hwnd, &pid);
                            HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                            if (hp) {
                                if (MatchProcessName(hp, c->proc)) {
                                    c->result = hwnd;
                                    CloseHandle(hp);
                                    return FALSE;
                                }
                                CloseHandle(hp);
                            }
                            return TRUE;
                        }, (LPARAM)&ctx);
                        hGame = ctx.result;
                        if (hGame) {
                            RECT rc;
                            GetClientRect(hGame, &rc);
                            POINT pt = {0, 0};
                            ClientToScreen(hGame, &pt);
                            sx = pt.x;
                            sy = pt.y;
                            sw = rc.right - rc.left;
                            sh = rc.bottom - rc.top;
                            intVars["winX"] = sx;
                            intVars["winY"] = sy;
                            intVars["winW"] = sw;
                            intVars["winH"] = sh;
                        } else {
                            sw = GetSystemMetrics(SM_CXSCREEN);
                            sh = GetSystemMetrics(SM_CYSCREEN);
                            intVars["winX"] = 0;
                            intVars["winY"] = 0;
                            intVars["winW"] = sw;
                            intVars["winH"] = sh;
                        }
                    } else if (act.detectAreaMode == 2 && act.searchW > 0 && act.searchH > 0) {
                        sx = scaleCoordX(act.searchX);
                        sy = scaleCoordY(act.searchY);
                        sw = scaleW(act.searchW);
                        sh = scaleH(act.searchH);
                        intVars["winX"] = sx;
                        intVars["winY"] = sy;
                        intVars["winW"] = sw;
                        intVars["winH"] = sh;
                    } else if (act.detectAreaMode == 3 && !act.regions.empty()) {
                        intVars[act.varName] = 0;
                        sw = GetSystemMetrics(SM_CXSCREEN);
                        sh = GetSystemMetrics(SM_CYSCREEN);
                        intVars["winX"] = 0; intVars["winY"] = 0;
                        intVars["winW"] = sw; intVars["winH"] = sh;
                        // 收集所有非排除区域的匹配结果
                        struct ImgMatch { int cx, cy; int w, h; int score; };
                        std::vector<ImgMatch> allMatches;
                        for (auto& r : act.regions) {
                            if (r.exclude || r.w <= 0 || r.h <= 0) continue;
                            int rx = scaleCoordX(r.x), ry = scaleCoordY(r.y);
                            int rw = scaleW(r.w), rh = scaleH(r.h);
                            ImageData screen = CaptureScreen(rx, ry, rw, rh);
                            MatchResult result;
                            if (act.matchMode == 1) {
                                int minCount = (act.matchThreshold > 1.0f) ? (int)act.matchThreshold : 10;
                                result = MatchORB(screen, tmpl, minCount, 0, 0, screen.width, screen.height);
                            } else {
                                result = MatchTemplate(screen, tmpl, act.matchThreshold, 0, 0, screen.width, screen.height);
                            }
                            if (result.found) {
                                allMatches.push_back({result.x + rx, result.y + ry, result.w, result.h, (int)result.score});
                            }
                        }
                        // 用排除区域过滤：移除中心点落在排除区域内的匹配
                        for (auto& excl : act.regions) {
                            if (!excl.exclude || excl.w <= 0 || excl.h <= 0) continue;
                            int exLeft = scaleCoordX(excl.x), exTop = scaleCoordY(excl.y);
                            int exRight = exLeft + scaleW(excl.w), exBottom = exTop + scaleH(excl.h);
                            for (size_t i = 0; i < allMatches.size(); ) {
                                auto& m = allMatches[i];
                                if (m.cx >= exLeft && m.cx <= exRight && m.cy >= exTop && m.cy <= exBottom)
                                    allMatches.erase(allMatches.begin() + i);
                                else i++;
                            }
                        }
                        // 取第一个有效匹配作为结果
                        if (!allMatches.empty()) {
                            auto& m = allMatches[0];
                            intVars[act.varName] = 1;
                            int bx = toBaseX(m.cx), by = toBaseY(m.cy);
                            intVars[act.varName + "_found"] = 1;
                            intVars[act.varName + "_x"] = bx;
                            intVars[act.varName + "_y"] = by;
                            intVars[act.varName + "_w"] = m.w;
                            intVars[act.varName + "_h"] = m.h;
                            intVars[act.varName + "_score"] = m.score;
                            if (!act.matchXVar.empty()) intVars[act.matchXVar] = bx;
                            if (!act.matchYVar.empty()) intVars[act.matchYVar] = by;
                        }
                    } else {
                        sw = GetSystemMetrics(SM_CXSCREEN);
                        sh = GetSystemMetrics(SM_CYSCREEN);
                        intVars["winX"] = 0;
                        intVars["winY"] = 0;
                        intVars["winW"] = sw;
                        intVars["winH"] = sh;
                    }
                    if (act.detectAreaMode != 3) {
                        ImageData screen = CaptureScreen(sx, sy, sw, sh);
                        MatchResult result;
                        if (act.matchMode == 1) {
                            int minCount = (act.matchThreshold > 1.0f) ? (int)act.matchThreshold : 10;
                            result = MatchORB(screen, tmpl, minCount, 0, 0, screen.width, screen.height);
                        } else {
                            result = MatchTemplate(screen, tmpl, act.matchThreshold, 0, 0, screen.width, screen.height);
                        }
                        intVars[act.varName] = result.found ? 1 : 0;
                        if (result.found) {
                            int centerX = result.x + sx;
                            int centerY = result.y + sy;
                            int bx = toBaseX(centerX), by = toBaseY(centerY);
                            intVars[act.varName + "_found"] = 1;
                            intVars[act.varName + "_x"] = bx;
                            intVars[act.varName + "_y"] = by;
                            intVars[act.varName + "_w"] = result.w;
                            intVars[act.varName + "_h"] = result.h;
                            intVars[act.varName + "_score"] = (int)result.score;
                            if (!act.matchXVar.empty()) intVars[act.matchXVar] = bx;
                            if (!act.matchYVar.empty()) intVars[act.matchYVar] = by;
                        } else {
                            intVars[act.varName + "_found"] = 0;
                        }
                    }
                } else {
                    intVars[act.varName] = 0;
                    ShowDebugNotify("â\x9C\x97模板加载失败");
                }
            } else {
                ShowDebugNotify("â\x9C\x97模板路径或变量名为空");
            }
        } else if (act.type == "setDetectArea") {
            int sx = 0, sy = 0, sw = 0, sh = 0;
            if (act.detectAreaMode == 1 && !act.windowTitle.empty()) {
                std::string targetProc = act.windowTitle;
                HWND hGame = nullptr;
                struct FindCtx { std::string proc; HWND result; };
                FindCtx ctx = { targetProc, nullptr };
                EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                    auto* c = (FindCtx*)lp;
                    if (!IsWindowVisible(hwnd)) return TRUE;
                    DWORD pid = 0;
                    GetWindowThreadProcessId(hwnd, &pid);
                    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                    if (hp) {
                        if (MatchProcessName(hp, c->proc)) {
                            c->result = hwnd;
                            CloseHandle(hp);
                            return FALSE;
                        }
                        CloseHandle(hp);
                    }
                    return TRUE;
                }, (LPARAM)&ctx);
                hGame = ctx.result;
                if (hGame) {
                    RECT rc;
                    GetClientRect(hGame, &rc);
                    POINT pt = {0, 0};
                    ClientToScreen(hGame, &pt);
                    sx = pt.x; sy = pt.y;
                    sw = rc.right - rc.left;
                    sh = rc.bottom - rc.top;
                } else {
                    sw = GetSystemMetrics(SM_CXSCREEN);
                    sh = GetSystemMetrics(SM_CYSCREEN);
                }
            } else if (act.detectAreaMode == 2 && act.searchW > 0 && act.searchH > 0) {
                sx = scaleCoordX(act.searchX); sy = scaleCoordY(act.searchY);
                sw = scaleW(act.searchW); sh = scaleH(act.searchH);
            } else if (act.detectAreaMode == 3 && !act.regions.empty()) {
                int minX = INT_MAX, minY = INT_MAX, maxX = 0, maxY = 0;
                bool hasRegion = false;
                for (auto& r : act.regions) {
                    if (r.exclude || r.w <= 0 || r.h <= 0) continue;
                    int rx = scaleCoordX(r.x), ry = scaleCoordY(r.y);
                    int rright = rx + scaleW(r.w), rbottom = ry + scaleH(r.h);
                    if (rx < minX) minX = rx;
                    if (ry < minY) minY = ry;
                    if (rright > maxX) maxX = rright;
                    if (rbottom > maxY) maxY = rbottom;
                    hasRegion = true;
                }
                if (hasRegion) {
                    sx = minX; sy = minY;
                    sw = maxX - minX; sh = maxY - minY;
                } else {
                    sw = GetSystemMetrics(SM_CXSCREEN);
                    sh = GetSystemMetrics(SM_CYSCREEN);
                }
            } else {
                sw = GetSystemMetrics(SM_CXSCREEN);
                sh = GetSystemMetrics(SM_CYSCREEN);
            }
            std::string prefix = act.varName.empty() ? "area" : act.varName;
            intVars[prefix + "X"] = sx;
            intVars[prefix + "Y"] = sy;
            intVars[prefix + "W"] = sw;
            intVars[prefix + "H"] = sh;
            ShowDebugNotify("设置检测区域: " + prefix + "(" + std::to_string(sx) + "," + std::to_string(sy) + ") " + std::to_string(sw) + "x" + std::to_string(sh));
        } else if (act.type == "yoloDetect") {
            if (!act.yoloModel.empty()) {
                std::string dir = GetModelsDir();
                std::string modelPath = dir + act.yoloModel;
                std::string classesPath = dir + act.yoloModel;
                size_t dot = classesPath.rfind(".onnx");
                if (dot != std::string::npos) classesPath = classesPath.substr(0, dot) + ".txt";
                else {
                    dot = classesPath.rfind(".aism");
                    if (dot != std::string::npos) classesPath = classesPath.substr(0, dot) + ".txt";
                }
                if (!YoloIsLoaded() || YoloGetLoadedModelPath() != modelPath) {
                    YoloLoadModel(modelPath, classesPath);
                }
            }
            if (!YoloIsLoaded()) {
                ShowDebugNotify("YOLO: 模型未加载");
                continue;
            }

            int sx = 0, sy = 0, sw = 0, sh = 0;

            if (act.detectAreaMode == 1 && !act.windowTitle.empty()) {
                std::string targetProc = act.windowTitle;
                HWND hGame = nullptr;
                struct FindCtx { std::string proc; HWND result; };
                FindCtx ctx = { targetProc, nullptr };
                EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                    auto* c = (FindCtx*)lp;
                    if (!IsWindowVisible(hwnd)) return TRUE;
                    DWORD pid = 0;
                    GetWindowThreadProcessId(hwnd, &pid);
                    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                    if (hp) {
                        if (MatchProcessName(hp, c->proc)) {
                            c->result = hwnd;
                            CloseHandle(hp);
                            return FALSE;
                        }
                        CloseHandle(hp);
                    }
                    return TRUE;
                }, (LPARAM)&ctx);
                hGame = ctx.result;
                if (hGame) {
                    RECT rc;
                    GetClientRect(hGame, &rc);
                    POINT pt = {0, 0};
                    ClientToScreen(hGame, &pt);
                    sx = pt.x;
                    sy = pt.y;
                    sw = rc.right - rc.left;
                    sh = rc.bottom - rc.top;
                    intVars["winX"] = sx;
                    intVars["winY"] = sy;
                    intVars["winW"] = sw;
                    intVars["winH"] = sh;
                } else {
                    sw = GetSystemMetrics(SM_CXSCREEN);
                    sh = GetSystemMetrics(SM_CYSCREEN);
                    intVars["winX"] = 0;
                    intVars["winY"] = 0;
                    intVars["winW"] = sw;
                    intVars["winH"] = sh;
                }
            } else if (act.detectAreaMode == 2 && act.searchW > 0 && act.searchH > 0) {
                sx = scaleCoordX(act.searchX);
                sy = scaleCoordY(act.searchY);
                sw = scaleW(act.searchW);
                sh = scaleH(act.searchH);
                intVars["winX"] = sx;
                intVars["winY"] = sy;
                intVars["winW"] = sw;
                intVars["winH"] = sh;
            } else if (act.detectAreaMode == 3 && !act.regions.empty()) {
                sw = GetSystemMetrics(SM_CXSCREEN);
                sh = GetSystemMetrics(SM_CYSCREEN);
                intVars["winX"] = 0; intVars["winY"] = 0;
                intVars["winW"] = sw; intVars["winH"] = sh;

                std::vector<YoloBox> allResults;
                int globalSx = 0, globalSy = 0;
                for (auto& r : act.regions) {
                    if (r.exclude || r.w <= 0 || r.h <= 0) continue;
                    int rx = scaleCoordX(r.x), ry = scaleCoordY(r.y);
                    int rw = scaleW(r.w), rh = scaleH(r.h);
                    ImageData subScreen = CaptureScreen(rx, ry, rw, rh);
                    if (subScreen.width <= 0) continue;
                    auto regionResults = YoloDetect(subScreen.pixels.data(), subScreen.width, subScreen.height,
                                                    act.yoloConfThreshold, act.yoloNmsThreshold);
                    for (auto& box : regionResults) {
                        box.centerX += rx;
                        box.centerY += ry;
                        box.x += rx;
                        box.y += ry;
                    }
                    allResults.insert(allResults.end(), regionResults.begin(), regionResults.end());
                    if (globalSx == 0 && globalSy == 0) {
                        globalSx = rx; globalSy = ry;
                    }
                }
                for (auto& excl : act.regions) {
                    if (!excl.exclude || excl.w <= 0 || excl.h <= 0) continue;
                    int exLeft = scaleCoordX(excl.x), exTop = scaleCoordY(excl.y);
                    int exRight = exLeft + scaleW(excl.w), exBottom = exTop + scaleH(excl.h);
                    for (size_t i = 0; i < allResults.size(); ) {
                        auto& box = allResults[i];
                        if (box.centerX >= exLeft && box.centerX <= exRight &&
                            box.centerY >= exTop && box.centerY <= exBottom) {
                            allResults.erase(allResults.begin() + i);
                        } else {
                            i++;
                        }
                    }
                }
                bool foundTarget = false;
                for (size_t i = 0; i < allResults.size(); i++) {
                    const auto& r = allResults[i];
                    bool match = act.yoloTargetClass.empty() || (r.className == act.yoloTargetClass);
                    if (match && !foundTarget) {
                        foundTarget = true;
                        if (!act.varName.empty()) {
                            intVars[act.varName + "_found"] = 1;
                            intVars[act.varName + "_x"] = toBaseX(r.centerX);
                            intVars[act.varName + "_y"] = toBaseY(r.centerY);
                            intVars[act.varName + "_w"] = r.w;
                            intVars[act.varName + "_h"] = r.h;
                            intVars[act.varName + "_conf"] = (int)(r.confidence * 100);
                            intVars[act.varName + "_count"] = (int)allResults.size();
                            intVars["screenW"] = sw;
                            intVars["screenH"] = sh;
                        }
                    }
                }
                if (foundTarget && !act.varName.empty()) {
                    int cx = sw / 2, cy = sh / 2;
                    int selX = 0, selY = 0, selW = 0, selH = 0, selIdx = 0;
                    float bestScore = (act.targetStrategy == 1) ? -FLT_MAX : FLT_MAX;
                    for (size_t i = 0; i < allResults.size(); i++) {
                        const auto& r = allResults[i];
                        int px = r.centerX, py = r.centerY;
                        bool use = false;
                        float score = 0;
                        switch (act.targetStrategy) {
                            case 0: score = (float)((px-cx)*(px-cx)+(py-cy)*(py-cy)); use = score < bestScore; break;
                            case 1: score = (float)((px-cx)*(px-cx)+(py-cy)*(py-cy)); use = score > bestScore; break;
                            case 2: score = (float)(r.w * r.h); use = score > bestScore; break;
                            case 3: score = (float)(r.w * r.h); use = score < bestScore; break;
                            case 4: score = r.confidence; use = score > bestScore; break;
                        }
                        if (use) { bestScore = score; selX = px; selY = py; selW = r.w; selH = r.h; selIdx = (int)i; }
                    }
                    intVars[act.varName + "_near_x"] = toBaseX(selX);
                    intVars[act.varName + "_near_y"] = toBaseY(selY);
                    intVars[act.varName + "_near_w"] = selW;
                    intVars[act.varName + "_near_h"] = selH;
                    intVars[act.varName + "_near_idx"] = selIdx;
                }
                if (!foundTarget && !act.varName.empty()) {
                    intVars[act.varName + "_found"] = 0;
                    intVars[act.varName + "_count"] = 0;
                }
                ShowDebugNotify("YOLO多区域检测: " + act.yoloModel + " found=" + std::to_string(foundTarget ? 1 : 0) + " count=" + std::to_string(allResults.size()));
            } else {
                sw = GetSystemMetrics(SM_CXSCREEN);
                sh = GetSystemMetrics(SM_CYSCREEN);
                intVars["winX"] = 0;
                intVars["winY"] = 0;
                intVars["winW"] = sw;
                intVars["winH"] = sh;
            }

            if (act.detectAreaMode != 3) {
            ImageData screen = CaptureScreen(sx, sy, sw, sh);
            if (screen.width > 0 && screen.height > 0) {
                auto results = YoloDetect(screen.pixels.data(), screen.width, screen.height,
                                          act.yoloConfThreshold, act.yoloNmsThreshold);

                bool foundTarget = false;
                for (size_t ri = 0; ri < results.size(); ri++) {
                    const auto& r = results[ri];
                    bool match = act.yoloTargetClass.empty() || (r.className == act.yoloTargetClass);
                    if (match && !foundTarget) {
                        foundTarget = true;
                        if (!act.varName.empty()) {
                            intVars[act.varName + "_found"] = 1;
                            intVars[act.varName + "_x"] = toBaseX(r.centerX + sx);
                            intVars[act.varName + "_y"] = toBaseY(r.centerY + sy);
                            intVars[act.varName + "_w"] = r.w;
                            intVars[act.varName + "_h"] = r.h;
                            intVars[act.varName + "_conf"] = (int)(r.confidence * 100);
                            intVars[act.varName + "_count"] = (int)results.size();
                            intVars["screenW"] = screen.width;
                            intVars["screenH"] = screen.height;
                        }
                    }
                }
                if (foundTarget && !act.varName.empty()) {
                    int cx = sx + screen.width / 2;
                    int cy = sy + screen.height / 2;
                    int selX = 0, selY = 0, selW = 0, selH = 0, selIdx = 0;
                    float bestScore = (act.targetStrategy == 1) ? -FLT_MAX : FLT_MAX;
                    for (size_t ri = 0; ri < results.size(); ri++) {
                        const auto& r = results[ri];
                        int px = r.centerX + sx;
                        int py = r.centerY + sy;
                        bool use = false;
                        float score = 0;
                        switch (act.targetStrategy) {
                            case 0:
                                score = (float)((px - cx) * (px - cx) + (py - cy) * (py - cy));
                                use = score < bestScore; break;
                            case 1:
                                score = (float)((px - cx) * (px - cx) + (py - cy) * (py - cy));
                                use = score > bestScore; break;
                            case 2:
                                score = (float)(r.w * r.h);
                                use = score > bestScore; break;
                            case 3:
                                score = (float)(r.w * r.h);
                                use = score < bestScore; break;
                            case 4:
                                score = r.confidence;
                                use = score > bestScore; break;
                        }
                        if (use) {
                            bestScore = score;
                            selX = px; selY = py;
                            selW = r.w; selH = r.h;
                            selIdx = (int)ri;
                        }
                    }
                    intVars[act.varName + "_near_x"] = toBaseX(selX);
                    intVars[act.varName + "_near_y"] = toBaseY(selY);
                    intVars[act.varName + "_near_w"] = selW;
                    intVars[act.varName + "_near_h"] = selH;
                    intVars[act.varName + "_near_idx"] = selIdx;
                }
                if (!foundTarget && !act.varName.empty()) {
                    intVars[act.varName + "_found"] = 0;
                    intVars[act.varName + "_count"] = 0;
                }
                ShowDebugNotify("YOLO检测: " + act.yoloModel + " found=" + std::to_string(foundTarget ? 1 : 0) + " count=" + std::to_string(results.size()));
            }
            }
        } else if (act.type == "audioDetect") {
            std::string audioFile = act.audioFile;
            if (!audioFile.empty()) {
                std::string audioPath = GetScriptsPath() + "audios\\" + audioFile;
                AudioSpectrum tmpl;
                if (LoadAudioSpectrum(audioPath, tmpl)) {
                    bool detected = DetectSystemAudio(tmpl, act.audioThreshold, act.audioListenMs);
                    if (!act.audioVar.empty()) {
                        intVars[act.audioVar] = detected ? 1 : 0;
                        intVars[act.audioVar + "_found"] = detected ? 1 : 0;
                        g_ScriptIntVars = intVars;
                    }
                    ShowDebugNotify("音频识别: " + audioFile + " 结果=" + std::to_string(detected ? 1 : 0));
                } else {
                    if (!act.audioVar.empty()) {
                        intVars[act.audioVar] = 0;
                        intVars[act.audioVar + "_found"] = 0;
                        g_ScriptIntVars = intVars;
                    }
                    ShowDebugNotify("音频识别: 加载失败 " + audioFile);
                }
            }
        } else if (act.type == "screenshot") {
            // 解析保存路径（支持 $变量）
            std::string savePath = act.savePath.empty() ? "output" : ResolveStrVal(act.savePath, intVars, strVars);
            // 如果 savePath 不以 $ 开头但包含 $，逐段解析
            if (savePath.find('$') != std::string::npos) {
                std::string resolved;
                for (size_t si = 0; si < savePath.size(); si++) {
                    if (savePath[si] == '$' && si + 1 < savePath.size() && (isalpha(savePath[si+1]) || savePath[si+1] == '_')) {
                        size_t vs = si + 1, ve = vs;
                        while (ve < savePath.size() && (isalnum(savePath[ve]) || savePath[ve] == '_')) ve++;
                        std::string vn = savePath.substr(vs, ve - vs);
                        auto iti = intVars.find(vn);
                        if (iti != intVars.end()) resolved += std::to_string(iti->second);
                        else { auto its = strVars.find(vn); if (its != strVars.end()) resolved += its->second; else resolved += "$" + vn; }
                        si = ve - 1;
                    } else { resolved += savePath[si]; }
                }
                savePath = resolved;
            }
            // 解析文件名
            std::string fname;
            if (!act.filename.empty()) {
                fname = ResolveStrVal(act.filename, intVars, strVars);
                if (fname.find('$') != std::string::npos) {
                    std::string resolved;
                    for (size_t si = 0; si < fname.size(); si++) {
                        if (fname[si] == '$' && si + 1 < fname.size() && (isalpha(fname[si+1]) || fname[si+1] == '_')) {
                            size_t vs = si + 1, ve = vs;
                            while (ve < fname.size() && (isalnum(fname[ve]) || fname[ve] == '_')) ve++;
                            std::string vn = fname.substr(vs, ve - vs);
                            auto iti = intVars.find(vn);
                            if (iti != intVars.end()) resolved += std::to_string(iti->second);
                            else { auto its = strVars.find(vn); if (its != strVars.end()) resolved += its->second; else resolved += "$" + vn; }
                            si = ve - 1;
                        } else { resolved += fname[si]; }
                    }
                    fname = resolved;
                }
            } else {
                // 默认自动序号
                int sNum = intVars["screenshotNum"];
                fname = std::to_string(sNum + 1);
                intVars["screenshotNum"] = sNum + 1;
            }
            // 截屏
            int capX = 0, capY = 0, capW = 0, capH = 0;
            if (act.captureMode == 1) {
                capW = GetSystemMetrics(SM_CXSCREEN);
                capH = GetSystemMetrics(SM_CYSCREEN);
            } else {
                // 截游戏窗口
                HWND hGame = FindGameWindow();
                if (hGame) {
                    RECT rc; GetClientRect(hGame, &rc);
                    POINT pt = {0, 0}; ClientToScreen(hGame, &pt);
                    capX = pt.x; capY = pt.y;
                    capW = rc.right - rc.left; capH = rc.bottom - rc.top;
                }
                if (capW <= 0 || capH <= 0) {
                    capW = GetSystemMetrics(SM_CXSCREEN);
                    capH = GetSystemMetrics(SM_CYSCREEN);
                }
            }
            ImageData screen = CaptureScreen(capX, capY, capW, capH);
            if (screen.width > 0 && screen.height > 0) {
                // 创建目录
                std::wstring wSavePath = QString::fromStdString(savePath).toStdWString();
                // 递归创建目录
                {
                    std::wstring dir;
                    for (size_t i = 0; i < wSavePath.size(); i++) {
                        dir += wSavePath[i];
                        if (wSavePath[i] == L'\\' || wSavePath[i] == L'/' || i == wSavePath.size() - 1) {
                            CreateDirectoryW(dir.c_str(), nullptr);
                        }
                    }
                }
                std::wstring wFile = QString::fromStdString(savePath + "\\" + fname + ".png").toStdWString();
                // RGBA → QImage → PNG
                QImage img(screen.pixels.data(), screen.width, screen.height, screen.width * 4, QImage::Format_RGBA8888);
                if (img.save(QString::fromStdWString(wFile), "PNG")) {
                    WriteLog("[截图] 保存成功: " + savePath + "\\" + fname + ".png");
                    ShowDebugNotify("截图: " + savePath + "/" + fname + ".png");
                } else {
                    WriteLog("[截图] 保存失败: " + savePath + "\\" + fname + ".png");
                    ShowDebugNotify("截图保存失败");
                }
            } else {
                WriteLog("[截图] 截屏失败");
                ShowDebugNotify("截图: 截屏失败");
            }
        } else if (act.type == "runScript") {
            if (!act.targetScript.empty()) {
                for (const auto& sc : g_Config.scripts) {
                    if (sc.filename == act.targetScript || sc.displayName == act.targetScript) {
                        HandleScriptTrigger(sc);
                        break;
                    }
                }
                ShowDebugNotify("运行脚本: " + act.targetScript);
            }
        } else if (act.type == "stopScript") {
            std::string target = act.targetScript;
            bool selfStop = (target.empty() || target == "_self_");
            if (selfStop) {
                if (!g_CurrentScriptKey.empty()) {
                    g_ScriptShouldRun[g_CurrentScriptKey] = false;
                    ShowDebugNotify("停止脚本: _self_");
                }
            } else {
                for (const auto& sc : g_Config.scripts) {
                    if (sc.filename == target || sc.displayName == target) {
                        g_ScriptShouldRun[sc.filename] = false;
                        break;
                    }
                }
                ShowDebugNotify("停止脚本: " + target);
            }
        } else if (act.type == "randomRunScript") {
            if (!act.scripts.empty()) {
                int idx = rand() % (int)act.scripts.size();
                const std::string& target = act.scripts[idx];
                bool found = false;
                ScriptConfig loadedSc;
                bool loadedFromFile = false;

                // 先在已加载的脚本列表中查找
                for (const auto& sc : g_Config.scripts) {
                    if (sc.filename == target || sc.displayName == target) {
                        found = true;
                        loadedSc = sc;
                        break;
                    }
                }

                // 如果没找到，尝试从文件系统加载
                if (!found) {
                    std::string scriptsDir = GetScriptsPath();
                    std::string targetPath = target;
                    // 统一路径分隔符为反斜杠
                    for (auto& c : targetPath) { if (c == '/') c = '\\'; }
                    std::string fullPath = scriptsDir + targetPath;

                    // 转换为宽字符路径，支持中文
                    int wlen = MultiByteToWideChar(CP_UTF8, 0, fullPath.c_str(), -1, nullptr, 0);
                    std::wstring wFullPath(wlen > 0 ? wlen - 1 : 0, L'\0');
                    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, fullPath.c_str(), -1, &wFullPath[0], wlen);

                    std::string content;
                    FILE* f = _wfopen(wFullPath.c_str(), L"rb");
                    if (f) {
                        fseek(f, 0, SEEK_END);
                        long fsize = ftell(f);
                        fseek(f, 0, SEEK_SET);
                        if (fsize > 0) {
                            content.resize(fsize);
                            fread(&content[0], 1, fsize, f);
                        }
                        fclose(f);
                    }
                    if (!content.empty()) {
                        loadedSc.filename = target;
                        loadedSc.displayName = ParseJsonString(content, "name");
                        if (loadedSc.displayName.empty()) loadedSc.displayName = target;
                        std::string jsonHotkey = ParseJsonString(content, "hotkey");
                        if (!jsonHotkey.empty()) loadedSc.hotkey = ParseHotkey(jsonHotkey);
                        loadedSc.triggerMode = (ScriptConfig::TriggerMode)ParseJsonInt(content, "triggerMode", 0);
                        loadedSc.randRange = ParseJsonInt(content, "randRange", 0);
                        loadedSc.active = ParseJsonInt(content, "active", 1) != 0;
                        loadedSc.loopCount = ParseJsonInt(content, "loopCount", 0);
                        loadedSc.group = ParseJsonString(content, "group");
                        loadedSc.actions = ParseActions(content);
                        loadedSc.recordW = ParseJsonInt(content, "recordW", 1920);
                        loadedSc.recordH = ParseJsonInt(content, "recordH", 1080);
                        loadedSc.coordMode = ParseJsonInt(content, "coordMode", 0);
                        loadedSc.coordProcess = ParseJsonString(content, "coordProcess");
                        loadedFromFile = true;
                        found = true;
                        ShowDebugNotify("随机脚本[文件加载]: " + target);
                    }
                }

                if (found) {
                    if (act.syncMode == 0) {
                        // 同步等待：在当前线程内执行子脚本
                        std::string savedKey = g_CurrentScriptKey;
                        std::string subKey = scriptKey + "__sub__" + loadedSc.filename;
                        g_ScriptShouldRun[subKey] = true;
                        g_ScriptIsRunning[subKey] = true;
                        ShowDebugNotify("随机脚本[同步]: " + target + " 层级=" + std::to_string(loopStack.size()));
                        ExecuteScriptActions(loadedSc.actions, loadedSc.randRange, subKey, true, 0,
                            &loadedSc.variables, loadedSc.recordW, loadedSc.recordH, loadedSc.coordMode, loadedSc.coordProcess);
                        g_ScriptShouldRun.erase(subKey);
                        g_ScriptIsRunning.erase(subKey);
                        g_CurrentScriptKey = savedKey;
                    } else {
                        // 并行：开新线程执行
                        HandleScriptTrigger(loadedSc);
                        ShowDebugNotify("随机脚本[并行]: " + target);
                    }
                } else {
                    ShowDebugNotify("随机脚本: 未找到 \"" + target + "\"");
                }
            }
        } else if (act.type == "notify") {
            // 防刷屏：5秒内相同内容不重复发送
            static std::map<std::string, DWORD> s_lastNotifyTime;
            std::string notifyKey = std::to_string(act.notifyType) + ":" + act.msgContent;
            DWORD now = GetTickCount();
            auto it = s_lastNotifyTime.find(notifyKey);
            if (it != s_lastNotifyTime.end() && (now - it->second) < 5000) {
                ShowDebugNotify("提醒: 防刷屏，5秒内重复消息已忽略");
            } else {
                s_lastNotifyTime[notifyKey] = now;

                if (act.notifyType == 1) {
                    // QQ提醒
                    std::string server = act.notifyServer;
                    std::string groupId = act.notifyGroupId;
                    std::string atUser = act.notifyAtUser;
                    std::string msg = act.msgContent.empty() ? "AisenX通知" : act.msgContent;
                    // 替换 $varName 为变量值
                    {
                        std::string resolved;
                        for (size_t si = 0; si < msg.size(); si++) {
                            if (msg[si] == '$' && si + 1 < msg.size() && (isalpha(msg[si+1]) || msg[si+1] == '_')) {
                                size_t vs = si + 1;
                                size_t ve = vs;
                                while (ve < msg.size() && (isalnum(msg[ve]) || msg[ve] == '_')) ve++;
                                std::string varName = msg.substr(vs, ve - vs);
                                auto iti = intVars.find(varName);
                                if (iti != intVars.end()) resolved += std::to_string(iti->second);
                                else { auto its = strVars.find(varName); if (its != strVars.end()) resolved += its->second; else resolved += "$" + varName; }
                                si = ve - 1;
                            } else {
                                resolved += msg[si];
                            }
                        }
                        msg = resolved;
                    }
                    if (server.empty() || groupId.empty()) {
                        WriteLog("[QQ提醒] 服务地址或群号未配置");
                        ShowDebugNotify("QQ提醒: 请在动作设置中填写服务地址和群号");
                    } else {
                        WriteLog("[QQ提醒] server=" + server + " group=" + groupId + " at=" + atUser + " msg=" + msg);
                        std::string body = "{\"group_id\":\"" + groupId + "\",\"message\":[";
                        if (!atUser.empty()) body += "{\"type\":\"at\",\"data\":{\"qq\":\"" + atUser + "\"}},";
                        body += "{\"type\":\"text\",\"data\":{\"text\":\" " + msg + "\"}}]}";
                        WriteLog("[QQ提醒] body=" + body);
                        std::string resp;
                        std::string url = server + "/send_group_msg";
                        if (HttpPostJson(url, body, resp)) {
                            WriteLog("[QQ提醒] 发送成功, resp=" + resp);
                            ShowDebugNotify("QQ提醒: 已发送到群 " + groupId);
                        } else {
                            WriteLog("[QQ提醒] 发送失败, url=" + url);
                            ShowDebugNotify("QQ提醒: 发送失败, 服务器=" + server);
                        }
                    }
                } else {
                    // 弹窗提醒（默认），支持 $变量名 替换
                    std::string msg = act.msgContent.empty() ? "提示" : act.msgContent;
                    // 替换 $varName 为变量值
                    {
                        std::string resolved;
                        for (size_t si = 0; si < msg.size(); si++) {
                            if (msg[si] == '$' && si + 1 < msg.size() && (isalpha(msg[si+1]) || msg[si+1] == '_')) {
                                size_t vs = si + 1;
                                size_t ve = vs;
                                while (ve < msg.size() && (isalnum(msg[ve]) || msg[ve] == '_')) ve++;
                                std::string varName = msg.substr(vs, ve - vs);
                                auto iti = intVars.find(varName);
                                if (iti != intVars.end()) resolved += std::to_string(iti->second);
                                else { auto its = strVars.find(varName); if (its != strVars.end()) resolved += its->second; else resolved += "$" + varName; }
                                si = ve - 1;
                            } else {
                                resolved += msg[si];
                            }
                        }
                        msg = resolved;
                    }
                    int wlen = MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, nullptr, 0);
                    std::wstring wMsg(wlen > 0 ? wlen - 1 : 0, L'\0');
                    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, &wMsg[0], wlen);
                    ShowTopmostMsgBox(wMsg);
                    ShowDebugNotify("弹窗提示: " + msg);
                }
            }
        } else if (act.type == "bringToFront") {
            std::string targetRaw = act.windowTitle;
            if (!targetRaw.empty()) {
                HWND hGame = nullptr;
                // 解析格式: "hwnd:displayText" 或旧格式 "hwnd" / "procName:x,y"
                std::string hwndStr = targetRaw;
                size_t colon = targetRaw.find(':');
                if (colon != std::string::npos) {
                    // 检查冒号前是否是纯数字（HWND格式）
                    std::string prefix = targetRaw.substr(0, colon);
                    bool isHwnd = !prefix.empty();
                    for (char c : prefix) { if (!isdigit((unsigned char)c)) { isHwnd = false; break; } }
                    if (isHwnd) hwndStr = prefix;
                    else hwndStr = ""; // 不是HWND格式，走降级逻辑
                }
                // 优先: 按 HWND 匹配
                if (!hwndStr.empty()) {
                    HWND candidate = (HWND)(uintptr_t)std::stoull(hwndStr);
                    if (candidate && IsWindow(candidate) && IsWindowVisible(candidate)) {
                        hGame = candidate;
                    }
                }
                // 降级: 按进程名匹配（重启后 HWND 失效时）
                if (!hGame) {
                    std::string targetProc;
                    // 新格式 "hwnd:标题 (进程名) [x,y]" → 从括号提取进程名
                    size_t colon = targetRaw.find(':');
                    if (colon != std::string::npos) {
                        std::string display = targetRaw.substr(colon + 1);
                        size_t lp = display.find('(');
                        size_t rp = display.find(')');
                        if (lp != std::string::npos && rp != std::string::npos && rp > lp) {
                            targetProc = display.substr(lp + 1, rp - lp - 1);
                        }
                    }
                    // 兼容旧格式 "procName" 或 "procName:x,y"
                    if (targetProc.empty()) {
                        targetProc = targetRaw;
                        size_t c2 = targetRaw.find(':');
                        if (c2 != std::string::npos) {
                            std::string prefix = targetRaw.substr(0, c2);
                            bool isNum = true;
                            for (char ch : prefix) { if (!isdigit((unsigned char)ch)) { isNum = false; break; } }
                            if (!isNum) targetProc = prefix;
                        }
                    }
                    struct BtfCtx { std::string proc; HWND result; };
                    BtfCtx btf = { targetProc, nullptr };
                    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                        auto* c = (BtfCtx*)lp;
                        if (!IsWindowVisible(hwnd)) return TRUE;
                        DWORD pid = 0;
                        GetWindowThreadProcessId(hwnd, &pid);
                        HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                        if (hp) {
                            if (MatchProcessName(hp, c->proc)) {
                                    c->result = hwnd;
                                    CloseHandle(hp);
                                    return FALSE;
                                }
                            CloseHandle(hp);
                        }
                        return TRUE;
                    }, (LPARAM)&btf);
                    hGame = btf.result;
                }
                if (hGame) {
                    INPUT altDown = {};
                    altDown.type = INPUT_KEYBOARD;
                    altDown.ki.wVk = VK_MENU;
                    INPUT altUp = altDown;
                    altUp.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &altDown, sizeof(INPUT));
                    SendInput(1, &altUp, sizeof(INPUT));
                    Sleep(10);
                    SetForegroundWindow(hGame);
                    BringWindowToTop(hGame);
                    ShowWindow(hGame, SW_RESTORE);
                    // 切换坐标缩放到目标窗口
                    RECT rc;
                    GetClientRect(hGame, &rc);
                    POINT pt = {0, 0};
                    ClientToScreen(hGame, &pt);
                    coordOffX = pt.x;
                    coordOffY = pt.y;
                    coordBaseW = rc.right - rc.left;
                    coordBaseH = rc.bottom - rc.top;
                    coordScaled = true;
                    ShowDebugNotify("切换目标窗口: " + targetRaw);
                } else {
                    ShowDebugNotify("置于前台: 未找到 " + targetRaw);
                }
            }
        } else if (act.type == "keyDown") {
            std::string k = ResolveStrVal(act.key, intVars, strVars);
            SendKeyName(k, true);
            ShowDebugNotify("按键按下: " + k + " mode=" + InputGetLastUsedModeName());
            heldKeys.push_back(k);
        } else if (act.type == "keyUp") {
            std::string k = ResolveStrVal(act.key, intVars, strVars);
            SendKeyName(k, false);
            ShowDebugNotify("按键松开: " + k + " mode=" + InputGetLastUsedModeName());
            heldKeys.erase(std::remove(heldKeys.begin(), heldKeys.end(), k), heldKeys.end());
        } else if (act.type == "keyTap") {
            std::string k = ResolveStrVal(act.key, intVars, strVars);
            SendKeyTap(k, act.holdMs);
            ShowDebugNotify("按键轻触: " + k + " mode=" + InputGetLastUsedModeName());
        } else if (act.type == "comboKey") {
            for (const auto& mod : act.comboKeys) {
                SendKeyName(mod, true);
                Sleep(10);
            }
            if (!act.key.empty()) {
                std::string k = ResolveStrVal(act.key, intVars, strVars);
                SendKeyName(k, true);
                if (act.holdMs > 0) Sleep(act.holdMs);
                else Sleep(10);
                SendKeyName(k, false);
            }
            Sleep(50);
            for (int ci = (int)act.comboKeys.size() - 1; ci >= 0; ci--) {
                SendKeyName(act.comboKeys[ci], false);
                Sleep(10);
            }
            ShowDebugNotify("组合键: " + act.key + " mode=" + InputGetLastUsedModeName());
        } else if (act.type == "typeText") {
            std::string txt = act.text;
            int charDelay = act.holdMs > 0 ? act.holdMs : 50;
            // 转换UTF-8到wchar_t逐字符发送
            int wlen = MultiByteToWideChar(CP_UTF8, 0, txt.c_str(), -1, NULL, 0);
            if (wlen > 1) {
                std::wstring wstr(wlen - 1, L'\0');
                MultiByteToWideChar(CP_UTF8, 0, txt.c_str(), -1, &wstr[0], wlen);
                for (wchar_t wc : wstr) {
                    INPUT inputs[2] = {};
                    inputs[0].type = INPUT_KEYBOARD;
                    inputs[0].ki.wScan = wc;
                    inputs[0].ki.dwFlags = KEYEVENTF_UNICODE;
                    inputs[1].type = INPUT_KEYBOARD;
                    inputs[1].ki.wScan = wc;
                    inputs[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
                    SendInput(2, inputs, sizeof(INPUT));
                    Sleep(charDelay);
                }
            }
            ShowDebugNotify("输入文本: " + txt + " (" + std::to_string(txt.size()) + "字节)");
        } else if (act.type == "mouseDown") {
            SendMouse(act.mouseFlags, act.mouseData);
            ShowDebugNotify("鼠标按下: " + std::to_string(act.mouseFlags) + " mode=" + InputGetLastUsedModeName());
            heldMouseFlags |= act.mouseFlags;
            heldMouseData = act.mouseData;
        } else if (act.type == "mouseUp") {
            SendMouse(act.mouseFlags, act.mouseData);
            ShowDebugNotify("鼠标松开: " + std::to_string(act.mouseFlags) + " mode=" + InputGetLastUsedModeName());
            heldMouseFlags &= ~act.mouseFlags;
        } else if (act.type == "mouseDrag") {
            int ex = ResolveIntVal(act.dragEndX.empty() ? "0" : act.dragEndX, intVars, strVars);
            int ey = ResolveIntVal(act.dragEndY.empty() ? "0" : act.dragEndY, intVars, strVars);
            ex = scaleCoordX(ex);
            ey = scaleCoordY(ey);
            unsigned long downFlags = act.mouseFlags ? act.mouseFlags : 0x0002;
            unsigned long upFlags = (downFlags & 0x0002) ? 0x0004 : 0x0010;
            SendMouse(downFlags, act.mouseData);
            Sleep(40);
            bool jitter = (act.moveMode == 1 || act.moveMode == 3);
            SendMouseSmoothMove(ex, ey, act.moveDuration, jitter);
            Sleep(10);
            SendMouse(upFlags, act.mouseData);
            ShowDebugNotify("鼠标拖拽: 到(" + std::to_string(ex) + "," + std::to_string(ey) + ") mode=" + InputGetLastUsedModeName());
        } else if (act.type == "mouseClick") {
            SendMouse(act.mouseFlags, act.mouseData);
            Sleep(act.holdMs > 0 ? act.holdMs : 10);
            unsigned long upFlags = 0;
            if (act.mouseFlags & MOUSEEVENTF_LEFTDOWN) upFlags = MOUSEEVENTF_LEFTUP;
            else if (act.mouseFlags & MOUSEEVENTF_RIGHTDOWN) upFlags = MOUSEEVENTF_RIGHTUP;
            else if (act.mouseFlags & MOUSEEVENTF_MIDDLEDOWN) upFlags = MOUSEEVENTF_MIDDLEUP;
            else if (act.mouseFlags & MOUSEEVENTF_XDOWN) upFlags = MOUSEEVENTF_XUP;
            SendMouse(upFlags, act.mouseData);
            ShowDebugNotify("鼠标点击: " + std::to_string(act.mouseFlags) + " mode=" + InputGetLastUsedModeName());
        } else if (act.type == "mouseMove") {
            int mx = ResolveIntVal(act.x.empty() ? "0" : act.x, intVars, strVars);
            int my = ResolveIntVal(act.y.empty() ? "0" : act.y, intVars, strVars);
            if (act.moveMode == 1 || act.moveMode == 3) {
                POINT pt; GetCursorPos(&pt);
                SendMouseSmoothMove(pt.x + mx, pt.y + my, act.moveDuration, true);
            } else {
                POINT pt; GetCursorPos(&pt);
                SendMouseSmoothMove(pt.x + mx, pt.y + my, act.moveDuration);
            }
            ShowDebugNotify("鼠标相对移动: dx=" + std::to_string(mx) + " dy=" + std::to_string(my)
                + " mode=" + InputGetLastUsedModeName());
        } else if (act.type == "mouseMoveTo") {
            int mx = ResolveIntVal(act.x.empty() ? "0" : act.x, intVars, strVars);
            int my = ResolveIntVal(act.y.empty() ? "0" : act.y, intVars, strVars);
            if (!act.noOffset) { mx = scaleCoordX(mx); my = scaleCoordY(my); applyJitter(mx, my, act.pixelJitter); }
            if (act.moveMode == 1 || act.moveMode == 3) SendMouseSmoothMove(mx, my, act.moveDuration, true);
            else SendMouseSmoothMove(mx, my, act.moveDuration);
            ShowDebugNotify("鼠标绝对定位: x=" + std::to_string(mx) + " y=" + std::to_string(my)
                + " mode=" + InputGetLastUsedModeName());
            Sleep(10);
        } else if (act.type == "mouseClickAt") {
            int mx = ResolveIntVal(act.x.empty() ? "0" : act.x, intVars, strVars);
            int my = ResolveIntVal(act.y.empty() ? "0" : act.y, intVars, strVars);
            if (!act.noOffset) { mx = scaleCoordX(mx); my = scaleCoordY(my); applyJitter(mx, my, act.pixelJitter); }
            if (act.moveMode == 1 || act.moveMode == 3) SendMouseSmoothMove(mx, my, act.moveDuration, true);
            else SendMouseSmoothMove(mx, my, act.moveDuration);
            Sleep(10);
            SendMouse(act.mouseFlags, act.mouseData);
            Sleep(10);
            unsigned long upFlags = 0;
            if (act.mouseFlags & MOUSEEVENTF_LEFTDOWN) upFlags = MOUSEEVENTF_LEFTUP;
            else if (act.mouseFlags & MOUSEEVENTF_RIGHTDOWN) upFlags = MOUSEEVENTF_RIGHTUP;
            else if (act.mouseFlags & MOUSEEVENTF_MIDDLEDOWN) upFlags = MOUSEEVENTF_MIDDLEUP;
            else if (act.mouseFlags & MOUSEEVENTF_XDOWN) upFlags = MOUSEEVENTF_XUP;
            SendMouse(upFlags, act.mouseData);
            ShowDebugNotify("鼠标点击坐标: x=" + std::to_string(mx) + " y=" + std::to_string(my)
                + " mode=" + InputGetLastUsedModeName());
        } else if (act.type == "mouseDblClick") {
            SendMouse(act.mouseFlags, act.mouseData);
            Sleep(30);
            unsigned long dblUpFlags = 0;
            if (act.mouseFlags & MOUSEEVENTF_LEFTDOWN) dblUpFlags = MOUSEEVENTF_LEFTUP;
            else if (act.mouseFlags & MOUSEEVENTF_RIGHTDOWN) dblUpFlags = MOUSEEVENTF_RIGHTUP;
            else if (act.mouseFlags & MOUSEEVENTF_MIDDLEDOWN) dblUpFlags = MOUSEEVENTF_MIDDLEUP;
            else if (act.mouseFlags & MOUSEEVENTF_XDOWN) dblUpFlags = MOUSEEVENTF_XUP;
            SendMouse(dblUpFlags, act.mouseData);
            Sleep(40);
            SendMouse(act.mouseFlags, act.mouseData);
            Sleep(30);
            SendMouse(dblUpFlags, act.mouseData);
            ShowDebugNotify("鼠标双击: " + std::to_string(act.mouseFlags) + " mode=" + InputGetLastUsedModeName());
        } else if (act.type == "mouseWheel") {
            int wd = ResolveIntVal(std::to_string(act.wheelDelta), intVars, strVars);
            WriteLog("[mouseWheel] wheelDelta=" + std::to_string(act.wheelDelta) + " wd=" + std::to_string(wd) + " varValue=\"" + act.varValue + "\"");
            // 如果 wheelDelta 为0 且有 varValue 表达式，用 varValue 解析
            if (act.wheelDelta == 0 && !act.varValue.empty()) {
                wd = ResolveIntVal(act.varValue, intVars, strVars);
                WriteLog("[mouseWheel] varValue解析结果 wd=" + std::to_string(wd));
            }
            // 大数值拆成单格发送，每格间隔50ms，确保游戏逐格响应
            int notches = wd / 120;
            if (notches == 0) notches = (wd > 0) ? 1 : -1;
            int step = (wd > 0) ? 120 : -120;
            for (int wi = 0; wi < abs(notches); wi++) {
                SendMouseWheel(step);
                if (abs(notches) > 1) Sleep(50);
            }
            ShowDebugNotify("鼠标滚轮: " + std::to_string(wd) + " (" + std::to_string(abs(notches)) + "格) mode=" + InputGetLastUsedModeName());
        } else if (act.type == "delay") {
            int d = act.delay;
            if (randRange > 0) {
                d += (rand() % (randRange * 2 + 1)) - randRange;
                if (d < 0) d = 0;
            }
            ShowDebugNotify("延时: " + std::to_string(d) + "ms");
            auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(d);
            while (g_ScriptShouldRun[scriptKey].load()) {
                auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
                if (remaining <= 0) break;
                int chunk;
                if (remaining > 200) chunk = 100;
                else if (remaining > 20) chunk = 10;
                else chunk = 1;
                Sleep(chunk);
            }
            if (!g_ScriptShouldRun[scriptKey].load()) {
                releaseAll();
                g_ScriptIsRunning[scriptKey] = false;
                return;
            }
        }

        if (act.randDelay > 0) {
            int rd = rand() % (act.randDelay + 1);
            auto rdDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(rd);
            while (g_ScriptShouldRun[scriptKey].load()) {
                auto rdRemain = std::chrono::duration_cast<std::chrono::milliseconds>(rdDeadline - std::chrono::steady_clock::now()).count();
                if (rdRemain <= 0) break;
                Sleep(rdRemain > 20 ? 10 : 1);
            }
        }

        g_ScriptIntVars = intVars;
        g_ScriptStrVars = strVars;

        if (advance) pc++;
    }

    releaseAll();
    g_ScriptIsRunning[scriptKey] = false;
}

void HandleScriptTrigger(const ScriptConfig& sc) {
    const std::string& key = sc.filename;

    if (sc.triggerMode == ScriptConfig::Toggle) {
        if (g_ScriptIsRunning[key].load()) {
            g_ScriptShouldRun[key] = false;
        } else {
            g_ScriptShouldRun[key] = true;
            g_ScriptIsRunning[key] = true;
            RunAsync([actions = sc.actions, randRange = sc.randRange, key, vars = sc.variables, rw = sc.recordW, rh = sc.recordH, cm = sc.coordMode, cp = sc.coordProcess]() {
                ExecuteScriptActions(actions, randRange, key, false, 0, &vars, rw, rh, cm, cp);
            });
        }
    } else if (sc.triggerMode == ScriptConfig::Once) {
        if (!g_ScriptIsRunning[key].load()) {
            g_ScriptShouldRun[key] = true;
            g_ScriptIsRunning[key] = true;
            RunAsync([actions = sc.actions, randRange = sc.randRange, key, vars = sc.variables, rw = sc.recordW, rh = sc.recordH, cm = sc.coordMode, cp = sc.coordProcess]() {
                ExecuteScriptActions(actions, randRange, key, true, 0, &vars, rw, rh, cm, cp);
            });
        }
    } else if (sc.triggerMode == ScriptConfig::LoopCount) {
        if (!g_ScriptIsRunning[key].load()) {
            g_ScriptShouldRun[key] = true;
            g_ScriptIsRunning[key] = true;
            RunAsync([actions = sc.actions, randRange = sc.randRange, key, loopCount = sc.loopCount, vars = sc.variables, rw = sc.recordW, rh = sc.recordH, cm = sc.coordMode, cp = sc.coordProcess]() {
                ExecuteScriptActions(actions, randRange, key, false, loopCount, &vars, rw, rh, cm, cp);
            });
        }
    } else {
        if (!g_ScriptIsRunning[key].load()) {
            g_ScriptShouldRun[key] = true;
            g_ScriptIsRunning[key] = true;
            RunAsync([actions = sc.actions, randRange = sc.randRange, key, vars = sc.variables, rw = sc.recordW, rh = sc.recordH, cm = sc.coordMode, cp = sc.coordProcess]() {
                ExecuteScriptActions(actions, randRange, key, false, 0, &vars, rw, rh, cm, cp);
            });
        }
    }
}

void HandleScriptKeyUp(const ScriptConfig& sc) {
    if (sc.triggerMode == ScriptConfig::Hold) {
        g_ScriptShouldRun[sc.filename] = false;
    }
}

std::atomic<bool> s_AutoCaptureRunning{false};
std::atomic<bool> s_AutoClearBoxRunning{false};

struct AutoDetectResult {
    bool found = false;
    int cx = 0, cy = 0, w = 0, h = 0;
    float conf = 0;
};

static std::string GetAutoDir() {
    wchar_t wbuf[MAX_PATH];
    GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    int len = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return "";
    std::string p(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &p[0], len, nullptr, nullptr);
    size_t pos = p.find_last_of("\\/");
    return p.substr(0, pos) + "\\auto\\models\\";
}

static bool FileExistsW(const std::string& utf8Path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return false;
    std::wstring wpath(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, &wpath[0], wlen);
    return GetFileAttributesW(wpath.c_str()) != INVALID_FILE_ATTRIBUTES;
}

static std::string ReplaceExt(const std::string& path, const std::string& newExt) {
    size_t dot = path.rfind('.');
    if (dot != std::string::npos) return path.substr(0, dot) + newExt;
    return path + newExt;
}

static bool LoadAutoModel(const std::string& modelName) {
    std::string dir = GetAutoDir();
    std::string modelPath = dir + modelName;

    // 如果指定的是 .onnx，优先尝试同名 .aism
    std::string tryPath = modelPath;
    if (modelName.size() >= 5 && modelName.substr(modelName.size() - 5) == ".onnx") {
        std::string aismPath = ReplaceExt(modelPath, ".aism");
        if (FileExistsW(aismPath)) {
            tryPath = aismPath;
        }
    }

    // 如果指定的文件不存在，尝试另一种格式
    if (!FileExistsW(tryPath)) {
        std::string altPath = (tryPath == modelPath)
            ? ReplaceExt(modelPath, ".onnx")
            : modelPath;
        if (FileExistsW(altPath)) {
            tryPath = altPath;
        } else {
            WriteLog("[LoadAutoModel] 文件不存在: " + modelPath + " (也尝试了 " + altPath + ")");
            return false;
        }
    }

    std::string classesPath = ReplaceExt(tryPath, ".txt");

    WriteLog("[LoadAutoModel] dir=" + dir);
    WriteLog("[LoadAutoModel] modelPath=" + tryPath);

    if (!YoloIsLoaded() || YoloGetLoadedModelPath() != tryPath) {
        bool ok = YoloLoadModel(tryPath, classesPath);
        WriteLog("[LoadAutoModel] YoloLoadModel结果: " + std::string(ok ? "成功" : "失败"));
        return ok;
    }
    WriteLog("[LoadAutoModel] 模型已加载, 跳过");
    return YoloIsLoaded();
}

static HWND FindGameWindow() {
    struct Ctx { std::string proc; HWND result; };
    Ctx ctx = { "NRC-Win64-Shipping.exe", nullptr };
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = (Ctx*)lp;
        if (!IsWindowVisible(hwnd)) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (hp) {
            if (MatchProcessName(hp, c->proc)) { c->result = hwnd; CloseHandle(hp); return FALSE; }
            CloseHandle(hp);
        }
        return TRUE;
    }, (LPARAM)&ctx);
    return ctx.result;
}

static void GetWindowRect(HWND hGame, int& sx, int& sy, int& sw, int& sh) {
    RECT rc;
    GetClientRect(hGame, &rc);
    POINT pt = {0, 0};
    ClientToScreen(hGame, &pt);
    sx = pt.x; sy = pt.y;
    sw = rc.right - rc.left; sh = rc.bottom - rc.top;
}

void StopAutoCapture() {
    s_AutoCaptureRunning.store(false);
}

void HandleAutoCapture(const AutoCaptureConfig& cfg) {
    if (s_AutoCaptureRunning.exchange(true)) return;

    std::thread([cfg]() {
        WriteLog("[自动捕捉] 启动, 模型=" + cfg.spiritModel);

        // Resolution scaling (base = 1920x1080)
        float sx = 1.0f, sy = 1.0f;
        switch (cfg.resolution) {
            case 0: sx = 1.0f; sy = 1.0f; break;              // 1920x1080
            case 1: sx = 2560.0f/1920.0f; sy = 1440.0f/1080.0f; break; // 2560x1440
            case 2: sx = 1600.0f/1920.0f; sy = 900.0f/1080.0f; break;  // 1600x900
        }
        int fc1x = (int)(cfg.fightClick1X * sx), fc1y = (int)(cfg.fightClick1Y * sy);
        int fc2x = (int)(cfg.fightClick2X * sx), fc2y = (int)(cfg.fightClick2Y * sy);
        int alignX = (int)(cfg.alignThresholdX * sx), alignY = (int)(cfg.alignThresholdY * sy);
        int nearH = (int)(cfg.nearHeightThreshold * sy);
        int searchOff = (int)(cfg.searchOffset * sx);
        // 屏蔽区域（相对窗口坐标）
        int bx1 = (int)(cfg.blockX1 * sx), by1 = (int)(cfg.blockY1 * sy);
        int bx2 = (int)(cfg.blockX2 * sx), by2 = (int)(cfg.blockY2 * sy);

        // 屏蔽区域过滤：移除中心点落在屏蔽区内的检测结果
        auto filterBlock = [&](std::vector<YoloBox>& results, int winX, int winY) {
            int absX1 = winX + bx1, absY1 = winY + by1;
            int absX2 = winX + bx2, absY2 = winY + by2;
            for (size_t i = 0; i < results.size(); ) {
                auto& b = results[i];
                if (b.centerX >= absX1 && b.centerX <= absX2 &&
                    b.centerY >= absY1 && b.centerY <= absY2) {
                    results.erase(results.begin() + i);
                } else { i++; }
            }
        };

        // 从检测结果中找最大框（离得近的精灵框更大）
        auto findBest = [&](const std::vector<YoloBox>& results, int screenCx, int screenCy) -> int {
            int best = -1; float maxArea = 0;
            for (size_t i = 0; i < results.size(); i++) {
                float area = (float)results[i].w * results[i].h;
                if (area > maxArea) { maxArea = area; best = (int)i; }
            }
            return best;
        };

        int noSpiritCount = 0;
        while (s_AutoCaptureRunning.load()) {
            if (!g_GlobalEnabledAtomic.load()) { Sleep(100); continue; }

            HWND hGame = FindGameWindow();
            if (!hGame) { Sleep(500); continue; }

            int wx, wy, ww, wh;
            GetWindowRect(hGame, wx, wy, ww, wh);
            if (ww <= 0 || wh <= 0) { Sleep(500); continue; }

            // Step 1: Fight detection
            if (!LoadAutoModel("Fighting.aism")) {
                WriteLog("[自动捕捉] Fighting.aism 加载失败");
                Sleep(500); continue;
            }
            ImageData fightScreen = CaptureScreen(wx, wy, ww, wh);
            if (fightScreen.width <= 0) { Sleep(200); continue; }
            auto fightResults = YoloDetect(fightScreen.pixels.data(), fightScreen.width, fightScreen.height,
                                           0.56f, 0.30f);
            bool fightFound = false;
            for (auto& r : fightResults) {
                if (r.className == "Fighting") { fightFound = true; break; }
            }
            if (fightFound) WriteLog("[自动捕捉] 检测到战斗, 开始退战斗");

            if (fightFound) {
                // Click fightClick1
                SendMouseSmoothMove(fc1x + wx, fc1y + wy, 20, true);
                Sleep(10);
                SendMouse(0x0002); Sleep(40); SendMouse(0x0004);
                Sleep(500);
                SendKeyTap("Esc", 100);
                Sleep(500);
                // Click fightClick2
                SendMouseSmoothMove(fc2x + wx, fc2y + wy, 20, false);
                Sleep(10);
                SendMouse(0x0002); Sleep(40); SendMouse(0x0004);
                Sleep(3000);
                continue;
            }

            // Step 2: Spirit detection
            if (!LoadAutoModel(cfg.spiritModel)) {
                WriteLog("[自动捕捉] " + cfg.spiritModel + " 加载失败");
                Sleep(500); continue;
            }
            ImageData pkmScreen = CaptureScreen(wx, wy, ww, wh);
            if (pkmScreen.width <= 0) { Sleep(200); continue; }
            auto pkmResults = YoloDetect(pkmScreen.pixels.data(), pkmScreen.width, pkmScreen.height,
                                         cfg.spiritConfThreshold, cfg.spiritNmsThreshold);
            filterBlock(pkmResults, wx, wy);
            int screenCx = wx + ww / 2, screenCy = wy + wh / 2;
            int bestIdx = findBest(pkmResults, screenCx, screenCy);
            WriteLog("[自动捕捉] 精灵检测: 结果数=" + std::to_string(pkmResults.size()) + " best=" + std::to_string(bestIdx));

            if (bestIdx >= 0) {
                noSpiritCount = 0;
                auto& box = pkmResults[bestIdx];
                int targetX = box.centerX + wx;
                int targetY = box.centerY + wy;
                int screenCx = ww / 2 + wx;
                int screenCy = wh / 2 + wy;

                WriteLog("[自动捕捉] 精灵锁定: (" + std::to_string(targetX) + "," + std::to_string(targetY)
                    + ") " + std::to_string(box.w) + "x" + std::to_string(box.h)
                    + " conf=" + std::to_string(box.confidence));
                // Align loop
                for (int iter = 0; iter < cfg.maxAlignIter && s_AutoCaptureRunning.load(); iter++) {
                    int dx = targetX - screenCx;
                    int dy = targetY - screenCy;
                    if (abs(dx) <= alignX && abs(dy) <= alignY) break;
                    POINT ap; GetCursorPos(&ap);
                    SendMouseSmoothMove(ap.x + dx, ap.y + dy, cfg.moveDuration);
                    Sleep(30);
                    // Re-detect
                    ImageData re = CaptureScreen(wx, wy, ww, wh);
                    if (re.width <= 0) break;
                    auto res = YoloDetect(re.pixels.data(), re.width, re.height, cfg.spiritConfThreshold, cfg.spiritNmsThreshold);
                    filterBlock(res, wx, wy);
                    int bi = findBest(res, screenCx, screenCy);
                    if (bi < 0) break;
                    targetX = res[bi].centerX + wx;
                    targetY = res[bi].centerY + wy;
                }

                if (!s_AutoCaptureRunning.load()) break;

                // Approach loop
                int boxH = box.h;
                for (int wi = 0; wi < cfg.maxApproachIter && s_AutoCaptureRunning.load(); wi++) {
                    if (boxH >= nearH) break;
                    SendKeyName("W", true);
                    Sleep(cfg.walkDuration);
                    SendKeyName("W", false);
                    Sleep(100);
                    ImageData re2 = CaptureScreen(wx, wy, ww, wh);
                    if (re2.width <= 0) break;
                    auto res2 = YoloDetect(re2.pixels.data(), re2.width, re2.height, cfg.spiritConfThreshold, cfg.spiritNmsThreshold);
                    Sleep(50);
                    filterBlock(res2, wx, wy);
                    int bi2 = findBest(res2, screenCx, screenCy);
                    if (bi2 < 0) break;
                    boxH = res2[bi2].h;
                    targetX = res2[bi2].centerX + wx;
                    targetY = res2[bi2].centerY + wy;
                }

                if (!s_AutoCaptureRunning.load()) break;

                // Final capture
                int fdx = targetX - screenCx;
                int fdy = targetY - screenCy;
                WriteLog("[自动捕捉] 最终捕捉: dx=" + std::to_string(fdx) + " dy=" + std::to_string(fdy) + " 按E+左键");
                POINT fp; GetCursorPos(&fp);
                SendMouseSmoothMove(fp.x + fdx, fp.y + fdy, cfg.moveDuration);
                Sleep(10);
                SendKeyTap("E", 100);
                Sleep(20);
                SendMouse(0x0002); Sleep(200); SendMouse(0x0004);
                Sleep(20);
            } else {
                noSpiritCount++;
                WriteLog("[自动捕捉] 未检测到精灵, noSpirit=" + std::to_string(noSpiritCount));
                if (noSpiritCount >= 20) {
                    WriteLog("[自动捕捉] 20次未检测到精灵, 按Esc重试");
                    SendKeyTap("Esc", 100);
                    Sleep(3000);
                    SendKeyTap("Esc", 100);
                    Sleep(500);
                    noSpiritCount = 0;
                }
                // Search loop
                for (int si = 0; si < cfg.maxSearchIter && s_AutoCaptureRunning.load(); si++) {
                    POINT sp; GetCursorPos(&sp);
                    SendMouseSmoothMove(sp.x + searchOff, sp.y, 10);
                    Sleep(30);
                    ImageData re3 = CaptureScreen(wx, wy, ww, wh);
                    if (re3.width <= 0) continue;
                    auto res3 = YoloDetect(re3.pixels.data(), re3.width, re3.height, cfg.searchConfThreshold, cfg.searchNmsThreshold);
                    filterBlock(res3, wx, wy);
                    if (findBest(res3, screenCx, screenCy) >= 0) break;
                }
            }

            Sleep(100);
        }
        s_AutoCaptureRunning.store(false);
        WriteLog("[自动捕捉] 已停止");
        ShowDebugNotify("自动捕捉已停止");
    }).detach();
}

void StopAutoClearBox() {
    s_AutoClearBoxRunning.store(false);
}

void HandleAutoClearBox(const AutoClearBoxConfig& cfg) {
    if (s_AutoClearBoxRunning.exchange(true)) return;

    std::thread([cfg]() {
        WriteLog("[自动清盒] 启动, 分辨率=" + std::to_string(cfg.resolution));

        // Resolution scaling (base = 1920x1080)
        float sx = 1.0f, sy = 1.0f;
        switch (cfg.resolution) {
            case 0: sx = 1.0f; sy = 1.0f; break;
            case 1: sx = 2560.0f/1920.0f; sy = 1440.0f/1080.0f; break;
            case 2: sx = 1600.0f/1920.0f; sy = 900.0f/1080.0f; break;
        }
        int cx1 = (int)(cfg.clickX1 * sx), cy1 = (int)(cfg.clickY1 * sy);
        int cx2 = (int)(cfg.clickX2 * sx), cy2 = (int)(cfg.clickY2 * sy);
        int alignThr = (int)(cfg.alignThreshold * sx);
        int cruiseOff = (int)(cfg.cruiseOffset * sx);

        auto findGame = []() -> HWND {
            struct Ctx { std::string proc; HWND result; };
            Ctx ctx = { "NRC-Win64-Shipping.exe", nullptr };
            EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                auto* c = (Ctx*)lp;
                if (!IsWindowVisible(hwnd)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                if (hp) {
                    if (MatchProcessName(hp, c->proc)) { c->result = hwnd; CloseHandle(hp); return FALSE; }
                    CloseHandle(hp);
                }
                return TRUE;
            }, (LPARAM)&ctx);
            return ctx.result;
        };

        auto getWinRect = [](HWND hGame, int& wx, int& wy, int& ww, int& wh) {
            RECT rc;
            GetClientRect(hGame, &rc);
            POINT pt = {0, 0};
            ClientToScreen(hGame, &pt);
            wx = pt.x; wy = pt.y;
            ww = rc.right - rc.left; wh = rc.bottom - rc.top;
        };

        auto loadModel = [&cfg](const std::string& modelName) -> bool {
            wchar_t wbuf[MAX_PATH];
            GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
            int len = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
            std::string p(len - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &p[0], len, nullptr, nullptr);
            size_t pos = p.find_last_of("\\/");
            std::string dir = p.substr(0, pos) + "\\auto\\";
            std::string modelPath = dir + modelName;

            // 优先尝试 .aism，再尝试 .onnx
            std::string tryPath = modelPath;
            if (modelName.size() >= 5 && modelName.substr(modelName.size() - 5) == ".onnx") {
                std::string aismPath = ReplaceExt(modelPath, ".aism");
                if (FileExistsW(aismPath)) tryPath = aismPath;
            }
            if (!FileExistsW(tryPath)) {
                std::string altPath = (tryPath == modelPath)
                    ? ReplaceExt(modelPath, ".onnx") : modelPath;
                if (FileExistsW(altPath)) {
                    tryPath = altPath;
                } else {
                    WriteLog("[自动清盒] 文件不存在: " + modelPath);
                    return false;
                }
            }

            std::string classesPath = ReplaceExt(tryPath, ".txt");

            WriteLog("[自动清盒] 加载: modelPath=" + tryPath + " classesPath=" + classesPath + " gpu=" + std::to_string(cfg.useGpu));
            if (!YoloIsLoaded() || YoloGetLoadedModelPath() != tryPath) {
                bool ok = YoloLoadModel(tryPath, classesPath, cfg.useGpu);
                WriteLog("[自动清盒] YoloLoadModel结果: " + std::string(ok ? "成功" : "失败"));
                return ok;
            }
            WriteLog("[自动清盒] 模型已加载, 跳过");
            return YoloIsLoaded();
        };

        auto detectBest = [&](const std::string& model, float conf, float nms,
                              int wx, int wy, int ww, int wh) -> AutoDetectResult {
            AutoDetectResult res;
            if (!loadModel(model)) {
                WriteLog("[自动清盒] 模型加载失败: " + model);
                return res;
            }
            ImageData screen = CaptureScreen(wx, wy, ww, wh);
            if (screen.width <= 0) return res;
            auto results = YoloDetect(screen.pixels.data(), screen.width, screen.height, conf, nms);
            float maxArea = 0;
            for (auto& b : results) {
                float area = (float)b.w * b.h;
                if (area > maxArea) {
                    maxArea = area;
                    res.found = true;
                    res.cx = b.centerX + wx;
                    res.cy = b.centerY + wy;
                    res.w = b.w;
                    res.h = b.h;
                    res.conf = b.confidence;
                }
            }
            if (res.found)
                WriteLog("[自动清盒] " + model + " 检测到 conf=" + std::to_string(res.conf));
            return res;
        };

        while (s_AutoClearBoxRunning.load()) {
            if (!g_GlobalEnabledAtomic.load()) { Sleep(100); continue; }

            HWND hGame = findGame();
            if (!hGame) { Sleep(500); continue; }

            int wx, wy, ww, wh;
            getWinRect(hGame, wx, wy, ww, wh);
            if (ww <= 0 || wh <= 0) { Sleep(500); continue; }

            int screenCx = ww / 2 + wx;
            int screenCy = wh / 2 + wy;

            // Step 2: Main loop
            int execCount = 0;
            int wCount = 0;

            while (s_AutoClearBoxRunning.load() && !s_AutoCaptureRunning.load()) {
                // Check fighting
                AutoDetectResult fight = detectBest("Icon\\Fighting.aism", 0.6f, 0.30f, wx, wy, ww, wh);
                WriteLog("[自动清盒] 战斗检测: found=" + std::to_string(fight.found) + " conf=" + std::to_string(fight.conf) + " cx=" + std::to_string(fight.cx) + " cy=" + std::to_string(fight.cy));

                if (fight.found) {
                    WriteLog("[自动清盒] 检测到战斗, 先检查异色...");
                    // 异色检测（挪到这里，战斗时优先检查）
                    AutoDetectResult yise = detectBest("Icon\\Yise.aism", 0.50f, 0.50f, wx, wy, ww, wh);
                    if (yise.found) {
                        WriteLog("[自动清盒] 检测到异色! conf=" + std::to_string(yise.conf));
                        SendMouseSmoothMove(cx1 + wx, cy1 + wy, 30, false);
                        Sleep(10);
                        SendMouse(0x0002); Sleep(40); SendMouse(0x0004);
                        Sleep(500);
                        SendKeyTap("Esc", 100);
                        Sleep(500);
                        SendMouseSmoothMove(cx2 + wx, cy2 + wy, 20, false);
                        Sleep(10);
                        SendMouse(0x0002); Sleep(40); SendMouse(0x0004);
                        Sleep(500);
                        WriteLog("[自动清盒] 异色处理完成, 弹窗并停止");
                        ShowTopmostMsgBox(L"发现异色，自动清盒已停止");
                        ShowDebugNotify("自动清盒: 发现异色，已停止");
                        s_AutoClearBoxRunning.store(false);
                        break;
                    }
                    WriteLog("[自动清盒] 无异色, 检查盒子...");
                    // Check for box
                    AutoDetectResult box = detectBest("Icon\\Box.aism", 0.55f, 0.50f, wx, wy, ww, wh);
                    WriteLog("[自动清盒] 盒子检测: found=" + std::to_string(box.found) + " conf=" + std::to_string(box.conf) + " cx=" + std::to_string(box.cx) + " cy=" + std::to_string(box.cy) + " w=" + std::to_string(box.w) + " h=" + std::to_string(box.h));
                    if (box.found) {
                        WriteLog("[自动清盒] 检测到盒子! conf=" + std::to_string(box.conf) + " 按技能位" + std::to_string(cfg.skillSlot));
                        std::string skillKey = std::to_string(cfg.skillSlot);
                        SendKeyTap(skillKey.c_str(), 100);
                        Sleep(800);
                        WriteLog("[自动清盒]   按Space");
                        SendKeyTap("Space", 100);
                        WriteLog("[自动清盒]   技能后等待 " + std::to_string(cfg.skillWaitMs) + "ms");
                        Sleep(cfg.skillWaitMs);
                        if (cfg.juNeng) {
                            WriteLog("[自动清盒]   聚能: 按X");
                            SendKeyTap("X", 100);
                            Sleep(8000);
                        }
                        WriteLog("[自动清盒]   战斗处理完成, 回到Step1");
                        break;
                    } else {
                        WriteLog("[自动清盒] 有战斗但无盒子, 按W+1+Space");
                        SendKeyTap("W", 100);
                        Sleep(200);
                        SendKeyTap("1", 100);
                        Sleep(200);
                        SendKeyTap("Space", 100);
                        WriteLog("[自动清盒]   捕捉后等待 " + std::to_string(cfg.captureWaitMs) + "ms");
                        Sleep(cfg.captureWaitMs);
                    }
                } else {
                    // No fighting - cruise search for box
                    WriteLog("[自动清盒] 无战斗, 巡航搜索盒子...");
                    bool foundBox = false;
                    for (int ci = 0; ci < cfg.maxCruiseIter && s_AutoClearBoxRunning.load(); ci++) {
                        // 右键旋转视角搜索（替代固定平移鼠标）
                        int rotUnits = cfg.rotateAngle;
                        if (rotUnits <= 0) rotUnits = (int)(ww * 0.6f / 1.5f);  // 自动: 约转90°
                        SendMouse(0x0008);  // 右键按下
                        Sleep(50);
                        SendMouseMoveRel(rotUnits, 0);  // 水平旋转
                        Sleep(300);
                        SendMouse(0x0010);  // 右键松开
                        Sleep(100);

                        AutoDetectResult pkm = detectBest("Icon\\Box.aism", 0.55f, 0.50f, wx, wy, ww, wh);
                        
                        // 调试日志：显示盒子检测结果
                        WriteLog("[自动清盒] Box检测: found=" + std::to_string(pkm.found) + " conf=" + std::to_string(pkm.conf) + 
                                 " cx=" + std::to_string(pkm.cx) + " cy=" + std::to_string(pkm.cy) +
                                 " w=" + std::to_string(pkm.w) + " h=" + std::to_string(pkm.h));

                        AutoDetectResult fightCheck = detectBest("Icon\\Fighting.aism", 0.6f, 0.30f, wx, wy, ww, wh);
                        
                        // 调试日志：显示战斗检测结果
                        if (fightCheck.found) {
                            WriteLog("[自动清盒] Fighting检测: found=true conf=" + std::to_string(fightCheck.conf));
                        }

                        if (fightCheck.found) {
                            WriteLog("[自动清盒] 巡航中检测到战斗, 中断巡航");
                            break;
                        }

                        if (pkm.found) {
                            WriteLog("[自动清盒] 巡航发现盒子! ci=" + std::to_string(ci) + " conf=" + std::to_string(pkm.conf));
                            foundBox = true;
                            execCount = 0;

                            // Aim at box — 跟自动捕捉同款: GetCursorPos实时修正 + 每步重检更新目标
                            bool aimOK = false;
                            int targetX = pkm.cx;
                            int targetY = pkm.cy + pkm.h / 4;
                            int lastStepX = 0, lastStepY = 0;

                            for (int ai = 0; ai < cfg.maxAlignIter && s_AutoClearBoxRunning.load(); ai++) {
                                int dx = targetX - screenCx;
                                int dy = targetY - screenCy;
                                if (abs(dx) <= alignThr && abs(dy) <= alignThr) {
                                    WriteLog("[自动清盒] 对准完成 ai=" + std::to_string(ai) + " dx=" + std::to_string(dx) + " dy=" + std::to_string(dy));
                                    aimOK = true;
                                    break;
                                }

                                POINT ap; GetCursorPos(&ap);
                                SendMouseSmoothMove(ap.x + dx, ap.y + dy, cfg.moveDuration);
                                Sleep(30);

                                // 重检，更新目标坐标
                                ImageData re = CaptureScreen(wx, wy, ww, wh);
                                if (re.width <= 0) break;
                                auto res = YoloDetect(re.pixels.data(), re.width, re.height, 0.55f, 0.50f);
                                int bestIdx = -1;
                                float maxArea = 0;
                                for (size_t ri = 0; ri < res.size(); ri++) {
                                    float area = (float)res[ri].w * res[ri].h;
                                    if (area > maxArea) { maxArea = area; bestIdx = (int)ri; }
                                }

                                if (bestIdx < 0) {
                                    // 盒子丢失 — 沿原方向恢复
                                    if (cfg.alignRecoverIter <= 0) {
                                        WriteLog("[自动清盒] 对准中盒子丢失, 恢复已禁用");
                                        break;
                                    }
                                    // 记录最后移动方向
                                    lastStepX = (dx > 0) ? 1 : -1;
                                    lastStepY = (dy > 0) ? 1 : -1;
                                    WriteLog("[自动清盒] 对准中盒子丢失, 沿原方向恢复...");
                                    bool recovered = false;
                                    for (int ri = 0; ri < cfg.alignRecoverIter && s_AutoClearBoxRunning.load(); ri++) {
                                        int recX = lastStepX * cfg.alignRecoverStepMul;
                                        int recY = lastStepY * cfg.alignRecoverStepMul;
                                        POINT rp; GetCursorPos(&rp);
                                        SendMouseSmoothMove(rp.x + recX, rp.y + recY, cfg.moveDuration);
                                        Sleep(30);
                                        ImageData re2 = CaptureScreen(wx, wy, ww, wh);
                                        if (re2.width <= 0) break;
                                        auto res2 = YoloDetect(re2.pixels.data(), re2.width, re2.height, 0.55f, 0.50f);
                                        for (size_t r2i = 0; r2i < res2.size(); r2i++) {
                                            float r2area = (float)res2[r2i].w * res2[r2i].h;
                                            if (r2area > maxArea) { maxArea = r2area; bestIdx = (int)r2i; targetX = res2[r2i].centerX + wx; targetY = res2[r2i].centerY + wy + res2[r2i].h / 4; }
                                        }
                                        if (bestIdx >= 0) { recovered = true; WriteLog("[自动清盒] 恢复成功 ri=" + std::to_string(ri)); break; }
                                    }
                                    if (!recovered) { WriteLog("[自动清盒] 恢复失败, 放弃对准"); break; }
                                } else {
                                    // 更新目标坐标（目标可能在移动）
                                    targetX = res[bestIdx].centerX + wx;
                                    targetY = res[bestIdx].centerY + wy + res[bestIdx].h / 4;
                                }
                            }

                            if (aimOK && s_AutoClearBoxRunning.load()) {
                                // ② 靠近循环 — 跟自动捕捉一样：按W走近直到框高度达标
                                int nearH = (int)(cfg.nearHeightThreshold * sy);
                                int boxH = pkm.h;
                                for (int wi = 0; wi < cfg.maxApproachIter && s_AutoClearBoxRunning.load(); wi++) {
                                    if (boxH >= nearH) break;
                                    WriteLog("[自动清盒] 靠近: boxH=" + std::to_string(boxH) + " nearH=" + std::to_string(nearH));
                                    SendKeyName("W", true);
                                    Sleep(cfg.walkDuration);
                                    SendKeyName("W", false);
                                    Sleep(100);
                                    ImageData re2 = CaptureScreen(wx, wy, ww, wh);
                                    if (re2.width <= 0) break;
                                    auto res2 = YoloDetect(re2.pixels.data(), re2.width, re2.height, 0.55f, 0.50f);
                                    int bi2 = -1; float maxA2 = 0;
                                    for (size_t r2i = 0; r2i < res2.size(); r2i++) {
                                        float a2 = (float)res2[r2i].w * res2[r2i].h;
                                        if (a2 > maxA2) { maxA2 = a2; bi2 = (int)r2i; }
                                    }
                                    if (bi2 < 0) break;
                                    boxH = res2[bi2].h;
                                    targetX = res2[bi2].centerX + wx;
                                    targetY = res2[bi2].centerY + wy + res2[bi2].h / 4;
                                }

                                // ③ 最终捕捉 — 跟自动捕捉一样：最终对准 + E键 + 左键
                                int fdx = targetX - screenCx;
                                int fdy = targetY - screenCy;
                                WriteLog("[自动清盒] 最终捕捉: dx=" + std::to_string(fdx) + " dy=" + std::to_string(fdy));
                                POINT fp; GetCursorPos(&fp);
                                SendMouseSmoothMove(fp.x + fdx, fp.y + fdy, cfg.moveDuration);
                                Sleep(10);
                                SendKeyTap("E", 100);
                                Sleep(20);
                                SendMouse(0x0002); Sleep(200); SendMouse(0x0004);
                                Sleep(6000);
                            }
                            break;
                        }
                    }

                    execCount++;
                    if (execCount >= cfg.maxExecCount) {
                        WriteLog("[自动清盒] execCount=" + std::to_string(execCount) + ", 按W行走 " + std::to_string(cfg.walkDuration) + "ms, wCount=" + std::to_string(wCount + 1));
                        SendKeyName("W", true);
                        Sleep(cfg.walkDuration);
                        SendKeyName("W", false);
                        Sleep(200);
                        wCount++;
                        execCount = 0;
                    }
                    if (wCount > cfg.maxWalkCount) {
                        WriteLog("[自动清盒] wCount=" + std::to_string(wCount) + " > " + std::to_string(cfg.maxWalkCount) + ", 盒子已清完");
                        ShowDebugNotify("自动清盒: 盒子已清完");
                        s_AutoClearBoxRunning.store(false);
                        break;
                    }
                }

                Sleep(100);
            }
        }

        s_AutoClearBoxRunning.store(false);
        WriteLog("[自动清盒] 已停止");
        ShowDebugNotify("自动清盒已停止");
    }).detach();
}

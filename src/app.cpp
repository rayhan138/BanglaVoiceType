/// @file app.cpp
/// @brief Implementation of the App class.

#include "app.h"
#include <chrono>
#include <vector>
#include <commctrl.h>
#include <gdiplus.h>
#include <dwmapi.h>

#include "ui.h"
#include "indicator.h"
#include "recorder.h"
#include "transcriber.h"
#include "paster.h"
#include "config.h"
#include "updater.h"
#include "wav_utils.h"
#include "notification_sound.h"

static std::string WideToUtf8Str(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string strTo(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), &strTo[0], size_needed, NULL, NULL);
    return strTo;
}

static std::wstring Utf8ToWideStr(const std::string& str) {
    if (str.empty()) return L"";
    int size_needed = MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), NULL, 0);
    std::wstring strTo(size_needed, 0);
    MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), &strTo[0], size_needed);
    return strTo;
}

// ─── AutoStart Registry Helpers ──────────────────────────────────────────
static const wchar_t* REG_RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* APP_REG_VALUE = L"BanglaVoiceTyping";

static bool IsAutoStartEnabled() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_RUN_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD type = 0;
        DWORD cbData = 0;
        LRESULT res = RegQueryValueExW(hKey, APP_REG_VALUE, nullptr, &type, nullptr, &cbData);
        RegCloseKey(hKey);
        return (res == ERROR_SUCCESS);
    }
    return false;
}

static void SetAutoStart(bool enable) {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_RUN_KEY, 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        if (enable) {
            wchar_t exePath[MAX_PATH];
            GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            const std::wstring quotedExePath = L"\"" + std::wstring(exePath) + L"\"";
            RegSetValueExW(hKey, APP_REG_VALUE, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(quotedExePath.c_str()),
                static_cast<DWORD>((quotedExePath.size() + 1) * sizeof(wchar_t)));
        } else {
            RegDeleteValueW(hKey, APP_REG_VALUE);
        }
        RegCloseKey(hKey);
    }
}

// ─── Welcome Window WndProc ──────────────────────────────────────────────
LRESULT CALLBACK WelcomeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (dis->CtlID == 202 || dis->CtlID == 204 || dis->CtlID == 205 || dis->CtlID == 206) {
            const int width = dis->rcItem.right - dis->rcItem.left;
            const int height = dis->rcItem.bottom - dis->rcItem.top;
            const bool primary = dis->CtlID == 204;
            const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
            const bool hovered = (dis->itemState & ODS_HOTLIGHT) != 0;
            const bool focused = (dis->itemState & ODS_FOCUS) != 0;

            Gdiplus::Graphics graphics(dis->hDC);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            const int radius = height / 2;
            Gdiplus::GraphicsPath path;
            path.AddArc(0, 0, radius * 2, radius * 2, 180, 90);
            path.AddArc(width - radius * 2, 0, radius * 2, radius * 2, 270, 90);
            path.AddArc(width - radius * 2, height - radius * 2, radius * 2, radius * 2, 0, 90);
            path.AddArc(0, height - radius * 2, radius * 2, radius * 2, 90, 90);
            path.CloseFigure();

            const Gdiplus::Color fillColor = primary
                ? Gdiplus::Color(255, pressed ? 38 : 49, pressed ? 84 : 100, pressed ? 184 : 206)
                : Gdiplus::Color(255, pressed ? 231 : (hovered ? 238 : 246),
                                      pressed ? 239 : (hovered ? 243 : 250), 255);
            Gdiplus::SolidBrush fill(fillColor);
            Gdiplus::Pen border(primary
                ? Gdiplus::Color(255, 49, 100, 206)
                : Gdiplus::Color(255, 213, 222, 236), 1.0f);
            graphics.FillPath(&fill, &path);
            graphics.DrawPath(&border, &path);

            if (focused) {
                Gdiplus::Pen focus(Gdiplus::Color(255, 47, 99, 190), 1.8f);
                graphics.DrawPath(&focus, &path);
            }

            Gdiplus::FontFamily textFamily(L"Inter");
            const bool providerLink = dis->CtlID == 205 || dis->CtlID == 206;
            Gdiplus::Font textFont(&textFamily, providerLink ? 8.5f : 10.0f,
                                   Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
            Gdiplus::SolidBrush text(primary
                ? Gdiplus::Color(255, 255, 255, 255)
                : Gdiplus::Color(255, 45, 78, 128));
            Gdiplus::StringFormat format;
            format.SetAlignment(Gdiplus::StringAlignmentCenter);
            format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            const wchar_t* label = dis->CtlID == 202 ? L"Open Settings"
                : (dis->CtlID == 204 ? L"Continue"
                    : (dis->CtlID == 205 ? L"Get Groq API key" : L"Open Google AI Studio"));
            graphics.DrawString(label, -1, &textFont,
                Gdiplus::RectF(0.0f, 0.0f, static_cast<Gdiplus::REAL>(width),
                               static_cast<Gdiplus::REAL>(height)), &format, &text);
            return TRUE;
        }
        break;
    }
    case WM_SETCURSOR: {
        HWND control = reinterpret_cast<HWND>(wParam);
        const int id = GetDlgCtrlID(control);
        if (id == 202 || id == 204 || id == 205 || id == 206) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id == 205 || id == 206) {
            const wchar_t* url = id == 205
                ? L"https://console.groq.com/keys"
                : L"https://aistudio.google.com/app/apikey";
            ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        if (id == 202 || id == 204) {
            App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (app) app->MarkWelcomeShown();
            DestroyWindow(hwnd);
            if (app && id == 202) app->ShowSettingsWindow();
            return 0;
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP oldBmp = static_cast<HBITMAP>(SelectObject(memDC, memBmp));

        Gdiplus::Graphics graphics(memDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        Gdiplus::SolidBrush background(Gdiplus::Color(255, 243, 246, 251));
        graphics.FillRectangle(&background, 0, 0, static_cast<INT>(rc.right), static_cast<INT>(rc.bottom));

        Gdiplus::GraphicsPath panelPath;
        constexpr int panelRadius = 16;
        const int panelWidth = rc.right - 28;
        const int panelHeight = rc.bottom - 28;
        panelPath.AddArc(14, 14, panelRadius * 2, panelRadius * 2, 180, 90);
        panelPath.AddArc(14 + panelWidth - panelRadius * 2, 14,
                        panelRadius * 2, panelRadius * 2, 270, 90);
        panelPath.AddArc(14 + panelWidth - panelRadius * 2,
                        14 + panelHeight - panelRadius * 2,
                        panelRadius * 2, panelRadius * 2, 0, 90);
        panelPath.AddArc(14, 14 + panelHeight - panelRadius * 2,
                        panelRadius * 2, panelRadius * 2, 90, 90);
        panelPath.CloseFigure();
        Gdiplus::SolidBrush panelFill(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Pen panelBorder(Gdiplus::Color(255, 229, 234, 243), 1.0f);
        graphics.FillPath(&panelFill, &panelPath);
        graphics.DrawPath(&panelBorder, &panelPath);

        auto drawCard = [&graphics](int x, int y, int width, int height) {
            constexpr int radius = 12;
            Gdiplus::GraphicsPath path;
            path.AddArc(x, y, radius * 2, radius * 2, 180, 90);
            path.AddArc(x + width - radius * 2, y, radius * 2, radius * 2, 270, 90);
            path.AddArc(x + width - radius * 2, y + height - radius * 2,
                        radius * 2, radius * 2, 0, 90);
            path.AddArc(x, y + height - radius * 2, radius * 2, radius * 2, 90, 90);
            path.CloseFigure();
            Gdiplus::SolidBrush fill(Gdiplus::Color(255, 248, 250, 254));
            Gdiplus::Pen border(Gdiplus::Color(255, 229, 234, 243), 1.0f);
            graphics.FillPath(&fill, &path);
            graphics.DrawPath(&border, &path);
        };

        Gdiplus::FontFamily textFamily(L"Inter");
        Gdiplus::Font titleFont(&textFamily, 17.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        Gdiplus::Font subtitleFont(&textFamily, 9.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::Font sectionFont(&textFamily, 10.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        Gdiplus::Font bodyFont(&textFamily, 9.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::Font hintFont(&textFamily, 8.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush titleBrush(Gdiplus::Color(255, 27, 39, 62));
        Gdiplus::SolidBrush bodyBrush(Gdiplus::Color(255, 82, 96, 119));
        Gdiplus::SolidBrush accentBrush(Gdiplus::Color(255, 47, 99, 190));
        Gdiplus::StringFormat bodyFormat;

        graphics.DrawString(L"Start with Bangla voice typing", -1, &titleFont,
                            Gdiplus::PointF(32.0f, 28.0f), &titleBrush);
        graphics.DrawString(L"Bangla works without a key. Groq enables English; Gemini is optional.",
                            -1, &subtitleFont, Gdiplus::PointF(33.0f, 57.0f), &bodyBrush);

        const int cardWidth = rc.right - 60;
        drawCard(30, 86, cardWidth, 128);
        graphics.DrawString(L"BANGLA  ·  GOOGLE SPEECH", -1, &sectionFont,
                            Gdiplus::PointF(46.0f, 100.0f), &titleBrush);
        graphics.DrawString(L"Google speech works without a key. For optional Gemini transcription, create a key in Google AI Studio.",
            -1, &bodyFont, Gdiplus::RectF(46.0f, 126.0f,
            static_cast<Gdiplus::REAL>(rc.right - 238), 46.0f), &bodyFormat, &bodyBrush);

        drawCard(30, 228, cardWidth, 128);
        graphics.DrawString(L"ENGLISH  ·  GROQ API KEY", -1, &sectionFont,
                            Gdiplus::PointF(46.0f, 242.0f), &titleBrush);
        graphics.DrawString(L"1. Select Get Groq API Key and sign in.\n"
                            L"2. Create an API key and copy it.\n"
                            L"3. Paste it in Settings to enable English.",
            -1, &bodyFont, Gdiplus::RectF(46.0f, 268.0f,
            static_cast<Gdiplus::REAL>(rc.right - 238), 58.0f), &bodyFormat, &bodyBrush);

        Gdiplus::StringFormat hintFormat;
        hintFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        graphics.DrawString(L"Create keys on the provider websites, then paste them in Settings.", -1,
                            &hintFont, Gdiplus::RectF(32.0f, 367.0f,
                            static_cast<Gdiplus::REAL>(rc.right - 64), 22.0f),
                            &hintFormat, &accentBrush);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDC);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE: {
        App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (app) app->MarkWelcomeShown();
        DestroyWindow(hwnd);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void App::ShowWelcomeWindow() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WelcomeWndProc;
    wc.hInstance = m_hInstance;
    wc.lpszClassName = L"WelcomeWindowClass";
    wc.hbrBackground = CreateSolidBrush(RGB(243, 246, 251));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);

    RegisterClassW(&wc);

    constexpr int winW = 580;
    constexpr int winH = 500;
    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);

    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"WelcomeWindowClass", L"Welcome",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                (screenW - winW) / 2, (screenH - winH) / 2, winW, winH,
                                m_ui ? m_ui->GetHandle() : nullptr, nullptr, m_hInstance, nullptr);
    if (!hwnd) return;

    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    DWORD cornerPref = 2;
    DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));

    RECT client = {};
    GetClientRect(hwnd, &client);
    constexpr int margin = 26;
    constexpr int gap = 12;
    const int buttonWidth = (client.right - margin * 2 - gap) / 2;
    const int buttonY = 398;
    const int linkX = client.right - 180;
    const HFONT controlFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    HWND groqLink = CreateWindowExW(0, L"BUTTON", L"Get Groq API key",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY,
        linkX, 300, 134, 34, hwnd, reinterpret_cast<HMENU>(205), m_hInstance, nullptr);
    HWND geminiLink = CreateWindowExW(0, L"BUTTON", L"Open Google AI Studio",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY,
        linkX, 158, 134, 34, hwnd, reinterpret_cast<HMENU>(206), m_hInstance, nullptr);
    HWND settingsButton = CreateWindowExW(0, L"BUTTON", L"Open Settings",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY,
        margin, buttonY, buttonWidth, 40, hwnd, reinterpret_cast<HMENU>(202), m_hInstance, nullptr);
    HWND continueButton = CreateWindowExW(0, L"BUTTON", L"Continue",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY,
        margin + buttonWidth + gap, buttonY, buttonWidth, 40,
        hwnd, reinterpret_cast<HMENU>(204), m_hInstance, nullptr);

    SendMessageW(groqLink, WM_SETFONT, reinterpret_cast<WPARAM>(controlFont), TRUE);
    SendMessageW(geminiLink, WM_SETFONT, reinterpret_cast<WPARAM>(controlFont), TRUE);
    SendMessageW(settingsButton, WM_SETFONT, reinterpret_cast<WPARAM>(controlFont), TRUE);
    SendMessageW(continueButton, WM_SETFONT, reinterpret_cast<WPARAM>(controlFont), TRUE);
    SetFocus(settingsButton);
}


// ─── Settings Window WndProc ─────────────────────────────────────────────
LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wParam;
        SetTextColor(hdcStatic, RGB(26, 32, 44));
        SetBkMode(hdcStatic, TRANSPARENT);
        static HBRUSH s_bgBrush = CreateSolidBrush(RGB(255, 255, 255));
        return (LRESULT)s_bgBrush;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdcEdit = (HDC)wParam;
        SetTextColor(hdcEdit, RGB(40, 50, 70));
        SetBkColor(hdcEdit, RGB(250, 252, 255));
        static HBRUSH s_editBrush = CreateSolidBrush(RGB(250, 252, 255));
        return (LRESULT)s_editBrush;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (dis->CtlID == 109 || dis->CtlID == 110) { // Provider-specific API key links
            const int width = dis->rcItem.right - dis->rcItem.left;
            const int height = dis->rcItem.bottom - dis->rcItem.top;
            const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
            const bool focused = (dis->itemState & ODS_FOCUS) != 0;
            const bool hovered = (dis->itemState & ODS_HOTLIGHT) != 0;

            Gdiplus::Graphics graphics(dis->hDC);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            const int radius = height / 2;
            Gdiplus::GraphicsPath path;
            path.AddArc(0, 0, radius * 2, radius * 2, 180, 90);
            path.AddArc(width - radius * 2, 0, radius * 2, radius * 2, 270, 90);
            path.AddArc(width - radius * 2, height - radius * 2,
                        radius * 2, radius * 2, 0, 90);
            path.AddArc(0, height - radius * 2, radius * 2, radius * 2, 90, 90);
            path.CloseFigure();

            const Gdiplus::Color fillColor = pressed
                ? Gdiplus::Color(255, 221, 233, 250)
                : (hovered ? Gdiplus::Color(255, 231, 239, 252)
                           : Gdiplus::Color(255, 242, 246, 252));
            Gdiplus::SolidBrush fill(fillColor);
            Gdiplus::Pen border(Gdiplus::Color(255, 198, 213, 235), 1.0f);
            graphics.FillPath(&fill, &path);
            graphics.DrawPath(&border, &path);

            if (focused) {
                Gdiplus::Pen focus(Gdiplus::Color(255, 47, 99, 190), 1.8f);
                graphics.DrawPath(&focus, &path);
            }

            Gdiplus::FontFamily family(L"Inter");
            Gdiplus::Font font(&family, 9.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
            Gdiplus::SolidBrush text(Gdiplus::Color(255, 35, 75, 137));
            Gdiplus::StringFormat format;
            format.SetAlignment(Gdiplus::StringAlignmentCenter);
            format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            const wchar_t* label = dis->CtlID == 109
                ? L"Get Groq API key"
                : L"Get Gemini API key";
            graphics.DrawString(label, -1, &font,
                Gdiplus::RectF(0.0f, 0.0f, static_cast<Gdiplus::REAL>(width),
                               static_cast<Gdiplus::REAL>(height)),
                &format, &text);
            return TRUE;
        }
        if (dis->CtlID == 103 || dis->CtlID == 105 || dis->CtlID == 106) { // Preference toggles
            bool isChecked = (GetWindowLongPtrW(dis->hwndItem, GWLP_USERDATA) != 0);
            HDC hdc = dis->hDC;
            RECT rc = dis->rcItem;
            Gdiplus::Graphics graphics(hdc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            int r = h / 2;
            
            Gdiplus::GraphicsPath path;
            path.AddArc(0, 0, r * 2, r * 2, 180, 90);
            path.AddArc(w - r * 2, 0, r * 2, r * 2, 270, 90);
            path.AddArc(w - r * 2, h - r * 2, r * 2, r * 2, 0, 90);
            path.AddArc(0, h - r * 2, r * 2, r * 2, 90, 90);
            path.CloseFigure();

            if (isChecked) {
                Gdiplus::SolidBrush blueBrush(Gdiplus::Color(255, 49, 130, 206));
                graphics.FillPath(&blueBrush, &path);
                Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
                graphics.FillEllipse(&whiteBrush, w - r * 2 + 3, 3, r * 2 - 6, r * 2 - 6);
            } else {
                Gdiplus::SolidBrush grayBrush(Gdiplus::Color(255, 210, 215, 220));
                graphics.FillPath(&grayBrush, &path);
                Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
                graphics.FillEllipse(&whiteBrush, 3, 3, r * 2 - 6, r * 2 - 6);
            }
            return TRUE;
        }
        if (dis->CtlID == 108) { // Sound preview button
            HDC hdc = dis->hDC;
            RECT rc = dis->rcItem;
            Gdiplus::Graphics graphics(hdc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            Gdiplus::SolidBrush bg(Gdiplus::Color(255, 239, 244, 252));
            Gdiplus::Pen border(Gdiplus::Color(255, 210, 220, 235), 1.0f);
            Gdiplus::GraphicsPath path;
            const int r = 8;
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            path.AddArc(0, 0, r * 2, r * 2, 180, 90);
            path.AddArc(w - r * 2, 0, r * 2, r * 2, 270, 90);
            path.AddArc(w - r * 2, h - r * 2, r * 2, r * 2, 0, 90);
            path.AddArc(0, h - r * 2, r * 2, r * 2, 90, 90);
            path.CloseFigure();
            graphics.FillPath(&bg, &path);
            graphics.DrawPath(&border, &path);
            Gdiplus::FontFamily family(L"Inter");
            Gdiplus::Font font(&family, 9.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
            Gdiplus::SolidBrush text(Gdiplus::Color(255, 50, 90, 160));
            Gdiplus::StringFormat fmt;
            fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
            fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            graphics.DrawString(L"Preview", -1, &font,
                Gdiplus::RectF(0.0f, 0.0f, static_cast<Gdiplus::REAL>(w), static_cast<Gdiplus::REAL>(h)),
                &fmt, &text);
            return TRUE;
        }
        if (dis->CtlID == 104) { // Update button (owner-drawn)
            HDC hdc = dis->hDC;
            RECT rc = dis->rcItem;
            Gdiplus::Graphics graphics(hdc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            int r = 6; // slightly rounded

            Gdiplus::GraphicsPath path;
            path.AddArc(0, 0, r * 2, r * 2, 180, 90);
            path.AddArc(w - r * 2, 0, r * 2, r * 2, 270, 90);
            path.AddArc(w - r * 2, h - r * 2, r * 2, r * 2, 0, 90);
            path.AddArc(0, h - r * 2, r * 2, r * 2, 90, 90);
            path.CloseFigure();

            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, 235, 240, 245));
            graphics.FillPath(&bgBrush, &path);
            
            Gdiplus::Pen borderPen(Gdiplus::Color(255, 200, 210, 220), 1.0f);
            graphics.DrawPath(&borderPen, &path);

            // Icon
            Gdiplus::FontFamily iconFam(L"Segoe Fluent Icons");
            Gdiplus::Font iconFont(&iconFam, 10.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
            Gdiplus::SolidBrush darkBrush(Gdiplus::Color(255, 40, 50, 70));
            Gdiplus::StringFormat fmt;
            fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
            
            Gdiplus::RectF iconR(18.0f, 0.0f, 24.0f, static_cast<Gdiplus::REAL>(h));
            graphics.DrawString(L"\xE895", -1, &iconFont, iconR, &fmt, &darkBrush);

            Gdiplus::FontFamily textFam(L"Inter");
            Gdiplus::Font textFont(&textFam, 9.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
            Gdiplus::RectF textR(44.0f, 0.0f, static_cast<Gdiplus::REAL>(w - 54), static_cast<Gdiplus::REAL>(h));
            graphics.DrawString(L"Check updates", -1, &textFont, textR, &fmt, &darkBrush);
            return TRUE;
        }
        if (dis->CtlID == 1) { // Save button (owner-drawn)
            HDC hdc = dis->hDC;
            RECT rc = dis->rcItem;
            Gdiplus::Graphics graphics(hdc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            int r = h / 2;

            // Blue pill background
            Gdiplus::GraphicsPath path;
            path.AddArc(0, 0, r * 2, r * 2, 180, 90);
            path.AddArc(w - r * 2, 0, r * 2, r * 2, 270, 90);
            path.AddArc(w - r * 2, h - r * 2, r * 2, r * 2, 0, 90);
            path.AddArc(0, h - r * 2, r * 2, r * 2, 90, 90);
            path.CloseFigure();

            Gdiplus::SolidBrush blueBrush(Gdiplus::Color(255, 49, 100, 206));
            graphics.FillPath(&blueBrush, &path);

            // Floppy disk icon
            Gdiplus::FontFamily iconFam(L"Segoe Fluent Icons");
            Gdiplus::Font iconFont(&iconFam, 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
            Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::StringFormat fmt;
            fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            Gdiplus::RectF iconR(static_cast<Gdiplus::REAL>(w/2 - 35), 0.0f, 25.0f, static_cast<Gdiplus::REAL>(h));
            graphics.DrawString(L"\xE74E", -1, &iconFont, iconR, &fmt, &whiteBrush); // Save icon

            // "Save" text
            Gdiplus::FontFamily textFam(L"Inter");
            Gdiplus::Font textFont(&textFam, 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
            Gdiplus::RectF textR(static_cast<Gdiplus::REAL>(w/2 - 10), 0.0f, 60.0f, static_cast<Gdiplus::REAL>(h));
            graphics.DrawString(L"Save", -1, &textFont, textR, &fmt, &whiteBrush);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND: {
        if (LOWORD(wParam) == 109 || LOWORD(wParam) == 110) {
            const wchar_t* keyUrl = LOWORD(wParam) == 109
                ? L"https://console.groq.com/keys"
                : L"https://aistudio.google.com/app/apikey";
            ShellExecuteW(nullptr, L"open", keyUrl, nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        if (LOWORD(wParam) == 103 || LOWORD(wParam) == 105 || LOWORD(wParam) == 106) { // Toggle clicked
            HWND hToggle = (HWND)lParam;
            bool isChecked = (GetWindowLongPtrW(hToggle, GWLP_USERDATA) != 0);
            SetWindowLongPtrW(hToggle, GWLP_USERDATA, !isChecked);
            if (LOWORD(wParam) == 106) {
                SetWindowTextW(hToggle, isChecked ? L"Off" : L"On");
            }
            InvalidateRect(hToggle, nullptr, FALSE);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (LOWORD(wParam) == 108) { // Preview completion sound
            NotificationSound::Play(NotificationSound::UI_SOUND);
            return 0;
        }
        if (LOWORD(wParam) == 104) { // Update button
            Updater::UpdateInfo info = Updater::CheckForUpdates();
            if (!info.errorMessage.empty()) {
                MessageBoxW(hwnd, Utf8ToWideStr(info.errorMessage).c_str(), L"Update Check Failed", MB_ICONERROR);
            } else if (info.updateAvailable) {
                std::wstring updatePrompt = L"Version " + Utf8ToWideStr(info.latestVersion) + L" is available!\n\nDo you want to update now? The app will restart.";
                if (MessageBoxW(hwnd, updatePrompt.c_str(), L"Update Available", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                    if (!Updater::DownloadAndApplyUpdate(info.downloadUrl, hwnd)) {
                        MessageBoxW(hwnd, L"Failed to download or apply the update.", L"Update Error", MB_ICONERROR);
                    }
                }
            } else {
                MessageBoxW(hwnd, L"You are already on the latest version!", L"Up to date", MB_ICONINFORMATION);
            }
            return 0;
        }
        if (LOWORD(wParam) == 1) { // Save button
            HWND hGroq = GetDlgItem(hwnd, 101);
            HWND hGemini = GetDlgItem(hwnd, 102);
            HWND hStartup = GetDlgItem(hwnd, 103);
            HWND hGeminiToggle = GetDlgItem(hwnd, 105);
            HWND hSoundToggle = GetDlgItem(hwnd, 106);
            wchar_t bufGroq[512] = {0};
            wchar_t bufGemini[512] = {0};
            GetWindowTextW(hGroq, bufGroq, 512);
            GetWindowTextW(hGemini, bufGemini, 512);
            
            bool autoStart = (GetWindowLongPtrW(hStartup, GWLP_USERDATA) != 0);
            SetAutoStart(autoStart);

            bool geminiEnabled = (GetWindowLongPtrW(hGeminiToggle, GWLP_USERDATA) != 0);
            bool soundEnabled = (GetWindowLongPtrW(hSoundToggle, GWLP_USERDATA) != 0);
            const int soundPreset = NotificationSound::UI_SOUND;
            
            App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (app) {
                app->UpdateApiKeys(WideToUtf8Str(bufGroq), WideToUtf8Str(bufGemini));
                app->SetGeminiEnabled(geminiEnabled);
                app->UpdateCompletionSoundSettings(soundEnabled, soundPreset);
            }
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        
        // Double buffer
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

        Gdiplus::Graphics graphics(memDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, 244, 247, 252));
        graphics.FillRectangle(&bgBrush, 0, 0, (INT)rc.right, (INT)rc.bottom);
        auto drawCard = [&graphics](int x, int y, int width, int height) {
            constexpr int radius = 12;
            Gdiplus::GraphicsPath path;
            path.AddArc(x, y, radius * 2, radius * 2, 180, 90);
            path.AddArc(x + width - radius * 2, y, radius * 2, radius * 2, 270, 90);
            path.AddArc(x + width - radius * 2, y + height - radius * 2,
                        radius * 2, radius * 2, 0, 90);
            path.AddArc(x, y + height - radius * 2, radius * 2, radius * 2, 90, 90);
            path.CloseFigure();
            Gdiplus::SolidBrush fill(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::Pen border(Gdiplus::Color(255, 231, 235, 243), 1.0f);
            graphics.FillPath(&fill, &path);
            graphics.DrawPath(&border, &path);
        };
        drawCard(12, 70, rc.right - 24, 220);
        drawCard(12, 294, rc.right - 24, 166);

        // Title icon (blue circle with {})
        Gdiplus::SolidBrush iconBg(Gdiplus::Color(255, 230, 235, 255));
        graphics.FillEllipse(&iconBg, 20, 18, 32, 32);
        Gdiplus::FontFamily iconFam(L"Segoe Fluent Icons");
        Gdiplus::Font iconFont(&iconFam, 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush iconClr(Gdiplus::Color(255, 49, 80, 180));
        Gdiplus::StringFormat cfmt;
        cfmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        cfmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        graphics.DrawString(L"\xE713", -1, &iconFont, Gdiplus::RectF(20.0f, 18.0f, 32.0f, 32.0f), &cfmt, &iconClr);

        // Settings title and short orientation line.
        Gdiplus::FontFamily titleFam(L"Inter");
        Gdiplus::Font titleFont(&titleFam, 16.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush titleBrush(Gdiplus::Color(255, 20, 30, 50));
        graphics.DrawString(L"Settings", -1, &titleFont,
                            Gdiplus::PointF(60.0f, 18.0f), &titleBrush);
        Gdiplus::Font subtitleFont(&titleFam, 8.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush subtitleBrush(Gdiplus::Color(255, 86, 101, 124));
        graphics.DrawString(L"Voice typing preferences", -1, &subtitleFont,
                            Gdiplus::PointF(61.0f, 40.0f), &subtitleBrush);

        // App Version
        Gdiplus::Font versionFont(&titleFam, 9.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush versionBrush(Gdiplus::Color(255, 112, 126, 149));
        std::wstring wVer(Updater::CURRENT_VERSION.begin(), Updater::CURRENT_VERSION.end());
        graphics.DrawString(wVer.c_str(), -1, &versionFont, Gdiplus::PointF(rc.right - 65.0f, 28.0f), &versionBrush);

        // Separator line under title
        Gdiplus::Pen sepPen(Gdiplus::Color(255, 235, 240, 250), 1.0f);
        graphics.DrawLine(&sepPen, 20, 60, rc.right - 20, 60);

        // ── Section 1: Groq ──
        // Globe icon circle
        Gdiplus::SolidBrush greenBg(Gdiplus::Color(255, 220, 245, 230));
        graphics.FillEllipse(&greenBg, 20, 75, 28, 28);
        Gdiplus::SolidBrush greenClr(Gdiplus::Color(255, 50, 160, 100));
        Gdiplus::Font smallIcon(&iconFam, 10.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        graphics.DrawString(L"\xE774", -1, &smallIcon, Gdiplus::RectF(20.0f, 75.0f, 28.0f, 28.0f), &cfmt, &greenClr); // Globe

        Gdiplus::Font labelFont(&titleFam, 10.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush labelBrush(Gdiplus::Color(255, 30, 40, 60));
        graphics.DrawString(L"English recognition · Groq API key", -1, &labelFont,
                            Gdiplus::PointF(55.0f, 80.0f), &labelBrush);

        // Input field border (rounded rect)
        Gdiplus::GraphicsPath fieldPath1;
        int fR = 8;
        int fX = 20, fY = 110, fW = rc.right - 40, fH = 38;
        fieldPath1.AddArc(fX, fY, fR*2, fR*2, 180, 90);
        fieldPath1.AddArc(fX + fW - fR*2, fY, fR*2, fR*2, 270, 90);
        fieldPath1.AddArc(fX + fW - fR*2, fY + fH - fR*2, fR*2, fR*2, 0, 90);
        fieldPath1.AddArc(fX, fY + fH - fR*2, fR*2, fR*2, 90, 90);
        fieldPath1.CloseFigure();
        Gdiplus::Pen fieldPen(Gdiplus::Color(255, 210, 220, 240), 1.2f);
        graphics.DrawPath(&fieldPen, &fieldPath1);

        // ── Section 2: Gemini ──
        Gdiplus::SolidBrush greenBg2(Gdiplus::Color(255, 220, 245, 230));
        graphics.FillEllipse(&greenBg2, 20, 165, 28, 28);
        Gdiplus::FontFamily bnFam(L"Hind Siliguri");
        Gdiplus::Font bnIcon(&bnFam, 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        graphics.DrawString(L"\x0985", -1, &bnIcon, Gdiplus::RectF(20.0f, 165.0f, 28.0f, 28.0f), &cfmt, &greenClr); // Bengali letter

        graphics.DrawString(L"Bangla recognition · Gemini API key", -1, &labelFont,
                            Gdiplus::PointF(55.0f, 170.0f), &labelBrush);

        // Input field border 2
        Gdiplus::GraphicsPath fieldPath2;
        int f2Y = 200;
        fieldPath2.AddArc(fX, f2Y, fR*2, fR*2, 180, 90);
        fieldPath2.AddArc(fX + fW - fR*2, f2Y, fR*2, fR*2, 270, 90);
        fieldPath2.AddArc(fX + fW - fR*2, f2Y + fH - fR*2, fR*2, fR*2, 0, 90);
        fieldPath2.AddArc(fX, f2Y + fH - fR*2, fR*2, fR*2, 90, 90);
        fieldPath2.CloseFigure();
        graphics.DrawPath(&fieldPen, &fieldPath2);

        // ── Section 3: Use Gemini API ──
        Gdiplus::SolidBrush orangeBg(Gdiplus::Color(255, 255, 242, 225));
        graphics.FillEllipse(&orangeBg, 20, 252, 28, 28);
        Gdiplus::SolidBrush orangeClr(Gdiplus::Color(255, 225, 120, 30));
        graphics.DrawString(L"\xE71D", -1, &smallIcon, Gdiplus::RectF(20.0f, 252.0f, 28.0f, 28.0f), &cfmt, &orangeClr); // VPN / Key icon

        graphics.DrawString(L"Use Gemini for Bangla", -1, &labelFont,
                            Gdiplus::PointF(55.0f, 250.0f), &labelBrush);

        Gdiplus::Font subFont(&titleFam, 9.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::SolidBrush subBrush(Gdiplus::Color(255, 88, 103, 126));
        graphics.DrawString(L"Gemini needs a key. With it off, Google handles Bangla.", -1, &subFont,
                            Gdiplus::PointF(55.0f, 269.0f), &subBrush);

        // ── Section 4: Run on Startup ──
        // Rocket icon circle (purple)
        Gdiplus::SolidBrush purpleBg(Gdiplus::Color(255, 235, 225, 250));
        graphics.FillEllipse(&purpleBg, 20, 302, 28, 28);
        Gdiplus::SolidBrush purpleClr(Gdiplus::Color(255, 130, 80, 200));
        graphics.DrawString(L"\xE7C1", -1, &smallIcon, Gdiplus::RectF(20.0f, 302.0f, 28.0f, 28.0f), &cfmt, &purpleClr); // Send/rocket

        graphics.DrawString(L"Run on startup", -1, &labelFont,
                            Gdiplus::PointF(55.0f, 300.0f), &labelBrush);
        graphics.DrawString(L"Start the app when you sign in.", -1, &subFont,
                            Gdiplus::PointF(55.0f, 319.0f), &subBrush);

        // ── Section 5: Completion sound ──
        Gdiplus::SolidBrush soundBg(Gdiplus::Color(255, 230, 238, 252));
        graphics.FillEllipse(&soundBg, 20, 355, 28, 28);
        Gdiplus::SolidBrush soundClr(Gdiplus::Color(255, 70, 105, 175));
        graphics.DrawString(L"\xE8D6", -1, &smallIcon,
            Gdiplus::RectF(20.0f, 355.0f, 28.0f, 28.0f), &cfmt, &soundClr);
        graphics.DrawString(L"Completion sound", -1, &labelFont,
                            Gdiplus::PointF(55.0f, 353.0f), &labelBrush);
        graphics.DrawString(L"Play the selected cue when text is delivered.", -1, &subFont,
                            Gdiplus::PointF(55.0f, 372.0f), &subBrush);
        const bool soundEnabled = GetWindowLongPtrW(GetDlgItem(hwnd, 106), GWLP_USERDATA) != 0;
        graphics.DrawString(soundEnabled ? L"On" : L"Off", -1, &subFont,
                            Gdiplus::PointF(static_cast<Gdiplus::REAL>(rc.right - 92), 355.0f), &subBrush);
        graphics.DrawString(L"Sound", -1, &subFont,
                            Gdiplus::PointF(26.0f, 407.0f), &labelBrush);

        // Divider above the secondary actions.
        graphics.DrawLine(&sepPen, 20, 465, rc.right - 20, 465);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDC);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}



App::App(HINSTANCE hInstance) : m_hInstance(hInstance) {}

App::~App() = default;

bool App::Initialize() {
    m_config = std::make_unique<Config>();
    m_config->LoadFromFile(Config::GetDefaultConfigPath());

    m_recorder = std::make_unique<Recorder>();

    m_transcriber = std::make_unique<Transcriber>(m_config->GetGroqApiKey(), m_config->GetGeminiApiKey());
    std::string engineStr = m_config->GetSTTEngine();
    if (engineStr == "groq") m_transcriber->SetEngine(STTEngine::GROQ);
    else if (engineStr == "google") m_transcriber->SetEngine(STTEngine::GOOGLE);
    else if (engineStr == "gemini") m_transcriber->SetEngine(STTEngine::GEMINI);
    else m_transcriber->SetEngine(STTEngine::AUTO);

    m_paster = std::make_unique<Paster>();
    m_paster->SetAutoPaste(m_config->IsAutoPasteEnabled());

    m_ui = std::make_unique<UI>(m_hInstance);
    if (!m_ui->Create()) {
        return false;
    }

    m_indicator = std::make_unique<Indicator>(m_hInstance);
    if (!m_indicator->Create()) {
        return false;
    }

    m_ui->Show();
    m_ui->SetState(static_cast<int>(m_state));

    if (m_config->GetGroqApiKey().empty() && !m_config->HasSeenWelcome()) {
        ShowWelcomeWindow();
    }

    return true;
}

void App::ToggleRecording() {
    switch (m_state) {
        case AppState::READY:
        case AppState::DONE:
            StartRecording();
            break;
        case AppState::RECORDING:
            StopRecordingAndTranscribe();
            break;
        case AppState::PROCESSING:
            break;
    }
}

void App::OnRecordButtonClick() {
    ToggleRecording();
}

void App::ToggleLanguage() {
    if (m_langMode == LanguageMode::BANGLA) {
        if (!m_config || !m_config->HasGroqApiKey()) {
            const int result = MessageBoxW(m_ui ? m_ui->GetHandle() : nullptr,
                L"English dictation needs a Groq API key. Bangla works without one.\n\nWould you like to open Settings?",
                L"Groq API key needed", MB_YESNO | MB_ICONINFORMATION);
            if (result == IDYES) ShowSettingsWindow();
            return;
        }
        m_langMode = LanguageMode::ENGLISH;
    } else {
        m_langMode = LanguageMode::BANGLA;
    }
    
    // Tell UI to update its indicator
    m_ui->SetLanguageMode(static_cast<int>(m_langMode));
    
    // Update the tiny indicator if it's currently showing
    if (m_state == AppState::RECORDING && m_indicator) {
        m_indicator->Show(m_langMode == LanguageMode::BANGLA);
    }
    
    // Play a system beep to confirm
    MessageBeep(MB_OK);
}

void App::MarkWelcomeShown() {
    m_config->SetWelcomeShown(true);
    m_config->Save();
}


void App::UpdateApiKeys(const std::string& groq, const std::string& gemini) {
    m_config->SetGroqApiKey(groq);
    m_config->SetGeminiApiKey(gemini);
    m_config->Save();
    
    m_transcriber->SetGroqApiKey(groq);
    m_transcriber->SetGeminiApiKey(gemini);
}

void App::SetGeminiEnabled(bool enable) {
    m_config->SetGeminiEnabled(enable);
    m_config->Save();
}

void App::UpdateCompletionSoundSettings(bool enabled, int preset) {
    m_config->SetCompletionSoundEnabled(enabled);
    m_config->SetCompletionSound(preset);
    m_config->Save();
}

void App::ShowSettingsWindow() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = m_hInstance;
    wc.lpszClassName = L"SettingsWindowClass";
    wc.hbrBackground = CreateSolidBrush(RGB(255, 255, 255));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    
    RegisterClassW(&wc);
    
    int winW = 500, winH = 640;
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SettingsWindowClass", L"Settings",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                (screenW - winW) / 2, (screenH - winH) / 2, winW, winH,
                                m_ui ? m_ui->GetHandle() : nullptr, nullptr, m_hInstance, nullptr);
    if (!hwnd) return;

    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    // DWM rounded corners
    DWORD cornerPref = 2;
    DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));
    
    // Create Inter font for controls
    HFONT hFont = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, L"Inter");

    RECT clientArea = {};
    GetClientRect(hwnd, &clientArea);
    constexpr int keyButtonWidth = 130;
    constexpr int keyButtonRightInset = 24;
    const int keyLinkX = clientArea.right - keyButtonRightInset - keyButtonWidth;

    HWND hGroq = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", Utf8ToWideStr(m_config->GetGroqApiKey()).c_str(),
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
                                 28, 117, winW - 85, 28, hwnd, (HMENU)101, m_hInstance, nullptr);
    CreateWindowExW(0, L"BUTTON", L"Get Groq API key",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                    keyLinkX, 76, keyButtonWidth, 24, hwnd, (HMENU)109, m_hInstance, nullptr);

    HWND hGemini = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", Utf8ToWideStr(m_config->GetGeminiApiKey()).c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
                                   28, 207, winW - 85, 28, hwnd, (HMENU)102, m_hInstance, nullptr);
    CreateWindowExW(0, L"BUTTON", L"Get Gemini API key",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                    keyLinkX, 166, keyButtonWidth, 24, hwnd, (HMENU)110, m_hInstance, nullptr);

    // Gemini API Enable Toggle
    HWND hGeminiToggle = CreateWindowExW(0, L"BUTTON", L"",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         winW - 80, 255, 46, 22, hwnd, (HMENU)105, m_hInstance, nullptr);
    
    SetWindowLongPtrW(hGeminiToggle, GWLP_USERDATA, m_config->IsGeminiEnabled() ? 1 : 0);

    // Auto-Start Toggle
    HWND hStartup = CreateWindowExW(0, L"BUTTON", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                    winW - 80, 305, 46, 22, hwnd, (HMENU)103, m_hInstance, nullptr);
    
    SetWindowLongPtrW(hStartup, GWLP_USERDATA, IsAutoStartEnabled() ? 1 : 0);

    HWND hSoundToggle = CreateWindowExW(0, L"BUTTON",
                                        m_config->IsCompletionSoundEnabled() ? L"On" : L"Off",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                        winW - 80, 358, 46, 22, hwnd, (HMENU)106, m_hInstance, nullptr);
    SetWindowLongPtrW(hSoundToggle, GWLP_USERDATA,
                      m_config->IsCompletionSoundEnabled() ? 1 : 0);

    HWND hSoundPreset = CreateWindowExW(0, L"STATIC", L"UI sound 4",
                                        WS_CHILD | WS_VISIBLE,
                                        26, 427, 270, 30, hwnd, (HMENU)107, m_hInstance, nullptr);

    CreateWindowExW(0, L"BUTTON", L"",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         310, 427, 130, 30, hwnd, (HMENU)108, m_hInstance, nullptr);

    // Save Button (owner-drawn blue pill)
    CreateWindowExW(0, L"BUTTON", L"",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                   26, 485, 180, 34, hwnd, (HMENU)104, m_hInstance, nullptr);

    CreateWindowExW(0, L"BUTTON", L"Save",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                 winW - 206, 530, 180, 40, hwnd, (HMENU)1, m_hInstance, nullptr);
                    
    SendMessageW(hGroq, WM_SETFONT, (WPARAM)hFont, TRUE);
    SendMessageW(hGemini, WM_SETFONT, (WPARAM)hFont, TRUE);
    SendMessageW(hSoundPreset, WM_SETFONT, (WPARAM)hFont, TRUE);
}

void App::StartRecording() {
    if (m_recorder->StartRecording()) {
        m_state = AppState::RECORDING;
        m_ui->SetState(static_cast<int>(m_state));
        m_ui->SetStatusText(L"Listening...");
        m_ui->SetResultText(L"");
        
        if (m_indicator) {
            m_indicator->Show(m_langMode == LanguageMode::BANGLA);
        }
    } else {
        HandleError(L"Failed to start microphone.");
    }
}

void App::StopRecordingAndTranscribe() {
    m_recorder->StopRecording();
    
    if (m_indicator) {
        m_indicator->Hide();
    }
    
    auto pcmData = m_recorder->GetPCMData();
    float duration = WavUtils::GetDurationSeconds(pcmData.size());

    if (duration < 0.5f) {
        HandleError(L"Recording too short.");
        return;
    }

    m_state = AppState::PROCESSING;
    m_ui->SetState(static_cast<int>(m_state));
    m_ui->SetStatusText(L"Processing...");

    // Route audio based on current language mode
    if (m_langMode == LanguageMode::ENGLISH) {
        m_transcriber->SetEngine(STTEngine::GROQ);
    } else {
        if (m_config->IsGeminiEnabled() && !m_config->GetGeminiApiKey().empty()) {
            m_transcriber->SetEngine(STTEngine::GEMINI);
        } else {
            m_transcriber->SetEngine(STTEngine::GOOGLE);
        }
    }

    m_transcriber->TranscribeAsync(pcmData, m_ui->GetHandle());
}

void App::OnTranscriptionComplete() {
    bool success = m_transcriber->WasSuccessful();
    if (success) {
        std::wstring text = m_transcriber->GetLastResult();
        m_state = AppState::DONE;
        m_ui->SetState(static_cast<int>(m_state));
        m_ui->SetStatusText(L"Done");
        m_ui->SetResultText(text);

        const bool outputSucceeded = m_paster->PasteText(text);
        if (outputSucceeded) {
            m_ui->SetStatusText(m_paster->IsAutoPasteEnabled()
                ? L"Pasted"
                : L"Copied to clipboard");
            if (m_config->IsCompletionSoundEnabled()) {
                NotificationSound::Play(m_config->GetCompletionSound());
            }
        } else {
            m_ui->ShowError(L"Could not copy or paste the transcription.");
        }
    } else {
        std::wstring err = m_transcriber->GetLastError();
        HandleError(err.empty() ? L"Transcription failed." : err);
    }
}

void App::HandleError(const std::wstring& message) {
    m_state = AppState::READY;
    m_ui->SetState(static_cast<int>(m_state));
    m_ui->ShowError(message);
}

HWND App::GetWindowHandle() const {
    return m_ui ? m_ui->GetHandle() : nullptr;
}

AppState App::GetState() const {
    return m_state;
}

LanguageMode App::GetLanguageMode() const {
    return m_langMode;
}

#include "ThemeUtil.h"

#include <uxtheme.h>
#include <vssym32.h>

#include <algorithm>

namespace fur {

UINT DpiOfWindow(HWND window)
{
    UINT dpi = window != nullptr ? GetDpiForWindow(window) : 0;
    if (dpi == 0) {
        dpi = GetDpiForSystem();
    }
    if (dpi == 0) {
        dpi = 96;
    }
    return dpi;
}

HFONT CreateUiFont(UINT dpi)
{
    NONCLIENTMETRICSW metrics = {};
    metrics.cbSize = sizeof(metrics);
    typedef BOOL(WINAPI* GetSystemParametersInfoForDpiFn)(UINT, UINT, PVOID, UINT, UINT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    GetSystemParametersInfoForDpiFn getForDpi = user32 == nullptr ? nullptr :
        reinterpret_cast<GetSystemParametersInfoForDpiFn>(GetProcAddress(user32, "SystemParametersInfoForDpi"));
    BOOL obtained = FALSE;
    if (getForDpi != nullptr && dpi != 0) {
        obtained = getForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
    } else {
        obtained = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
        if (obtained && dpi != 0 && dpi != 96) {
            metrics.lfMessageFont.lfHeight = MulDiv(metrics.lfMessageFont.lfHeight, static_cast<int>(dpi), 96);
            metrics.lfMessageFont.lfWidth = MulDiv(metrics.lfMessageFont.lfWidth, static_cast<int>(dpi), 96);
        }
    }
    if (obtained) {
        HFONT created = CreateFontIndirectW(&metrics.lfMessageFont);
        if (created != nullptr) {
            return created;
        }
    }
    return static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
}

SIZE MeasureUiButton(HWND reference, const std::wstring& text, UINT dpi, HFONT font)
{
    SIZE size = {};
    HDC dc = reference != nullptr ? GetDC(reference) : GetDC(nullptr);
    if (dc == nullptr) {
        size.cx = MulDiv(140, static_cast<int>(dpi), 96);
        size.cy = MulDiv(23, static_cast<int>(dpi), 96);
        return size;
    }
    HGDIOBJ previous = SelectObject(dc, font);
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    HTHEME theme = reference != nullptr ? OpenThemeData(reference, L"BUTTON") : nullptr;
    if (theme != nullptr) {
        RECT rect = {};
        SIZE themed = {};
        if (SUCCEEDED(GetThemeTextExtent(theme, dc, BP_PUSHBUTTON, PBS_NORMAL, text.c_str(),
                                        static_cast<int>(text.size()), DT_SINGLELINE | DT_CENTER | DT_VCENTER,
                                        nullptr, &rect))) {
            themed.cx = rect.right - rect.left;
            themed.cy = rect.bottom - rect.top;
        }
        CloseThemeData(theme);
        size.cx = std::max(size.cx, themed.cx);
        size.cy = std::max(size.cy, themed.cy);
    }
    SelectObject(dc, previous);
    ReleaseDC(reference, dc);
    const int padding = MulDiv(14, static_cast<int>(dpi), 96);
    size.cx += padding * 2;
    const int minimumHeight = MulDiv(23, static_cast<int>(dpi), 96);
    size.cy = std::max(static_cast<int>(size.cy), minimumHeight);
    return size;
}

}

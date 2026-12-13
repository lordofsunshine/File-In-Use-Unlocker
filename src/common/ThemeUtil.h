#pragma once

#include <windows.h>
#include <string>

namespace fur {

UINT DpiOfWindow(HWND window);
HFONT CreateUiFont(UINT dpi);
SIZE MeasureUiButton(HWND reference, const std::wstring& text, UINT dpi, HFONT font);

}

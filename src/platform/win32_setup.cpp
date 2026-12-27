#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include "desktop_setup.hpp"

#include <algorithm>

namespace id4::setup {
namespace {

std::vector<fs::path> choose(HWND owner, bool folder) {
    std::vector<fs::path> paths;
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) return paths;
    FILEOPENDIALOGOPTIONS flags{};
    dialog->GetOptions(&flags);
    dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_DONTADDTORECENT |
                       FOS_PATHMUSTEXIST | (folder ? FOS_PICKFOLDERS : FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST));
    dialog->SetTitle(folder ? L"Choose a POWERDS folder" : L"Choose Mission Disks or an HD recipe");
    if (!folder) {
        const COMDLG_FILTERSPEC filters[] = {
            {L"Mission Disks and HD recipes", L"*.exe;*.id4recipe"}, {L"All files", L"*.*"}};
        dialog->SetFileTypes(2, filters);
    }
    IShellItemArray* items = nullptr;
    if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResults(&items))) {
        DWORD n = 0;
        items->GetCount(&n);
        for (DWORD i = 0; i < n; ++i) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(items->GetItemAt(i, &item))) {
                PWSTR name = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                    paths.emplace_back(name);
                    CoTaskMemFree(name);
                }
                item->Release();
            }
        }
        items->Release();
    }
    dialog->Release();
    return paths;
}

COLORREF color(unsigned c) { return RGB(c >> 16, c >> 8, c); }

struct Window {
    Setup& setup;
    Button pressed = Button::inactive;
    HWND hwnd = nullptr;
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ old = nullptr;
    void* pixels = nullptr;
    int width = panelWidth, height = panelHeight;

    bool createSurface() {
        BITMAPINFO bmi{};
        auto& h = bmi.bmiHeader;
        h.biSize = sizeof(h);
        h.biWidth = width;
        h.biHeight = -height;
        h.biPlanes = 1;
        h.biBitCount = 32;
        bitmap = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!dc || !bitmap || !pixels) return false;
        old = SelectObject(dc, bitmap);
        return true;
    }
    ~Window() {
        if (old) SelectObject(dc, old);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }

    void render() {
        if (!setup.redraw()) return;
        const auto& panel = setup.panel();
        BITMAPINFO info{};
        auto& h = info.bmiHeader;
        h.biSize = sizeof(h);
        h.biWidth = panelWidth;
        h.biHeight = -panelHeight;
        h.biPlanes = 1;
        h.biBitCount = 32;
        SetStretchBltMode(dc,HALFTONE);
        SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,0,0,width,height,0,0,panelWidth,panelHeight,
                      panel.pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        // Rasterize type at native display resolution, including high DPI.
        int saved = SaveDC(dc);
        SetMapMode(dc,MM_ANISOTROPIC);
        SetWindowExtEx(dc,panelWidth,panelHeight,nullptr);
        SetViewportExtEx(dc,width,height,nullptr);
        SetBkMode(dc, TRANSPARENT);
        for (const auto& label : panel.labels) {
            const auto& r = label.bounds;
            auto font = CreateFontW(-label.size, 0, 0, 0, label.bold ? FW_BOLD : FW_NORMAL,
                FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
                ANTIALIASED_QUALITY,DEFAULT_PITCH,label.mono ? L"Consolas" : L"Segoe UI");
            auto previous = SelectObject(dc, font);
            auto str = nativePath(label.text).wstring();
            SetTextColor(dc, color(label.rgb));
            RECT rect{r.x,r.y,r.x+r.w,r.y+r.h};
            auto flags = DT_NOPREFIX | DT_END_ELLIPSIS | (label.center ? DT_CENTER : DT_LEFT);
            if (r.h > 2 * label.size && !label.center) {
                RECT measure{0,0,r.w,0};
                DrawTextW(dc,str.c_str(),-1,&measure,flags | DT_WORDBREAK | DT_CALCRECT);
                rect.top += std::max(0L,(r.h-measure.bottom)/2);
                flags |= DT_WORDBREAK;
            } else flags |= DT_SINGLELINE | DT_VCENTER;
            DrawTextW(dc,str.c_str(),-1,&rect,flags);
            SelectObject(dc, previous);
            DeleteObject(font);
        }
        RestoreDC(dc, saved);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void activate(Button button) {
        if (!setup.enabled(button)) return;
        setup.press(button);
        if (button == Button::folder || button == Button::files)
            setup.select(choose(hwnd, button == Button::folder));
    }
    void key(WPARAM code) {
        switch (code) {
        case VK_ESCAPE: setup.cancel(); break;
        case VK_TAB: setup.focusNext(GetKeyState(VK_SHIFT) < 0); break;
        case VK_RETURN: case VK_SPACE:
            activate(setup.focused() == Button::inactive ? Button::prepare : setup.focused());
            break;
        case 'T': activate(Button::picture); break;
        case 'S': activate(Button::sound); break;
        case 'F': activate(Button::folder); break;
        case 'O': activate(Button::files); break;
        case 'V':
            if (GetKeyState(VK_CONTROL) < 0 && setup.enabled(Button::files) && OpenClipboard(hwnd)) {
                std::string text;
                auto handle = GetClipboardData(CF_UNICODETEXT);
                if (handle) {
                    auto* path = static_cast<const wchar_t*>(GlobalLock(handle));
                    if (path) {
                        const auto length = wcsnlen(path, std::min<size_t>(GlobalSize(handle)/sizeof(wchar_t),32768));
                        if (length < 32768) text = pathText(std::wstring(path,length));
                        GlobalUnlock(handle);
                    }
                }
                CloseClipboard();
                setup.paste(text);
            }
            break;
        }
    }
};

LRESULT CALLBACK dispatch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* w = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!w) return DefWindowProcW(hwnd,msg,wp,lp);
    const int x = GET_X_LPARAM(lp) * panelWidth / w->width;
    const int y = GET_Y_LPARAM(lp) * panelHeight / w->height;
    switch (msg) {
    case WM_KEYDOWN:
        if (!(lp & (1L<<30))) w->key(wp);
        break;
    case WM_MOUSEMOVE: {
        w->setup.hover(x,y);
        TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&tracking);
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(w->setup.at(x,y) != Button::inactive ? 32649 : 32512)));
        break;
    }
    case WM_MOUSELEAVE: w->setup.hover(-1,-1); break;
    case WM_LBUTTONDOWN:
        w->pressed = w->setup.at(x,y);
        SetCapture(hwnd);
        break;
    case WM_LBUTTONUP: {
        auto button = w->pressed;
        w->pressed = Button::inactive;
        ReleaseCapture();
        if (button == w->setup.at(x,y)) w->activate(button);
        break;
    }
    case WM_DROPFILES: {
        auto files = reinterpret_cast<HDROP>(wp);
        auto n = DragQueryFileW(files, 0xffffffff, nullptr, 0);
        std::vector<fs::path> paths;
        for (UINT i = 0; i < n; ++i) {
            auto length = DragQueryFileW(files,i,nullptr,0);
            std::vector<wchar_t> buf(length + 1);
            if (DragQueryFileW(files,i,buf.data(),length+1)) paths.emplace_back(buf.data());
        }
        DragFinish(files);
        w->setup.select(std::move(paths));
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd,&ps);
        BitBlt(dc,0,0,w->width,w->height,w->dc,0,0,SRCCOPY);
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: w->setup.poll(); break;
    case WM_CLOSE: w->setup.cancel(); break;
    default: return DefWindowProcW(hwnd,msg,wp,lp);
    }
    w->render();
    return 0;
}
} // namespace

bool showSetup(Setup& setup) {
    Window w{setup};
    w.dc = CreateCompatibleDC(nullptr);
    if (!w.dc) return false;
    WNDCLASSW wc{};
    wc.lpfnWndProc = dispatch;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"OpenID4MissionDisksSetup";
    RegisterClassW(&wc);
    RECT area{0,0,1024,768};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    const double scale = std::clamp(std::min((area.right-area.left-24.)/panelWidth,
        (area.bottom-area.top-64.)/panelHeight), .5, std::max(1.,GetDeviceCaps(w.dc,LOGPIXELSX)/96.));
    w.width = int(panelWidth*scale+.5);
    w.height = int(panelHeight*scale+.5);
    if (!w.createSurface()) return false;
    RECT box{0,0,w.width,w.height};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&box,style,FALSE);
    const int width = box.right-box.left, height = box.bottom-box.top;
    w.hwnd = CreateWindowExW(WS_EX_ACCEPTFILES,wc.lpszClassName,L"OpenID4MissionDisks — Mission Disk setup",
        style,(area.right+area.left-width)/2,(area.bottom+area.top-height)/2,width,height,
        nullptr,nullptr,wc.hInstance,nullptr);
    if (!w.hwnd) return false;
    SetWindowLongPtrW(w.hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&w));
    w.render();
    ShowWindow(w.hwnd,SW_SHOW);
    SetTimer(w.hwnd,1,25,nullptr);
    const auto com = CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    MSG msg{};
    while (!setup.done() && GetMessageW(&msg,nullptr,0,0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    KillTimer(w.hwnd,1);
    DestroyWindow(w.hwnd);
    return true;
}
} // namespace id4::setup

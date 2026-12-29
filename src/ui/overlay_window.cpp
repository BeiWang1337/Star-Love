#include "ui/overlay_window.hpp"
#include "ui/theme.hpp"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include <dwmapi.h>
#include <chrono>
#include <thread>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace star::ui {

OverlayWindow::~OverlayWindow() {
    destroy();
}

LRESULT CALLBACK OverlayWindow::wndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }

    auto* self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    switch (msg) {
        case WM_SIZE:
            if (self && self->device_ && wParam != SIZE_MINIMIZED) {
                self->cleanupRenderTarget();
                self->swapChain_->ResizeBuffers(0, LOWORD(lParam), HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
                self->width_ = LOWORD(lParam);
                self->height_ = HIWORD(lParam);
                self->createRenderTarget();
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
}

bool OverlayWindow::create(int width, int height) {
    width_  = (width > 0) ? width : GetSystemMetrics(SM_CXSCREEN);
    height_ = (height > 0) ? height : GetSystemMetrics(SM_CYSCREEN);

    wc_.cbSize = sizeof(WNDCLASSEXW);
    wc_.style = CS_CLASSDC;
    wc_.lpfnWndProc = wndProc;
    wc_.hInstance = GetModuleHandleW(nullptr);
    wc_.lpszClassName = L"StarLoveOverlayClass";
    RegisterClassExW(&wc_);

    DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    hwnd_ = CreateWindowExW(
        exStyle,
        wc_.lpszClassName,
        L"Star-Love Overlay",
        WS_POPUP,
        0, 0, width_, height_,
        nullptr, nullptr, wc_.hInstance, nullptr
    );
    if (!hwnd_) return false;

    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    SetLayeredWindowAttributes(hwnd_, RGB(0, 0, 0), 255, LWA_ALPHA);

    MARGINS margins = {-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd_, &margins);

    if (!createD3D11Device()) {
        destroy();
        return false;
    }

    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd_);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // 避免在桌面/工作目录生成 imgui.ini

    applyDarkTheme();
    loadChineseFonts(16.0f);

    ImGui_ImplWin32_Init(hwnd_);
    ImGui_ImplDX11_Init(device_, context_);
    return true;
}

void OverlayWindow::destroy() {
    if (ImGui::GetCurrentContext()) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    cleanupD3D11();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (wc_.lpszClassName) {
        UnregisterClassW(wc_.lpszClassName, wc_.hInstance);
        wc_.lpszClassName = nullptr;
    }
}

bool OverlayWindow::createD3D11Device() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = static_cast<UINT>(width_);
    sd.BufferDesc.Height = static_cast<UINT>(height_);
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 0;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd_;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL featureLevel{};
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION,
        &sd, &swapChain_, &device_, &featureLevel, &context_);
    if (FAILED(hr)) return false;

    createRenderTarget();
    return rtv_ != nullptr;
}

void OverlayWindow::createRenderTarget() {
    ID3D11Texture2D* backBuf = nullptr;
    if (SUCCEEDED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuf))) && backBuf) {
        device_->CreateRenderTargetView(backBuf, nullptr, &rtv_);
        backBuf->Release();
    }
}

void OverlayWindow::cleanupRenderTarget() {
    if (rtv_) {
        rtv_->Release();
        rtv_ = nullptr;
    }
}

void OverlayWindow::cleanupD3D11() {
    cleanupRenderTarget();
    if (swapChain_) { swapChain_->Release(); swapChain_ = nullptr; }
    if (context_) { context_->Release(); context_ = nullptr; }
    if (device_) { device_->Release(); device_ = nullptr; }
}

void OverlayWindow::setClickThrough(bool enable) {
    if (!hwnd_ || clickThrough_ == enable) return;
    clickThrough_ = enable;
    LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    if (enable) {
        style |= (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    } else {
        style &= ~(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    }
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, style);
    if (!enable) {
        SetForegroundWindow(hwnd_);
    }
}

bool OverlayWindow::pumpMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (msg.message == WM_QUIT) return false;
    }
    return true;
}

void OverlayWindow::beginFrame(bool menuOpen) {
    setClickThrough(!menuOpen);
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
}

void OverlayWindow::endFrame(int fpsLimit) {
    ImGui::Render();
    const float clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    context_->OMSetRenderTargets(1, &rtv_, nullptr);
    context_->ClearRenderTargetView(rtv_, clearColor);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    swapChain_->Present(0, 0);

    if (fpsLimit > 0) {
        static auto nextFrame = std::chrono::steady_clock::now();
        auto step = std::chrono::microseconds(1000000 / fpsLimit);
        nextFrame += step;
        auto now = std::chrono::steady_clock::now();
        if (nextFrame > now) {
            std::this_thread::sleep_until(nextFrame);
        } else {
            nextFrame = now;
        }
    }
}

} // namespace star::ui

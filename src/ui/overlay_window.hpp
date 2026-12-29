#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <functional>

namespace star::ui {

/**
 * @brief DirectX 11 + DWM 透明置顶覆盖层窗口
 *
 * - 通过 DwmExtendFrameIntoClientArea 实现全窗口 Alpha 透明合成；
 * - 菜单关闭时自动开启 WS_EX_TRANSPARENT（鼠标事件 100% 穿透至游戏）；
 * - 菜单打开时取消穿透，允许正常点击与拖拽 ImGui 控件。
 */
class OverlayWindow {
public:
    OverlayWindow() = default;
    ~OverlayWindow();

    bool create(int width = 0, int height = 0);
    void destroy();

    /// 处理 Win32 消息队列；返回 false 表示收到退出信号
    bool pumpMessages();

    /// 开始 ImGui 新帧
    void beginFrame(bool menuOpen);

    /// 提交 ImGui 绘制并 Present
    void endFrame(int fpsLimit);

    /// 若目标窗口客户区发生变化（如窗口模式/非 100% DPI 缩放），自动同步覆盖层位置与分辨率
    void syncToTargetPid(uint64_t targetPid);

    void setClickThrough(bool enable);
    int posX() const { return posX_; }
    int posY() const { return posY_; }
    int width() const { return width_; }
    int height() const { return height_; }
    HWND hwnd() const { return hwnd_; }

private:
    bool createD3D11Device();
    void cleanupD3D11();
    void createRenderTarget();
    void cleanupRenderTarget();

    static LRESULT CALLBACK wndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HWND hwnd_ = nullptr;
    WNDCLASSEXW wc_{};
    int posX_ = 0;
    int posY_ = 0;
    int width_ = 1920;
    int height_ = 1080;
    bool clickThrough_ = true;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swapChain_ = nullptr;
    ID3D11RenderTargetView* rtv_ = nullptr;
};

} // namespace star::ui

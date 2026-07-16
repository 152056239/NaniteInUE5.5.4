#pragma once
#include "WindowsApp.h"
#include "D3D12Context.h"
namespace Alice
{
    class App :public WindowsApp<App> {
    public:
        D3D12Context mD3D12Context;
        D3D12SwapChain mD3D12SwapChain;
        App(HINSTANCE hInstance, int inCanvasWidth, int inCanvasHeight) :WindowsApp<App>(hInstance, inCanvasWidth, inCanvasHeight) {}
        void InitNaniteTest();
        void Init(int inCanvasWidth, int inCanvasHeight);
        void Run();
        void RenderOneFrame(float inFrameTimeInSecond, float inTimeSinceAppStartInSecond);
        bool CheckShaderModelSupport(uint8_t majorVersion, uint8_t minorVersion);
        float GetHighestSupportedShaderModel();
    };
}

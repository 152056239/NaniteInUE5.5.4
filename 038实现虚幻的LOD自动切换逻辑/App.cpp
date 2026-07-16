#include "App.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <iostream>
#include <d3d12sdklayers.h>
#include <d3d12shader.h>
#include <windows.h>
#include "Nanite.h"
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxcompiler.lib")

extern "C" { __declspec(dllexport) extern const UINT D3D12SDKVersion = 618; }
extern "C" { __declspec(dllexport) extern const char* D3D12SDKPath = u8".\\D3D12\\"; }
//Engine/Plugins/Editor/EngineAssetDefinitions/Source/Private/AssetDefinition_StaticMesh.cpp

static int sCurrentMipLevelIndex = 9;
static unsigned int mipLevels[] = { 0,1,2,3,4,5,6,7,8,10 };
namespace Alice {
    static GlobalConstants sGlobalConstants;
    static bool sIsManualMipLevelChanged = false;
    static D3DResource* sHierarchyBuffer,*sWorkArgs[2],*sQueueState,
        * sClusterPageData, * sVisualizeBuffer, * sVisBuffer64
        //offset,count
        , * sRasterBinMeta, * sRasterBinData
        , * sVisibleClustersSWHW
        , * sMainAndPostNodeAndClusterBatches;//R32G32_UINT
    App* sApp = nullptr;
    void App::Init(int inCanvasWidth, int inCanvasHeight) {
        try {
        sApp = this;
        HRESULT hResult;
        UINT dxgiFactoryFlags = 0;
#ifdef _DEBUG
        {
            ID3D12Debug* debugController = nullptr;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
                debugController->EnableDebugLayer();
                dxgiFactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
            }
        }
#endif
        IDXGIFactory4* dxgiFactory;
        hResult = CreateDXGIFactory2(dxgiFactoryFlags, IID_PPV_ARGS(&dxgiFactory));
        if (FAILED(hResult)) {
            return;
        }

        IDXGIAdapter1* adapter;
        int adapterIndex = 0;
        bool adapterFound = false;
        while (dxgiFactory->EnumAdapters1(adapterIndex, &adapter) != DXGI_ERROR_NOT_FOUND) {
            DXGI_ADAPTER_DESC1 desc;
            adapter->GetDesc1(&desc);
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                adapterIndex++;
                continue;
            }
            hResult = D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_1, __uuidof(ID3D12Device), nullptr);
            if (SUCCEEDED(hResult)) {
                adapterFound = true;
                break;
            }
            adapterIndex++;
        }
        if (false == adapterFound) {
            return;
        }
        D3D12CreateDevice(
            adapter,
            D3D_FEATURE_LEVEL_12_1,
            IID_PPV_ARGS(&mD3D12Context.mDevice)
        );
        hResult = mD3D12Context.mDevice->QueryInterface(IID_PPV_ARGS(&mD3D12Context.mDevice2));
        D3D12_COMMAND_QUEUE_DESC d3d12CommandQueueDesc = {};
        hResult = mD3D12Context.mDevice->CreateCommandQueue(&d3d12CommandQueueDesc, IID_PPV_ARGS(&mD3D12Context.mCommandQueue));
        if (FAILED(hResult)) {
            return;
        }
        mD3D12Context.mDevice->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS19, &mD3D12Context.mD3D12_FEATURE_DATA_D3D12_OPTIONS19, sizeof(mD3D12Context.mD3D12_FEATURE_DATA_D3D12_OPTIONS19));
        DXGI_SWAP_CHAIN_DESC swapChainDesc = {};
        swapChainDesc.BufferCount = 3;
        swapChainDesc.BufferDesc = {};
        swapChainDesc.BufferDesc.Width = inCanvasWidth;
        swapChainDesc.BufferDesc.Height = inCanvasHeight;
        swapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.OutputWindow = hWnd;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.Windowed = true;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

        IDXGISwapChain* swapChain = nullptr;
        dxgiFactory->CreateSwapChain(mD3D12Context.mCommandQueue, &swapChainDesc, &swapChain);
        mD3D12SwapChain.mSwapChain = static_cast<IDXGISwapChain3*>(swapChain);

        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC d3d12ResourceDesc = {};
        d3d12ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d3d12ResourceDesc.Alignment = 0;
        d3d12ResourceDesc.Width = inCanvasWidth;
        d3d12ResourceDesc.Height = inCanvasHeight;
        d3d12ResourceDesc.DepthOrArraySize = 1;
        d3d12ResourceDesc.MipLevels = 1;
        d3d12ResourceDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        d3d12ResourceDesc.SampleDesc.Count = 1;
        d3d12ResourceDesc.SampleDesc.Quality = 0;
        d3d12ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE dsClearValue = {};
        dsClearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        dsClearValue.DepthStencil.Depth = 1.0f;
        dsClearValue.DepthStencil.Stencil = 0;
        for (int i = 0; i < 3; i++) {
            mD3D12Context.mDevice->CreateCommittedResource(&d3dHeapProperties,
                D3D12_HEAP_FLAG_NONE,
                &d3d12ResourceDesc,
                D3D12_RESOURCE_STATE_DEPTH_READ,
                &dsClearValue,
                IID_PPV_ARGS(&mD3D12SwapChain.mDSBuffer[i])
            );
        }
        //RTV,DSV,alloc
        D3D12_DESCRIPTOR_HEAP_DESC d3dDescriptorHeapDescRTV = {};
        d3dDescriptorHeapDescRTV.NumDescriptors = 3;
        d3dDescriptorHeapDescRTV.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        mD3D12Context.mDevice->CreateDescriptorHeap(&d3dDescriptorHeapDescRTV, IID_PPV_ARGS(&mD3D12SwapChain.mRTVDescriptorHeap));
        mD3D12SwapChain.mRTVDescriptorSize = mD3D12Context.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        D3D12_DESCRIPTOR_HEAP_DESC d3dDescriptorHeapDescDSV = {};
        d3dDescriptorHeapDescDSV.NumDescriptors = 3;
        d3dDescriptorHeapDescDSV.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        mD3D12Context.mDevice->CreateDescriptorHeap(&d3dDescriptorHeapDescDSV, IID_PPV_ARGS(&mD3D12SwapChain.mDSVDescriptorHeap));
        mD3D12SwapChain.mDSVDescriptorSize = mD3D12Context.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

        D3D12_CPU_DESCRIPTOR_HANDLE rtvHeapStart = mD3D12SwapChain.mRTVDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
        for (int i = 0; i < 3; i++) {
            mD3D12SwapChain.mSwapChain->GetBuffer(i, IID_PPV_ARGS(&mD3D12SwapChain.mColorRTV[i]));
            D3D12_CPU_DESCRIPTOR_HANDLE rtvPointer;
            rtvPointer.ptr = rtvHeapStart.ptr + i * mD3D12SwapChain.mRTVDescriptorSize;
            mD3D12Context.mDevice->CreateRenderTargetView(mD3D12SwapChain.mColorRTV[i], nullptr, rtvPointer);
        }
        D3D12_DEPTH_STENCIL_VIEW_DESC d3dDSViewDesc = {};
        d3dDSViewDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        d3dDSViewDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;

        D3D12_CPU_DESCRIPTOR_HANDLE dsvHeapStart = mD3D12SwapChain.mDSVDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
        for (int i = 0; i < 3; i++) {
            D3D12_CPU_DESCRIPTOR_HANDLE dsvPointer;
            dsvPointer.ptr = dsvHeapStart.ptr + i * mD3D12SwapChain.mDSVDescriptorSize;
            mD3D12Context.mDevice->CreateDepthStencilView(mD3D12SwapChain.mDSBuffer[i], &d3dDSViewDesc, dsvPointer);
        }
        mD3D12SwapChain.mWidth = inCanvasWidth;
        mD3D12SwapChain.mHeight = inCanvasHeight;
        mD3D12SwapChain.mCurrentBufferIndex = 0;

        mD3D12Context.mDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&mD3D12Context.mCommandAllocator));
        mD3D12Context.mDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, mD3D12Context.mCommandAllocator, nullptr, IID_PPV_ARGS(&mD3D12Context.mCommandList));

        mD3D12Context.mDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&mD3D12Context.mFence));
        mD3D12Context.mFenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        mD3D12Context.mFenceValue = 0;
        {
            D3D12_DESCRIPTOR_HEAP_DESC d3dDescriptorHeapDesc = {};
            d3dDescriptorHeapDesc.NumDescriptors = 10000;
            d3dDescriptorHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            d3dDescriptorHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            mD3D12Context.mDevice->CreateDescriptorHeap(&d3dDescriptorHeapDesc, IID_PPV_ARGS(&mD3D12Context.mGlobalResourceHeap));
            
            ID3D12Resource* globalConstantBuffer = mD3D12Context.CreateCPUGPUBufferObject(_4MB);
            globalConstantBuffer->SetName(L"Global Constant Buffer");
            mD3D12Context.mGlobalConstantBuffer = new D3DResource();
            mD3D12Context.mGlobalConstantBuffer->mResource = globalConstantBuffer;

            DirectX::XMVECTOR mPosition = DirectX::XMVectorSet(330.0f, 330.0f, -330.0f, 1.0f);
            DirectX::XMVECTOR mFocusPoint = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
            DirectX::XMMATRIX viewMatrix = DirectX::XMMatrixTranspose(DirectX::XMMatrixLookAtLH(mPosition, mFocusPoint, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)));
            
            float viewDirection[] = {-330.0f,-330.0f,330.0f };
            float magnitude = sqrtf(viewDirection[0] * viewDirection[0] + viewDirection[1] * viewDirection[1]+viewDirection[2]*viewDirection[2]);
            viewDirection[0] = viewDirection[0] / magnitude;
            viewDirection[1] = viewDirection[1] / magnitude;
            viewDirection[2] = viewDirection[2] / magnitude;
            //571.576782f
            //float x = viewDirection[0] * 571.576782f;
            //float y = viewDirection[1] * 571.576782f;
            //float z = viewDirection[2] * 571.576782f;
            DirectX::XMMATRIX modelMatrix = DirectX::XMMatrixTranspose(DirectX::XMMatrixRotationX(3.1415926f));
            sGlobalConstants.SetProjectionMatrix(90.0f,float(inCanvasWidth)/float(inCanvasHeight),10.0f,1000.0f);
            sGlobalConstants.SetViewMatrix(viewMatrix);
            sGlobalConstants.SetModelMatrix(modelMatrix);
            sGlobalConstants.SetMisc0(mipLevels[sCurrentMipLevelIndex], 0, 0, 0);
            float lodScale = (0.5f * sGlobalConstants.mProjectionMatrix[5] * float(inCanvasHeight))/1.0f ;
            float lodScaleHW = (0.5f * sGlobalConstants.mProjectionMatrix[5] * float(inCanvasHeight))/32.0f;//CVAR
            sGlobalConstants.SetCameraPositionWS(330.0f, 330.0f, -330.0f, lodScale);
            sGlobalConstants.SetCameraViewDirectionWS(viewDirection[0], viewDirection[1], viewDirection[2], lodScaleHW);
            mD3D12Context.UpdateCPUGPUBuffer(mD3D12Context.mGlobalConstantBuffer->mResource, &sGlobalConstants, sizeof(GlobalConstants));

        }
        {
            sHierarchyBuffer = InitHierarchyBuffer(mD3D12Context);
            sClusterPageData = InitNaniteMeshBuffer(mD3D12Context);
            sVisualizeBuffer = InitVisualizeBuffer(mD3D12Context);
            sVisBuffer64 = InitVisBuffer64(mD3D12Context);
            sRasterBinMeta = InitRasterBinMeta(mD3D12Context);
            sRasterBinData = InitRasterBinData(mD3D12Context);
            sQueueState = InitQueueState(mD3D12Context);
            sMainAndPostNodeAndClusterBatches = InitMainAndPostNodeAndClusterBatches(mD3D12Context);
            sVisibleClustersSWHW = InitVisbleClusters(mD3D12Context);
            sWorkArgs[0] = mD3D12Context.InitBufferResource(_4MB);
            sWorkArgs[0]->mResource->SetName(L"sWorkArgs[0]");
            sWorkArgs[1] = mD3D12Context.InitBufferResource(_4MB);
            sWorkArgs[1]->mResource->SetName(L"sWorkArgs[1]");
        }
        {
            InitRasterClearPass(mD3D12Context, sQueueState,sVisBuffer64,sWorkArgs[0],sWorkArgs[1]);
            InitNodeAndClusterCullPass(mD3D12Context,sQueueState, sHierarchyBuffer, sMainAndPostNodeAndClusterBatches);
            InitClusterCullPass(mD3D12Context, sClusterPageData, sQueueState, sMainAndPostNodeAndClusterBatches, sVisibleClustersSWHW);
            InitHWRasterizePass(mD3D12Context, sClusterPageData, sVisBuffer64, sVisibleClustersSWHW);
            InitVisualizationPass(mD3D12Context, sVisBuffer64, sVisualizeBuffer);
            InitSwapChainPass(mD3D12Context, sVisualizeBuffer);
        }
        mD3D12Context.SubmitCommandList();
    }
    catch (...) {
        HANDLE hFile = CreateFileA("error_log.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile != INVALID_HANDLE_VALUE) {
            DWORD written;
            const char* msg = "SEH Exception or C++ exception occurred in Init()";
            WriteFile(hFile, msg, (DWORD)strlen(msg), &written, NULL);
            CloseHandle(hFile);
        }
    }
    }
    void App::RenderOneFrame(float inFrameTimeInSecond, float inTimeSinceAppStartInSecond) {
        int moveState = 0;
        if (GetAsyncKeyState('W') & 0x8000) {
            moveState = 1;
        }else if (GetAsyncKeyState('S') & 0x8000) {
            moveState = 2;
        }//nVidia : 2015 100 => 1~3
        float moveSpeed = 100.0f;
        if (moveState == 1) {
            sGlobalConstants.mCameraPositionWS[0] += sGlobalConstants.mViewDirectionWS[0] * moveSpeed * inFrameTimeInSecond;
            sGlobalConstants.mCameraPositionWS[1] += sGlobalConstants.mViewDirectionWS[1] * moveSpeed * inFrameTimeInSecond;
            sGlobalConstants.mCameraPositionWS[2] += sGlobalConstants.mViewDirectionWS[2] * moveSpeed * inFrameTimeInSecond;
        } else if (moveState == 2) {
            sGlobalConstants.mCameraPositionWS[0] -= sGlobalConstants.mViewDirectionWS[0] * moveSpeed * inFrameTimeInSecond;
            sGlobalConstants.mCameraPositionWS[1] -= sGlobalConstants.mViewDirectionWS[1] * moveSpeed * inFrameTimeInSecond;
            sGlobalConstants.mCameraPositionWS[2] -= sGlobalConstants.mViewDirectionWS[2] * moveSpeed * inFrameTimeInSecond;
        }
        if (sIsManualMipLevelChanged) {
            sIsManualMipLevelChanged = false;
            mD3D12Context.UpdateCPUGPUBuffer(mD3D12Context.mGlobalConstantBuffer->mResource, &sGlobalConstants, sizeof(GlobalConstants));
            mD3D12Context.SubmitCommandList();
        }
        ExecuteRasterClearPass(mD3D12Context, sVisBuffer64,sWorkArgs[0],sWorkArgs[1]);
        //select lod => clusters
        int inputArgIndex = 0;
        int outArgIndex = 1;
        D3DResource* lastNodeAndClusterCullOutPut=nullptr;
        for (int i = 0; i < 4; i++) {
            ExecuteNodeAndClusterCullPass(mD3D12Context,
                i, sWorkArgs[inputArgIndex], sWorkArgs[outArgIndex], 
                sMainAndPostNodeAndClusterBatches);
            lastNodeAndClusterCullOutPut = sWorkArgs[outArgIndex];
            inputArgIndex = (inputArgIndex + 1) % 2; 
            outArgIndex = (outArgIndex + 1) % 2;
        }
        ExecuteClusterCullPass(mD3D12Context, lastNodeAndClusterCullOutPut, sVisibleClustersSWHW);
        //lod => hw + sw => args
        ExecuteHWRasterizePass(mD3D12Context,1400,480, lastNodeAndClusterCullOutPut,sVisBuffer64);
        // => visBuffer64 (R32G32_UINT)
        ExecuteVisualizationPass(mD3D12Context, sVisBuffer64, sVisualizeBuffer);//visBuffer64 => visualize buffer(R32G32B32A32_FLOAT)
        //=> visualize buffer
        //swap chain
        mD3D12SwapChain.BeginRenderToSwapChain(mD3D12Context.mCommandList);
        ExecuteSwapChainPass(mD3D12Context);
        mD3D12SwapChain.EndRenderToSwapChain(mD3D12Context.mCommandList);
        mD3D12Context.SubmitCommandList();
    }
    void App::Run() {
        MSG msg;
        DWORD last_time = timeGetTime();
        DWORD appStartTime = last_time;
        while (true) {
            ZeroMemory(&msg, sizeof(MSG));
            if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            else {
                //rendering
                DWORD current_time = timeGetTime();//ms
                DWORD frameTime = current_time - last_time;
                DWORD timeSinceAppStartInMS = current_time - appStartTime;
                last_time = current_time;
                float frameTimeInSecond = float(frameTime) / 1000.0f;//second
                float timeSinceAppStartInSecond = float(timeSinceAppStartInMS) / 1000.0f;
                RenderOneFrame(frameTimeInSecond, timeSinceAppStartInSecond);
                mD3D12SwapChain.mSwapChain->Present(0, 0);
            }
        }
    }
}
extern "C" void OnKeyDown(unsigned long long inKeyCode) {
    //0,1,2,3,4,5,6,7,8,10
    if (inKeyCode == VK_UP) {
        sCurrentMipLevelIndex++;
    }
    else if (inKeyCode==VK_DOWN) {
        sCurrentMipLevelIndex--;
    }
    if (sCurrentMipLevelIndex < 0) {
        sCurrentMipLevelIndex = 9;
    }
    else if (sCurrentMipLevelIndex > 9) {
        sCurrentMipLevelIndex = 0;
    }
    Alice::sGlobalConstants.SetMisc0(mipLevels[sCurrentMipLevelIndex], 0, 0, 0);
    Alice::sIsManualMipLevelChanged = true;
}
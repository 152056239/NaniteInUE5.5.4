#pragma once
#include <d3d12.h>
#include <dxgi1_4.h>
#include <DirectXMath.h>
#include <utility>
#include <vector>
#include <list>
#include <algorithm>

namespace Alice {
#define D3D12_MAX_SWAP_CHAIN_BUFFERS 3
#define _4MB 4194304
#define _128MB 0x08000000
    struct GlobalConstants {
        union {
            struct {
                float mProjectionMatrix[16];
                float mViewMatrix[16];
                float mModelMatrix[16];
                unsigned int mMisc0[4];//0xFFFFFFFFu
                float mCameraPositionWS[4];
                float mViewDirectionWS[4];
            };
            float mData[1024];
        };
        void SetProjectionMatrix(float inAngleX, float inAspect, float inNearZ, float inFarZ);
        void SetViewMatrix(DirectX::XMMATRIX& inMatrix);
        void SetModelMatrix(DirectX::XMMATRIX& inMatrix);
        void SetMisc0(unsigned int x,unsigned int y,unsigned int z,unsigned int w);
        void SetCameraPositionWS(float inX,float inY,float inZ,float inW=0.0f);
        void SetCameraViewDirectionWS(float inX, float inY, float inZ,float inW=0.0f);
    };
    unsigned char* LoadFileContent(const char* inFilePath, size_t& outFileSize);
    struct D3DResource {
        ID3D12Resource* mResource;
        D3D12_RESOURCE_STATES mState;
        D3DResource(D3D12_RESOURCE_STATES inState = D3D12_RESOURCE_STATE_COMMON)
            :mResource(nullptr), mState(inState) {
        }
        void OnChangeToState(D3D12_RESOURCE_STATES inState) {
            mState = inState;
        }
    };
    D3D12_RESOURCE_BARRIER InitResourceBarrier(
        ID3D12Resource* inResource, D3D12_RESOURCE_STATES inPrevState,
        D3D12_RESOURCE_STATES inNextState);
    void CreateShaderFromFileSM6(
        LPCTSTR inShaderFilePath,
        const char* inMainFunctionName,
        const char* inTarget,
        D3D12_SHADER_BYTECODE* inShader);
    struct D3D12SwapChain {
        IDXGISwapChain3* mSwapChain;
        ID3D12Resource* mColorRTV[D3D12_MAX_SWAP_CHAIN_BUFFERS];
        ID3D12Resource* mDSBuffer[D3D12_MAX_SWAP_CHAIN_BUFFERS];
        ID3D12Resource* mDSV[D3D12_MAX_SWAP_CHAIN_BUFFERS];
        ID3D12DescriptorHeap* mRTVDescriptorHeap;
        ID3D12DescriptorHeap* mDSVDescriptorHeap;
        UINT mRTVDescriptorSize;
        UINT mDSVDescriptorSize;
        int mCurrentBufferIndex;
        int mWidth;
        int mHeight;
        void BeginRenderToSwapChain(ID3D12GraphicsCommandList* inCommandList);
        void EndRenderToSwapChain(ID3D12GraphicsCommandList* inCommandList);
    };
    struct UploadBuffer {
        ID3D12Resource* mResource;
        UploadBuffer* mNext;
    };
    struct D3D12Context {
        ID3D12Device* mDevice;
        ID3D12Device2* mDevice2;
        ID3D12CommandQueue* mCommandQueue;
        ID3D12CommandAllocator* mCommandAllocator;
        ID3D12GraphicsCommandList* mCommandList;
        ID3D12Fence* mFence;
        HANDLE mFenceEvent;
        UINT64 mFenceValue;
        UploadBuffer* mUploadBuffersHead;
        UploadBuffer* mUploadBuffersTail;
        D3D12_FEATURE_DATA_D3D12_OPTIONS19  mD3D12_FEATURE_DATA_D3D12_OPTIONS19;
        D3DResource* mGlobalConstantBuffer;
        ID3D12DescriptorHeap* mGlobalResourceHeap;
        int mFreeResourceBlockOffset;
        int AllocResourceBlock();
        D3D12_CPU_DESCRIPTOR_HANDLE GetResourceBlockBaseCPUDescriptorHandle(int inIndex);
        D3D12_GPU_DESCRIPTOR_HANDLE GetResourceBlockBaseGPUDescriptorHandle(int inIndex);
        D3D12Context() :mUploadBuffersHead(nullptr), mUploadBuffersTail(nullptr) {}
        void AddUploadBuffer(ID3D12Resource* inResource);
        void WaitForCommandListCompletion();
        void EndCommandList();
        void SubmitCommandList();
        D3DResource* InitBufferResource(UINT64 inBufferSize, UINT64 inAlignment=0llu,D3D12_RESOURCE_STATES inInitialState=D3D12_RESOURCE_STATE_COMMON);
        ID3D12Resource* CreateCPUGPUBufferObject(int inDataLen, const char* inFilePath = nullptr);
        void UpdateCPUGPUBuffer(ID3D12Resource* inCB, void* inData, int inDataLen);
        void UploadDataToGPUBuffer(D3DResource* inTargetGPUBuffer, const unsigned char* inData, size_t inDataSize);
        void CreateTexture2DUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat = DXGI_FORMAT_UNKNOWN, int inMipMap = 0);
        void CreateTexture2DSRV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat = DXGI_FORMAT_UNKNOWN, int inMipMap = 0);
        void CreateStructuredBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inArraySize, int inElementSize);
        void CreateRWStructuredBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inArraySize, int inElementSize, DXGI_FORMAT inFormat = DXGI_FORMAT_UNKNOWN);
        void CreateRWByteAddressBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat = DXGI_FORMAT_UNKNOWN);
        void CreateRWBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inBufferSizeInBytes, int inElementSize, DXGI_FORMAT inFormat = DXGI_FORMAT_UNKNOWN);
        ID3D12RootSignature* CreateRootSignature(D3D12_ROOT_SIGNATURE_DESC inRootSignatureDesc);
    };
    struct ScopedEvent {
        D3D12Context& mContext;
        ScopedEvent(D3D12Context& inContext, LPCTSTR inName) :mContext(inContext) {
            mContext.mCommandList->BeginEvent(0u, inName, (wcslen(inName) + 1) * sizeof(wchar_t));
        }
        ~ScopedEvent() {
            mContext.mCommandList->EndEvent();
        }
    };
}
#define EVENT_VAR_INNER(inContext, inName, line) _scopedEvent_##line(inContext, inName)
#define EventVar(inContext,inName,n) EVENT_VAR_INNER(inContext, inName, n)
#define SCOPED_EVENT(inContext,inName) \
        Alice::ScopedEvent EventVar(inContext,inName,__LINE__)
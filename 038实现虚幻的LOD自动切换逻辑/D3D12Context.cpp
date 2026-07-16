#include "D3D12Context.h"
#include <immintrin.h>
#include <stdio.h>
#include <d3dcompiler.h>
#include <dxcapi.h>
#include <string>
#include <locale>
#include <codecvt>
#include <wrl.h>
#include <vector>
#include <string>
#include <stdexcept>
#include <Windows.h>
#include <iostream>

using Microsoft::WRL::ComPtr;

static ComPtr<IDxcUtils> s_dxcUtils;
static ComPtr<IDxcCompiler3> s_dxcCompiler;
static ComPtr<IDxcIncludeHandler> s_includeHandler;

namespace Alice {
    void GlobalConstants::SetProjectionMatrix(float inAngleX, float inAspect, float inNearZ, float inFarZ) {
        memset(mProjectionMatrix, 0, sizeof(float) * 16);
        float angleInRadius = inAngleX * 3.1415926f / 180.0f;
        float halfAngle = angleInRadius / 2.0f;
        float tanHalfAngle = tanf(halfAngle);

        float R = inNearZ * tanHalfAngle;
        float L = -R;
        float nearPlaneWidth = R - L;
        float nearPlaneHeight = nearPlaneWidth / inAspect;
        float T = nearPlaneHeight / 2.0f;
        float B = -T;

        mProjectionMatrix[0] = 2.0f * inNearZ / nearPlaneWidth;//nearPlaneHeight * inAspect: 2T * inAspect : 2 * inNearZ * tanHalfAngle * inAspect
        mProjectionMatrix[5] = 2.0f * inNearZ / nearPlaneHeight;//2T : 2 * inNearZ * tanHalfAngle
        mProjectionMatrix[10] = inFarZ / (inFarZ - inNearZ);
        mProjectionMatrix[11] = inNearZ * inFarZ / (inNearZ - inFarZ);
        mProjectionMatrix[14] = 1.0f;
    }
    void GlobalConstants::SetViewMatrix(DirectX::XMMATRIX& inMatrix) {
        DirectX::XMFLOAT4X4 tempMatrix;
        DirectX::XMStoreFloat4x4(&tempMatrix, inMatrix);
        tempMatrix._14 = 0.0f;
        tempMatrix._24 = 0.0f;
        tempMatrix._34 = 0.0f;
        memcpy(mViewMatrix, &tempMatrix, sizeof(mProjectionMatrix));
    }
    void GlobalConstants::SetModelMatrix(DirectX::XMMATRIX& inMatrix) {
        DirectX::XMFLOAT4X4 tempMatrix;
        DirectX::XMStoreFloat4x4(&tempMatrix, inMatrix);
        memcpy(mModelMatrix, &tempMatrix, sizeof(mProjectionMatrix));
    }
    void GlobalConstants::SetMisc0(unsigned int x, unsigned int y, unsigned int z, unsigned int w) {
        mMisc0[0] = x;
        mMisc0[1] = y;
        mMisc0[2] = z;
        mMisc0[3] = w;
    }

    void GlobalConstants::SetCameraPositionWS(float inX, float inY, float inZ, float inW) {
        mCameraPositionWS[0] = inX;
        mCameraPositionWS[1] = inY;
        mCameraPositionWS[2] = inZ;
        mCameraPositionWS[3] = inW;
    }
    void GlobalConstants::SetCameraViewDirectionWS(float inX, float inY, float inZ, float inW) {
        mViewDirectionWS[0] = inX;
        mViewDirectionWS[1] = inY;
        mViewDirectionWS[2] = inZ;
        mViewDirectionWS[3] = inW;
    }
    unsigned char* LoadFileContent(const char* inFilePath, size_t& outFileSize) {
        FILE* file = nullptr;
        errno_t err = fopen_s(&file, inFilePath, "rb");
        if (err != 0) {
            return nullptr;
        }
        fseek(file, 0, SEEK_END);
        outFileSize = ftell(file);
        fseek(file, 0, SEEK_SET);
        unsigned char* fileContent = new unsigned char[outFileSize];
        fread(fileContent, 1, outFileSize, file);
        fclose(file);
        return fileContent;
    }
    static std::wstring GetErrorDescription(HRESULT hr) {
        WCHAR msg[256];
        FormatMessageW(
            FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, hr, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            msg, _countof(msg), nullptr
        );
        return msg;
    }
    bool InitDXC() {
        if (s_dxcUtils && s_dxcCompiler) {
            return true; // ÒÑ³õÊ¼»¯
        }

        HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&s_dxcUtils));
        if (FAILED(hr)) return false;

        hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&s_dxcCompiler));
        if (FAILED(hr)) return false;

        hr = s_dxcUtils->CreateDefaultIncludeHandler(&s_includeHandler);
        if (FAILED(hr)) return false;

        return true;
    }
    D3D12_RESOURCE_BARRIER InitResourceBarrier(
        ID3D12Resource* inResource, D3D12_RESOURCE_STATES inPrevState,
        D3D12_RESOURCE_STATES inNextState) {
        D3D12_RESOURCE_BARRIER d3d12ResourceBarrier;
        memset(&d3d12ResourceBarrier, 0, sizeof(d3d12ResourceBarrier));
        d3d12ResourceBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        d3d12ResourceBarrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        d3d12ResourceBarrier.Transition.pResource = inResource;
        d3d12ResourceBarrier.Transition.StateBefore = inPrevState;
        d3d12ResourceBarrier.Transition.StateAfter = inNextState;
        d3d12ResourceBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        return d3d12ResourceBarrier;
    }
    static std::wstring CharToWString(const char* str) {
        if (!str) return L"";
        int length = MultiByteToWideChar(CP_ACP, 0, str, -1, nullptr, 0);
        if (length == 0) {
            throw std::runtime_error("String conversion failed (MultiByteToWideChar)");
        }
        std::wstring wstr(length, L'\0');
        MultiByteToWideChar(CP_ACP, 0, str, -1, &wstr[0], length);
        return wstr;
    }
    void CreateShaderFromFileSM6(
        LPCTSTR inShaderFilePath,
        const char* inMainFunctionName,
        const char* inTarget,
        D3D12_SHADER_BYTECODE* inShader) {
        if (!s_dxcUtils || !s_dxcCompiler || !s_includeHandler) {
            if (!InitDXC()) {
                throw std::runtime_error("Failed to initialize DXC compiler");
            }
        }
        inShader->pShaderBytecode = nullptr;
        inShader->BytecodeLength = 0;
        ComPtr<IDxcBlobEncoding> sourceBlob;
        HRESULT hr = s_dxcUtils->LoadFile(inShaderFilePath, nullptr, &sourceBlob);
        if (FAILED(hr)) {
            throw std::runtime_error("Failed to load shader file: ");
        }
        std::wstring targetWStr = CharToWString(inTarget);
        std::wstring mainFuncWStr = CharToWString(inMainFunctionName);
        std::vector<LPCWSTR> args;

        args.push_back(L"-T");
        args.push_back(targetWStr.c_str());
        args.push_back(L"-E");
        args.push_back(mainFuncWStr.c_str());
        args.push_back(L"-Zi");
        args.push_back(L"/Zpr");
        args.push_back(L"-Qembed_debug");
        args.push_back(L"-O3");
        //args.push_back(L"-WX");
        DxcBuffer sourceBuffer{};
        sourceBuffer.Ptr = sourceBlob->GetBufferPointer();
        sourceBuffer.Size = sourceBlob->GetBufferSize();
        sourceBuffer.Encoding = DXC_CP_UTF8;
        ComPtr<IDxcResult> compileResult;
        hr = s_dxcCompiler->Compile(
            &sourceBuffer,
            args.data(),
            (UINT)args.size(),
            s_includeHandler.Get(),
            IID_PPV_ARGS(&compileResult)
        );
        ComPtr<IDxcBlobUtf8> errorBlob;
        ComPtr<IDxcBlob> outputBlob;
        compileResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errorBlob), nullptr);
        HRESULT compileHr;
        compileResult->GetStatus(&compileHr);
        if (FAILED(compileHr) && errorBlob && errorBlob->GetStringLength() > 0) {
            std::string errorMsg = "Shader compilation failed: ";
            errorMsg += errorBlob->GetStringPointer();
            throw std::runtime_error(errorMsg);
        }
        if (FAILED(compileHr)) {
            throw std::runtime_error("DXC compilation failed with HRESULT: " + std::to_string(hr));
        }
        ComPtr<IDxcBlob> shaderBlob;
        hr = compileResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
        if (FAILED(hr)) {
            throw std::runtime_error("Failed to get shader bytecode");
        }
        inShader->pShaderBytecode = shaderBlob->GetBufferPointer();
        inShader->BytecodeLength = shaderBlob->GetBufferSize();
        shaderBlob.Detach();
    }
    void D3D12Context::EndCommandList() {
        mFenceValue++;
        mCommandList->Close();
        ID3D12CommandList* commandLists[] = { mCommandList };
        mCommandQueue->ExecuteCommandLists(1, commandLists);
        mCommandQueue->Signal(mFence, mFenceValue);
    }
    void D3D12Context::SubmitCommandList() {
        EndCommandList();
        WaitForCommandListCompletion();
        mCommandAllocator->Reset();
        mCommandList->Reset(mCommandAllocator, nullptr);
        mCommandList->SetDescriptorHeaps(1, &mGlobalResourceHeap);
    }
    int D3D12Context::AllocResourceBlock() {
        return mFreeResourceBlockOffset++;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE D3D12Context::GetResourceBlockBaseCPUDescriptorHandle(int inIndex) {
        D3D12_CPU_DESCRIPTOR_HANDLE cpuDescriptorHandle = mGlobalResourceHeap->GetCPUDescriptorHandleForHeapStart();
        cpuDescriptorHandle.ptr += mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 32 * inIndex;
        return cpuDescriptorHandle;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE D3D12Context::GetResourceBlockBaseGPUDescriptorHandle(int inIndex) {
        D3D12_GPU_DESCRIPTOR_HANDLE gpuDescriptorHandle = mGlobalResourceHeap->GetGPUDescriptorHandleForHeapStart();
        gpuDescriptorHandle.ptr += mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 32 * inIndex;
        return gpuDescriptorHandle;
    }
    void D3D12Context::AddUploadBuffer(ID3D12Resource* inResource) {
        UploadBuffer* uploadBuffer = new UploadBuffer();
        uploadBuffer->mResource = inResource;
        uploadBuffer->mNext = nullptr;
        if (mUploadBuffersTail == nullptr) {
            mUploadBuffersHead = uploadBuffer;
            mUploadBuffersTail = uploadBuffer;
        }
        else {
            mUploadBuffersTail->mNext = uploadBuffer;
            mUploadBuffersTail = uploadBuffer;
        }
    }
    void D3D12Context::WaitForCommandListCompletion() {
        if (mFence->GetCompletedValue() < mFenceValue) {
            mFence->SetEventOnCompletion(mFenceValue, mFenceEvent);
            WaitForSingleObject(mFenceEvent, INFINITE);
        }
        UploadBuffer* uploadBuffer = mUploadBuffersHead;
        while (uploadBuffer != nullptr) {
            uploadBuffer->mResource->Release();
            uploadBuffer = uploadBuffer->mNext;
        }
        mUploadBuffersHead = nullptr;
        mUploadBuffersTail = nullptr;
    }
    D3DResource* D3D12Context::InitBufferResource(UINT64 inBufferSize, UINT64 inAlignment, D3D12_RESOURCE_STATES inInitialState) {
        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
        D3D12_RESOURCE_DESC d3d12ResourceDesc = {};
        d3d12ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d3d12ResourceDesc.Alignment = inAlignment;
        d3d12ResourceDesc.Width = inBufferSize;
        d3d12ResourceDesc.Height = 1;
        d3d12ResourceDesc.DepthOrArraySize = 1;
        d3d12ResourceDesc.MipLevels = 1;
        d3d12ResourceDesc.Format = DXGI_FORMAT_UNKNOWN;
        d3d12ResourceDesc.SampleDesc.Count = 1;
        d3d12ResourceDesc.SampleDesc.Quality = 0;
        d3d12ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        ID3D12Resource* bufferObject = nullptr;
        HRESULT hResult = mDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &d3d12ResourceDesc,
            inInitialState,
            nullptr,
            IID_PPV_ARGS(&bufferObject)
        );
        D3DResource* resource = new D3DResource(inInitialState);
        resource->mResource = bufferObject;
        return resource;
    }
    ID3D12Resource* D3D12Context::CreateCPUGPUBufferObject(int inBufferSize, const char* inFilePath) {
        size_t fileSize = 0;
        unsigned char* fileContent = nullptr;
        if (inFilePath != nullptr) {
            fileContent = LoadFileContent(inFilePath, fileSize);
        }
        int bufferSize = fileSize < inBufferSize ? inBufferSize : fileSize;
        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;//cpu,gpu
        D3D12_RESOURCE_DESC d3d12ResourceDesc = {};
        d3d12ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d3d12ResourceDesc.Alignment = 0;
        d3d12ResourceDesc.Width = bufferSize;
        d3d12ResourceDesc.Height = 1;
        d3d12ResourceDesc.DepthOrArraySize = 1;
        d3d12ResourceDesc.MipLevels = 1;
        d3d12ResourceDesc.Format = DXGI_FORMAT_UNKNOWN;
        d3d12ResourceDesc.SampleDesc.Count = 1;
        d3d12ResourceDesc.SampleDesc.Quality = 0;
        d3d12ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        ID3D12Resource* bufferObject = nullptr;
        HRESULT hResult = mDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &d3d12ResourceDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&bufferObject)
        );
        if (fileContent != nullptr) {
            UpdateCPUGPUBuffer(bufferObject, fileContent, fileSize);
            delete[] fileContent;
        }
        return bufferObject;
    }
    void D3D12Context::CreateStructuredBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inArraySize, int inElementSize) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
        uavDesc.Format = DXGI_FORMAT_UNKNOWN;
        uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
        uavDesc.Buffer.NumElements = inArraySize;
        uavDesc.Buffer.StructureByteStride = inElementSize;
        uavDesc.Buffer.FirstElement = 0;
        mDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
    }
    void D3D12Context::CreateRWStructuredBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inArraySize, int inElementSize, DXGI_FORMAT inFormat) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
        uavDesc.Format = inFormat;
        uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
        uavDesc.Buffer.NumElements = inArraySize;
        uavDesc.Buffer.StructureByteStride = inElementSize;
        uavDesc.Buffer.FirstElement = 0;
        mDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
    }
    void D3D12Context::CreateTexture2DUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat, int inMipMapLevel) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
        uavDesc.Format = inFormat;
        uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        uavDesc.Texture2D.MipSlice = inMipMapLevel;
        mDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
    }
    void D3D12Context::CreateTexture2DSRV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat, int inMipMap) {
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = inFormat;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MipLevels = inMipMap;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        mDevice->CreateShaderResourceView(inResource, &srvDesc, inMemory);
    }
    void D3D12Context::CreateRWByteAddressBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
        uavDesc.Format = inFormat;
        uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        uavDesc.Buffer.NumElements = inResource->GetDesc().Width / 4;
        uavDesc.Buffer.StructureByteStride = 0;
        uavDesc.Buffer.FirstElement = 0;
        uavDesc.Buffer.CounterOffsetInBytes = 0;
        mDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
    }
    void D3D12Context::CreateRWBufferUAV(D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inBufferSizeInBytes, int inElementSize, DXGI_FORMAT inFormat) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
        uavDesc.Format = inFormat;
        uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
        uavDesc.Buffer.NumElements = inBufferSizeInBytes;
        uavDesc.Buffer.StructureByteStride = inElementSize;
        mDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
    }
    ID3D12RootSignature* D3D12Context::CreateRootSignature(D3D12_ROOT_SIGNATURE_DESC inRootSignatureDesc) {
        ID3DBlob* signature;
        HRESULT hResult = D3D12SerializeRootSignature(&inRootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr);
        if (FAILED(hResult)) {
            HRESULT errorReason = mDevice->GetDeviceRemovedReason();
            std::wstring errorMsg = GetErrorDescription(errorReason);
            OutputDebugString(errorMsg.c_str());
            OutputDebugString(L"\n");
            return nullptr;
        }
        ID3D12RootSignature* rootSignature = nullptr;
        hResult = mDevice->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature));
        if (FAILED(hResult)) {
            HRESULT errorReason = mDevice->GetDeviceRemovedReason();
            std::wstring errorMsg = GetErrorDescription(errorReason);
            OutputDebugString(errorMsg.c_str());
            OutputDebugString(L"\n");
            signature->Release();
            return nullptr;
        }
        signature->Release();
        return rootSignature;
    }
    void D3D12Context::UpdateCPUGPUBuffer(ID3D12Resource* inCB, void* inData, int inDataLen) {
        D3D12_RANGE d3d12Range = { 0 };
        unsigned char* pBuffer = nullptr;
        inCB->Map(0, &d3d12Range, (void**)&pBuffer);
        memcpy(pBuffer, inData, inDataLen);
        inCB->Unmap(0, nullptr);
    }
    void D3D12Context::UploadDataToGPUBuffer(D3DResource* inTargetGPUBuffer, const unsigned char* inData, size_t inDataSize) {
        D3D12_RESOURCE_DESC d3d12ResourceDesc = inTargetGPUBuffer->mResource->GetDesc();
        d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
        UINT64 memorySizeUsed = 0;
        UINT64 rowSizeInBytes = 0;
        UINT rowUsed = 0;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT subresourceFootprint;
        mDevice->GetCopyableFootprints(&d3d12ResourceDesc, 0, 1, 0, &subresourceFootprint, &rowUsed, &rowSizeInBytes, &memorySizeUsed);
        // 3 x 4 x 4 = 48bytes,32bytes,24bytes + 24bytes
        ID3D12Resource* tempBufferObject = nullptr;
        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;
        mDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &d3d12ResourceDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&tempBufferObject)
        );
        BYTE* pData;
        tempBufferObject->Map(0, nullptr, reinterpret_cast<void**>(&pData));
        BYTE* pDstTempBuffer = reinterpret_cast<BYTE*>(pData + subresourceFootprint.Offset);
        const BYTE* pSrcData = reinterpret_cast<const BYTE*>(inData);
        size_t dataToCopy = rowSizeInBytes > inDataSize ? inDataSize : rowSizeInBytes;
        for (UINT i = 0; i < rowUsed; i++) {
            memcpy(pDstTempBuffer + subresourceFootprint.Footprint.RowPitch * i, pSrcData + rowSizeInBytes * i, dataToCopy);
        }
        tempBufferObject->Unmap(0, nullptr);
        D3D12_RESOURCE_BARRIER barrier = InitResourceBarrier(inTargetGPUBuffer->mResource, inTargetGPUBuffer->mState, D3D12_RESOURCE_STATE_COPY_DEST);
        mCommandList->ResourceBarrier(1, &barrier);
        mCommandList->CopyBufferRegion(inTargetGPUBuffer->mResource, 0, tempBufferObject, 0, subresourceFootprint.Footprint.Width);
        barrier = InitResourceBarrier(inTargetGPUBuffer->mResource, D3D12_RESOURCE_STATE_COPY_DEST, inTargetGPUBuffer->mState);
        mCommandList->ResourceBarrier(1, &barrier);
        AddUploadBuffer(tempBufferObject);
    }
    void D3D12SwapChain::BeginRenderToSwapChain(ID3D12GraphicsCommandList* inCommandList) {
        mCurrentBufferIndex = mSwapChain->GetCurrentBackBufferIndex();
        D3D12_RESOURCE_BARRIER barriers[2];
        barriers[0] = InitResourceBarrier(mColorRTV[mCurrentBufferIndex], D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        barriers[1] = InitResourceBarrier(mDSBuffer[mCurrentBufferIndex], D3D12_RESOURCE_STATE_DEPTH_READ, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        inCommandList->ResourceBarrier(2, barriers);

        D3D12_CPU_DESCRIPTOR_HANDLE colorRT, dsvRT;
        colorRT.ptr = mRTVDescriptorHeap->GetCPUDescriptorHandleForHeapStart().ptr + mCurrentBufferIndex * mRTVDescriptorSize;
        dsvRT.ptr = mDSVDescriptorHeap->GetCPUDescriptorHandleForHeapStart().ptr + mCurrentBufferIndex * mDSVDescriptorSize;

        inCommandList->OMSetRenderTargets(1, &colorRT, FALSE, &dsvRT);
        inCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D12_VIEWPORT viewport = { 0.0f,0.0f,float(mWidth),float(mHeight),0.0f,1.0f };
        D3D12_RECT scissorRect = { 0,0,mWidth,mHeight };

        inCommandList->RSSetViewports(1, &viewport);
        inCommandList->RSSetScissorRects(1, &scissorRect);

        const float clearColor[] = { 0.1f,0.4f,0.6f,1.0f };
        inCommandList->ClearRenderTargetView(colorRT, clearColor, 0, nullptr);
        inCommandList->ClearDepthStencilView(dsvRT, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
    }
    void D3D12SwapChain::EndRenderToSwapChain(ID3D12GraphicsCommandList* inCommandList) {
        D3D12_RESOURCE_BARRIER barriers[2];
        barriers[0] = InitResourceBarrier(mColorRTV[mCurrentBufferIndex], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        barriers[1] = InitResourceBarrier(mDSBuffer[mCurrentBufferIndex], D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_DEPTH_READ);
        inCommandList->ResourceBarrier(2, barriers);
    }
}
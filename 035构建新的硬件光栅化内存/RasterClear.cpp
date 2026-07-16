#include "Nanite.h"
namespace Alice {
    static ID3D12RootSignature* sRootSignature = nullptr;
    static ID3D12PipelineState* sPSO = nullptr;
    static int sResourceBlockIndex = 0;
    void InitRasterClearPass(D3D12Context& inContext, 
        D3DResource* inQueueState, D3DResource* inVisBuffer64,
        D3DResource* inWorkArg0, D3DResource* inWorkArg1) {
        {
            sResourceBlockIndex = inContext.AllocResourceBlock();
            D3D12_CPU_DESCRIPTOR_HANDLE descriptorHeapHandle = inContext.GetResourceBlockBaseCPUDescriptorHandle(sResourceBlockIndex);//0
            inContext.CreateTexture2DUAV(descriptorHeapHandle, inVisBuffer64->mResource, DXGI_FORMAT_R32G32_UINT, 0);
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//1
            inContext.CreateRWStructuredBufferUAV(descriptorHeapHandle, inQueueState->mResource, 1, 8);
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//2
            inContext.CreateRWByteAddressBufferUAV(descriptorHeapHandle, inWorkArg0->mResource, DXGI_FORMAT_R32_TYPELESS);
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//3
            inContext.CreateRWByteAddressBufferUAV(descriptorHeapHandle, inWorkArg1->mResource, DXGI_FORMAT_R32_TYPELESS);
        }
        {
            D3D12_SHADER_BYTECODE csShader;
            CreateShaderFromFileSM6(L"Res/Shader/RasterClear.hlsl", "MainCS", "cs_6_0", &csShader);

            D3D12_ROOT_PARAMETER rootParameters[2];
            rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[0].Descriptor.RegisterSpace = 0;
            rootParameters[0].Descriptor.ShaderRegister = 0;//cbv

            D3D12_DESCRIPTOR_RANGE descriptorRange[4];
            descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
            descriptorRange[0].RegisterSpace = 0;
            descriptorRange[0].BaseShaderRegister = 0;//u0
            descriptorRange[0].NumDescriptors = 1;
            descriptorRange[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
            descriptorRange[1].RegisterSpace = 0;
            descriptorRange[1].BaseShaderRegister = 1;//u1
            descriptorRange[1].NumDescriptors = 1;
            descriptorRange[1].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
            descriptorRange[2].RegisterSpace = 0;
            descriptorRange[2].BaseShaderRegister = 2;//u2
            descriptorRange[2].NumDescriptors = 1;
            descriptorRange[2].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
            descriptorRange[3].RegisterSpace = 0;
            descriptorRange[3].BaseShaderRegister = 3;//u3
            descriptorRange[3].NumDescriptors = 1;
            descriptorRange[3].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;//2 DWORD
            rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[1].DescriptorTable.pDescriptorRanges = descriptorRange;
            rootParameters[1].DescriptorTable.NumDescriptorRanges = _countof(descriptorRange);//uav

            D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
            rootSignatureDesc.NumParameters = _countof(rootParameters);
            rootSignatureDesc.pParameters = rootParameters;
            rootSignatureDesc.NumStaticSamplers = 0;
            rootSignatureDesc.pStaticSamplers = nullptr;
            rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

            sRootSignature = inContext.CreateRootSignature(rootSignatureDesc);
            D3D12_COMPUTE_PIPELINE_STATE_DESC csPSODesc = {};
            csPSODesc.pRootSignature = sRootSignature;
            csPSODesc.CS = csShader;
            inContext.mDevice->CreateComputePipelineState(&csPSODesc, IID_PPV_ARGS(&sPSO));
        }
    }
    void ExecuteRasterClearPass(D3D12Context& inContext, 
        D3DResource* inVisBuffer64, D3DResource* inWorkArg0, D3DResource* inWorkArg1) {
        SCOPED_EVENT(inContext, L"RasterClear");
        inContext.mCommandList->SetDescriptorHeaps(1, &inContext.mGlobalResourceHeap);
        D3D12_RESOURCE_BARRIER barriers[3];
        barriers[0] = InitResourceBarrier(inVisBuffer64->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[1] = InitResourceBarrier(inWorkArg0->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[2] = InitResourceBarrier(inWorkArg1->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);

        inContext.mCommandList->SetPipelineState(sPSO);
        inContext.mCommandList->SetComputeRootSignature(sRootSignature);
        inContext.mCommandList->SetComputeRootConstantBufferView(0, inContext.mGlobalConstantBuffer->mResource->GetGPUVirtualAddress());
        inContext.mCommandList->SetComputeRootDescriptorTable(1, inContext.GetResourceBlockBaseGPUDescriptorHandle(sResourceBlockIndex));
        
        inContext.mCommandList->DiscardResource(inVisBuffer64->mResource, nullptr);
        inContext.mCommandList->Dispatch(175, 60, 1);

        barriers[0] = InitResourceBarrier(inVisBuffer64->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[1] = InitResourceBarrier(inWorkArg0->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[2] = InitResourceBarrier(inWorkArg1->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);
        inContext.SubmitCommandList();
    }
}
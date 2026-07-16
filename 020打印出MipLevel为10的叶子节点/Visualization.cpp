#include "Nanite.h"
namespace Alice {
    static int sResourceBlockIndex = 0;
    static ID3D12RootSignature* sRootSignature = nullptr;
    static ID3D12PipelineState* sPSO = nullptr;
    void InitVisualizationPass(D3D12Context& inContext, D3DResource* inVisBuffer64, D3DResource* inVisualizationBuffer) {
        {
            sResourceBlockIndex = inContext.AllocResourceBlock();
            D3D12_CPU_DESCRIPTOR_HANDLE descriptorHeapHandle = inContext.GetResourceBlockBaseCPUDescriptorHandle(sResourceBlockIndex);//0
            
            {
                D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
                uavDesc.Format = DXGI_FORMAT_R32G32_UINT;
                uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
                uavDesc.Texture2D.MipSlice = 0;
                inContext.mDevice->CreateUnorderedAccessView(inVisBuffer64->mResource, nullptr, &uavDesc, descriptorHeapHandle);
                descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
                descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
                uavDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                inContext.mDevice->CreateUnorderedAccessView(inVisualizationBuffer->mResource, nullptr, &uavDesc, descriptorHeapHandle);
            }
        }
        {
            D3D12_SHADER_BYTECODE csShader;
            CreateShaderFromFileSM6(L"Res/Shader/Visualization.hlsl", "MainCS", "cs_6_0", &csShader);

            D3D12_ROOT_PARAMETER rootParameters[4];

            rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[0].Descriptor.RegisterSpace = 0;
            rootParameters[0].Descriptor.ShaderRegister = 0;//cbv

            rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[1].Descriptor.RegisterSpace = 0;
            rootParameters[1].Descriptor.ShaderRegister = 1;//cbv

            rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[2].Descriptor.RegisterSpace = 0;
            rootParameters[2].Descriptor.ShaderRegister = 2;//cbv

            D3D12_DESCRIPTOR_RANGE descriptorRange[4];
            descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[0].RegisterSpace = 1;
            descriptorRange[0].BaseShaderRegister = 0;//t0
            descriptorRange[0].NumDescriptors = 1;
            descriptorRange[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[1].RegisterSpace = 1;
            descriptorRange[1].BaseShaderRegister = 1;//t1
            descriptorRange[1].NumDescriptors = 1;
            descriptorRange[1].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[2].RegisterSpace = 1;
            descriptorRange[2].BaseShaderRegister = 2;//t2
            descriptorRange[2].NumDescriptors = 1;
            descriptorRange[2].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
            descriptorRange[3].RegisterSpace = 2;
            descriptorRange[3].BaseShaderRegister = 0;//u0
            descriptorRange[3].NumDescriptors = 1;
            descriptorRange[3].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;//2 DWORD
            rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[3].DescriptorTable.pDescriptorRanges = descriptorRange;
            rootParameters[3].DescriptorTable.NumDescriptorRanges = _countof(descriptorRange);//uav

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
    void ExecuteVisualizationPass(D3D12Context& inContext, D3DResource* inVisBuffer64, D3DResource* inVisualizationBuffer) {
        SCOPED_EVENT(inContext, L"Visualization");
        D3D12_RESOURCE_BARRIER barriers[2];
        barriers[0] = InitResourceBarrier(inVisBuffer64->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[1] = InitResourceBarrier(inVisualizationBuffer->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);
        inContext.mCommandList->SetPipelineState(sPSO);
        inContext.mCommandList->SetComputeRootSignature(sRootSignature);

        inContext.mCommandList->SetComputeRootConstantBufferView(2, inContext.mGlobalConstantBuffer->mResource->GetGPUVirtualAddress());
        inContext.mCommandList->SetComputeRootDescriptorTable(3, inContext.GetResourceBlockBaseGPUDescriptorHandle(sResourceBlockIndex));
        //inContext.mCommandList->DiscardResource(visBuffer, nullptr);
        //inContext.mCommandList->Dispatch(175, 60, 1);
        barriers[0] = InitResourceBarrier(inVisBuffer64->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[1] = InitResourceBarrier(inVisualizationBuffer->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);
    }
}
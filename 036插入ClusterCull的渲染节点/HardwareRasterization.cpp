#include "Nanite.h"
namespace Alice {
	static int sResourceBlockIndex = 0;
    static ID3D12RootSignature* sRootSignature = nullptr;
    static ID3D12PipelineState* sPSO = nullptr;
    static ID3D12CommandSignature* sCommandSignature=nullptr;
	void InitHWRasterizePass(D3D12Context& inContext, 
		D3DResource* inCluterPageData, 
		D3DResource* inVisBuffer64,
        D3DResource* inMainAndPostNodeAndClusterBatches) {
        D3D12_SHADER_BYTECODE vsShader, psShader;
        CreateShaderFromFileSM6(L"Res/Shader/HWRasterize.hlsl", "MainVS", "vs_6_6", &vsShader);
        CreateShaderFromFileSM6(L"Res/Shader/HWRasterize.hlsl", "MainPS", "ps_6_6", &psShader);
        //SSBO -> triangle
        //root signature
        {
            D3D12_ROOT_PARAMETER rootParameters[2];
            
            rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;//2 DWORD
            rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[0].Descriptor.RegisterSpace = 0;
            rootParameters[0].Descriptor.ShaderRegister = 0;//b0

            D3D12_DESCRIPTOR_RANGE descriptorRange[8];

            descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[0].RegisterSpace = 0;
            descriptorRange[0].BaseShaderRegister = 0;//t0
            descriptorRange[0].NumDescriptors = 1;
            descriptorRange[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[1].RegisterSpace = 0;
            descriptorRange[1].BaseShaderRegister = 1;//t1
            descriptorRange[1].NumDescriptors = 1;
            descriptorRange[1].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[2].RegisterSpace = 0;
            descriptorRange[2].BaseShaderRegister = 2;//t0
            descriptorRange[2].NumDescriptors = 1;
            descriptorRange[2].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[3].RegisterSpace = 0;
            descriptorRange[3].BaseShaderRegister = 3;//t0
            descriptorRange[3].NumDescriptors = 1;
            descriptorRange[3].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[4].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[4].RegisterSpace = 0;
            descriptorRange[4].BaseShaderRegister = 4;//t0
            descriptorRange[4].NumDescriptors = 1;
            descriptorRange[4].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[5].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[5].RegisterSpace = 0;
            descriptorRange[5].BaseShaderRegister = 5;//t0
            descriptorRange[5].NumDescriptors = 1;
            descriptorRange[5].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[6].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[6].RegisterSpace = 0;
            descriptorRange[6].BaseShaderRegister = 6;//t0
            descriptorRange[6].NumDescriptors = 1;
            descriptorRange[6].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            descriptorRange[7].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
            descriptorRange[7].RegisterSpace = 0;
            descriptorRange[7].BaseShaderRegister = 0;//u0
            descriptorRange[7].NumDescriptors = 1;
            descriptorRange[7].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;//2 DWORD
            rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[1].DescriptorTable.pDescriptorRanges = descriptorRange;
            rootParameters[1].DescriptorTable.NumDescriptorRanges = _countof(descriptorRange);//t0


            D3D12_STATIC_SAMPLER_DESC samplerDesc[1];
            memset(samplerDesc, 0, sizeof(D3D12_STATIC_SAMPLER_DESC) * _countof(samplerDesc));
            samplerDesc[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            samplerDesc[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplerDesc[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplerDesc[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplerDesc[0].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
            samplerDesc[0].MaxLOD = D3D12_FLOAT32_MAX;
            samplerDesc[0].RegisterSpace = 0;
            samplerDesc[0].ShaderRegister = 0;//s0
            samplerDesc[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

            D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
            rootSignatureDesc.NumParameters = _countof(rootParameters);
            rootSignatureDesc.pParameters = rootParameters;
            rootSignatureDesc.NumStaticSamplers = _countof(samplerDesc);
            rootSignatureDesc.pStaticSamplers = samplerDesc;
            rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

            ID3DBlob* signature;
            HRESULT hResult = D3D12SerializeRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr);
            inContext.mDevice->CreateRootSignature(
                0, signature->GetBufferPointer(), signature->GetBufferSize(),
                IID_PPV_ARGS(&sRootSignature));
            signature->Release();


            sResourceBlockIndex = inContext.AllocResourceBlock();
            D3D12_CPU_DESCRIPTOR_HANDLE descriptorHeapHandle = inContext.GetResourceBlockBaseCPUDescriptorHandle(sResourceBlockIndex);//0
            inContext.CreateRWByteAddressBufferUAV(descriptorHeapHandle, inCluterPageData->mResource, DXGI_FORMAT_R32_TYPELESS);
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//1
            inContext.CreateRWByteAddressBufferUAV(descriptorHeapHandle, inMainAndPostNodeAndClusterBatches->mResource, DXGI_FORMAT_R32_TYPELESS);
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//2
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//3
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//4
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//5
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//6
            descriptorHeapHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//7
            {
                D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
                uavDesc.Format = DXGI_FORMAT_R32G32_UINT;
                uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
                uavDesc.Texture2D.MipSlice = 0;
                inContext.mDevice->CreateUnorderedAccessView(inVisBuffer64->mResource, nullptr, &uavDesc, descriptorHeapHandle);
            }
        }
        //pipeline state object
        {
            D3D12_INPUT_LAYOUT_DESC vertexDataLayoutDesc = {};
            vertexDataLayoutDesc.NumElements = 0;
            vertexDataLayoutDesc.pInputElementDescs = nullptr;

            D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
            psoDesc.pRootSignature = sRootSignature;
            psoDesc.VS = vsShader;
            psoDesc.PS = psShader;
            psoDesc.RTVFormats[0] = DXGI_FORMAT_UNKNOWN;
            psoDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
            psoDesc.SampleDesc.Count = 1;
            psoDesc.SampleDesc.Quality = 0;
            psoDesc.SampleMask = 0xffffffff;
            psoDesc.InputLayout = vertexDataLayoutDesc;
            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

            psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
            psoDesc.RasterizerState.DepthClipEnable = TRUE;
            psoDesc.RasterizerState.FrontCounterClockwise = true;

            psoDesc.DepthStencilState.DepthEnable = FALSE;
            psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
            psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
            psoDesc.DepthStencilState.StencilEnable = FALSE;

            psoDesc.BlendState = { 0 };
            D3D12_RENDER_TARGET_BLEND_DESC rtBlendDesc = {
                FALSE,FALSE,
                D3D12_BLEND_SRC_ALPHA,D3D12_BLEND_INV_SRC_ALPHA,D3D12_BLEND_OP_ADD,
                D3D12_BLEND_SRC_ALPHA,D3D12_BLEND_INV_SRC_ALPHA,D3D12_BLEND_OP_ADD,
                D3D12_LOGIC_OP_NOOP,
                D3D12_COLOR_WRITE_ENABLE_ALL,
            };
            for (int i = 0; i < D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
                psoDesc.BlendState.RenderTarget[i] = rtBlendDesc;
            psoDesc.NumRenderTargets = 0;

            HRESULT hResult = inContext.mDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&sPSO));
            if (FAILED(hResult)) {
                printf("CreateGraphicsPipelineState failed: 0x%08x\n", hResult);
            }
        }
        {
            D3D12_INDIRECT_ARGUMENT_DESC argumentDesc[1] = {};
            argumentDesc[0].Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;

            D3D12_COMMAND_SIGNATURE_DESC commandSignatureDesc = {};
            commandSignatureDesc.pArgumentDescs = argumentDesc;
            commandSignatureDesc.NumArgumentDescs = _countof(argumentDesc);
            commandSignatureDesc.ByteStride = sizeof(unsigned int) * 4;

            inContext.mDevice->CreateCommandSignature(&commandSignatureDesc, nullptr, IID_PPV_ARGS(&sCommandSignature));
        }
	}
	void ExecuteHWRasterizePass(D3D12Context& inContext, int inCanvasWidth, int inCanvasHeight, D3DResource* inDrawArgs, D3DResource* inVisBuffer64) {
        SCOPED_EVENT(inContext, L"HWRasterize");
        D3D12_RESOURCE_BARRIER barriers[1];
        barriers[0] = InitResourceBarrier(inVisBuffer64->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);

        inContext.mCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        inContext.mCommandList->SetGraphicsRootSignature(sRootSignature);
        inContext.mCommandList->SetPipelineState(sPSO);

        D3D12_VIEWPORT viewport = { 0.0f,0.0f,float(inCanvasWidth),float(inCanvasHeight),0.0f,1.0f};
        D3D12_RECT scissorRect = { 0,0,unsigned int(inCanvasWidth),unsigned int(inCanvasHeight)};
        inContext.mCommandList->RSSetViewports(1, &viewport);
        inContext.mCommandList->RSSetScissorRects(1, &scissorRect);
        inContext.mCommandList->SetGraphicsRootConstantBufferView(0, inContext.mGlobalConstantBuffer->mResource->GetGPUVirtualAddress());
        inContext.mCommandList->SetGraphicsRootDescriptorTable(1, inContext.GetResourceBlockBaseGPUDescriptorHandle(sResourceBlockIndex));
        //128 x 3 = 384
        //inContext.mCommandList->DrawInstanced(384, 1, 0, 0);
        inContext.mCommandList->ExecuteIndirect(sCommandSignature, 1, inDrawArgs->mResource, 0, nullptr, 0);
        barriers[0] = InitResourceBarrier(inVisBuffer64->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);
        inContext.SubmitCommandList();
	}
}
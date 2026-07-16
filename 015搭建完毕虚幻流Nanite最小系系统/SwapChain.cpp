#include "Nanite.h"
namespace Alice {
	static ID3D12Resource* sFSQVertexBuffer = nullptr;
	static D3D12_VERTEX_BUFFER_VIEW sFSQVertexBufferView = {};
	static ID3D12PipelineState* sPSO = nullptr;
	static ID3D12RootSignature* sRootSignature = nullptr;
	static int sResourceBlockIndex = 0;
    ID3D12Resource* CreateBufferObject(D3D12Context& inContext, void* inData, int inDataLen, D3D12_RESOURCE_STATES inFinalResourceState) {
        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
        D3D12_RESOURCE_DESC d3d12ResourceDesc = {};
        d3d12ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d3d12ResourceDesc.Alignment = 0;
        d3d12ResourceDesc.Width = inDataLen;
        d3d12ResourceDesc.Height = 1;
        d3d12ResourceDesc.DepthOrArraySize = 1;
        d3d12ResourceDesc.MipLevels = 1;
        d3d12ResourceDesc.Format = DXGI_FORMAT_UNKNOWN;
        d3d12ResourceDesc.SampleDesc.Count = 1;
        d3d12ResourceDesc.SampleDesc.Quality = 0;
        d3d12ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        ID3D12Resource* bufferObject = nullptr;
        inContext.mDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &d3d12ResourceDesc,
            D3D12_RESOURCE_STATE_COMMON,//initial state
            nullptr,
            IID_PPV_ARGS(&bufferObject)
        );
        d3d12ResourceDesc = bufferObject->GetDesc();
        UINT64 memorySizeUsed = 0;
        UINT64 rowSizeInBytes = 0;
        UINT rowUsed = 0;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT subresourceFootprint;
        inContext.mDevice->GetCopyableFootprints(&d3d12ResourceDesc, 0, 1, 0, &subresourceFootprint, &rowUsed, &rowSizeInBytes, &memorySizeUsed);
        // 3 x 4 x 4 = 48bytes,32bytes,24bytes + 24bytes
        ID3D12Resource* tempBufferObject = nullptr;
        d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;//cpu,gpu
        inContext.mDevice->CreateCommittedResource(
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
        const BYTE* pSrcData = reinterpret_cast<BYTE*>(inData);
        for (UINT i = 0; i < rowUsed; i++) {
            memcpy(pDstTempBuffer + subresourceFootprint.Footprint.RowPitch * i, pSrcData + rowSizeInBytes * i, rowSizeInBytes);
        }
        tempBufferObject->Unmap(0, nullptr);
        inContext.mCommandList->CopyBufferRegion(bufferObject, 0, tempBufferObject, 0, subresourceFootprint.Footprint.Width);
        D3D12_RESOURCE_BARRIER barrier = InitResourceBarrier(bufferObject, D3D12_RESOURCE_STATE_COPY_DEST, inFinalResourceState);
        inContext.mCommandList->ResourceBarrier(1, &barrier);
        return bufferObject;
    }
	void InitSwapChainPass(D3D12Context& inContext, D3DResource* inVisualizeBuffer) {
        sResourceBlockIndex = inContext.AllocResourceBlock();
        D3D12_SHADER_BYTECODE vsShader, psShader;
        CreateShaderFromFileSM6(L"Res/Shader/SwapChainPresent.hlsl", "MainVS", "vs_6_0", &vsShader);
        CreateShaderFromFileSM6(L"Res/Shader/SwapChainPresent.hlsl", "MainPS", "ps_6_0", &psShader);
        //root signature
        {
            D3D12_ROOT_PARAMETER rootParameters[1];

            D3D12_DESCRIPTOR_RANGE descriptorRange[1];
            descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            descriptorRange[0].RegisterSpace = 0;
            descriptorRange[0].BaseShaderRegister = 0;//t0
            descriptorRange[0].NumDescriptors = 1;
            descriptorRange[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

            rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;//2 DWORD
            rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            rootParameters[0].DescriptorTable.pDescriptorRanges = descriptorRange;
            rootParameters[0].DescriptorTable.NumDescriptorRanges = _countof(descriptorRange);//t0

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

            D3D12_CPU_DESCRIPTOR_HANDLE descriptorHeapHandle = inContext.GetResourceBlockBaseCPUDescriptorHandle(sResourceBlockIndex);
            D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
            srvDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
            srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = 1;
            inContext.mDevice->CreateShaderResourceView(inVisualizeBuffer->mResource, &srvDesc, descriptorHeapHandle);
        }
        //pipeline state object
        {
            D3D12_INPUT_ELEMENT_DESC vertexDataElementDesc[] = {
                {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,sizeof(float) * 4,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"NORMAL",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,sizeof(float) * 8,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TANGENT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,sizeof(float) * 12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}
            };
            D3D12_INPUT_LAYOUT_DESC vertexDataLayoutDesc = {};
            vertexDataLayoutDesc.NumElements = 4;
            vertexDataLayoutDesc.pInputElementDescs = vertexDataElementDesc;

            D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
            psoDesc.pRootSignature = sRootSignature;
            psoDesc.VS = vsShader;
            psoDesc.PS = psShader;
            psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
            psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
            psoDesc.SampleDesc.Count = 1;
            psoDesc.SampleDesc.Quality = 0;
            psoDesc.SampleMask = 0xffffffff;
            psoDesc.InputLayout = vertexDataLayoutDesc;
            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

            psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
            psoDesc.RasterizerState.DepthClipEnable = TRUE;

            psoDesc.DepthStencilState.DepthEnable = TRUE;
            psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
            psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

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
            psoDesc.NumRenderTargets = 1;
            HRESULT hResult = inContext.mDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&sPSO));
            if (FAILED(hResult)) {
                printf("CreateGraphicsPipelineState failed: 0x%08x\n", hResult);
            }
        }
        //vertex buffer
        {
            struct StaticMeshComponentVertexData {
                float mPosition[4];
                float mTexcoord[4];
                float mNormal[4];
                float mTangent[4];
            };
            auto vertexData = new StaticMeshComponentVertexData[3];
            vertexData[0].mPosition[0] = -3.0f;
            vertexData[0].mPosition[1] = -1.0f;
            vertexData[0].mPosition[2] = 0.5f;
            vertexData[0].mPosition[3] = 1.0f;
            vertexData[0].mTexcoord[0] = -1.0f;
            vertexData[0].mTexcoord[1] = 1.0f;
            vertexData[0].mTexcoord[2] = 0.5f;
            vertexData[0].mTexcoord[3] = 1.0f;

            vertexData[1].mPosition[0] = 1.0f;
            vertexData[1].mPosition[1] = 3.0f;
            vertexData[1].mPosition[2] = 0.5f;
            vertexData[1].mPosition[3] = 1.0f;
            vertexData[1].mTexcoord[0] = 1.0f;
            vertexData[1].mTexcoord[1] = -1.0f;
            vertexData[1].mTexcoord[2] = 0.5f;
            vertexData[1].mTexcoord[3] = 1.0f;

            vertexData[2].mPosition[0] = 1.0f;
            vertexData[2].mPosition[1] = -1.0f;
            vertexData[2].mPosition[2] = 0.5f;
            vertexData[2].mPosition[3] = 1.0f;
            vertexData[2].mTexcoord[0] = 1.0f;
            vertexData[2].mTexcoord[1] = 1.0f;
            vertexData[2].mTexcoord[2] = 0.5f;
            vertexData[2].mTexcoord[3] = 1.0f;

            sFSQVertexBuffer = CreateBufferObject(inContext, vertexData, sizeof(StaticMeshComponentVertexData) * 3, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);

            sFSQVertexBufferView.BufferLocation = sFSQVertexBuffer->GetGPUVirtualAddress();
            sFSQVertexBufferView.StrideInBytes = sizeof(StaticMeshComponentVertexData);
            sFSQVertexBufferView.SizeInBytes = sizeof(StaticMeshComponentVertexData) * 3;
        }
	}
	void ExecuteSwapChainPass(D3D12Context& inContext) {
		SCOPED_EVENT(inContext, L"SwapChain");
        inContext.mCommandList->SetGraphicsRootSignature(sRootSignature);
        inContext.mCommandList->SetPipelineState(sPSO);
        inContext.mCommandList->SetGraphicsRootDescriptorTable(0, inContext.GetResourceBlockBaseGPUDescriptorHandle(sResourceBlockIndex));
        inContext.mCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        inContext.mCommandList->IASetVertexBuffers(0, 1, &sFSQVertexBufferView);
        inContext.mCommandList->DrawInstanced(3, 1, 0, 0);
	}
}
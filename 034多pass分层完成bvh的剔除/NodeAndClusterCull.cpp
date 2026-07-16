#include "Nanite.h"
namespace Alice {
	static int sResourceBlockIndex = 0;
	ID3D12RootSignature* sRootSignature;
	ID3D12PipelineState* sPSO;
	void InitNodeAndClusterCullPass(D3D12Context& inContext,
		D3DResource* inHierarchyBuffer,
		D3DResource* inOutRasterBinMeta, D3DResource* inOutMainAndPostNodeAndClusterBatches) {
		D3D12_SHADER_BYTECODE csShader;//1->group->wave lane
		CreateShaderFromFileSM6(L"Res/Shader/NodeAndClusterCull.hlsl","MainCS","cs_6_0",&csShader);

		D3D12_ROOT_PARAMETER rootParameters[2];

		rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
		rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
		rootParameters[0].Descriptor.RegisterSpace = 0;
		rootParameters[0].Descriptor.ShaderRegister = 0;

		D3D12_DESCRIPTOR_RANGE descriptorRanges[5];
		descriptorRanges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		descriptorRanges[0].RegisterSpace = 0;
		descriptorRanges[0].BaseShaderRegister = 0;//t0,hb
		descriptorRanges[0].NumDescriptors = 1;
		descriptorRanges[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

		descriptorRanges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		descriptorRanges[1].RegisterSpace = 0;
		descriptorRanges[1].BaseShaderRegister = 1;//t0,hb
		descriptorRanges[1].NumDescriptors = 1;
		descriptorRanges[1].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

		descriptorRanges[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
		descriptorRanges[2].RegisterSpace = 0;
		descriptorRanges[2].BaseShaderRegister = 0;//u0
		descriptorRanges[2].NumDescriptors = 1;
		descriptorRanges[2].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

		descriptorRanges[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
		descriptorRanges[3].RegisterSpace = 0;
		descriptorRanges[3].BaseShaderRegister = 1;//u1
		descriptorRanges[3].NumDescriptors = 1;
		descriptorRanges[3].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

		descriptorRanges[4].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
		descriptorRanges[4].RegisterSpace = 0;
		descriptorRanges[4].BaseShaderRegister = 2;//u2
		descriptorRanges[4].NumDescriptors = 1;
		descriptorRanges[4].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

		rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
		rootParameters[1].DescriptorTable.pDescriptorRanges = descriptorRanges;
		rootParameters[1].DescriptorTable.NumDescriptorRanges = _countof(descriptorRanges);

		D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
		rootSignatureDesc.NumParameters = _countof(rootParameters);
		rootSignatureDesc.pParameters = rootParameters;
		rootSignatureDesc.pStaticSamplers = nullptr;
		rootSignatureDesc.NumStaticSamplers = 0;
		rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

		sRootSignature = inContext.CreateRootSignature(rootSignatureDesc);

		D3D12_COMPUTE_PIPELINE_STATE_DESC computePipelineStateDesc = {};
		computePipelineStateDesc.CS = csShader;
		computePipelineStateDesc.pRootSignature = sRootSignature;

		inContext.mDevice->CreateComputePipelineState(&computePipelineStateDesc, IID_PPV_ARGS(&sPSO));

		sResourceBlockIndex = inContext.AllocResourceBlock();
		D3D12_CPU_DESCRIPTOR_HANDLE descriptorHandle = inContext.GetResourceBlockBaseCPUDescriptorHandle(sResourceBlockIndex);//0
		inContext.CreateRWByteAddressBufferUAV(descriptorHandle,inHierarchyBuffer->mResource, DXGI_FORMAT_R32_TYPELESS);
		descriptorHandle.ptr+= inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//1
		descriptorHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//2
		//inContext.CreateRWByteAddressBufferUAV(descriptorHandle, inOutResult->mResource, DXGI_FORMAT_R32_TYPELESS);
		descriptorHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//3
		inContext.CreateRWByteAddressBufferUAV(descriptorHandle, inOutRasterBinMeta->mResource, DXGI_FORMAT_R32_TYPELESS);
		descriptorHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//4
		inContext.CreateRWByteAddressBufferUAV(descriptorHandle, inOutMainAndPostNodeAndClusterBatches->mResource, DXGI_FORMAT_R32_TYPELESS);
	}
	void ExecuteNodeAndClusterCullPass(D3D12Context& inContext, int inLevel,
		D3DResource* inWorkArgs, D3DResource* inOutResult,
		D3DResource* inOutMainAndPostNodeAndClusterBatches
	) {
		TCHAR buffer[256] = {0};
		wsprintf(buffer, L"NodeAndClusterCull_%d", inLevel);
		SCOPED_EVENT(inContext, buffer);

		D3D12_RESOURCE_BARRIER barriers[2];
		barriers[0] = InitResourceBarrier(inOutMainAndPostNodeAndClusterBatches->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		barriers[1] = InitResourceBarrier(inOutResult->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);

		D3D12_CPU_DESCRIPTOR_HANDLE descriptorHandle = inContext.GetResourceBlockBaseCPUDescriptorHandle(sResourceBlockIndex);//0
		descriptorHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//1
		inContext.CreateRWByteAddressBufferUAV(descriptorHandle, inWorkArgs->mResource, DXGI_FORMAT_R32_TYPELESS);
		descriptorHandle.ptr += inContext.mDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);//2
		inContext.CreateRWByteAddressBufferUAV(descriptorHandle, inOutResult->mResource, DXGI_FORMAT_R32_TYPELESS);
		
		inContext.mCommandList->SetPipelineState(sPSO);
		inContext.mCommandList->SetComputeRootSignature(sRootSignature);

		inContext.mCommandList->SetComputeRootConstantBufferView(0, inContext.mGlobalConstantBuffer->mResource->GetGPUVirtualAddress());
		inContext.mCommandList->SetComputeRootDescriptorTable(1, inContext.GetResourceBlockBaseGPUDescriptorHandle(sResourceBlockIndex));

		inContext.mCommandList->Dispatch(1, 1, 1);//thread group

		barriers[0] = InitResourceBarrier(inOutMainAndPostNodeAndClusterBatches->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
		barriers[1] = InitResourceBarrier(inOutResult->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
		inContext.mCommandList->ResourceBarrier(_countof(barriers), barriers);

		inContext.SubmitCommandList();
	}
}
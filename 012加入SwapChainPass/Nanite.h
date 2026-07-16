#pragma once
#include "D3D12Context.h"

namespace Alice {
	//resource
	D3DResource* InitHierarchyBuffer(D3D12Context& inContext);
	D3DResource* InitNaniteMeshBuffer(D3D12Context& inContext);
	D3DResource* InitVisualizeBuffer(D3D12Context& inContext);

	//init cluster selection
	void InitClusterSelectionPass(D3D12Context& inContext,D3DResource* inHierarchyBuffer
		, D3DResource* inOutResult);
	void InitSwapChainPass(D3D12Context& inContext, D3DResource* inVisualizeBuffer);

	//cluster selection pass
	void ExecuteClusterSelectionPass(D3D12Context& inContext);
	void ExecuteSwapChainPass(D3D12Context& inContext);
}
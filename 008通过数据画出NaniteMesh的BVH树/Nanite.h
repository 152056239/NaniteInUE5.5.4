#pragma once
#include "D3D12Context.h"

namespace Alice {
	//resource
	D3DResource* InitHierarchyBuffer(D3D12Context& inContext);

	//init cluster selection
	void InitClusterSelectionPass(D3D12Context& inContext,D3DResource* inHierarchyBuffer
		, D3DResource* inOutResult);

	//cluster selection pass
	void ExecuteClusterSelectionPass(D3D12Context& inContext);
}
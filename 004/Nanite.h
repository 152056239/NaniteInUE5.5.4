#pragma once
#include "D3D12Context.h"

namespace Alice {
	//init cluster selection
	void InitClusterSelectionPass(D3D12Context& inContext,D3DResource* inHierarchyBuffer);

	//cluster selection pass
	void ExecuteClusterSelectionPass(D3D12Context& inContext);
}
#pragma once
#include "D3D12Context.h"

namespace Alice {
	//init cluster selection
	void InitClusterSelectionPass(D3D12Context& inContext);

	//cluster selection pass
	void ExecuteClusterSelectionPass(D3D12Context& inContext);
}
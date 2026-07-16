#pragma once
#include "D3D12Context.h"

namespace Alice {
	//resource
	D3DResource* InitHierarchyBuffer(D3D12Context& inContext);
	D3DResource* InitNaniteMeshBuffer(D3D12Context& inContext);
	D3DResource* InitVisualizeBuffer(D3D12Context& inContext);
	D3DResource* InitMainAndPostNodeAndClusterBatches(D3D12Context& inContext);
	D3DResource* InitVisbleClusters(D3D12Context& inContext);
	D3DResource* InitVisBuffer64(D3D12Context& inContext);
	D3DResource* InitRasterBinMeta(D3D12Context& inContext);
	D3DResource* InitRasterBinData(D3D12Context& inContext);
	D3DResource* InitQueueState(D3D12Context& inContext);

	//init cluster selection
	void InitRasterClearPass(D3D12Context& inContext, D3DResource* inQueueState, 
		D3DResource* inVisBuffer64, D3DResource* inWorkArg0, D3DResource* inWorkArg1);
	void InitNodeAndClusterCullPass(D3D12Context& inContext,D3DResource*inQueueState,
		D3DResource* inHierarchyBuffer,
		D3DResource* inOutMainAndPostNodeAndClusterBatches);
	void InitClusterCullPass(D3D12Context& inContext, D3DResource* inCluterPageData,
		D3DResource* inQueueState, D3DResource* inMainAndPostNodeAndClusterBatches,
		D3DResource* inOutVisibleClusters);
	void InitHWRasterizePass(D3D12Context& inContext,D3DResource* inCluterPageData,D3DResource* inVisBuffer64, D3DResource* inMainAndPostNodeAndClusterBatches);
	void InitVisualizationPass(D3D12Context& inContext,D3DResource* inVisBuffer64, D3DResource* inVisualizationBuffer);
	void InitSwapChainPass(D3D12Context& inContext, D3DResource* inVisualizeBuffer);

	//cluster selection pass
	void ExecuteRasterClearPass(D3D12Context& inContext, D3DResource* inVisBuffer64, D3DResource* inWorkArg0, D3DResource* inWorkArg1);
	void ExecuteNodeAndClusterCullPass(D3D12Context& inContext,int inLevel,
		D3DResource* inWorkArgs, D3DResource* inOutResult,
		D3DResource* inOutMainAndPostNodeAndClusterBatches);
	void ExecuteClusterCullPass(D3D12Context& inContext, D3DResource* inWorkArgs,
		D3DResource* inOutVisibleClusters
	);
	void ExecuteHWRasterizePass(D3D12Context& inContext,int inCanvasWidth,int inCanvasHeight, D3DResource* inDrawArgs, D3DResource* inVisBuffer64);
	void ExecuteVisualizationPass(D3D12Context& inContext, D3DResource* inVisBuffer64, D3DResource* inVisualizationBuffer);
	void ExecuteSwapChainPass(D3D12Context& inContext);
}
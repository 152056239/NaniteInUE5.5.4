#include "Nanite.h"

namespace Alice {
	//ClusterPageData
	D3DResource* InitHierarchyBuffer(D3D12Context& inContext) {
		D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
		resourceWrapper->mResource->SetName(L"Nanite.HierarchyBuffer");
		size_t fileSize = 0;
		unsigned char* fileContent = LoadFileContent("Res/Data/mitsuba.bvh", fileSize);
		//upload data to gpu
		inContext.UploadDataToGPUBuffer(resourceWrapper, fileContent, fileSize);
		delete[] fileContent;
		return resourceWrapper;
	}
	D3DResource* InitNaniteMeshBuffer(D3D12Context& inContext) {
        D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
        resourceWrapper->mResource->SetName(L"Nanite.ClusterPageData");
        size_t fileSize = 0;
        unsigned char* fileContent = LoadFileContent("Res/Data/mitsuba.nanitemesh", fileSize);
        //upload data to gpu
        inContext.UploadDataToGPUBuffer(resourceWrapper, fileContent, fileSize);
        delete[] fileContent;
        return resourceWrapper;
	}
	D3DResource* InitVisualizeBuffer(D3D12Context& inContext) {
        D3D12_RESOURCE_DESC resourceDesc = {};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Alignment = 65536;
        resourceDesc.Width = 1399;
        resourceDesc.Height = 479;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.SampleDesc.Quality = 0;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
        ID3D12Resource* resource;
        HRESULT hResult = inContext.mDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &resourceDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&resource)
        );
        resource->SetName(L"Nanite.VisualizeBuffer");
        D3DResource* d3dResource = new D3DResource(D3D12_RESOURCE_STATE_GENERIC_READ);
        d3dResource->mResource = resource;
        return d3dResource;
	}
    D3DResource* InitVisBuffer64(D3D12Context& inContext) {
        D3D12_RESOURCE_DESC resourceDesc = {};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Alignment = 65536;
        resourceDesc.Width = 1400;
        resourceDesc.Height = 480;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = DXGI_FORMAT_R32G32_UINT;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.SampleDesc.Quality = 0;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
        ID3D12Resource* resource;
        HRESULT hResult = inContext.mDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &resourceDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&resource)
        );
        resource->SetName(L"Nanite.VisBuffer64");
        D3DResource* visBuffer64 = new D3DResource(D3D12_RESOURCE_STATE_GENERIC_READ);
        visBuffer64->mResource = resource;
        return visBuffer64;
    }
    D3DResource* InitMainAndPostNodeAndClusterBatches(D3D12Context& inContext) {
        D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
        resourceWrapper->mResource->SetName(L"Nanite.MainAndPostNodeAndClusterBatches");
        return resourceWrapper;
    }
    D3DResource* InitVisbleClusters(D3D12Context& inContext) {
        D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
        resourceWrapper->mResource->SetName(L"Nanite.VisbleClustersSWHW");
        return resourceWrapper;
    }
    D3DResource* InitRasterBinMeta(D3D12Context& inContext) {
        D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
        resourceWrapper->mResource->SetName(L"Nanite.RasterBinMeta");
        return resourceWrapper;
    }
    D3DResource* InitRasterBinData(D3D12Context& inContext) {
        D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
        resourceWrapper->mResource->SetName(L"Nanite.RasterBinData");
        return resourceWrapper;
    }
    D3DResource* InitQueueState(D3D12Context& inContext) {
        D3DResource* resourceWrapper = inContext.InitBufferResource(8);
        resourceWrapper->mResource->SetName(L"Nanite.QueueState");
        return resourceWrapper;
    }
}
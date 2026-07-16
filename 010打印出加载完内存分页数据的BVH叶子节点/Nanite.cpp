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
}
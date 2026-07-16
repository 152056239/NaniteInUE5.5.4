cbuffer globalConstants:register(b0){
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    float4x4 ModelMatrix;
    uint4 GlobalConstants_Misc0;//x=>MipLevel
	float4 Nanite_ViewOrigin;//=>FNaniteView
	float4 Nanite_ViewForward;//=>FNaniteView.ViewForward
};
struct FQueueState{
	uint mTotalClusterCount;
	// 0
	uint mClusterWriteOffset;
	// 1
};
ByteAddressBuffer MainAndPostNodeAndClusterBatches:register(t0);
ByteAddressBuffer ClusterPageData:register(t1);
RWByteAddressBuffer WorkArg:register(u0);
RWStructuredBuffer<FQueueState> QueueState:register(u1);//cluster
RWByteAddressBuffer OutVisibleClustersSWHW:register(u2);//

#define NANITE_MAX_BVH_NODE_FANOUT_BITS						2
#define NANITE_MAX_BVH_NODE_FANOUT_MASK						((1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)-1)
#define NANITE_MAX_BVH_NODE_FANOUT							(1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)
#define NANITE_BVH_NODE_ENABLE_MASK							((1 << NANITE_MAX_BVH_NODE_FANOUT)-1)
#define HIERARCHY_NODE_SLICE_SIZE	((4 + 4 + 4 + 1) * 4 * NANITE_MAX_BVH_NODE_FANOUT)

#define NANITE_MAX_CLUSTERS_PER_GROUP_BITS					9
#define NANITE_MAX_GROUP_PARTS_BITS							5
#define NANITE_MAX_RESOURCE_PAGES_BITS						16 // 2GB of 32kb root pages or 4GB of 64kb streaming pages

struct FHierarchyNodeSlice
{
	float4	LODBounds;
	float3	BoxBoundsCenter;
	float3	BoxBoundsExtent;
	float	MinLODError;
	float	MaxParentLODError;
	uint	ChildStartReference;	// Can be node (index) or cluster (page:cluster)
	uint	NumChildren;
	uint	StartPageIndex;
	uint	NumPages;
	bool	bEnabled;
	bool	bLoaded;
	bool	bLeaf;
};
struct ClusterInfo{
	uint BaseAddress;
	uint IndexDataOffset;
	uint IndexCount;
	float4 LODBounds;//bounding sphere
	float LODError;//
	float EdgeLength;//
};
ClusterInfo GetClusterinfo(uint inPageIndex,uint inClusterIndex){
	uint pageBaseAddressOffset=ClusterPageData.Load(4u+inPageIndex*4u);
	uint clusterCountOnPage=ClusterPageData.Load(pageBaseAddressOffset);//4u
	uint clusterDataOffset=ClusterPageData.Load(pageBaseAddressOffset+4u+4u*inClusterIndex);
	uint clusterBaseAddressOffset=pageBaseAddressOffset+4u+clusterCountOnPage*4u+clusterDataOffset;
	uint clusterIndexDataOffset=ClusterPageData.Load(clusterBaseAddressOffset);
	uint clusterIndexCount=ClusterPageData.Load(clusterBaseAddressOffset+4u);
	uint4 clusterLODBounds=ClusterPageData.Load4(clusterBaseAddressOffset+8u);
	uint clusterLODErrorAndEdgeLength=ClusterPageData.Load(clusterBaseAddressOffset+24u);
	ClusterInfo clusterInfo;
	clusterInfo.BaseAddress=clusterBaseAddressOffset;
	clusterInfo.IndexDataOffset=clusterIndexDataOffset;
	clusterInfo.IndexCount=clusterIndexCount;
	clusterInfo.LODBounds=asfloat(clusterLODBounds);
	clusterInfo.LODError=f16tof32(clusterLODErrorAndEdgeLength);
	clusterInfo.EdgeLength=f16tof32(clusterLODErrorAndEdgeLength>>16);
	return clusterInfo;
}
float2 GetProjectionScales(float4 inSphereWS){
	if(ProjectionMatrix[3][3]>=1.0f){//not ortho
		return float2(1.0f,1.0f);
	}
	//translated world
	//min z(0.1) * 0.1,max(0.9) z * 100.0
	float3 center=inSphereWS.xyz;
	float radius=inSphereWS.w;
	
	float distanceToSphereCenterSq=dot(center,center);
	float distanceToSphereCenter=sqrt(distanceToSphereCenterSq);
	
	float zVS=dot(Nanite_ViewForward.xyz,center);//center
	
	float xVSSq=distanceToSphereCenterSq-zVS*zVS;
	float xVS=sqrt(max(0.0f,xVSSq));

	float distanceToTangentPointSq=distanceToSphereCenterSq-radius*radius;
	float distanceToTangentPoint=sqrt(max(0.0f,distanceToTangentPointSq));

	float sinTheta=radius/distanceToSphereCenter;
	float cosTheta=distanceToTangentPoint/distanceToSphereCenter;

	float a=(-sinTheta*xVS+cosTheta*zVS)/distanceToSphereCenter;
	float b=(sinTheta*xVS+cosTheta*zVS)/distanceToSphereCenter;

	float minZ=max(10.0f,zVS-radius);
	float maxZ=max(10.0f,zVS+radius);
	
	if(zVS+radius>10.0f){
		return float2(minZ*a,maxZ*b);
	}
	return float2(0.0f,0.0f);
}
uint BitFieldExtractU32(uint Data, uint Size, uint Offset)
{
	// Shift amounts are implicitly &31 in HLSL, so they should be optimized away on most platforms
	// In GLSL shift amounts < 0 or >= word_size are undefined, so we better be explicit
	Size &= 31;
	Offset &= 31;
	return (Data >> Offset) & ((1u << Size) - 1u);
}

void StoreCluster(inout uint inClusterOffset,FHierarchyNodeSlice inHierarchyNodeSlice){
	uint clusterCount=inHierarchyNodeSlice.NumChildren;
	uint pageIndex=inHierarchyNodeSlice.ChildStartReference>>8;
	uint localClusterOffset=inHierarchyNodeSlice.ChildStartReference&0xFFu;
	uint localClusterPageIndexEnd=localClusterOffset+clusterCount;
	for(uint localClusterPageIndex=localClusterOffset;localClusterPageIndex<localClusterPageIndexEnd;localClusterPageIndex++){
		//OutMainAndPostNodeAndClusterBatches.Store2(inClusterOffset*8u,uint2(pageIndex,localClusterPageIndex));
		inClusterOffset++;
	}
}
FHierarchyNodeSlice UnpackHierarchyNodeSlice(uint4 RawData0, uint4 RawData1, uint4 RawData2, uint RawData3)
{
	const uint4 Misc0 = RawData1;
	const uint4 Misc1 = RawData2;
	const uint  Misc2 = RawData3;

	FHierarchyNodeSlice Node;
	Node.LODBounds				= asfloat(RawData0);

	Node.BoxBoundsCenter		= asfloat(Misc0.xyz);
	Node.BoxBoundsExtent		= asfloat(Misc1.xyz);

	Node.MinLODError			= f16tof32(Misc0.w);
	Node.MaxParentLODError		= f16tof32(Misc0.w >> 16);
	Node.ChildStartReference	= Misc1.w;						// When changing this, remember to also update StoreHierarchyNodeChildStartReference
	Node.bLoaded				= (Misc1.w != 0xFFFFFFFFu);

	Node.NumChildren			= BitFieldExtractU32(Misc2, NANITE_MAX_CLUSTERS_PER_GROUP_BITS, 0);
	Node.NumPages				= BitFieldExtractU32(Misc2, NANITE_MAX_GROUP_PARTS_BITS, NANITE_MAX_CLUSTERS_PER_GROUP_BITS);
	Node.StartPageIndex			= BitFieldExtractU32(Misc2, NANITE_MAX_RESOURCE_PAGES_BITS, NANITE_MAX_CLUSTERS_PER_GROUP_BITS + NANITE_MAX_GROUP_PARTS_BITS);
	Node.bEnabled				= Misc2 != 0u;
	Node.bLeaf					= Misc2 != 0xFFFFFFFFu;

	return Node;
}
FHierarchyNodeSlice GetHierarchyNodeSlice(ByteAddressBuffer InputBuffer, uint NodeIndex, uint ChildIndex)
{
	const uint BaseAddress	= NodeIndex * HIERARCHY_NODE_SLICE_SIZE;

	const uint4 RawData0	= InputBuffer.Load4(BaseAddress + 16 * ChildIndex);
	const uint4 RawData1	= InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 16) + 16 * ChildIndex);
	const uint4 RawData2	= InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 32) + 16 * ChildIndex);
	const uint  RawData3	= InputBuffer.Load( BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 48) +  4 * ChildIndex);
	
	return UnpackHierarchyNodeSlice(RawData0, RawData1, RawData2, RawData3);
}
bool ShouldVisitChild(FHierarchyNodeSlice inHierarchyNodeSlice){
	float3 boundingSphere=inHierarchyNodeSlice.LODBounds.xyz;
	float4 boundingSpherePositionWS=mul(ModelMatrix,float4(boundingSphere,1.0f));
	boundingSpherePositionWS=float4(boundingSpherePositionWS.xyz-Nanite_ViewOrigin.xyz,1.0f);
	//QEM : Quadric Error Metric
	float2 projectionScales=GetProjectionScales(float4(boundingSpherePositionWS.xyz,inHierarchyNodeSlice.LODBounds.w));
	float lodScale=Nanite_ViewOrigin.w;
	float threshold=lodScale*inHierarchyNodeSlice.MaxParentLODError;
	if(projectionScales.x<=threshold){
		//projectionScales.y>minLODError
		return true;
	}
	return false;
}
struct NextClusterSelectionArgs{
	uint mNextArgOffset;
	uint mNextArgCount;
	bool mIsNextArgOffsetInited;
};
uint VisitBVHNode(FHierarchyNodeSlice inHierarchyNodeSlice,
	inout NextClusterSelectionArgs inNextClusterSelectionArgs,
	inout uint inNodeOffset,//shared space
	inout uint inClusterOffset){
	//inHierarchyNodeSlice => BVH Node index
	//					   => Clusters
	//BVH Node index : true => inHierarchyNodeSlice.ChildStartReference , false => stop
	//Clusters : true => StoreCluster , false => stop
	bool bShouldVisitChild=ShouldVisitChild(inHierarchyNodeSlice);
	if(!inHierarchyNodeSlice.bLeaf&&inHierarchyNodeSlice.ChildStartReference!=0u){
		if(!inNextClusterSelectionArgs.mIsNextArgOffsetInited){
			inNextClusterSelectionArgs.mIsNextArgOffsetInited=true;
			inNextClusterSelectionArgs.mNextArgOffset=inNodeOffset;
		}
		//OutMainAndPostNodeAndClusterBatches.Store(inNodeOffset*4+1024*8,inHierarchyNodeSlice.ChildStartReference);
		inNextClusterSelectionArgs.mNextArgCount++;
		inNodeOffset++;
	}else{
		if(GlobalConstants_Misc0.x==inHierarchyNodeSlice.NumPages){
			StoreCluster(inClusterOffset,inHierarchyNodeSlice);
			return inHierarchyNodeSlice.NumChildren;
		}
	}
	return 0;
}
void DumpBVH(){
	/*uint offset=0;
	for(uint i=0;i<21;i++){
		for(uint j=0;j<4;j++){
			FHierarchyNodeSlice hierarchyNodeSlice=GetHierarchyNodeSlice(HierarchyBuffer,i,j);
			OutRasterBinMeta.Store4(offset*16u,
				uint4(
					asuint(float(i)),
					asuint(float(j)),
					hierarchyNodeSlice.bEnabled?asuint(float(1.0f)):asuint(float(0.0f)),
					hierarchyNodeSlice.bLeaf?asuint(float(1.0f)):asuint(float(0.0f))
				));
			offset++;
			OutRasterBinMeta.Store4(offset*16u,
				uint4(
					asuint(float(i)),
					asuint(float(j)),
					asuint(float(hierarchyNodeSlice.NumPages)),
					asuint(hierarchyNodeSlice.MaxParentLODError)
				));
			offset++;
		}
	}*/
}
//View Direction (World Space),depth
//Translated World
//View Matrix : RotationScale + Translate + ViewForward
//Projection Matrix,fov : y => x : x,y,z
//0~1024 : cluster 0~n
//4096~2048 : cluster n ~ 0
[numthreads(1,1,1)]//1 -> wave : 32
void MainCS(){
	uint clusterCount=WorkArg.Load2(0).y;
	uint visibleClusterCount=0;
	for(uint i=0;i<clusterCount;i++){
		uint2 packedCluster=MainAndPostNodeAndClusterBatches.Load2(i*8u);
		uint pageIndex=packedCluster.x;
		uint clusterIndex=packedCluster.y;//MipLevel,LODBounds,LODError,EdgeLength => SW,HW,Visible(false)
		ClusterInfo clusterInfo=GetClusterinfo(pageIndex,clusterIndex);
		float3 boundingSphere=clusterInfo.LODBounds.xyz;
		float4 boundingSpherePositionWS=mul(ModelMatrix,float4(boundingSphere,1.0f));
		boundingSpherePositionWS=float4(boundingSpherePositionWS.xyz-Nanite_ViewOrigin.xyz,1.0f);
		//QEM : Quadric Error Metrics,METIS
		float2 projectionScales=GetProjectionScales(float4(boundingSpherePositionWS.xyz,clusterInfo.LODBounds.w));
		float lodScale=Nanite_ViewOrigin.w;
		float lodScaleHW=Nanite_ViewForward.w;
		if(projectionScales.x>clusterInfo.LODError*lodScale){
			if(projectionScales.x<abs(clusterInfo.EdgeLength)*lodScaleHW){
				//hw
			}else{
				//sw
			}
			OutVisibleClustersSWHW.Store2(visibleClusterCount*8u,packedCluster);
			visibleClusterCount++;
		}
	}
	WorkArg.Store(4,visibleClusterCount);
}
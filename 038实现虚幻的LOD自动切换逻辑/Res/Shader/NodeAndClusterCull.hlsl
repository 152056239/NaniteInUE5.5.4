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
ByteAddressBuffer HierarchyBuffer:register(t0);
ByteAddressBuffer CurrentIndirectArgs:register(t1);
//PackedHierarchyNode : 208 bytes => 52 uint => 13 uint(child) x 4
RWByteAddressBuffer OutResult:register(u0);
RWStructuredBuffer<FQueueState> QueueState:register(u1);
RWByteAddressBuffer OutMainAndPostNodeAndClusterBatches:register(u2);

#define USE_MANUAL_LOD_LEVEL 0u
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
		OutMainAndPostNodeAndClusterBatches.Store2(inClusterOffset*8u,uint2(pageIndex,localClusterPageIndex));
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
//frustum volumen vs sphere,bvh node and cluster
//view space,world space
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
bool ShouldVisitChild(FHierarchyNodeSlice inHierarchyNodeSlice){
	float3 boundingSphere=inHierarchyNodeSlice.LODBounds.xyz;
	float4 boundingSpherePositionWS=mul(ModelMatrix,float4(boundingSphere,1.0f));
	boundingSpherePositionWS=float4(boundingSpherePositionWS.xyz-Nanite_ViewOrigin.xyz,1.0f);
	//QEM : Quadric Error Metrics,METIS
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
	if(USE_MANUAL_LOD_LEVEL==1u){
		bShouldVisitChild=true;
	}
	if(bShouldVisitChild&&!inHierarchyNodeSlice.bLeaf&&inHierarchyNodeSlice.ChildStartReference!=0u){
		if(!inNextClusterSelectionArgs.mIsNextArgOffsetInited){
			inNextClusterSelectionArgs.mIsNextArgOffsetInited=true;
			inNextClusterSelectionArgs.mNextArgOffset=inNodeOffset;
		}
		OutMainAndPostNodeAndClusterBatches.Store(inNodeOffset*4+1024*8,inHierarchyNodeSlice.ChildStartReference);
		inNextClusterSelectionArgs.mNextArgCount++;
		inNodeOffset++;
	}else{
		if(bShouldVisitChild){
			if(USE_MANUAL_LOD_LEVEL==1u){
				if(GlobalConstants_Misc0.x==inHierarchyNodeSlice.NumPages){
					StoreCluster(inClusterOffset,inHierarchyNodeSlice);
					return inHierarchyNodeSlice.NumChildren;
				}
			}else{
				StoreCluster(inClusterOffset,inHierarchyNodeSlice);
				return inHierarchyNodeSlice.NumChildren;
			}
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
[numthreads(64,1,1)]//1 -> wave : 32
void MainCS(){
    //hierarchy node -> cluster :index , work graph
    //hierarchy node -> child node -> OutResult
    //0->1091 : 1092 uint => 52 uint bvh node => 4 child [13 uint]
	uint totalClusterCount=0u;

	NextClusterSelectionArgs nextClusterSelectionArgs;
	nextClusterSelectionArgs.mIsNextArgOffsetInited=false;
	nextClusterSelectionArgs.mNextArgOffset=0u;
	nextClusterSelectionArgs.mNextArgCount=0u;

	uint dataOffset=20u;
	uint currentArgOffset=0u;
	uint currentStartIndexDataOffset=CurrentIndirectArgs.Load(dataOffset);
	uint currentArgCount=CurrentIndirectArgs.Load(dataOffset+4);
	//cluster => uint2(pageIndex,clusterIndex) => 8byte
	
	//OutMainAndPostNodeAndClusterBatches:c0,c1 ... cn,1024 => node, 0,1,10,18,20
	uint currentWorkIndirectNodeOffset=currentStartIndexDataOffset+currentArgCount;
	uint clusterOffset=QueueState[0].mClusterWriteOffset;
	//while(true){
	for(uint i=0;i<currentArgCount;i++){
		uint currentNodeIndex=OutMainAndPostNodeAndClusterBatches.Load(2048*4+(currentStartIndexDataOffset+i)*4);
		FHierarchyNodeSlice hierarchyNodeSlice=GetHierarchyNodeSlice(HierarchyBuffer,currentNodeIndex,0u);
		totalClusterCount+=VisitBVHNode(hierarchyNodeSlice,nextClusterSelectionArgs,currentWorkIndirectNodeOffset,clusterOffset);
		hierarchyNodeSlice=GetHierarchyNodeSlice(HierarchyBuffer,currentNodeIndex,1u);
		totalClusterCount+=VisitBVHNode(hierarchyNodeSlice,nextClusterSelectionArgs,currentWorkIndirectNodeOffset,clusterOffset);
		hierarchyNodeSlice=GetHierarchyNodeSlice(HierarchyBuffer,currentNodeIndex,2u);
		totalClusterCount+=VisitBVHNode(hierarchyNodeSlice,nextClusterSelectionArgs,currentWorkIndirectNodeOffset,clusterOffset);
		hierarchyNodeSlice=GetHierarchyNodeSlice(HierarchyBuffer,currentNodeIndex,3u);
		totalClusterCount+=VisitBVHNode(hierarchyNodeSlice,nextClusterSelectionArgs,currentWorkIndirectNodeOffset,clusterOffset);
	}
		/*currentArgCount--;
		if(currentArgCount==0u){
			if(nextClusterSelectionArgs.mNextArgCount==0u){
				break;
			}
			currentArgOffset=nextClusterSelectionArgs.mNextArgOffset;
			currentArgCount=nextClusterSelectionArgs.mNextArgCount;
			currentNodeIndex=OutResult.Load4(currentArgOffset*16).x;
			nextClusterSelectionArgs.mNextArgOffset=nextClusterSelectionArgs.mNextArgCount;
			nextClusterSelectionArgs.mNextArgCount=0u;
			nextClusterSelectionArgs.mIsNextArgOffsetInited=false;
		}else{
			currentArgOffset++;
			currentNodeIndex=OutResult.Load4(currentArgOffset*16).x;
		}*/
	//}
	//wave front
	//offset,count
	//cluster index
	//DumpBVH();
	QueueState[0].mTotalClusterCount=clusterOffset;
	QueueState[0].mClusterWriteOffset=clusterOffset;
	OutResult.Store4(0,uint4(384u,clusterOffset,0u,0u));
	OutResult.Store4(dataOffset,uint4(currentStartIndexDataOffset+currentArgCount,
		currentWorkIndirectNodeOffset-currentStartIndexDataOffset-currentArgCount,0u,0u));
}
cbuffer globalConstants:register(b0){
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    float4x4 ModelMatrix;
    float4 misc;
	float4 Nanite_ViewOrigin;//=>FNaniteView
	float4 Nanite_ViewForward;//=>FNaniteView.ViewForward
};
struct ClusterInfo{
	uint BaseAddress;
	uint IndexDataOffset;
	uint IndexCount;
	float4 LODBounds;//bounding sphere
	float LODError;//
	float EdgeLength;//
};
ByteAddressBuffer ClusterPageData:register(t0);
ByteAddressBuffer VisibleClustersSWHW:register(t1);
RWTexture2D<uint64_t> VisBuffer64:register(u0);
struct PrimitiveAttributesPacked
{
	nointerpolation uint4 PixelValue_ViewId_SwapVW_Mip_ArrayIndex_LevelOffset_ViewRect : TEXCOORD1;
};
struct VSOut
{
	PrimitiveAttributesPacked PrimitivePacked;
	float4 Position								: SV_Position;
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
VSOut MainVS(
	uint VertexID		: SV_VertexID,//0~383
	uint VisibleIndex	: SV_InstanceID//0,1
	)
{
	uint2 packedCluster=VisibleClustersSWHW.Load2(VisibleIndex*8u);

	uint pageIndex=packedCluster.x;
	uint clusterIndex=packedCluster.y;

	ClusterInfo clusterInfo=GetClusterinfo(pageIndex,clusterIndex);

	uint currentVertexIndexOffset=clusterInfo.BaseAddress+clusterInfo.IndexDataOffset;
	uint currentVertexIndexDataOffset=currentVertexIndexOffset+VertexID*4u;
	uint currentVertexIndex=ClusterPageData.Load(currentVertexIndexDataOffset);
	float3 positionMS=asfloat(ClusterPageData.Load3(clusterInfo.BaseAddress+28u+currentVertexIndex*12u));
	VSOut Out;
	Out.Position=float4(0.0f,0.0f,0.0f,1.0f);
	if(VertexID<clusterInfo.IndexCount){
		float4 positionWS=mul(ModelMatrix,float4(positionMS,1.0f));
		positionWS=float4(positionWS.xyz-Nanite_ViewOrigin.xyz,1.0f);
		float4 positionVS=mul(ViewMatrix,positionWS);
		Out.Position=mul(ProjectionMatrix,positionVS);
		Out.PrimitivePacked.PixelValue_ViewId_SwapVW_Mip_ArrayIndex_LevelOffset_ViewRect.x=(pageIndex+1)<<8 | (clusterIndex +1);
	}
	return Out;
}
void MainPS(VSOut In)
{
	uint2 screenCoord=(uint2)In.Position.xy;
	float z=In.Position.z;//depth => ue revert z,0.1->1000, => 0~1
	uint uintz=asuint(z);//a>b=> uinta > uintb
	//R32G32 => float4 color;color.x,color.y,color.z,color.w
	//color.w color.z color.y color.x
	uint64_t pixelValue=In.PrimitivePacked.PixelValue_ViewId_SwapVW_Mip_ArrayIndex_LevelOffset_ViewRect.x;
	uint64_t psOut=(uint64_t)uintz <<32 | pixelValue;
	InterlockedMin(VisBuffer64[screenCoord],psOut);
}
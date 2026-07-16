cbuffer globalConstants:register(b0){
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    float4x4 ModelMatrix;
    float4 misc;
};
ByteAddressBuffer ClusterPageData:register(t0);
struct PrimitiveAttributesPacked
{
	nointerpolation uint4 PixelValue_ViewId_SwapVW_Mip_ArrayIndex_LevelOffset_ViewRect : TEXCOORD1;
};
struct VSOut
{
	PrimitiveAttributesPacked PrimitivePacked;
	float4 Position								: SV_Position;
};
VSOut MainVS(
	uint VertexID		: SV_VertexID,//0~383
	uint VisibleIndex	: SV_InstanceID//0
	)
{
	uint pageIndex=0u;
	uint clusterIndex=0u;
	uint pageCount = ClusterPageData.Load(0);
	uint pageBaseAddressOffset=ClusterPageData.Load(4u+pageIndex*4u);
	uint clusterCountOnPage=ClusterPageData.Load(pageBaseAddressOffset);//4u
	uint clusterDataOffset=ClusterPageData.Load(pageBaseAddressOffset+4u+4u*clusterIndex);
	uint cluserBaseAddressOffset=pageBaseAddressOffset+4u+clusterCountOnPage*4u+clusterDataOffset;
	uint clusterIndexOffset=ClusterPageData.Load(cluserBaseAddressOffset);//1112
	uint clusterIndexCount=ClusterPageData.Load(cluserBaseAddressOffset+4u);//378
	uint currentVertexIndexOffset=cluserBaseAddressOffset+clusterIndexOffset;
	uint currentVertexIndexDataOffset=currentVertexIndexOffset+VertexID*4u;
	uint currentVertexIndex=ClusterPageData.Load(currentVertexIndexDataOffset);
	float3 positionMS=asfloat(ClusterPageData.Load3(cluserBaseAddressOffset+8u+currentVertexIndex*12u));
	VSOut Out;
	Out.Position=float4(0.0f,0.0f,0.0f,1.0f);
	if(VertexID<clusterIndexCount){
		float4 positionWS=mul(ModelMatrix,float4(positionMS,1.0f));
		float4 positionVS=mul(ViewMatrix,positionWS);
		Out.Position=mul(ProjectionMatrix,positionVS);
	}
	return Out;
}
void MainPS(VSOut In)
{
	//return float4(1.0f,1.0f,1.0f,1.0f);
}
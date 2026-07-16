cbuffer globalConstants:register(b0){
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    float4x4 ModelMatrix;
    float4 misc;
};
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
	uint VertexID		: SV_VertexID,
	uint VisibleIndex	: SV_InstanceID//0
	)
{
	float4 v0=float4(-0.5f,-0.5f,0.0f,1.0f);
	float4 v1=float4(0.5f,-0.5f,0.0f,1.0f);
	float4 v2=float4(0.0f,0.5f,0.0f,1.0f);
	float4 positionMS=float4(0.0f,0.0f,0.0f,1.0f);
	if(VertexID==0){
		positionMS=v0;
	}else if(VertexID==1){
		positionMS=v1;
	}else{
		positionMS=v2;
	}
    float4 positionWS=mul(ModelMatrix,positionMS);
    float4 positionVS=mul(ViewMatrix,positionWS);
	VSOut Out;
	Out.Position=mul(ProjectionMatrix,positionVS);
	return Out;
}
void MainPS(VSOut In)
{
	//return float4(1.0f,1.0f,1.0f,1.0f);
}
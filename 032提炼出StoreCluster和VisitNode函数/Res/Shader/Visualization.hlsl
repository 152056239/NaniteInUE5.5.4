Texture2D<uint64_t> VisBuffer64:register(t0);
RWTexture2D<float4> VisualizationBuffer:register(u0);
uint MurmurMix(uint Hash)
{
	Hash ^= Hash >> 16;
	Hash *= 0x85ebca6b;
	Hash ^= Hash >> 13;
	Hash *= 0xc2b2ae35;
	Hash ^= Hash >> 16;
	return Hash;
}
float3 IntToColor(uint Index)
{
	uint Hash = MurmurMix(Index);
	float3 Color = float3
	(
		(Hash >>  0) & 255,
		(Hash >>  8) & 255,
		(Hash >> 16) & 255
	);
	return Color * (1.0f / 255.0f);
}
[numthreads(8, 8, 1)]
void MainCS(uint3 inDispatchThreadID : SV_DispatchThreadID, uint3 GID : SV_GroupID)
{
    if(any(inDispatchThreadID.xy>=uint2(1399u,479u))){
        return ;
    }
	float3 Result=float3(0.0f,0.0f,0.0f);
	uint64_t pixelValue=VisBuffer64[inDispatchThreadID.xy];
	uint packedData=(uint)(pixelValue & 0x00000000FFFFFFFFllu);
	if(packedData!=0){
		uint pageIndex=(packedData>>8)-1;
		uint clusterIndex=(packedData&0xFF)-1;
		Result = IntToColor(clusterIndex);
		Result = Result * 0.8 + 0.2;
	}
	VisualizationBuffer[inDispatchThreadID.xy]=float4(Result,1.0f);
}

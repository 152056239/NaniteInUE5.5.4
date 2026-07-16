RWTexture2D<uint64_t> VisBuffer64:register(u0);
[numthreads(8, 8, 1)]
void MainCS(uint3 inDispatchThreadID : SV_DispatchThreadID)
{
    if(any(inDispatchThreadID.xy>=uint2(1400u,480u))){
        return ;
    }
    uint64_t pixelValue=0xFFFFFFFF00000000llu;//revert z
    VisBuffer64[inDispatchThreadID.xy]=pixelValue;
}

RWTexture2D<uint64_t> VisBuffer64:register(u0);
[numthreads(1, 1, 1)]
void MainCS(uint3 inDispatchThreadID : SV_DispatchThreadID)
{
    for(uint x=0u;x<1400u;x++){
        for(uint y=0u;y<480u;y++){
            uint64_t pixelValue=0xFFFFFFFF00000000llu;
            VisBuffer64[uint2(x,y)]=pixelValue;
        }
    }
}

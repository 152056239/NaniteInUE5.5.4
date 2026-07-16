struct FQueueState{
	uint mTotalClusterCount;
	// 0
	uint mClusterWriteOffset;
	// 1
};
RWTexture2D<uint64_t> VisBuffer64:register(u0);
RWStructuredBuffer<FQueueState> QueueState:register(u1);
RWByteAddressBuffer WorkArg0:register(u2);
RWByteAddressBuffer WorkArg1:register(u3);
[numthreads(8, 8, 1)]
void MainCS(uint3 inDispatchThreadID : SV_DispatchThreadID)
{
    if(any(inDispatchThreadID.xy>=uint2(1400u,480u))){
        return ;
    }
    if(inDispatchThreadID.x==0&&inDispatchThreadID.y==0){
        QueueState[0].mTotalClusterCount=0;
        QueueState[0].mClusterWriteOffset=0;
        WorkArg0.Store4(0,uint4(0,0,0,0));
        WorkArg0.Store4(16,uint4(0,0,1,0));
        WorkArg1.Store4(0,uint4(0,0,0,0));
        WorkArg1.Store4(16,uint4(0,0,1,0));
    }
    uint64_t pixelValue=0xFFFFFFFF00000000llu;//revert z
    VisBuffer64[inDispatchThreadID.xy]=pixelValue;
}

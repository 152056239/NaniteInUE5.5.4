struct VertexData{
    float4 position:POSITION;
    float4 texcoord:TEXCOORD0;
    float4 normal:NORMAL;
    float4 tangent:TANGENT;
};
struct VSOut{
    float4 position:SV_POSITION;
    float4 texcoord:TEXCOORD0;
};
Texture2D T_Texture:register(t0,space0);
SamplerState samplerState:register(s0,space0);
VSOut MainVS(VertexData inVertexData){
    VSOut vo;
    vo.position=inVertexData.position;
    vo.texcoord=inVertexData.texcoord;
    return vo;
}
float4 MainPS(VSOut inPSInput):SV_TARGET{
    return T_Texture.Sample(samplerState,inPSInput.texcoord.xy);
}
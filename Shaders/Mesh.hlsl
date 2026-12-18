// 푸시 상수 (RHI PushConstants -> D3D12 root constants)
cbuffer FrameConstants : register(b0)
{
    row_major float4x4 ViewProj;
    float3 LightDir;
    float Pad;
};

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float3 InstPos : INST_POS;
    float3 InstScale : INST_SCALE;
    float4 InstColor : INST_COLOR;
};

struct VSOutput
{
    float4 Position : SV_Position;
    float3 Normal : NORMAL;
    float4 Color : COLOR;
};

VSOutput VSMain(VSInput In)
{
    VSOutput Out;
    const float3 World = In.Position * In.InstScale + In.InstPos;
    Out.Position = mul(float4(World, 1.0f), ViewProj);
    Out.Normal = In.Normal;
    Out.Color = In.InstColor;
    return Out;
}

float4 PSMain(VSOutput In) : SV_Target
{
    const float NdotL = saturate(dot(normalize(In.Normal), -LightDir));
    return float4(In.Color.rgb * (0.3f + 0.7f * NdotL), 1.0f);
}

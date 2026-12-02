#pragma pack_matrix(row_major)

#include "ForwardLightingCommon.hlsli"
#include "VertexFactory.hlsli"

struct VS_OUT
{
    float4 Position : SV_POSITION;
    nointerpolation int LOD : TEXCOORD0;
};

struct PS_OUT
{
    float4 Color : SV_Target0;
};

VS_OUT Landscape_VS(FVertexFactoryInput Input)
{
    const FVFIntermediates VF = VF_GetIntermediates(Input, World, NormalMatrix);
    
    VS_OUT Output;
    
    float4 WorldPosition = float4(VF.WorldPosition, 1.0f);
    float4 ViewPosition = mul(WorldPosition, View);
    
    Output.Position = mul(ViewPosition, Projection);
#if VF_LANDSCAPE
    Output.LOD = LOD;
#else
    Output.LOD = 0;
#endif

    return Output;
}

PS_OUT Landscape_PS(VS_OUT Input)
{
    static const float4 Colors[8] =
    {
        float4(1.f, 1.f, 1.f, 1.f),
        float4(1.f, 0.f, 0.f, 1.f),
        float4(0.f, 1.f, 0.f, 1.f),
        float4(0.f, 0.f, 1.f, 1.f),
        float4(1.f, 1.f, 0.f, 1.f),
        float4(1.f, 0.f, 1.f, 1.f),
        float4(0.f, 1.f, 1.f, 1.f),
        float4(0.5f, 0.f, 0.5f, 1.f)
    };
    
    int ColorIndex = clamp(Input.LOD, 0, 7);
    
    PS_OUT Output;
    Output.Color = Colors[ColorIndex];
    
    return Output;
}

VS_OUT mainVS(FVertexFactoryInput Input)
{
    return Landscape_VS(Input);
}

PS_OUT mainPS(VS_OUT Input)
{
    return Landscape_PS(Input);
}


Texture2D<float4> LightingHDR : register(t0);

cbuffer ToneMapconstants : register(b0)
{
    float InvGamma;
    float bGammaCorrection;
    float Exposure;
    float Padding;
}


struct FPSInput
{
    float4 Position : SV_POSITION;
};

FPSInput mainVS(uint VertexID : SV_VertexID)
{
    FPSInput Output;
    float2 UV = float2((VertexID << 1) & 2, VertexID & 2);
    Output.Position = float4(UV * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    return Output;
}

// ACES Filmic 근사 커브로 1.0을 넘는 HDR 밝기를 [0, 1] 범위로 부드럽게 압축한다.
float3 ACESFilm(float3 X)
{
    const float A = 2.51f;
    const float B = 0.03f;
    const float C = 2.43f;
    const float D = 0.59f;
    const float E = 0.14f;
    return saturate((X * (A * X + B)) / (X * (C * X + D) + E));
}

float4 mainPS(FPSInput Input) : SV_Target
{
    int2 Pixel = int2(Input.Position.xy);
    float3 HDR = max(LightingHDR.Load(int3(Pixel, 0)).rgb, 0.0f);
    // 1.0 초과 HDR 하이라이트가 그대로 잘려 하얗게 타지 않도록 톤 매핑 커브로 압축한다.
    float3 Ldr = ACESFilm(HDR * Exposure);
    // SceneColor는 UNORM이므로 화면에 표시할 sRGB 근사값으로 변환한다.
    float3 DisplayColor = (bGammaCorrection > 0.5f) ? pow(Ldr, InvGamma) : Ldr;
    return float4(DisplayColor, 1.0f);
}

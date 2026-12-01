#define HALF_UINT16_MAX 32768

// FVertex
struct FVertexFactoryInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float4 Tangent  : TANGENT;
    float2 UV       : TEXCOORD;
    float4 Color    : COLOR;
};

cbuffer LandscapeConstants : register(b4)
{
    int LOD;
    int LeftNeighborLOD;
    int RightNeighborLOD;
    float QuadSize;
    
    int ComponentSizeQuads;
    float HeightMapScale;
    int SectionBaseX;
    int SectionBaseY;
    
    int HeightMapWidth;
    int HeightMapHeight;
    int UpNeighborLOD;
    int BotNeighborLOD;
}

Texture2D<uint> HeightMapTexture : register(t16);

void CalcCentralNormal(float QuadUnitSize, int SampleColumnIndex, int SampleRowIndex, out float3 OutNormal, out float3 OutTangent)
{
    int LeftColumn = max(SampleColumnIndex - 1, 0);
    int RightColumn = min(SampleColumnIndex + 1, HeightMapWidth - 1);
    float LeftHeight = HeightMapTexture.Load(int3(LeftColumn, SampleRowIndex, 0));
    float RightHeight = HeightMapTexture.Load(int3(RightColumn, SampleRowIndex, 0));
    float3 LR = float3(0.f, QuadUnitSize * (RightColumn - LeftColumn), RightHeight - LeftHeight);
    LR.z *= HeightMapScale;

    int UpRow = max(SampleRowIndex - 1, 0);
    int BottomRow = min(SampleRowIndex + 1, HeightMapHeight - 1);
    float UpHeight = HeightMapTexture.Load(int3(SampleColumnIndex, UpRow, 0));
    float BottomHeight = HeightMapTexture.Load(int3(SampleColumnIndex, BottomRow, 0));
    float3 UB = float3(QuadUnitSize * (UpRow - BottomRow), 0.f, BottomHeight - UpHeight);
    UB.z *= HeightMapScale;
    
    OutNormal = normalize(cross(LR, UB));
    OutTangent.xyz = normalize(LR);
}

FVFIntermediates VF_GetIntermediates(FVertexFactoryInput Input, float4x4 World, float4x4 NormalMatrix)
{
    float QuadUnitSize = QuadSize / ComponentSizeQuads;
    
    int ColumnIndex = int(round(Input.UV.x * ComponentSizeQuads));
    int RowIndex = int(round(Input.UV.y * ComponentSizeQuads));
    int MergedColumnIndex = ColumnIndex;
    int MergedRowIndex = RowIndex;

    if (ColumnIndex == 0 && LOD < LeftNeighborLOD)
    {
        int LeftIndexInterval = 1 << LeftNeighborLOD;
        MergedRowIndex = (RowIndex / LeftIndexInterval) * LeftIndexInterval;
    }
    else if (ColumnIndex == ComponentSizeQuads && LOD < RightNeighborLOD)
    {
        int RightIndexInterval = 1 << RightNeighborLOD;
        MergedRowIndex = (RowIndex / RightIndexInterval) * RightIndexInterval;
    }

    if (RowIndex == 0 && LOD < UpNeighborLOD)
    {
        int UpIndexInterval = 1 << UpNeighborLOD;
        MergedColumnIndex = (ColumnIndex / UpIndexInterval) * UpIndexInterval;
    }
    else if (RowIndex == ComponentSizeQuads && LOD < BotNeighborLOD)
    {
        int BotIndexInterval = 1 << BotNeighborLOD;
        MergedColumnIndex = (ColumnIndex / BotIndexInterval) * BotIndexInterval;
    }

    int SampleColumnIndex = SectionBaseX + MergedColumnIndex;
    int SampleRowIndex = SectionBaseY + MergedRowIndex;
    float3 Position = Input.Position;
    Position.x += QuadUnitSize * (RowIndex - MergedRowIndex);
    Position.y += QuadUnitSize * (MergedColumnIndex - ColumnIndex);
    Position.z = (float(HeightMapTexture.Load(int3(SampleColumnIndex, SampleRowIndex, 0))) - HALF_UINT16_MAX) * HeightMapScale;

    float3 Normal = Input.Normal;
    float4 Tangent = Input.Tangent;
    CalcCentralNormal(QuadUnitSize, SampleColumnIndex, SampleRowIndex, Normal, Tangent.xyz);

    FVFIntermediates Result;
    Result.WorldPosition = mul(float4(Position, 1.0f), World).xyz;
    Result.WorldNormal = mul(float4(Normal, 0.0f), NormalMatrix).xyz;
    
    // 로컬 공간 부호에 월드 변환의 거울 반전만 반영한다
    const float Handedness = Tangent.w * (determinant((float3x3) World) < 0.0f ? -1.0f : 1.0f);
    Result.WorldTangent = float4(mul(float4(Tangent.xyz, 0.0f), World).xyz, Handedness);
    // 전체 지형 기준 0~1 Splat UV를 넘겨야 레이어 가중치 맵이 청크마다 반복되지 않는다.
    Result.UV = float2(SampleColumnIndex, SampleRowIndex) / float2(max(HeightMapWidth - 1, 1), max(HeightMapHeight - 1, 1));
    Result.Color = Input.Color;
    
    return Result;
}

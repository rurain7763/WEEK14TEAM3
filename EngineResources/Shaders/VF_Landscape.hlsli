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
    float MorphAlpha;
    float LeftNeighborLOD;
    float RightNeighborLOD;
    
    float QuadSize;
    int ComponentSizeQuads;
    float HeightMapScale;
    int SectionBaseX;
    
    int SectionBaseY;
    int HeightMapWidth;
    int HeightMapHeight;
    float UpNeighborLOD;
    
    float BotNeighborLOD;
    int3 LandscapeConstantsPadding;
}

Texture2D<uint> HeightMapTexture : register(t16);

float GetHeightMapValue(int ColumnIndex, int RowIndex)
{
    return (float(HeightMapTexture.Load(int3(ColumnIndex, RowIndex, 0))) - HALF_UINT16_MAX) * HeightMapScale;
}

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

    if (ColumnIndex == 0 && LOD < int(LeftNeighborLOD))
    {
        int LeftIndexInterval = 1 << int(LeftNeighborLOD);
        MergedRowIndex = (RowIndex / LeftIndexInterval) * LeftIndexInterval;
    }
    else if (ColumnIndex == ComponentSizeQuads && LOD < int(RightNeighborLOD))
    {
        int RightIndexInterval = 1 << int(RightNeighborLOD);
        MergedRowIndex = (RowIndex / RightIndexInterval) * RightIndexInterval;
    }

    if (RowIndex == 0 && LOD < int(UpNeighborLOD))
    {
        int UpIndexInterval = 1 << int(UpNeighborLOD);
        MergedColumnIndex = (ColumnIndex / UpIndexInterval) * UpIndexInterval;
    }
    else if (RowIndex == ComponentSizeQuads && LOD < int(BotNeighborLOD))
    {
        int BotIndexInterval = 1 << int(BotNeighborLOD);
        MergedColumnIndex = (ColumnIndex / BotIndexInterval) * BotIndexInterval;
    }

    int SampleColumnIndex = SectionBaseX + MergedColumnIndex;
    int SampleRowIndex = SectionBaseY + MergedRowIndex;
    
    float3 Position = Input.Position;
    Position.x += QuadUnitSize * (RowIndex - MergedRowIndex);
    Position.y += QuadUnitSize * (MergedColumnIndex - ColumnIndex);
    Position.z = GetHeightMapValue(SampleColumnIndex, SampleRowIndex);
       
    float2 SurfaceSample = float2(SampleColumnIndex, SampleRowIndex);
    
    float3 Normal;
    float4 Tangent = Input.Tangent;
    CalcCentralNormal(QuadUnitSize, SampleColumnIndex, SampleRowIndex, Normal, Tangent.xyz);
    
    bool IsLeftEdge = ColumnIndex == 0;
    bool IsRightEdge = ColumnIndex == ComponentSizeQuads;
    bool IsTopEdge = RowIndex == 0;
    bool IsBottomEdge = RowIndex == ComponentSizeQuads;
    
    bool bIsInternalVertex = RowIndex > 0 && RowIndex < ComponentSizeQuads && ColumnIndex > 0 && ColumnIndex < ComponentSizeQuads;
    bool bIsEdgeVertex = IsLeftEdge || IsRightEdge || IsTopEdge || IsBottomEdge;
    bool bIsCornerVertex = (IsLeftEdge || IsRightEdge) && (IsTopEdge || IsBottomEdge);
    
    int TargetRow;
    int TargetColumn;
    float TargetMorphAlpha = 0.f;
    
    if (bIsInternalVertex)
    {
        int NextStep = 1 << (LOD + 1);
        
        // 다음 격자 간격에서의 현재 정점 인덱스들을 구함
        TargetRow = (MergedRowIndex / NextStep) * NextStep;
        TargetColumn = (MergedColumnIndex / NextStep) * NextStep;
        TargetMorphAlpha = MorphAlpha;
    }
    else if (bIsEdgeVertex && !bIsCornerVertex)
    {
        // 경계 정점(모서리 제외)은 자기 청크의 LOD와 이웃 청크의 LOD를 비교하여 더 성긴 쪽으로 이동한다.
        float EdgeLOD = float(LOD) + MorphAlpha;
        if (IsLeftEdge)
        {
            EdgeLOD = max(EdgeLOD, LeftNeighborLOD);
        }
        else if (IsRightEdge)
        {
            EdgeLOD = max(EdgeLOD, RightNeighborLOD);
        }
        else if (IsTopEdge)
        {
            EdgeLOD = max(EdgeLOD, UpNeighborLOD);
        }
        else if (IsBottomEdge)
        {
            EdgeLOD = max(EdgeLOD, BotNeighborLOD);
        }
        
        int NextStep = 1 << (int(EdgeLOD) + 1);
        
        // 좌우 변은 열 고정, 상하 변은 행 고정으로 다음 격자 간격에서의 목표 인덱스를 구함
        TargetRow = (IsLeftEdge || IsRightEdge) ? (MergedRowIndex / NextStep) * NextStep : MergedRowIndex;
        TargetColumn = (IsTopEdge || IsBottomEdge) ? (MergedColumnIndex / NextStep) * NextStep : MergedColumnIndex;
        TargetMorphAlpha = frac(EdgeLOD);
    }
    
    if (TargetMorphAlpha > 0.f)
    {
        // 다음 격자 간격에서의 목표 위치를 구함
        float3 TargetPosition = Position;
        TargetPosition.x += QuadUnitSize * (MergedRowIndex - TargetRow);
        TargetPosition.y += QuadUnitSize * (TargetColumn - MergedColumnIndex);
        TargetPosition.z = GetHeightMapValue(SectionBaseX + TargetColumn, SectionBaseY + TargetRow);

        Position = lerp(Position, TargetPosition, TargetMorphAlpha);
        SurfaceSample = lerp(SurfaceSample, float2(SectionBaseX + TargetColumn, SectionBaseY + TargetRow), TargetMorphAlpha);
        
        float3 TargetNormal;
        float4 TargetTangent = Input.Tangent;
        CalcCentralNormal(QuadUnitSize, SectionBaseX + TargetColumn, SectionBaseY + TargetRow, TargetNormal, TargetTangent.xyz);
        
        Normal = normalize(lerp(Normal, TargetNormal, TargetMorphAlpha));
        Tangent.xyz = normalize(lerp(Tangent.xyz, TargetTangent.xyz, TargetMorphAlpha));
    }

    FVFIntermediates Result;
    Result.WorldPosition = mul(float4(Position, 1.0f), World).xyz;
    Result.WorldNormal = mul(float4(Normal, 0.0f), NormalMatrix).xyz;
    
    // 로컬 공간 부호에 월드 변환의 거울 반전만 반영한다
    const float Handedness = Tangent.w * (determinant((float3x3) World) < 0.0f ? -1.0f : 1.0f);
    Result.WorldTangent = float4(mul(float4(Tangent.xyz, 0.0f), World).xyz, Handedness);
    // 전체 지형 기준 0~1 Splat UV를 넘겨야 레이어 가중치 맵이 청크마다 반복되지 않는다.
    Result.UV = SurfaceSample / float2(max(HeightMapWidth - 1, 1), max(HeightMapHeight - 1, 1));
    Result.Color = Input.Color;
    
    return Result;
}

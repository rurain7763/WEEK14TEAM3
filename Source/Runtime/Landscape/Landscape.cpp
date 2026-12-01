#include "EnginePCH.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeRender.h"
#include "Asset/AssetManager.h"
#include "Core/Misc/Paths.h"
#include "Render/Material.h"
#include "UObject/UObjectGlobals.h"

ALandscapeActor::ALandscapeActor()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>("RootComponent");
	SetRootComponent(Root);
}

void ALandscapeActor::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);

	FArchive& Ar = Record.GetUnderlyingArchive();

	if (auto HeightMapSlot = Record.TryEnterField("HeightMap", true))
	{
		int32 HeightMapNum = HeightMap.Num();

		auto HeightMapRecord = HeightMapSlot->EnterArray(HeightMapNum);
		if (Ar.IsLoading())
		{
			HeightMap.SetNum(HeightMapNum);
		}

		for (int32 i = 0; i < HeightMapNum; i++)
		{
			HeightMapRecord << HeightMap[i];
		}
	}
}

void ALandscapeActor::Import(const std::filesystem::path& InHeightMapPath)
{
	std::ifstream File(FPaths::EngineDir() / InHeightMapPath, std::ios::binary);
	if (!File.is_open())
	{
		return;
	}

	// NOTE: Clear components
	for (UActorComponent* Component : GetComponents())
	{
		if (ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component))
		{
			DestroyComponent(Component);
		}
	}

	File.seekg(0, std::ios::end);
	std::streamsize FileSize = File.tellg();
	File.seekg(0, std::ios::beg);

	int32 Size = FileSize / sizeof(int16);

	HeightMap.SetNum(Size);
	File.read(reinterpret_cast<char*>(HeightMap.GetData()), sizeof(int16) * Size);

	HeightMapWidth = 257;
	HeightMapHeight = 257;

	LoadDefaultSplatTexturesIfAvailable();
	SyncLandscapeMaterial();
	Build();
}

// 지형 전체 SplatMap 텍스처를 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetSplatMap(UTexture2D* InSplatMap)
{
	SplatMap = InSplatMap;
	SyncLandscapeMaterial();
}

// 지정 레이어의 Albedo 텍스처를 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerAlbedo(int32 LayerIndex, UTexture2D* InAlbedo)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
	{
		return;
	}

	Layers[LayerIndex].AlbedoTexture = InAlbedo;
	SyncLandscapeMaterial();
}

// 지정 레이어의 노멀맵을 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerNormal(int32 LayerIndex, UTexture2D* InNormal)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
	{
		return;
	}
	Layers[LayerIndex].NormalTexture = InNormal;
	SyncLandscapeMaterial();
}

// 지정 레이어의 월드 타일 스케일을 바꾸고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerTileScale(int32 LayerIndex, float InTileScale)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
	{
		return;
	}

	Layers[LayerIndex].TileScale = InTileScale;
	SyncLandscapeMaterial();
}

// 지형 전용 PSO를 쓰는 공유 머티리얼을 최초 1회 생성해 반환한다.
UMaterial* ALandscapeActor::GetOrCreateLandscapeMaterial()
{
	if (!LandscapeMaterial)
	{
		LandscapeMaterial = NewObject<UMaterial>(this);
		LandscapeMaterial->PSOType = EPSOType::Landscape;
		LandscapeMaterial->SamplerState = ESamplerState::LinearWrap;
		LandscapeMaterial->Textures.SetNum(1 + 2 * MaxLayerCount);
		LandscapeMaterial->Textures[0] = SplatMap;
		for (int32 i = 0; i < MaxLayerCount; ++i)
		{
			LandscapeMaterial->Textures[1 + i] = Layers[i].AlbedoTexture;
			LandscapeMaterial->Textures[1 + MaxLayerCount + i] = Layers[i].NormalTexture;
		}
	}
	return LandscapeMaterial;
}

// 현재 지형 머티리얼과 4레이어 타일 스케일로 GPU 상수 버퍼 구조체를 채운다.
FLandscapeMaterialConstants ALandscapeActor::BuildMaterialConstants() const
{
	FLandscapeMaterialConstants Constants{};
	if (LandscapeMaterial)
	{
		Constants.BaseColor = LandscapeMaterial->BaseColor;
		Constants.SpecularColorShininess = FVector4(
		    LandscapeMaterial->SpecularColor.X,
		    LandscapeMaterial->SpecularColor.Y,
		    LandscapeMaterial->SpecularColor.Z,
		    FMath::Max(1.0f, LandscapeMaterial->Shininess));
		Constants.FlipNormalY = LandscapeMaterial->bFlipNormalY ? 1u : 0u;
	}
	Constants.LayerTileScales = FVector4(
	    Layers[0].TileScale,
	    Layers[1].TileScale,
	    Layers[2].TileScale,
	    Layers[3].TileScale);
	return Constants;
}

// 액터의 Splat·레이어 설정을 공유 머티리얼과 모든 청크 프록시에 밀어 넣는다.
void ALandscapeActor::SyncLandscapeMaterial()
{
	UMaterial* Material = GetOrCreateLandscapeMaterial();
	Material->Textures.SetNum(1 + 2 * MaxLayerCount);
	Material->Textures[0] = SplatMap;
	for (int32 i = 0; i < MaxLayerCount; ++i)
	{
		Material->Textures[1 + i] = Layers[i].AlbedoTexture;
		Material->Textures[1 + MaxLayerCount + i] = Layers[i].NormalTexture;
	}

	// 정점 버퍼를 다시 만들지 않도록 머티리얼 캐시만 갱신한다.
	for (UActorComponent* Component : GetComponents())
	{
		if (ULandscapeComponent* Chunk = Cast<ULandscapeComponent>(Component))
		{
			if (FLandscapeSceneProxy* Proxy = static_cast<FLandscapeSceneProxy*>(Chunk->GetSceneProxy()))
			{
				Proxy->UpdateMaterialState();
			}
		}
	}
}

// Content/Landscape 폴더에 검증용 Splat·레이어 PNG가 있으면 미지정 슬롯에 자동 로드한다.
void ALandscapeActor::LoadDefaultSplatTexturesIfAvailable()
{
	auto TryLoadIfPresent = [](const char* RelativePath) -> UTexture2D*
	{
		std::error_code ErrorCode;
		if (!std::filesystem::exists(FPaths::ProjectContentDir() / RelativePath, ErrorCode))
		{
			return nullptr;
		}
		return UAssetManager::Get().LoadTexture(RelativePath);
	};

	if (!SplatMap)
	{
		SplatMap = TryLoadIfPresent("Landscape/SplatMap.png");
	}

	struct FDefaultLayerPaths
	{
		const char* Albedo;
		const char* Normal;
	};
	constexpr FDefaultLayerPaths DefaultLayerPaths[MaxLayerCount] = {
	    {"Landscape/Layer0_Grass.png", "Landscape/Layer0_Grass_Normal.png"},
	    {"Landscape/Layer1_Dirt.png", "Landscape/Layer1_Dirt_Normal.png"},
	    {"Landscape/Layer2_Rock.png", "Landscape/Layer2_Rock_Normal.png"},
	    {"Landscape/Layer3_Sand.png", "Landscape/Layer3_Sand_Normal.png"},
	};
	for (int32 i = 0; i < MaxLayerCount; ++i)
	{
		if (!Layers[i].AlbedoTexture)
		{
			Layers[i].AlbedoTexture = TryLoadIfPresent(DefaultLayerPaths[i].Albedo);
		}
		if (!Layers[i].NormalTexture)
		{
			Layers[i].NormalTexture = TryLoadIfPresent(DefaultLayerPaths[i].Normal);
		}
	}
}

void ALandscapeActor::Build()
{
	int32 RowChunkCount = 4;
	int32 ColumnticChunkCount = 4;
	float SizePerChunk = 100.f;
	float HalfSizePerChunk = SizePerChunk * 0.5f;
	int32 ComponentSizeQuads = 64;

	FVector2 LTPivot = FVector2(HalfSizePerChunk * (RowChunkCount - 1), -HalfSizePerChunk * (ColumnticChunkCount - 1));
	int32 CurrentSectionBaseX = 0, CurrentSectionBaseY = 0;
	for (int32 i = 0; i < RowChunkCount; i++)
	{
		for (int32 j = 0; j < ColumnticChunkCount; j++)
		{
			ULandscapeComponent* Chunk = CreateDefaultSubobject<ULandscapeComponent>(std::format("Chunk_{}_{}", i, j));
			Chunk->SetSectionBase(CurrentSectionBaseX, CurrentSectionBaseY);
			Chunk->SetComponentSizeQuads(ComponentSizeQuads);

			// NOTE: Calc pivot location
			FVector2 Pivot = LTPivot + FVector2(-SizePerChunk * i, SizePerChunk * j);

			Chunk->SetWorldLocation(FVector(Pivot.X, Pivot.Y, 0.f), false);

			CurrentSectionBaseX += ComponentSizeQuads;
		}

		CurrentSectionBaseX = 0;
		CurrentSectionBaseY += ComponentSizeQuads;
	}
}

#include "EnginePCH.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeRender.h"
#include "Asset/AssetManager.h"
#include "Core/Misc/Paths.h"
#include "Render/ImageLoader.h"
#include "Render/Material.h"
#include "Render/Texture2D.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	constexpr int32 TestRawSize = 257;

	// 지형 텍스처 참조를 에셋 경로로 저장하고 로드할 때 다시 찾는다.
	void SerializeLandscapeTexture(FStructuredArchive::FSlot Slot, UTexture2D*& Texture)
	{
		FArchive& Ar = Slot.GetUnderlyingArchive();
		FString Path = Ar.IsSaving() && Texture ? Texture->GetPath() : FString{};
		Slot << Path;
		if (Ar.IsLoading())
		{
			Texture = Path.empty() ? nullptr : UAssetManager::GetAssetByPath<UTexture2D>(Path);
			if (!Texture && !Path.empty())
				Texture = UAssetManager::Get().LoadTexture(Path);
		}
	}
}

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

	if (auto SettingsSlot = Record.TryEnterField("LandscapeMaterialSettings", true))
	{
		auto Settings = SettingsSlot->EnterRecord();
		SerializeLandscapeTexture(Settings.EnterField("SplatMap"), SplatMap);

		int32 LayerCount = MaxLayerCount;
		auto LayerArray = Settings.EnterArray("Layers", LayerCount);
		for (int32 Index = 0; Index < LayerCount; ++Index)
		{
			FLandscapeLayer ExtraLayer;
			FLandscapeLayer& Layer = Index < MaxLayerCount ? Layers[Index] : ExtraLayer;
			auto LayerRecord = LayerArray.EnterElement().EnterRecord();
			SerializeLandscapeTexture(LayerRecord.EnterField("Albedo"), Layer.AlbedoTexture);
			SerializeLandscapeTexture(LayerRecord.EnterField("Normal"), Layer.NormalTexture);
			LayerRecord << SA_VALUE("TileScale", Layer.TileScale);
		}

		if (Ar.IsLoading())
			SyncLandscapeMaterial();
	}
}

// 테스트 RAW에서 고정 크기의 16비트 높이 샘플을 읽는다.
bool ALandscapeActor::Import(const std::filesystem::path& InHeightMapPath)
{
	constexpr int32 SampleCount = TestRawSize * TestRawSize;
	constexpr auto ByteCount = static_cast<std::streamsize>(SampleCount * sizeof(uint16));
	std::ifstream File(FPaths::EngineDir() / InHeightMapPath, std::ios::binary | std::ios::ate);
	if (!File || File.tellg() != ByteCount)
		return false;

	TArray<uint16> Samples;
	Samples.SetNum(SampleCount);
	File.seekg(0);
	if (!File.read(reinterpret_cast<char*>(Samples.GetData()), ByteCount))
		return false;

	ApplyHeightMap(std::move(Samples), TestRawSize, TestRawSize);
	return true;
}

// PNG의 원본 크기와 높이 샘플을 지형에 적용한다.
bool ALandscapeActor::ImportHeightMapPng(const std::filesystem::path& InHeightMapPath)
{
	int32 Width = 0, Height = 0;
	TArray<uint16> Samples = ImageLoader::LoadGrayscale16Png(InHeightMapPath, Width, Height);
	if (Samples.IsEmpty())
		return false;

	ApplyHeightMap(std::move(Samples), Width, Height);
	return true;
}

// 검증된 높이 샘플을 저장하고 기존 지형 청크를 교체한다.
void ALandscapeActor::ApplyHeightMap(TArray<uint16>&& Samples, int32 Width, int32 Height)
{
	// DestroyComponent가 원본 컴포넌트 배열을 바꾸므로 복사본을 순회한다.
	const auto PreviousComponents = GetComponents();
	for (UActorComponent* Component : PreviousComponents)
	{
		if (Cast<ULandscapeComponent>(Component))
			DestroyComponent(Component);
	}

	HeightMap = std::move(Samples);
	HeightMapWidth = Width;
	HeightMapHeight = Height;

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
	const int32 QuadsX = FMath::Max(1, HeightMapWidth - 1);
	const int32 QuadsY = FMath::Max(1, HeightMapHeight - 1);
	for (int32 BaseY = 0; BaseY < QuadsY; BaseY += QuadsPerChunk)
	{
		for (int32 BaseX = 0; BaseX < QuadsX; BaseX += QuadsPerChunk)
		{
			ULandscapeComponent* Chunk = CreateDefaultSubobject<ULandscapeComponent>(std::format("Chunk_{}_{}", BaseY / QuadsPerChunk, BaseX / QuadsPerChunk));
			Chunk->SetSectionBase(BaseX, BaseY);
			Chunk->SetComponentSizeQuads(QuadsPerChunk);

			// 끝 청크가 작아도 정점 간격을 유지하며 전체 지형을 액터 원점에 맞춘다.
			const float CenterX = BaseX + FMath::Min(QuadsPerChunk, QuadsX - BaseX) * 0.5f;
			const float CenterY = BaseY + FMath::Min(QuadsPerChunk, QuadsY - BaseY) * 0.5f;
			Chunk->SetupAttachment(GetRootComponent(), EAttachmentRule::KeepRelative);
			Chunk->SetRelativeLocation(FVector((QuadsY * 0.5f - CenterY) * SampleSpacing,
			                                  (CenterX - QuadsX * 0.5f) * SampleSpacing, 0.f));
		}
	}
}

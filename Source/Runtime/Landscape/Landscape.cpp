#include "EnginePCH.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeRender.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "Collision/Ray.h"
#include "Core/EngineLog.h"
#include "Core/Misc/Paths.h"
#include "Core/Misc/ScopeExit.h"
#include "Engine/World.h"
#include "Physics/PhysScene.h"
#include "Physics/PhysicsFilter.h"
#include "Physics/PhysicsMath.h"
#include "Render/ImageLoader.h"
#include "Render/Material.h"
#include "Render/RenderCommand.h"
#include "Render/Texture2D.h"
#include "UObject/UObjectGlobals.h"
#include "NavigationSystem/RecastGeometryExport.h"
#include <wincrypt.h>
#include <Math/Box.h>

#pragma comment(lib, "crypt32.lib")

namespace
{
	constexpr int32 TestRawSize = 257;
	constexpr int32 WeightmapPixelSize = 4;

	// 프로젝트 PNG를 재사용하고 외부 PNG는 복사해서 콘텐츠 기준 경로를 반환한다.
	FString StoreHeightMapPngInContent(const std::filesystem::path& Source)
	{
		const auto ContentDir = FPaths::ProjectContentDir();
		std::error_code Error;
		const auto Relative = std::filesystem::relative(Source, ContentDir, Error);
		if (!Error && !Relative.empty() && *Relative.begin() != "..")
			return FPaths::ToUtf8(Relative);

		const std::filesystem::path Directory = "Landscape";
		std::filesystem::create_directories(ContentDir / Directory, Error);
		if (Error)
			return {};

		auto Destination = Directory / Source.filename();
		for (int32 Suffix = 1; std::filesystem::exists(ContentDir / Destination, Error); ++Suffix)
		{
			Destination = Directory / (Source.stem().wstring() + L"_" + std::to_wstring(Suffix) + L".png");
		}
		if (Error || !std::filesystem::copy_file(Source, ContentDir / Destination, std::filesystem::copy_options::none, Error))
			return {};
		return FPaths::ToUtf8(Destination);
	}

	// 타일 크기 배수와 월드 단위당 반복 횟수 사이를 변환한다.
	float ConvertLandscapeTileScale(float Value)
	{
		return Value == 0.0f ? 0.0f : FLandscapeMaterialConstants::DefaultTileFrequency / Value;
	}

	// 픽셀 바이트를 JSON 숫자 배열보다 작은 Base64 문자열로 바꾼다.
	FString EncodeWeightmapPixels(const TArray<uint8>& Pixels)
	{
		constexpr DWORD Flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
		DWORD Length = 0;
		if (!CryptBinaryToStringA(Pixels.GetData(), Pixels.Num(), Flags, nullptr, &Length))
			return {};

		FString Encoded(Length, '\0');
		if (!CryptBinaryToStringA(Pixels.GetData(), Pixels.Num(), Flags, Encoded.data(), &Length))
			return {};
		Encoded.resize(Length);
		if (!Encoded.empty() && Encoded.back() == '\0')
			Encoded.pop_back();
		return Encoded;
	}

	// 저장된 문자열이 가중치 맵 크기와 맞을 때만 픽셀로 복원한다.
	bool DecodeWeightmapPixels(const FString& Encoded, int32 ByteCount, TArray<uint8>& OutPixels)
	{
		constexpr DWORD Flags = CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT;
		const DWORD Length = static_cast<DWORD>(Encoded.size());
		DWORD DecodedSize = 0;
		if (!Length || !CryptStringToBinaryA(Encoded.data(), Length, Flags, nullptr, &DecodedSize, nullptr, nullptr) ||
		    DecodedSize != static_cast<DWORD>(ByteCount))
			return false;

		OutPixels.SetNum(ByteCount);
		return CryptStringToBinaryA(Encoded.data(), Length, Flags, OutPixels.GetData(), &DecodedSize, nullptr, nullptr) != FALSE;
	}

	// 브러시 경계에 걸친 위치를 가중치 맵 안의 텍셀 번호로 바꾼다.
	int32 ClampWeightmapTexel(float Position, float TexelSize, int32 Count)
	{
		return static_cast<int32>(FMath::Clamp(floorf(Position / TexelSize), 0.f, static_cast<float>(Count - 1)));
	}

	// 해상도가 다른 맵을 같은 UV 위치의 픽셀끼리 함께 편집할 수 있게 맞춘다.
	TArray<uint8> ResampleWeightmapPixels(const TArray<uint8>& Source, int32 SourceWidth, int32 SourceHeight,
	                                      int32 Width, int32 Height)
	{
		TArray<uint8> Result;
		Result.SetNum(Width * Height * WeightmapPixelSize);
		for (int32 Y = 0; Y < Height; ++Y)
		{
			const float SourceY = FMath::Clamp((Y + 0.5f) * SourceHeight / Height - 0.5f, 0.f, float(SourceHeight - 1));
			const int32 Top = static_cast<int32>(SourceY);
			const int32 Bottom = FMath::Min(Top + 1, SourceHeight - 1);
			for (int32 X = 0; X < Width; ++X)
			{
				const float SourceX = FMath::Clamp((X + 0.5f) * SourceWidth / Width - 0.5f, 0.f, float(SourceWidth - 1));
				const int32 Left = static_cast<int32>(SourceX);
				const int32 Right = FMath::Min(Left + 1, SourceWidth - 1);
				for (int32 Channel = 0; Channel < WeightmapPixelSize; ++Channel)
				{
					const float TL = Source[(Top * SourceWidth + Left) * WeightmapPixelSize + Channel];
					const float TR = Source[(Top * SourceWidth + Right) * WeightmapPixelSize + Channel];
					const float BL = Source[(Bottom * SourceWidth + Left) * WeightmapPixelSize + Channel];
					const float BR = Source[(Bottom * SourceWidth + Right) * WeightmapPixelSize + Channel];
					const float TopWeight = FMath::Lerp(TL, TR, SourceX - Left);
					const float BottomWeight = FMath::Lerp(BL, BR, SourceX - Left);
					Result[(Y * Width + X) * WeightmapPixelSize + Channel] =
					    static_cast<uint8>(roundf(FMath::Lerp(TopWeight, BottomWeight, SourceY - Top)));
				}
			}
		}
		return Result;
	}

	// 브러시가 선택한 몫을 바꾸고 남은 가중치를 기존 레이어 비율대로 나눈다.
	bool BlendWeightmapTexel(int32 (&Weights)[ALandscapeActor::MaxLayerCount], int32 LayerIndex, int32 Delta)
	{
		int32 Sum = 0;
		for (int32 Weight : Weights)
			Sum += Weight;
		if (Sum == 0)
		{
			Weights[0] = 255;
			Sum = 255;
		}

		const int32 OtherSum = Sum - Weights[LayerIndex];
		const int32 CurrentWeight = (Weights[LayerIndex] * 255 + Sum / 2) / Sum;
		const int32 NewWeight = FMath::Clamp(CurrentWeight + Delta, 0, 255);
		if ((NewWeight == 0 && CurrentWeight == 0) || (LayerIndex == 0 && OtherSum == 0))
			return false;

		const int32 Budget = 255 - NewWeight;
		int32 RunningSum = 0, Distributed = 0;
		for (int32 Layer = 0; Layer < ALandscapeActor::MaxLayerCount; ++Layer)
		{
			if (Layer == LayerIndex)
			{
				Weights[Layer] = NewWeight;
			}
			else if (OtherSum > 0)
			{
				// 누적 몫을 반올림하면 각 채널을 따로 반올림할 때와 달리 합계가 255로 유지된다.
				RunningSum += Weights[Layer];
				const int32 Share = (RunningSum * Budget + OtherSum / 2) / OtherSum;
				Weights[Layer] = Share - Distributed;
				Distributed = Share;
			}
			else
			{
				Weights[Layer] = Layer == 0 ? Budget : 0;
			}
		}
		return true;
	}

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
	for (int32 Index = 0; Index < MaxLayerCount; ++Index)
		SetLayerName(Index, {});
}

// 액터가 보유한 편집용 가중치 텍스처를 액터와 함께 정리한다.
ALandscapeActor::~ALandscapeActor() = default;

void ALandscapeActor::Serialize(FStructuredArchive::FRecord Record)
{
	FArchive& Ar = Record.GetUnderlyingArchive();
	if (Ar.IsLoading())
	{
		HeightMapScale = 0.01f;
	}

	Super::Serialize(Record);

	const bool bDuplicate = Ar.HasAnyPortFlags(EPropertyPortFlags::PPF_Duplicate);
	if (auto PngSlot = Record.TryEnterField("HeightMapPng", bDuplicate || !HeightMapPngPath.empty()))
		*PngSlot << HeightMapPngPath;

	if (bDuplicate)
	{
		// 복제는 PNG를 다시 열지 않아도 현재 메모리의 샘플을 그대로 쓸 수 있다.
		int32 SampleCount = HeightMap.Num();
		Record << SA_VALUE("HeightMapSampleCount", SampleCount);
		if (Ar.IsLoading())
			HeightMap.SetNum(SampleCount);
		if (SampleCount > 0)
			Record.EnterField("HeightMapSamples").Serialize(HeightMap.GetData(), static_cast<uint64>(SampleCount) * sizeof(uint16));
	}
	else if (Ar.IsLoading() && !HeightMapPngPath.empty())
	{
		const auto Path = FPaths::ProjectContentDir() / FPaths::FromUtf8(HeightMapPngPath);
		int32 Width = 0, Height = 0;
		TArray<uint16> Samples = ImageLoader::LoadGrayscale16Png(Path, Width, Height);
		// 저장된 컴포넌트는 임포트 당시의 해상도를 기준으로 샘플을 읽는다.
		if (!Samples.IsEmpty() && Width == HeightMapWidth && Height == HeightMapHeight)
			HeightMap = std::move(Samples);
		else
			KRS_LOG(Warning, "Cannot load landscape heightmap '{}': missing PNG or changed dimensions", HeightMapPngPath);
	}
	else if (HeightMapPngPath.empty())
	{
		if (auto RawSlot = Record.TryEnterField("HeightMapRawSamples", !HeightMap.IsEmpty()))
		{
			int32 SampleCount = HeightMap.Num();
			auto Samples = RawSlot->EnterArray(SampleCount);
			if (Ar.IsLoading())
				HeightMap.SetNum(SampleCount);
			for (int32 Index = 0; Index < SampleCount; ++Index)
				Samples << HeightMap[Index];
		}
		else if (Ar.IsLoading() && HeightMapWidth > 0 && HeightMapHeight > 0)
		{
			KRS_LOG(Warning, "Landscape '{}' has no heightmap reference. Reimport the heightmap.", GetName());
		}
	}

	if (auto SettingsSlot = Record.TryEnterField("LandscapeMaterialSettings", true))
	{
		auto Settings = SettingsSlot->EnterRecord();
		SerializeLandscapeTexture(Settings.EnterField("SplatMap"), SplatMaps[0]);

		// 예전 씬에는 두 번째 맵과 레이어 4~7의 값이 없다.
		if (Ar.IsLoading())
		{
			SplatMaps[1] = nullptr;
			for (int32 Index = 0; Index < MaxLayerCount; ++Index)
			{
				if (Index >= ChannelsPerWeightmap)
					Layers[Index] = FLandscapeLayer{};
				SetLayerName(Index, {});
			}
		}

		int32 LayerCount = MaxLayerCount;
		auto LayerArray = Settings.EnterArray("Layers", LayerCount);
		for (int32 Index = 0; Index < LayerCount; ++Index)
		{
			FLandscapeLayer ExtraLayer;
			FLandscapeLayer& Layer = Index < MaxLayerCount ? Layers[Index] : ExtraLayer;
			auto LayerRecord = LayerArray.EnterElement().EnterRecord();
			SerializeLandscapeTexture(LayerRecord.EnterField("Albedo"), Layer.AlbedoTexture);
			SerializeLandscapeTexture(LayerRecord.EnterField("Normal"), Layer.NormalTexture);
			// 기존 씬과 같은 반복 횟수를 저장해 이전 타일 크기를 복원한다.
			float TileFrequency = ConvertLandscapeTileScale(Layer.TileScale);
			LayerRecord << SA_VALUE("TileScale", TileFrequency);
			if (Ar.IsLoading())
				Layer.TileScale = ConvertLandscapeTileScale(TileFrequency);
			if (auto NameSlot = LayerRecord.TryEnterField("Name", true))
				*NameSlot << Layer.Name;
		}

		if (LayerCount > ChannelsPerWeightmap)
		{
			if (auto SecondMapSlot = Settings.TryEnterField("SplatMap2", true))
				SerializeLandscapeTexture(*SecondMapSlot, SplatMaps[1]);
		}

		SerializePaintedWeightmaps(Settings);
	}

	if (Ar.IsLoading())
	{
		HeightMapTexture.reset();
		RegisterAllLandscapes();
		SyncLandscapeMaterial();
	}
}

void ALandscapeActor::PostDuplicate(bool bDuplicateForPIE)
{
	Super::PostDuplicate(bDuplicateForPIE);
	RegisterAllLandscapes();
	SyncLandscapeMaterial();
}

void ALandscapeActor::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);

	// 높이 배율이 바뀌면 충돌 청크의 바운드(Z 범위)와 내보낼 삼각형이 모두 달라진다
	if (Property.Name == "HeightMapScale")
	{
		for (UActorComponent* Component : GetComponents())
		{
			if (ULandscapeHeightfieldCollisionComponent* Collision = Cast<ULandscapeHeightfieldCollisionComponent>(Component))
			{
				Collision->UpdateNavigationData();
			}
		}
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

	HeightMapPngPath.clear();
	ApplyHeightMap(std::move(Samples), TestRawSize, TestRawSize);
	return true;
}

// 청크 격자 배수 크기의 16비트 PNG 높이 샘플을 지형에 적용한다.
bool ALandscapeActor::ImportHeightMapPng(const std::filesystem::path& InHeightMapPath)
{
	int32 Width = 0, Height = 0;
	TArray<uint16> Samples = ImageLoader::LoadGrayscale16Png(InHeightMapPath, Width, Height);
	if (Samples.IsEmpty() || Width <= 1 || Height <= 1 ||
	    (Width - 1) % ComponentSizeQuads != 0 || (Height - 1) % ComponentSizeQuads != 0)
		return false;

	FString PngPath = StoreHeightMapPngInContent(InHeightMapPath);
	if (PngPath.empty())
		return false;

	HeightMapPngPath = std::move(PngPath);
	ApplyHeightMap(std::move(Samples), Width, Height);
	return true;
}

// 검증된 높이 샘플을 저장하고 기존 지형 렌더·충돌 컴포넌트를 교체한다.
void ALandscapeActor::ApplyHeightMap(TArray<uint16>&& Samples, int32 Width, int32 Height)
{
	// DestroyComponent가 원본 컴포넌트 배열을 바꾸므로 복사본을 순회한다.
	const auto PreviousComponents = GetComponents();
	for (UActorComponent* Component : PreviousComponents)
	{
		if (Component->IsA<ULandscapeComponent>() || Component->IsA<ULandscapeHeightfieldCollisionComponent>())
		{
			DestroyComponent(Component);
		}
	}

	ColumnComponentCount = (Width - 1) / ComponentSizeQuads;
	RowComponentCount = (Height - 1) / ComponentSizeQuads;

	HeightMap = std::move(Samples);
	HeightMapWidth = Width;
	HeightMapHeight = Height;
	HeightMapTexture.reset();

	SyncLandscapeMaterial();
	Build();
	RegisterAllLandscapes();
}

// 지정한 SplatMap을 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetSplatMap(int32 MapIndex, UTexture2D* InSplatMap)
{
	if (MapIndex < 0 || MapIndex >= WeightmapCount || SplatMaps[MapIndex] == InSplatMap)
		return;

	SplatMaps[MapIndex] = InSplatMap;
	PaintedWeightmaps[MapIndex] = FPaintedWeightmap{};
	SyncLandscapeMaterial();
}

// 현재 머티리얼이 사용하는 편집본 또는 원본 가중치 텍스처를 반환한다.
UTexture2D* ALandscapeActor::GetRenderedSplatMap(int32 MapIndex) const
{
	UTexture2D* PaintedTexture = PaintedWeightmaps[MapIndex].Texture.get();
	return PaintedTexture ? PaintedTexture : SplatMaps[MapIndex];
}

// 현재 SplatMap을 PNG로 내보내거나 편집할 수 있는 RGBA8 픽셀로 읽는다.
FImageData ALandscapeActor::ReadSplatMapImage(int32 MapIndex) const
{
	const FPaintedWeightmap& Painted = PaintedWeightmaps[MapIndex];
	if (Painted.Texture)
	{
		FImageData Image;
		Image.Width = Painted.Width;
		Image.Height = Painted.Height;
		Image.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		Image.BytesPerPixel = WeightmapPixelSize;
		Image.Pixels = Painted.Pixels;
		return Image;
	}

	const UTexture2D* Source = SplatMaps[MapIndex];
	if (!Source || Source->GetPath().empty())
		return {};

	FImageData Image = ImageLoader::LoadAuto(FAssetUtils::ResolveAssetFilePath(Source->GetPath()));
	if (Image.Format != DXGI_FORMAT_R8G8B8A8_UNORM || Image.Width != Source->GetWidth() ||
	    Image.Height != Source->GetHeight() || Image.GetRowPitch() != Image.Width * WeightmapPixelSize ||
	    static_cast<uint64>(Image.Pixels.Num()) < static_cast<uint64>(Image.GetRowPitch()) * Image.Height)
		return {};

	Image.Pixels.SetNum(Image.GetRowPitch() * Image.Height);
	return Image;
}

// 편집된 픽셀이 있는 SplatMap만 씬에 저장하고 로드할 때 텍스처를 복원한다.
void ALandscapeActor::SerializePaintedWeightmaps(FStructuredArchive::FRecord Record)
{
	constexpr const char* Fields[] = {"PaintedWeightmap", "PaintedWeightmap2"};
	const bool bLoading = Record.GetUnderlyingArchive().IsLoading();
	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
	{
		FPaintedWeightmap& Painted = PaintedWeightmaps[MapIndex];
		if (bLoading)
			Painted = FPaintedWeightmap{};
		auto Slot = Record.TryEnterField(Fields[MapIndex], Painted.Texture != nullptr);
		if (!Slot)
			continue;

		auto MapRecord = Slot->EnterRecord();
		int32 Width = Painted.Width;
		int32 Height = Painted.Height;
		MapRecord << SA_VALUE("Width", Width) << SA_VALUE("Height", Height);
		FString Encoded = bLoading ? FString{} : EncodeWeightmapPixels(Painted.Pixels);
		MapRecord << SA_VALUE("Pixels", Encoded);
		if (bLoading)
		{
			constexpr int32 MaxSize = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
			if (Width < 1 || Height < 1 || Width > MaxSize || Height > MaxSize)
				continue;

			TArray<uint8> Pixels;
			if (DecodeWeightmapPixels(Encoded, Width * Height * WeightmapPixelSize, Pixels))
				InitPaintedWeightmap(MapIndex, Width, Height, std::move(Pixels));
		}
	}
}

// CPU 픽셀로 이 Landscape만 사용하는 가중치 텍스처를 만든다.
bool ALandscapeActor::InitPaintedWeightmap(int32 MapIndex, int32 Width, int32 Height, TArray<uint8> Pixels)
{
	FTextureDesc Desc{};
	Desc.Width = Width;
	Desc.Height = Height;
	Desc.Format = ETextureFormat::R8G8B8A8_UNorm;
	Desc.MipLevels = 0;
	Desc.BindFlags = ETextureBindFlags::ShaderResource | ETextureBindFlags::RenderTarget;
	Desc.bGenerateMips = true;
	TUniquePtr<FTexture2D> Resource = RenderCommand::CreateTexture2D(Desc, Pixels.GetData());
	if (!Resource || !Resource->GetSRV())
		return false;

	FPaintedWeightmap& Painted = PaintedWeightmaps[MapIndex];
	if (!Painted.Texture)
		Painted.Texture.reset(NewObject<UTexture2D>(this));
	Painted.Texture->SetResource(std::move(Resource));
	Painted.Width = Width;
	Painted.Height = Height;
	Painted.Pixels = std::move(Pixels);
	return true;
}

// 선택한 레이어의 맵과 함께 섞이는 맵을 모두 편집할 수 있는지 확인한다.
bool ALandscapeActor::CanPaintLayer(int32 LayerIndex) const
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
		return false;

	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
	{
		const UTexture2D* Source = SplatMaps[MapIndex];
		if (PaintedWeightmaps[MapIndex].Pixels.IsEmpty() && Source &&
		    (Source->GetPath().empty() || !Source->GetResource() ||
		     Source->GetResource()->GetFormat() != DXGI_FORMAT_R8G8B8A8_UNORM))
			return false;
	}
	return true;
}

// 원본 텍스처에서 가중치 맵의 CPU 편집본을 한 번 만든다.
bool ALandscapeActor::LoadPaintedWeightmapPixels(int32 MapIndex)
{
	FPaintedWeightmap& Painted = PaintedWeightmaps[MapIndex];
	const UTexture2D* Source = SplatMaps[MapIndex];
	if (!Painted.Pixels.IsEmpty() || !Source)
		return true;

	FImageData Image = ReadSplatMapImage(MapIndex);
	if (!Image.IsValid())
		return false;

	Painted.Width = Image.Width;
	Painted.Height = Image.Height;
	Painted.Pixels = std::move(Image.Pixels);
	return true;
}

// 브러시에 필요한 맵을 메모리에 준비하고 해상도를 맞춘다.
bool ALandscapeActor::PreparePaintedWeightmaps(int32 SelectedMapIndex)
{
	int32 Width = 0, Height = 0;
	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
	{
		if (!LoadPaintedWeightmapPixels(MapIndex))
			return false;
		Width = FMath::Max(Width, PaintedWeightmaps[MapIndex].Width);
		Height = FMath::Max(Height, PaintedWeightmaps[MapIndex].Height);
	}

	const bool bStartFromHeightmap = Width == 0;
	if (bStartFromHeightmap)
	{
		if (!HasHeightMap())
			return false;

		constexpr int32 MaxSize = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
		Width = FMath::Min(HeightMapWidth, MaxSize);
		Height = FMath::Min(HeightMapHeight, MaxSize);
	}
	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
	{
		FPaintedWeightmap& Painted = PaintedWeightmaps[MapIndex];
		const bool bEmpty = Painted.Pixels.IsEmpty();
		if (bEmpty && MapIndex != 0 && MapIndex != SelectedMapIndex)
			continue;

		const bool bResize = Painted.Width != Width || Painted.Height != Height;
		if (!bResize && Painted.Texture)
			continue;

		const bool bNewTexture = !Painted.Texture;
		TArray<uint8> Pixels;
		if (bEmpty)
		{
			Pixels.SetNum(Width * Height * WeightmapPixelSize);
			if (bStartFromHeightmap && MapIndex == 0)
			{
				// 기본 레이어도 픽셀에 기록해야 브러시 가장자리에서 GPU 보간이 자연스럽다.
				for (int32 Offset = 0; Offset < Pixels.Num(); Offset += WeightmapPixelSize)
					Pixels[Offset] = 255;
			}
		}
		else if (bResize)
			Pixels = ResampleWeightmapPixels(Painted.Pixels, Painted.Width, Painted.Height, Width, Height);
		else
			Pixels = std::move(Painted.Pixels);
		if (!InitPaintedWeightmap(MapIndex, Width, Height, std::move(Pixels)))
			return false;
		if (bNewTexture)
			SyncLandscapeMaterial();
	}
	return true;
}

// 두 브러시 위치 사이를 칠하고 달라진 픽셀만 GPU에 보낸다.
void ALandscapeActor::PaintLayer(int32 LayerIndex, const FVector2& StartUV, const FVector2& EndUV,
                                 const FVector2& WorldSize, float Radius, float WeightDelta)
{
	const int32 SelectedMapIndex = LayerIndex / ChannelsPerWeightmap;
	if (!CanPaintLayer(LayerIndex) || WorldSize.X <= 0.f || WorldSize.Y <= 0.f || Radius <= 0.f || WeightDelta == 0.f ||
	    !PreparePaintedWeightmaps(SelectedMapIndex))
		return;

	const FPaintedWeightmap& SelectedMap = PaintedWeightmaps[SelectedMapIndex];
	const int32 Width = SelectedMap.Width;
	const int32 Height = SelectedMap.Height;
	uint8* MapPixels[WeightmapCount];
	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
		MapPixels[MapIndex] = PaintedWeightmaps[MapIndex].Pixels.IsEmpty() ? nullptr : PaintedWeightmaps[MapIndex].Pixels.GetData();

	const FVector2 Start(StartUV.X * WorldSize.X, StartUV.Y * WorldSize.Y);
	const FVector2 End(EndUV.X * WorldSize.X, EndUV.Y * WorldSize.Y);
	const FVector2 TexelSize(WorldSize.X / Width, WorldSize.Y / Height);
	const int32 MinX = ClampWeightmapTexel(FMath::Min(Start.X, End.X) - Radius, TexelSize.X, Width);
	const int32 MaxX = ClampWeightmapTexel(FMath::Max(Start.X, End.X) + Radius, TexelSize.X, Width);
	const int32 MinY = ClampWeightmapTexel(FMath::Min(Start.Y, End.Y) - Radius, TexelSize.Y, Height);
	const int32 MaxY = ClampWeightmapTexel(FMath::Max(Start.Y, End.Y) + Radius, TexelSize.Y, Height);
	int32 DirtyMinX = Width, DirtyMinY = Height;
	int32 DirtyMaxX = -1, DirtyMaxY = -1;
	bool MapChanged[WeightmapCount]{};
	const int32 RowPitch = Width * WeightmapPixelSize;
	const int32 Direction = WeightDelta > 0.f ? 1 : -1;
	for (int32 Y = MinY; Y <= MaxY; ++Y)
	{
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			// SplatMap을 샘플링하는 GPU와 같은 텍셀 중심을 사용한다.
			const FVector2 Center((X + 0.5f) * TexelSize.X, (Y + 0.5f) * TexelSize.Y);
			const float Falloff = 1.f - DistanceToSegment(Center, Start, End) / Radius;
			if (Falloff <= 0.f)
				continue;

			// 약한 브러시도 8비트 반올림으로 멈추지 않도록 최소 1씩 바꾼다.
			const int32 Step = FMath::Max(1, static_cast<int32>(roundf(255.f * fabsf(WeightDelta) * Falloff)));
			const int32 PixelOffset = Y * RowPitch + X * WeightmapPixelSize;
			int32 Weights[MaxLayerCount]{};
			for (int32 Layer = 0; Layer < MaxLayerCount; ++Layer)
			{
				if (const uint8* Pixels = MapPixels[Layer / ChannelsPerWeightmap])
					Weights[Layer] = Pixels[PixelOffset + Layer % ChannelsPerWeightmap];
			}
			if (!BlendWeightmapTexel(Weights, LayerIndex, Direction * Step))
				continue;

			bool bPixelChanged = false;
			for (int32 Layer = 0; Layer < MaxLayerCount; ++Layer)
			{
				const int32 MapIndex = Layer / ChannelsPerWeightmap;
				uint8* Pixels = MapPixels[MapIndex];
				if (!Pixels)
					continue;

				const uint8 Result = static_cast<uint8>(Weights[Layer]);
				uint8& Weight = Pixels[PixelOffset + Layer % ChannelsPerWeightmap];
				if (Weight != Result)
				{
					Weight = Result;
					MapChanged[MapIndex] = true;
					bPixelChanged = true;
				}
			}
			if (!bPixelChanged)
				continue;

			DirtyMinX = FMath::Min(DirtyMinX, X);
			DirtyMinY = FMath::Min(DirtyMinY, Y);
			DirtyMaxX = FMath::Max(DirtyMaxX, X);
			DirtyMaxY = FMath::Max(DirtyMaxY, Y);
		}
	}
	if (DirtyMaxX < DirtyMinX)
		return;

	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
	{
		if (!MapChanged[MapIndex])
			continue;

		const FPaintedWeightmap& Painted = PaintedWeightmaps[MapIndex];
		const uint8* FirstPixel = Painted.Pixels.GetData() + DirtyMinY * RowPitch + DirtyMinX * WeightmapPixelSize;
		RenderCommand::UpdateTexture2DRegion(*Painted.Texture->GetResource(), DirtyMinX, DirtyMinY,
		                                     DirtyMaxX - DirtyMinX + 1, DirtyMaxY - DirtyMinY + 1,
		                                     FirstPixel, RowPitch, true);
	}
}

// 레이어의 표시 이름을 바꾸고, 비어 있으면 슬롯 기본 이름을 사용한다.
void ALandscapeActor::SetLayerName(int32 LayerIndex, FString InName)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
		return;

	Layers[LayerIndex].Name = InName.empty() ? std::format("Layer {}", LayerIndex) : std::move(InName);
}

// 지정 레이어의 Albedo 텍스처를 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerAlbedo(int32 LayerIndex, UTexture2D* InAlbedo)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
		return;

	Layers[LayerIndex].AlbedoTexture = InAlbedo;
	SyncLandscapeMaterial();
}

// 지정 레이어의 노멀맵을 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerNormal(int32 LayerIndex, UTexture2D* InNormal)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
		return;

	Layers[LayerIndex].NormalTexture = InNormal;
	SyncLandscapeMaterial();
}

// 지정 레이어의 월드 타일 스케일을 바꾸고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerTileScale(int32 LayerIndex, float InTileScale)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
		return;

	Layers[LayerIndex].TileScale = InTileScale;
	SyncLandscapeMaterial();
}

// 선택한 레이어를 미리 보거나 미리보기를 끄고 청크에 반영한다.
void ALandscapeActor::SetWeightDebugLayerIndex(int32 LayerIndex)
{
	if (LayerIndex < INDEX_NONE || LayerIndex >= MaxLayerCount || LayerIndex == WeightDebugLayerIndex)
		return;

	WeightDebugLayerIndex = LayerIndex;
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
		LandscapeMaterial->SpecularColor = FVector(0.05f, 0.05f, 0.05f);
		UpdateLandscapeMaterialTextures(*LandscapeMaterial);
	}
	return LandscapeMaterial;
}

// 현재 지형 머티리얼과 레이어 타일 스케일로 GPU 상수 버퍼 구조체를 채운다.
FLandscapeMaterialConstants ALandscapeActor::BuildMaterialConstants() const
{
	FLandscapeMaterialConstants Constants{};
	Constants.WeightDebugLayerPlusOne = static_cast<uint32>(WeightDebugLayerIndex + 1);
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
	for (int32 LayerIndex = 0; LayerIndex < MaxLayerCount; ++LayerIndex)
	{
		Constants.LayerTileScales[LayerIndex / ChannelsPerWeightmap][LayerIndex % ChannelsPerWeightmap] =
		    ConvertLandscapeTileScale(Layers[LayerIndex].TileScale);
	}
	return Constants;
}

// SplatMap, Albedo, Normal 순으로 공유 머티리얼에 텍스처 참조를 채운다.
void ALandscapeActor::UpdateLandscapeMaterialTextures(UMaterial& Material) const
{
	using FLayout = FLandscapeMaterialConstants;
	Material.Textures.SetNum(FLayout::TextureCount);
	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
		Material.Textures[MapIndex] = GetRenderedSplatMap(MapIndex);
	for (int32 LayerIndex = 0; LayerIndex < MaxLayerCount; ++LayerIndex)
	{
		Material.Textures[FLayout::AlbedoOffset + LayerIndex] = Layers[LayerIndex].AlbedoTexture;
		Material.Textures[FLayout::NormalOffset + LayerIndex] = Layers[LayerIndex].NormalTexture;
	}
}

// 액터의 Splat·레이어 설정을 공유 머티리얼과 모든 청크 프록시에 밀어 넣는다.
void ALandscapeActor::SyncLandscapeMaterial()
{
	if (LandscapeMaterial)
		UpdateLandscapeMaterialTextures(*LandscapeMaterial);
	else
		GetOrCreateLandscapeMaterial();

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

bool ALandscapeActor::TryGetSurfaceAtLocation(const FVector& WorldLocation, FLandscapeSurface& OutSurface) const
{
	if (!HasHeightMap())
		return false;

	FVector ActorLocation = GetActorLocation();
	FVector2 Size = GetLandscapeSize();

	FVector2 Min = FVector2(ActorLocation.X - Size.X * 0.5f, ActorLocation.Y - Size.Y * 0.5f);
	FVector2 Max = FVector2(ActorLocation.X + Size.X * 0.5f, ActorLocation.Y + Size.Y * 0.5f);
	if (WorldLocation.X < Min.X || WorldLocation.X > Max.X || WorldLocation.Y < Min.Y || WorldLocation.Y > Max.Y)
	{
		return false;
	}

	const float QuadSizePerComponent = LandscapeDefaultQuadSize / ComponentSizeQuads;

	int32 BaseSampleRow = (ComponentSizeQuads * RowComponentCount) / 2;
	int32 BaseSampleColumn = -(ComponentSizeQuads * ColumnComponentCount) / 2;

	FVector LocalLocation = FVector(WorldLocation.X - ActorLocation.X, WorldLocation.Y - ActorLocation.Y, 0.f) / QuadSizePerComponent;

	FVector LTLocation = FVector(FMath::Clamp(FMath::CeilToInt(LocalLocation.X), -BaseSampleRow + 1, BaseSampleRow), FMath::Clamp(FMath::FloorToInt(LocalLocation.Y), BaseSampleColumn, -BaseSampleColumn - 1), 0.f);
	FVector RTLocation = FVector(LTLocation.X, LTLocation.Y + 1, 0.f);
	FVector LBLocation = FVector(LTLocation.X - 1, LTLocation.Y, 0.f);
	FVector RBLocation = FVector(LTLocation.X - 1, LBLocation.Y + 1, 0.f);

	FTriangle TriangleA = FTriangle(LTLocation, RTLocation, RBLocation);
	FTriangle TriangleB = FTriangle(LTLocation, RBLocation, LBLocation);

	FTriangle* SurfaceTriangle = nullptr;
	if (TriangleA.IsInside(LocalLocation))
	{
		SurfaceTriangle = &TriangleA;
	}
	else if (TriangleB.IsInside(LocalLocation))
	{
		SurfaceTriangle = &TriangleB;
	}
	else
	{
		return false;
	}

	float U, V, W;
	SurfaceTriangle->GetBarycentricCoordinates(LocalLocation, U, V, W);

	int32 SampleHeightMapColumn0 = SurfaceTriangle->Vertex0.Y - BaseSampleColumn;
	int32 SampleHeightMapRow0 = BaseSampleRow - SurfaceTriangle->Vertex0.X;
	float Height0 = GetScaledHeight(SampleHeightMapRow0 * HeightMapWidth + SampleHeightMapColumn0);

	int32 SampleHeightMapColumn1 = SurfaceTriangle->Vertex1.Y - BaseSampleColumn;
	int32 SampleHeightMapRow1 = BaseSampleRow - SurfaceTriangle->Vertex1.X;
	float Height1 = GetScaledHeight(SampleHeightMapRow1 * HeightMapWidth + SampleHeightMapColumn1);

	int32 SampleHeightMapColumn2 = SurfaceTriangle->Vertex2.Y - BaseSampleColumn;
	int32 SampleHeightMapRow2 = BaseSampleRow - SurfaceTriangle->Vertex2.X;
	float Height2 = GetScaledHeight(SampleHeightMapRow2 * HeightMapWidth + SampleHeightMapColumn2);

	float Height = W * Height0 + U * Height1 + V * Height2;

	OutSurface.Location = FVector(WorldLocation.X, WorldLocation.Y, ActorLocation.Z + Height);

	SurfaceTriangle->Vertex0 = FVector(SurfaceTriangle->Vertex0.X * QuadSizePerComponent, SurfaceTriangle->Vertex0.Y * QuadSizePerComponent, Height0);
	SurfaceTriangle->Vertex1 = FVector(SurfaceTriangle->Vertex1.X * QuadSizePerComponent, SurfaceTriangle->Vertex1.Y * QuadSizePerComponent, Height1);
	SurfaceTriangle->Vertex2 = FVector(SurfaceTriangle->Vertex2.X * QuadSizePerComponent, SurfaceTriangle->Vertex2.Y * QuadSizePerComponent, Height2);

	OutSurface.Normal = SurfaceTriangle->GetNormal();

	return true;
}

float ALandscapeActor::GetScaledHeightAtLocation(const FVector& WorldLocation) const
{
	if (!HasHeightMap())
	{
		return 0.0f;
	}

	FVector ActorLocation = GetActorLocation();
	FVector2 Size = GetLandscapeSize();

	float LocalX = WorldLocation.X - (ActorLocation.X - Size.X * 0.5f);
	float LocalY = WorldLocation.Y - (ActorLocation.Y - Size.Y * 0.5f);
	int32 SampleX = FMath::Clamp(static_cast<int32>(LocalX / LandscapeDefaultQuadSize), 0, HeightMapWidth - 1);
	int32 SampleY = FMath::Clamp(static_cast<int32>(LocalY / LandscapeDefaultQuadSize), 0, HeightMapHeight - 1);
	int32 SampleIndex = SampleY * HeightMapWidth + SampleX;

	return GetHeight(SampleIndex) * HeightMapScale;
}

void ALandscapeActor::Build()
{
	FVector2 LTPivot = FVector2(LandscapeDefaultQuadSize * (RowComponentCount - 1) * 0.5f, -LandscapeDefaultQuadSize * (ColumnComponentCount - 1) * 0.5f);
	int32 CurrentSectionBaseX = 0, CurrentSectionBaseY = 0;

	for (int32 i = 0; i < RowComponentCount; i++)
	{
		for (int32 j = 0; j < ColumnComponentCount; j++)
		{
			ULandscapeComponent* Chunk = CreateDefaultSubobject<ULandscapeComponent>(std::format("Chunk_{}_{}", i, j));
			Chunk->SetSectionBase(CurrentSectionBaseX, CurrentSectionBaseY);
			Chunk->SetComponentSizeQuads(ComponentSizeQuads);

			ULandscapeHeightfieldCollisionComponent* Collision = CreateDefaultSubobject<ULandscapeHeightfieldCollisionComponent>(std::format("Collision_{}_{}", i, j));
			Collision->SetSectionBase(CurrentSectionBaseX, CurrentSectionBaseY);
			Collision->SetCollisionSizeQuads(ComponentSizeQuads);
			Collision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

			FVector2 Pivot = LTPivot + FVector2(-LandscapeDefaultQuadSize * i, LandscapeDefaultQuadSize * j);
			Chunk->SetupAttachment(GetRootComponent(), EAttachmentRule::KeepRelative);
			Chunk->SetRelativeLocation(FVector(Pivot.X, Pivot.Y, 0.f));
			Collision->SetupAttachment(GetRootComponent(), EAttachmentRule::KeepRelative);
			Collision->SetRelativeLocation(FVector(Pivot.X, Pivot.Y, 0.f));

			CurrentSectionBaseX += ComponentSizeQuads;
		}

		CurrentSectionBaseX = 0;
		CurrentSectionBaseY += ComponentSizeQuads;
	}
}

void ALandscapeActor::RegisterAllLandscapes()
{
	LandscapeComponents.Reset();
	for (UActorComponent* Component : GetComponents())
	{
		if (ULandscapeComponent* Landscape = Cast<ULandscapeComponent>(Component))
		{
			int32 IndexX = Landscape->GetSectionBaseX() / Landscape->GetComponentSizeQuads();
			int32 IndexY = Landscape->GetSectionBaseY() / Landscape->GetComponentSizeQuads();
			int32 Index1D = IndexY * ColumnComponentCount + IndexX;

			if (LandscapeComponents.Num() <= Index1D)
			{
				LandscapeComponents.SetNum(Index1D + 1);
			}

			LandscapeComponents[Index1D] = Landscape;
		}
	}
}

void ALandscapeActor::EnsureHeightMapTexture()
{
	if (HeightMapTexture || !HasHeightMap())
	{
		return;
	}

	FTextureDesc TexDesc;
	TexDesc.Width = HeightMapWidth;
	TexDesc.Height = HeightMapHeight;
	TexDesc.Format = ETextureFormat::R16_UInt;
	TexDesc.Usage = ETextureUsage::Immutable;
	TexDesc.BindFlags = ETextureBindFlags::ShaderResource;

	HeightMapTexture = RenderCommand::CreateTexture2D(TexDesc, HeightMap.GetData());
}

ULandscapeHeightfieldCollisionComponent::ULandscapeHeightfieldCollisionComponent()
{
	bCanEverAffectNavigation = true;
	bHasCustomNavigableGeometry = EHasCustomNavigableGeometry::Yes;
}

void ULandscapeHeightfieldCollisionComponent::SetSectionBase(int32 X, int32 Y)
{
	if (SectionBaseX == X && SectionBaseY == Y)
	{
		return;
	}

	SectionBaseX = X;
	SectionBaseY = Y;
}

FBox ULandscapeHeightfieldCollisionComponent::CalcLocalBounds() const
{
	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	if (!Landscape || !Landscape->HasHeightMap() || CollisionSizeQuads <= 0)
	{
		return Super::CalcLocalBounds();
	}

	const int32 VertexCount = CollisionSizeQuads + 1;
	const int32 Width = Landscape->GetHeightMapWidth();
	float MinZ = FLT_MAX;
	float MaxZ = -FLT_MAX;
	for (int32 Row = 0; Row < VertexCount; ++Row)
	{
		for (int32 Column = 0; Column < VertexCount; ++Column)
		{
			const float Z = Landscape->GetScaledHeight((SectionBaseY + Row) * Width + (SectionBaseX + Column));
			MinZ = std::min(MinZ, Z);
			MaxZ = std::max(MaxZ, Z);
		}
	}

	const float HalfSize = LandscapeDefaultQuadSize * 0.5f;
	return FBox(FVector(-HalfSize, -HalfSize, MinZ), FVector(HalfSize, HalfSize, MaxZ));
}

bool ULandscapeHeightfieldCollisionComponent::DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const
{
	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	if (!Landscape || !Landscape->HasHeightMap() || CollisionSizeQuads <= 0)
	{
		return false;
	}

	int32 VertexCount = CollisionSizeQuads + 1;
	const int32 Width = Landscape->GetHeightMapWidth();
	const float Spacing = LandscapeDefaultQuadSize / CollisionSizeQuads;
	const float HalfSize = LandscapeDefaultQuadSize * 0.5f;

	// 정점 : 행은 +X에서 -X로, 열은 -Y에서 +Y로
	TArray<FVector> Positions;
	Positions.Reserve(VertexCount * VertexCount);
	for (int32 Row = 0; Row < VertexCount; ++Row)
	{
		for (int32 Column = 0; Column < VertexCount; ++Column)
		{
			const float Z = Landscape->GetScaledHeight((SectionBaseY + Row) * Width + (SectionBaseX + Column));
			const float X = HalfSize - Row * Spacing;
			const float Y = -HalfSize + Column * Spacing;
			Positions.Add(FVector(X, Y, Z));
		}
	}

	// 인덱스: 칸마다 좌상단→우하단 대각선으로 두 삼각형 (PhysX tessFlag, 렌더 LOD 0 인덱스와 같다)
	// 쿼드당 6개 Index
	TArray<int32> Indices;
	Indices.Reserve(CollisionSizeQuads * CollisionSizeQuads * 6);
	for (int32 Row = 0; Row < CollisionSizeQuads; ++Row)
	{
		for (int32 Column = 0; Column < CollisionSizeQuads; ++Column)
		{
			const int32 LT = Row * VertexCount + Column;
			const int32 RT = LT + 1;
			const int32 LB = LT + VertexCount;
			const int32 RB = LB + 1;

			Indices.Add(LT);
			Indices.Add(RT);
			Indices.Add(RB);
			Indices.Add(LT);
			Indices.Add(RB);
			Indices.Add(LB);
		}
	}

	GeomExport.ExportCustomMesh(Positions.GetData(), Positions.Num(), Indices.GetData(), Indices.Num(), GetNavigableGeometryTransform());
	//기본 export는 비활성화
	return false;

}

bool ULandscapeHeightfieldCollisionComponent::ShouldCreatePhysicsState() const
{
	const UWorld* World = GetWorld();
	if (GetCollisionEnabled() == ECollisionEnabled::NoCollision || !World || !World->IsPhysicsActive())
	{
		return false;
	}

	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	return Landscape && Landscape->HasHeightMap();
}

bool ULandscapeHeightfieldCollisionComponent::OnCreatePhysicsState()
{
	SetSimulatePhysics(false);
	SetMobility(EComponentMobility::Static);
	SetCollisionResponseToChannel(ECollisionChannel::ECC_Visibility, ECollisionResponse::ECR_Block);

	ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());

	FPhysScene* Scene = GetWorld()->GetPhysicsScene();

	int32 VertexCount = CollisionSizeQuads + 1;

	FLandscapePhysicsSetup Setup;
	Setup.FilterData = PhysicsFilter::MakeFilterData(GetBodyInstance());
	Setup.Samples.SetNum(VertexCount * VertexCount);
	for (int32 RowIndex = 0; RowIndex < VertexCount; RowIndex++)
	{
		for (int32 ColumnIndex = 0; ColumnIndex < VertexCount; ColumnIndex++)
		{
			int32 SampleIndex = RowIndex * VertexCount + ColumnIndex;
			int32 HeightMapIndex = (SectionBaseY + RowIndex) * Landscape->GetHeightMapWidth() + (SectionBaseX + ColumnIndex);

			auto& Sample = Setup.Samples[SampleIndex];
			Sample.height = Landscape->GetHeight(HeightMapIndex);
			Sample.materialIndex0 = 0;
			Sample.materialIndex1 = 0;
			Sample.setTessFlag(); // 삼각형 분할 플래그를 설정 (우리 엔진에서는 좌상단에서 우하단 대각선으로 그어서 Quad를 만듬)
		}
	}

	Setup.RowCount = VertexCount;
	Setup.ColumnCount = VertexCount;
	Setup.HeightScale = Landscape->GetHeightMapScale();
	Setup.RowSampleScale = LandscapeDefaultQuadSize / CollisionSizeQuads;
	Setup.ColumnSampleScale = LandscapeDefaultQuadSize / CollisionSizeQuads;
	Setup.GeometryPosition = GetWorldLocation();

	FLandscapePhysicsInstance PhysicsInstance;

	bool bSuccess = PhysicsInstance.Init(Setup, *Scene) && BodyInstance.InitBodyFromExisting(PhysicsInstance.Actor, this, *Scene);
	if (!bSuccess)
	{
		PhysicsInstance.Term();
	}

	return bSuccess;
}

void ULandscapeHeightfieldCollisionComponent::OnDestroyPhysicsState()
{
	BodyInstance.TermBody();
}

void ULandscapeHeightfieldCollisionComponent::SetCollisionSizeQuads(int32 InComponentSizeQuads)
{
	if (CollisionSizeQuads == InComponentSizeQuads)
	{
		return;
	}

	CollisionSizeQuads = InComponentSizeQuads;
}

bool FLandscapePhysicsInstance::Init(const FLandscapePhysicsSetup& Setup, FPhysScene& Scene)
{
	using namespace physx;

	PxPhysics* CorePhysics = Scene.GetPhysics();

	PxCookingParams Parameters(CorePhysics->getTolerancesScale());
	PxCooking* Cooking = PxCreateCooking(PX_PHYSICS_VERSION, CorePhysics->getFoundation(), Parameters);
	if (!Cooking)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Cooking->release();
	};

	PxHeightFieldDesc Desc;
	Desc.nbRows = Setup.RowCount;
	Desc.nbColumns = Setup.ColumnCount;
	Desc.samples.data = Setup.Samples.GetData();
	Desc.samples.stride = sizeof(physx::PxHeightFieldSample);

	PxHeightField* Field = Cooking->createHeightField(Desc, CorePhysics->getPhysicsInsertionCallback());
	if (!Field)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Field->release();
	};

	PxMaterial* DefaultMaterial = Scene.AcquireMaterial(nullptr);

	const PxHeightFieldGeometry Geometry(Field, PxMeshGeometryFlags(), Setup.HeightScale, Setup.RowSampleScale, Setup.ColumnSampleScale);

	const PxQuat Rotation = PxQuat(PxPi, PxVec3(0.f, 0.f, 1.f)) * PxQuat(PxHalfPi, PxVec3(1.f, 0.f, 0.f));
	Actor = CorePhysics->createRigidStatic(PxTransform(PhysicsMath::ToPx(Setup.GeometryPosition + FVector(LandscapeDefaultQuadSize * 0.5f, -LandscapeDefaultQuadSize * 0.5f, 0.f)), Rotation));
	if (!Actor)
	{
		return false;
	}

	PxShape* Shape = CorePhysics->createShape(Geometry, *DefaultMaterial);
	if (!Shape)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Shape->release();
	};

	Shape->setSimulationFilterData(Setup.FilterData);

	if (!Actor->attachShape(*Shape))
	{
		return false;
	}

	return true;
}

void FLandscapePhysicsInstance::Term()
{
	if (!Actor)
	{
		return;
	}

	if (Actor->getScene())
	{
		Actor->getScene()->removeActor(*Actor);
	}

	Actor->release();
	Actor = nullptr;
}

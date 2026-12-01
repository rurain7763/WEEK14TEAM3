#include "EnginePCH.h"
#include "GameplayStatics.h"

#include "Audio/AudioDevice.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"

void UGameplayStatics::OpenLevel(UWorld* World, const FString& LevelName, bool bAbsolute, const FString& Options)
{
	if (!GEngine || !World || LevelName.empty())
		return;
	FString TravelURL = LevelName;
	if (!Options.empty())
		TravelURL += "?" + Options;
	const ETravelType TravelType = bAbsolute ? TRAVEL_Absolute : TRAVEL_Relative;
	if (const FWorldContext* Context = GEngine->GetWorldContextFromWorld(World); Context && World->IsGameWorld())
	{
		const FURL TestURL(&Context->LastURL, TravelURL, TravelType);
		if (TestURL.Valid && !GEngine->MakeSureMapNameIsValid(TestURL.Map))
			KRS_LOG(Warning, "OpenLevel: map '{}' does not exist.", TestURL.Map);
		GEngine->SetClientTravel(World, TravelURL, TravelType);
	}
}

UGameInstance* UGameplayStatics::GetGameInstance(const UWorld* World)
{
	return World ? World->GetGameInstance() : nullptr;
}

void UGameplayStatics::PlaySound2D(const UWorld* World, USoundBase* Sound, float VolumeMultiplier,
                                   float PitchMultiplier, float StartTime, bool bIsUISound)
{
	FAudioDevice* AudioDevice = GEngine ? GEngine->GetMainAudioDevice() : nullptr;
	if (!AudioDevice || !Sound)
		return;

	FActiveSound NewActiveSound;
	NewActiveSound.Sound = Sound;
	NewActiveSound.World = const_cast<UWorld*>(World);
	NewActiveSound.VolumeMultiplier = VolumeMultiplier;
	NewActiveSound.PitchMultiplier = PitchMultiplier;
	NewActiveSound.RequestedStartTime = StartTime;
	NewActiveSound.bIsUISound = bIsUISound;
	AudioDevice->AddNewActiveSound(NewActiveSound);
}

void UGameplayStatics::PlaySoundAtLocation(const UWorld* World, USoundBase* Sound, FVector Location,
                                           float VolumeMultiplier, float PitchMultiplier, float StartTime, const FSoundAttenuationSettings* AttenuationSettings)
{
	FAudioDevice* AudioDevice = GEngine ? GEngine->GetMainAudioDevice() : nullptr;
	if (!AudioDevice || !Sound)
		return;

	FActiveSound NewActiveSound;
	NewActiveSound.Sound = Sound;
	NewActiveSound.World = const_cast<UWorld*>(World);
	NewActiveSound.Location = Location;
	NewActiveSound.VolumeMultiplier = VolumeMultiplier;
	NewActiveSound.PitchMultiplier = PitchMultiplier;
	NewActiveSound.RequestedStartTime = StartTime;
	NewActiveSound.bHasAttenuationSettings = true;
	if (AttenuationSettings)
		NewActiveSound.AttenuationSettings = *AttenuationSettings;
	AudioDevice->AddNewActiveSound(NewActiveSound);
}
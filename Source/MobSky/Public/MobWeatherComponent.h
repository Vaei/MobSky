// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MobWeatherTypes.h"
#include "MobWeatherComponent.generated.h"

class UAudioComponent;
class UMaterialParameterCollection;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMobWeatherChanged, EMobWeatherType, NewWeather, EMobWeatherType, OldWeather);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FMobLightning, FVector, Location, float, Distance, float, ThunderDelay);

/**
 * The weather: clear, hazy heat, overcast, rain and storm, blended from one to the next.
 *
 * It drives the cloud layers, the wind, the rain and its splashes, the lightning, the wetness MobMaterials
 * reads, and, through the day cycle, the light, the sky and the haze. A scheduler picks what comes next
 * by weighted odds and game hours; story code sets it with SetWeather and holds it with Freeze.
 *
 * Other systems read it through Get: GetWeather, GetRainIntensity, GetVisibility, GetWindVelocity and
 * GetWetness. Audio hooks into OnLightning, OnWeatherChanged and the rain and wind loops' Intensity.
 *
 * Console: mob.Weather (status), mob.Weather.Set, mob.Weather.Auto, mob.Weather.Next, mob.Weather.Strike,
 * mob.Weather.Debug.
 */
UCLASS(ClassGroup=(Mob), meta=(BlueprintSpawnableComponent))
class MOBSKY_API UMobWeatherComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMobWeatherComponent();

	/** The weather in this world, if there is one. */
	UFUNCTION(BlueprintPure, Category="Weather", meta=(WorldContext="WorldContext"))
	static UMobWeatherComponent* Get(const UObject* WorldContext);

	/** The weather the level starts in, and what the editor previews. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weather")
	EMobWeatherType StartWeather = EMobWeatherType::Clear;

	/** Picks the next weather by the odds when the current one has run its hours. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Schedule")
	bool bAutoSchedule = true;

	/** Game hours one weather takes to turn into the next. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Schedule", meta=(ClampMin="0"))
	float TransitionHours = 0.75f;

	/** Clear, Hazy, Overcast, Rain, Storm, in that order. A storm only follows rain, and rain only follows overcast or a storm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Schedule", EditFixedSize)
	TArray<FMobWeatherOdds> Odds;

	/** What each kind of weather looks like: Clear, Hazy, Overcast, Rain, Storm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presets", EditFixedSize)
	TArray<FMobWeatherState> Presets;

	/** Which way the wind blows from, as a world yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wind", meta=(Units="Degrees"))
	float WindYaw = 200.f;

	/** The cloud layers' authored winds are for this ground wind; stronger wind moves them faster. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wind", meta=(ClampMin="0.1"))
	float CloudWindReference = 3.f;

	/**
	 * Rain that follows the camera. Every frame it is given Rain (0 to 1), Wind and Fall (cm/s, world), SheetDrift,
	 * Ground (an offset from the camera down to the ground under it) and the spawn rates StreakRate, SplashRate
	 * and SheetRate. NS_MobRain reads them.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain")
	TSoftObjectPtr<UNiagaraSystem> RainSystem;

	/** How fast the world gets wet in full rain and dries after it, in wetness a game hour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain", meta=(ClampMin="0"))
	FVector2D WetAndDryRate = FVector2D(6.f, 0.8f);

	/** Collections whose Wetness and PuddleAmount scalars are set from the rain: MobMaterials' weather and the project's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain")
	TArray<TSoftObjectPtr<UMaterialParameterCollection>> WetnessCollections;

	/** Loops whose Intensity parameter follows the rain and the wind, and the thunder played after each strike. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio")
	TSoftObjectPtr<USoundBase> RainSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio")
	TSoftObjectPtr<USoundBase> WindSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio")
	TSoftObjectPtr<USoundBase> ThunderSound;

	/** How far from the camera lightning strikes, in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lightning", meta=(ClampMin="0"))
	FVector2D StrikeRange = FVector2D(150000.f, 1500000.f);

	UPROPERTY(BlueprintAssignable, Category="Weather")
	FMobWeatherChanged OnWeatherChanged;

	/** A strike: where, how far from the camera, and how many seconds until its thunder arrives. */
	UPROPERTY(BlueprintAssignable, Category="Weather")
	FMobLightning OnLightning;

	/** Turns to a weather over Seconds of real time, or at once for 0. */
	UFUNCTION(BlueprintCallable, Category="Weather")
	void SetWeather(EMobWeatherType NewWeather, float Seconds = 10.f);

	/** Holds the weather where it is until each reason is released. A transition already under way finishes. */
	UFUNCTION(BlueprintCallable, Category="Weather")
	void Freeze(FName Reason);

	UFUNCTION(BlueprintCallable, Category="Weather")
	void Unfreeze(FName Reason);

	/** Moves on to the scheduler's next pick now. */
	UFUNCTION(BlueprintCallable, Category="Weather")
	void Advance();

	/** A lightning strike now, at a random place in StrikeRange. */
	UFUNCTION(BlueprintCallable, Category="Weather")
	void Strike();

	/** The weather it is turning to, or is. */
	UFUNCTION(BlueprintPure, Category="Weather")
	EMobWeatherType GetWeather() const { return Target; }

	/** How far the turn to the current weather has got, 0 to 1. */
	UFUNCTION(BlueprintPure, Category="Weather")
	float GetTransition() const { return Blend; }

	/** The blended state, as everything is being driven now. */
	UFUNCTION(BlueprintPure, Category="Weather")
	FMobWeatherState GetState() const { return Current; }

	/** How hard it is raining, 0 to 1. */
	UFUNCTION(BlueprintPure, Category="Weather")
	float GetRainIntensity() const { return Current.Rain; }

	/** How far anyone can see, in centimetres, through the haze and the rain. */
	UFUNCTION(BlueprintPure, Category="Weather")
	float GetVisibility() const;

	/** The wind at the ground, gusts included, in centimetres a second. */
	UFUNCTION(BlueprintPure, Category="Weather")
	FVector GetWindVelocity() const;

	/** How wet the world is, 0 to 1. Lags the rain: wet a while after it stops. */
	UFUNCTION(BlueprintPure, Category="Weather")
	float GetWetness() const { return Wetness; }

	/** The lightning flash this frame, 0 to about 3, for anything that should light up with it. */
	UFUNCTION(BlueprintPure, Category="Weather")
	float GetFlash() const { return Flash; }

	/** Everything mob.Weather and mob.Weather.Debug show. */
	void Describe(TArray<FString>& OutLines) const;

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	/** Game hours since the start, from the day cycle when there is one. */
	double GetClockHours() const;

	/** Hours a game second at the current rate, from the day cycle when there is one. */
	float GetHoursPerSecond() const;

	EMobWeatherType PickNext() const;
	void ScheduleNext(EMobWeatherType After);
	void TickLightning(float DeltaTime);
	void DriveClouds();
	void DriveRain(const FVector& View);
	void DriveWetness(float DeltaTime);
	void DriveAudio();
	void ShowDebug() const;

	/** Where the camera is, for the rain and the strikes. */
	bool GetViewLocation(FVector& Out) const;

	FMobWeatherState Current;
	FMobWeatherState From;
	EMobWeatherType Source = EMobWeatherType::Clear;
	EMobWeatherType Target = EMobWeatherType::Clear;
	float Blend = 1.f;
	/** Real seconds the current turn takes. */
	float BlendSeconds = 0.f;

	/** The clock reading the scheduler next moves on at. */
	double NextChangeHours = 0.0;
	TSet<FName> FreezeReasons;

	float Wetness = 0.f;
	float Puddles = 0.f;
	float Flash = 0.f;
	/** Seconds into the current strike's flash, or below zero with none. */
	float FlashAge = -1.f;
	float GustPhase = 0.f;
	float Gust = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Rain;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> RainAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindAudio;

	struct FPendingThunder
	{
		float Delay;
		FVector Location;
		float Loudness;
	};
	TArray<FPendingThunder> Thunder;
};

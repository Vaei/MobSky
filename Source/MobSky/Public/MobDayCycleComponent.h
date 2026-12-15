// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MobDayCycleTypes.h"
#include "MobDayCycleComponent.generated.h"

class ADirectionalLight;
class ASkyLight;
class UMobSkyComponent;
class UPostProcessComponent;
class USkyLightComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMobDayPhaseChanged, EMobDayPhase, NewPhase, EMobDayPhase, OldPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMobDayHourChanged, int32, Hour);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMobDayChanged, int32, Day);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMobDayTravelFinished);

/**
 * The time of day, and everything that follows from it: the sun and moon, the key light, the sky's colours,
 * the ambient, the sky light, the haze and the exposure.
 *
 * The clock runs at Rate game seconds per real second, slowed or hurried by SunriseRate and SunsetRate
 * while the sun is near the horizon. Story code takes it over with TravelTo, which runs the clock fast to
 * a time rather than cutting to it, and Freeze, which holds it for as long as any reason is held.
 *
 * Console: mob.Time (status), mob.Time.Set, mob.Time.Travel, mob.Time.Skip, mob.Time.Rate,
 * mob.Time.SunriseRate, mob.Time.SunsetRate, mob.Time.Freeze, mob.Time.Drama, mob.Time.Debug.
 */
UCLASS(ClassGroup=(Mob), meta=(BlueprintSpawnableComponent))
class MOBSKY_API UMobDayCycleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMobDayCycleComponent();

	/** The day cycle in this world, if there is one. */
	UFUNCTION(BlueprintPure, Category="Time", meta=(WorldContext="WorldContext"))
	static UMobDayCycleComponent* Get(const UObject* WorldContext);

	/** The hour of the day, 0 to 24. Where play starts, and what the editor previews. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock", meta=(UIMin="0", UIMax="24", ClampMin="0", ClampMax="24"))
	float TimeOfDay = 9.f;

	/** Days since the start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock", meta=(ClampMin="0"))
	int32 Day = 0;

	/** Game seconds per real second. 30 is a 48 minute day; 0 stops the clock. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock", meta=(UIMin="0", UIMax="600", ClampMin="0"))
	float Rate = 30.f;

	/** Rate is multiplied by this while the sun rises. Below 1 lingers on the sunrise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock", meta=(UIMin="0.05", UIMax="4", ClampMin="0"))
	float SunriseRate = 0.35f;

	/** Rate is multiplied by this while the sun sets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock", meta=(UIMin="0.05", UIMax="4", ClampMin="0"))
	float SunsetRate = 0.35f;

	/** The sun's heights, in degrees, between which SunriseRate and SunsetRate apply. Eased in over a few degrees either side. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock", meta=(Units="Degrees"))
	FVector2D HorizonWindow = FVector2D(-10.f, 10.f);

	/** Runs the clock in the editor viewport as well as in play. Off holds the editor at TimeOfDay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Clock")
	bool bRunInEditor = false;

	/** Latitude, for how high the sun climbs and when it rises. Tokyo is 35.7. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(Units="Degrees", UIMin="-66", UIMax="66", ClampMin="-89", ClampMax="89"))
	float Latitude = 35.7f;

	/** The sun's declination: the season. 15 is mid August, 23.4 midsummer, -23.4 midwinter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(Units="Degrees", UIMin="-23.44", UIMax="23.44", ClampMin="-23.44", ClampMax="23.44"))
	float Declination = 15.f;

	/** The clock time the sun is highest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(UIMin="10", UIMax="14", ClampMin="0", ClampMax="24"))
	float SolarNoon = 11.7f;

	/** The world yaw that is north. 0 puts north along +X and east along +Y. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(Units="Degrees"))
	float NorthYaw = 0.f;

	/** The key light's intensity at full day, which each look's KeyIntensity scales. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(Units="Lux", ClampMin="0"))
	float SunIntensity = 10.f;

	/** The light never comes from lower than this, so a low sun or moon rakes the world rather than lighting it from below. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(Units="Degrees", UIMin="0", UIMax="20", ClampMin="0", ClampMax="60"))
	float MinLightElevation = 5.f;

	/** How far below the horizon the sun goes before the key light hands over to the moon. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(Units="Degrees", UIMin="-18", UIMax="0"))
	float MoonHandover = -7.f;

	/** The directional light to drive. Empty takes the brightest in the level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun")
	TSoftObjectPtr<ADirectionalLight> KeyLight;

	/**
	 * A sky light in the level to drive and recapture as the sky changes. Empty takes the first in the level.
	 * Without one, the sky's own sky light is driven instead.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun")
	TSoftObjectPtr<ASkyLight> SkyLight;

	/** The level sky light's intensity at full day, which each look's SkyLightIntensity scales. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun", meta=(ClampMin="0"))
	float SkyLightBaseIntensity = 1.f;

	/** Angular radius of the moon's disc. The real moon is 0.26; a stylised sky wants it bigger. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Moon", meta=(Units="Degrees", UIMin="0.2", UIMax="5", ClampMin="0.05"))
	float MoonRadius = 1.6f;

	/** The disc's colour and brightness. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Moon", meta=(HideAlphaChannel))
	FLinearColor MoonColor = FLinearColor(2.2f, 2.3f, 2.9f);

	/** The glow round it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Moon", meta=(UIMin="0", UIMax="2", ClampMin="0"))
	float MoonHalo = 0.6f;

	/** Where the moon is against the sun: 180 is a full moon, opposite the sun, up all night. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Moon", meta=(Units="Degrees", UIMin="90", UIMax="270"))
	float MoonOffset = 165.f;

	/**
	 * Scales everything stylised about sunrise and sunset at once: the glow, the afterglow, the rays and the
	 * swollen sun. 1 is the looks as authored; 2 doubles the drama.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks", meta=(UIMin="0", UIMax="3", ClampMin="0"))
	float Drama = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks")
	FMobDayLook DayLook;

	/** The sun just up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks")
	FMobDayLook SunriseLook;

	/** The sun just down, evening's counterpart of SunriseLook. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks")
	FMobDayLook SunsetLook;

	/** The blue hour, either side of the night. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks")
	FMobDayLook TwilightLook;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks")
	FMobDayLook NightLook;

	/** The sun's height, in degrees, at which each look is pure: night, twilight, sunrise or sunset, day. Blended between. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks", meta=(Units="Degrees"))
	FVector4 LookElevations = FVector4(-16.f, -5.f, 3.f, 24.f);

	/** Adds each look's ExposureBias over the level's auto exposure, through a post process on the owner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Looks")
	bool bDrivesExposure = true;

	UPROPERTY(BlueprintAssignable, Category="Time")
	FMobDayPhaseChanged OnPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category="Time")
	FMobDayHourChanged OnHourChanged;

	UPROPERTY(BlueprintAssignable, Category="Time")
	FMobDayChanged OnDayChanged;

	/** A TravelTo or TravelBy has arrived. */
	UPROPERTY(BlueprintAssignable, Category="Time")
	FMobDayTravelFinished OnTravelFinished;

	/** Cuts to a time today. */
	UFUNCTION(BlueprintCallable, Category="Time")
	void SetTimeOfDay(float Hours);

	/**
	 * Runs the clock forward to the next time it reads Hours, over Seconds of real time, easing in and out.
	 * ExtraDays goes round that many more times. Seconds of 0 cuts there.
	 */
	UFUNCTION(BlueprintCallable, Category="Time", meta=(AdvancedDisplay="ExtraDays"))
	void TravelTo(float Hours, float Seconds = 4.f, int32 ExtraDays = 0);

	/** Runs the clock forward by Hours over Seconds of real time. */
	UFUNCTION(BlueprintCallable, Category="Time")
	void TravelBy(float Hours, float Seconds = 4.f);

	/** Stops a travel where it has got to. */
	UFUNCTION(BlueprintCallable, Category="Time")
	void CancelTravel();

	UFUNCTION(BlueprintPure, Category="Time")
	bool IsTravelling() const { return bTravelling; }

	/** Holds the clock until every reason it is held for is released. Travel still runs. */
	UFUNCTION(BlueprintCallable, Category="Time")
	void Freeze(FName Reason);

	UFUNCTION(BlueprintCallable, Category="Time")
	void Unfreeze(FName Reason);

	UFUNCTION(BlueprintPure, Category="Time")
	bool IsFrozen() const { return FreezeReasons.Num() > 0; }

	UFUNCTION(BlueprintPure, Category="Time")
	float GetTimeOfDay() const { return TimeOfDay; }

	UFUNCTION(BlueprintPure, Category="Time")
	int32 GetDay() const { return Day; }

	UFUNCTION(BlueprintPure, Category="Time")
	EMobDayPhase GetPhase() const { return Phase; }

	/** The sun's height above the horizon, in degrees. */
	UFUNCTION(BlueprintPure, Category="Time")
	float GetSunElevation() const { return SunElevation; }

	/** 0 at night, 1 in full day, eased through twilight. */
	UFUNCTION(BlueprintPure, Category="Time")
	float GetDaylight() const;

	/**
	 * How hard it is to be seen by the sky's light alone: 0 at noon, 1 on a moonless night. Local lights are
	 * the caller's to add.
	 */
	UFUNCTION(BlueprintPure, Category="Time")
	float GetDarkness() const;

	/** Whether the clock is between From and To, wrapping past midnight when From is later than To. */
	UFUNCTION(BlueprintPure, Category="Time")
	bool IsTimeBetween(float From, float To) const;

	/** Hours from now until the clock next reads Hours. */
	UFUNCTION(BlueprintPure, Category="Time")
	float GetHoursUntil(float Hours) const;

	/** Game seconds passing per real second right now, after the sunrise and sunset rates. 0 while frozen. */
	UFUNCTION(BlueprintPure, Category="Time")
	float GetEffectiveRate() const;

	/** The clock as HH:MM. */
	UFUNCTION(BlueprintPure, Category="Time")
	FString GetClockText() const;

	/** Towards the sun, in world space, wherever it is. */
	UFUNCTION(BlueprintPure, Category="Time")
	FVector GetSunDirection() const { return SunDirection; }

	/** Towards the moon, in world space, wherever it is. */
	UFUNCTION(BlueprintPure, Category="Time")
	FVector GetMoonDirection() const { return MoonDirection; }

	/** The look as blended for now, before Drama. */
	const FMobDayLook& GetCurrentLook() const { return CurrentLook; }

	/** Everything mob.Time and mob.Time.Debug show, a line each. */
	void Describe(TArray<FString>& OutLines) const;

	/** Recomputes the sun, the look and everything driven from them now, rather than on the next tick. */
	UFUNCTION(BlueprintCallable, Category="Time")
	void Apply();

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	/** Moves the clock by real seconds. */
	void Advance(float DeltaTime);

	/** Sets the absolute clock, hours since the start of day 0, and fires whatever it crossed. */
	void SetAbsoluteHours(double Hours);

	/** Places the sun and moon for the clock as it reads now. */
	void UpdateSun();

	/** Towards a body at the sun's place for clock time Hours, with the sun's declination scaled. */
	FVector BodyDirection(float Hours, float DeclinationScale) const;

	/** The rate multiplier the sun's height calls for: 1 by day and night, SunriseRate or SunsetRate near the horizon. */
	float GetHorizonRateScale() const;

	FMobDayLook BlendLook() const;
	EMobDayPhase ComputePhase() const;
	bool IsMorning() const;

	ADirectionalLight* ResolveKeyLight();
	USkyLightComponent* ResolveSkyLight();
	void DriveSkyLight(const FMobDayLook& Look, float DeltaTime);
	void DriveKeyLight(const FMobDayLook& Look);
	void DriveSky(const FMobDayLook& Look);
	void DriveExposure(const FMobDayLook& Look);

	/** Lays the weather over a look: less sun, a greyer sky, thicker haze, and the lightning's flash. */
	void ApplyWeather(FMobDayLook& Look) const;
	void ShowDebug() const;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Exposure;

	TWeakObjectPtr<ADirectionalLight> ResolvedKeyLight;
	TWeakObjectPtr<USkyLightComponent> ResolvedSkyLight;
	bool bSkyLightSearched = false;

	/** The sun as of the level sky light's last capture, and real seconds since it. */
	FVector SkyLightCapturedSun = FVector::ZeroVector;
	float SinceSkyLightCapture = 0.f;
	TWeakObjectPtr<UMobSkyComponent> DrivenSky;

	FMobDayLook CurrentLook;
	/** The look as driven: after Drama and the weather. */
	FMobDayLook DrivenLook;
	FVector SunDirection = FVector::UpVector;
	FVector MoonDirection = -FVector::UpVector;
	float SunElevation = 90.f;
	float MoonElevation = -90.f;
	/** 1 while the key light is the sun, 0 while it is the moon. */
	float KeyIsSun = 1.f;
	EMobDayPhase Phase = EMobDayPhase::Day;
	int32 LastHour = -1;

	TSet<FName> FreezeReasons;

	bool bTravelling = false;
	double TravelFrom = 0.0;
	double TravelTarget = 0.0;
	float TravelSeconds = 0.f;
	float TravelElapsed = 0.f;
};

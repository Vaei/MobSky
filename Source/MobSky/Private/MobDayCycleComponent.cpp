// Copyright (c) Jared Taylor

#include "MobDayCycleComponent.h"

#include "MobSkyComponent.h"
#include "MobSkySubsystem.h"
#include "MobWeatherComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

DEFINE_LOG_CATEGORY_STATIC(LogMobTime, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarTimeDebug(
		TEXT("mob.Time.Debug"),
		0,
		TEXT("Shows the day cycle on screen: clock, rates, sun and moon, the look's blend and what it drives."),
		ECVF_Cheat);

	float Smooth01(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}

	FLinearColor LerpColor(const FLinearColor& A, const FLinearColor& B, float Alpha)
	{
		return A + (B - A) * Alpha;
	}

	/** Lifts a direction to at least MinDegrees above the horizon, keeping its bearing. */
	FVector RaiseTo(const FVector& Dir, float MinDegrees)
	{
		const float Elevation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(Dir.Z), -1.f, 1.f)));
		if (Elevation >= MinDegrees)
		{
			return Dir;
		}
		const FVector2D Flat = FVector2D(Dir.X, Dir.Y).GetSafeNormal();
		const float Rad = FMath::DegreesToRadians(MinDegrees);
		return FVector(Flat.X * FMath::Cos(Rad), Flat.Y * FMath::Cos(Rad), FMath::Sin(Rad));
	}

	FString PhaseName(EMobDayPhase Phase)
	{
		switch (Phase)
		{
		case EMobDayPhase::Night: return TEXT("Night");
		case EMobDayPhase::Dawn: return TEXT("Dawn");
		case EMobDayPhase::Day: return TEXT("Day");
		case EMobDayPhase::Dusk: return TEXT("Dusk");
		}
		return TEXT("?");
	}

	/** Reads a clock time as hours: "1830" and "605" as HHMM, "18" as a whole hour. */
	bool ParseHours(const FString& Text, float& OutHours)
	{
		if (Text.IsEmpty() || !Text.IsNumeric() || Text.Contains(TEXT(".")) || Text.Contains(TEXT("-")))
		{
			UE_LOG(LogMobTime, Warning, TEXT("'%s' is not a time. Use HHMM, such as 1830 or 605."), *Text);
			return false;
		}
		const int32 Value = FCString::Atoi(*Text);
		OutHours = Text.Len() <= 2 ? static_cast<float>(Value) : (Value / 100) + (Value % 100) / 60.f;
		return true;
	}

	UMobDayCycleComponent* FindCycle(UWorld* World)
	{
		UMobDayCycleComponent* Cycle = UMobDayCycleComponent::Get(World);
		if (!Cycle)
		{
			UE_LOG(LogMobTime, Warning, TEXT("No day cycle in this world. Place one from Sky -> Place -> Day Cycle."));
		}
		return Cycle;
	}

	void PrintStatus(const UMobDayCycleComponent& Cycle)
	{
		TArray<FString> Lines;
		Cycle.Describe(Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogMobTime, Display, TEXT("%s"), *Line);
		}
	}

	/** A console command that reads or sets one float on the day cycle. */
	void FloatCommand(const TArray<FString>& Args, UWorld* World, const TCHAR* Name, float UMobDayCycleComponent::* Member)
	{
		UMobDayCycleComponent* Cycle = FindCycle(World);
		if (!Cycle)
		{
			return;
		}
		if (Args.Num() > 0 && Args[0].IsNumeric())
		{
			Cycle->*Member = FMath::Max(FCString::Atof(*Args[0]), 0.f);
			Cycle->Apply();
		}
		UE_LOG(LogMobTime, Display, TEXT("%s = %.3f (effective rate now %.1f game s per real s)"),
			Name, Cycle->*Member, Cycle->GetEffectiveRate());
	}

	FAutoConsoleCommandWithWorldAndArgs CmdStatus(
		TEXT("mob.Time"),
		TEXT("Prints the day cycle's state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const UMobDayCycleComponent* Cycle = FindCycle(World))
			{
				PrintStatus(*Cycle);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSet(
		TEXT("mob.Time.Set"),
		TEXT("mob.Time.Set <HHMM>: cuts to a time today, such as 1830."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			float Hours = 0.f;
			UMobDayCycleComponent* Cycle = FindCycle(World);
			if (Cycle && Args.Num() > 0 && ParseHours(Args[0], Hours))
			{
				Cycle->SetTimeOfDay(Hours);
				PrintStatus(*Cycle);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdTravel(
		TEXT("mob.Time.Travel"),
		TEXT("mob.Time.Travel <HHMM> [seconds=4] [extra days=0]: runs the clock forward to a time, such as 600, as story code does."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			float Hours = 0.f;
			UMobDayCycleComponent* Cycle = FindCycle(World);
			if (Cycle && Args.Num() > 0 && ParseHours(Args[0], Hours))
			{
				const float Seconds = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 4.f;
				const int32 Extra = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
				Cycle->TravelTo(Hours, Seconds, Extra);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSkip(
		TEXT("mob.Time.Skip"),
		TEXT("mob.Time.Skip <hours> [seconds=4]: runs the clock forward by some hours."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UMobDayCycleComponent* Cycle = FindCycle(World);
			if (Cycle && Args.Num() > 0)
			{
				Cycle->TravelBy(FCString::Atof(*Args[0]), Args.Num() > 1 ? FCString::Atof(*Args[1]) : 4.f);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRate(
		TEXT("mob.Time.Rate"),
		TEXT("mob.Time.Rate [game seconds per real second]: 30 is a 48 minute day, 0 stops the clock."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FloatCommand(Args, World, TEXT("Rate"), &UMobDayCycleComponent::Rate);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSunriseRate(
		TEXT("mob.Time.SunriseRate"),
		TEXT("mob.Time.SunriseRate [multiplier]: Rate is multiplied by this while the sun rises. 0.25 lingers four times as long."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FloatCommand(Args, World, TEXT("SunriseRate"), &UMobDayCycleComponent::SunriseRate);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSunsetRate(
		TEXT("mob.Time.SunsetRate"),
		TEXT("mob.Time.SunsetRate [multiplier]: Rate is multiplied by this while the sun sets."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FloatCommand(Args, World, TEXT("SunsetRate"), &UMobDayCycleComponent::SunsetRate);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdDrama(
		TEXT("mob.Time.Drama"),
		TEXT("mob.Time.Drama [scale]: scales the sunrise and sunset glow, afterglow, rays and swollen sun together."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FloatCommand(Args, World, TEXT("Drama"), &UMobDayCycleComponent::Drama);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdFreeze(
		TEXT("mob.Time.Freeze"),
		TEXT("mob.Time.Freeze [1|0]: holds or releases the clock for the console. Story holds are separate and stay."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			static const FName Reason(TEXT("Console"));
			if (UMobDayCycleComponent* Cycle = FindCycle(World))
			{
				const bool bFreeze = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Cycle->IsFrozen();
				bFreeze ? Cycle->Freeze(Reason) : Cycle->Unfreeze(Reason);
				UE_LOG(LogMobTime, Display, TEXT("Clock %s"), Cycle->IsFrozen() ? TEXT("frozen") : TEXT("running"));
			}
		}));
}

FMobDayLook FMobDayLook::Lerp(const FMobDayLook& A, const FMobDayLook& B, float Alpha)
{
	FMobDayLook Out;
	Out.Zenith = LerpColor(A.Zenith, B.Zenith, Alpha);
	Out.Horizon = LerpColor(A.Horizon, B.Horizon, Alpha);
	Out.Ground = LerpColor(A.Ground, B.Ground, Alpha);
	Out.GlowColor = LerpColor(A.GlowColor, B.GlowColor, Alpha);
	Out.GlowIntensity = FMath::Lerp(A.GlowIntensity, B.GlowIntensity, Alpha);
	Out.GlowHeight = FMath::Lerp(A.GlowHeight, B.GlowHeight, Alpha);
	Out.GlowFocus = FMath::Lerp(A.GlowFocus, B.GlowFocus, Alpha);
	Out.AfterglowColor = LerpColor(A.AfterglowColor, B.AfterglowColor, Alpha);
	Out.AfterglowIntensity = FMath::Lerp(A.AfterglowIntensity, B.AfterglowIntensity, Alpha);
	Out.ShadowColor = LerpColor(A.ShadowColor, B.ShadowColor, Alpha);
	Out.ShadowAmount = FMath::Lerp(A.ShadowAmount, B.ShadowAmount, Alpha);
	Out.Rays = FMath::Lerp(A.Rays, B.Rays, Alpha);
	Out.SunColor = LerpColor(A.SunColor, B.SunColor, Alpha);
	Out.SunSwell = FMath::Lerp(A.SunSwell, B.SunSwell, Alpha);
	Out.SpaceVisibility = FMath::Lerp(A.SpaceVisibility, B.SpaceVisibility, Alpha);
	Out.KeyColor = LerpColor(A.KeyColor, B.KeyColor, Alpha);
	Out.KeyIntensity = FMath::Lerp(A.KeyIntensity, B.KeyIntensity, Alpha);
	Out.SkyLightIntensity = FMath::Lerp(A.SkyLightIntensity, B.SkyLightIntensity, Alpha);
	Out.Ambient = LerpColor(A.Ambient, B.Ambient, Alpha);
	Out.HazeDensity = FMath::Lerp(A.HazeDensity, B.HazeDensity, Alpha);
	Out.HazeAlbedo = LerpColor(A.HazeAlbedo, B.HazeAlbedo, Alpha);
	Out.ExposureBias = FMath::Lerp(A.ExposureBias, B.ExposureBias, Alpha);
	return Out;
}

UMobDayCycleComponent::UMobDayCycleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bTickInEditor = true;

	// Day: the authored sky's own blue, a white sun.
	DayLook.Zenith = FLinearColor(0.12f, 0.3f, 0.8f);
	DayLook.Horizon = FLinearColor(0.6f, 0.75f, 0.95f);
	DayLook.Ground = FLinearColor(0.05f, 0.08f, 0.12f);
	DayLook.GlowColor = FLinearColor(1.f, 0.7f, 0.4f);
	DayLook.GlowIntensity = 0.f;
	DayLook.SunColor = FLinearColor(1.f, 0.97f, 0.9f);
	DayLook.KeyColor = FLinearColor(1.f, 0.96f, 0.9f);
	DayLook.KeyIntensity = 1.f;
	DayLook.SkyLightIntensity = 1.f;
	DayLook.Ambient = FLinearColor(0.35f, 0.45f, 0.6f);
	DayLook.HazeDensity = 4.f;
	DayLook.HazeAlbedo = FLinearColor(0.9f, 0.9f, 0.9f);

	// Sunrise: gold and rose, the sun swollen and red on the horizon, rays fanning out of it.
	SunriseLook.Zenith = FLinearColor(0.16f, 0.26f, 0.62f);
	SunriseLook.Horizon = FLinearColor(1.f, 0.6f, 0.3f);
	SunriseLook.Ground = FLinearColor(0.08f, 0.06f, 0.09f);
	SunriseLook.GlowColor = FLinearColor(1.f, 0.45f, 0.05f);
	SunriseLook.GlowIntensity = 3.f;
	SunriseLook.GlowHeight = 0.13f;
	SunriseLook.GlowFocus = 2.2f;
	SunriseLook.AfterglowColor = FLinearColor(1.f, 0.4f, 0.62f);
	SunriseLook.AfterglowIntensity = 0.7f;
	SunriseLook.ShadowColor = FLinearColor(0.32f, 0.26f, 0.62f);
	SunriseLook.ShadowAmount = 0.55f;
	SunriseLook.Rays = 0.6f;
	SunriseLook.SunColor = FLinearColor(1.f, 0.32f, 0.12f);
	SunriseLook.SunSwell = 4.f;
	SunriseLook.KeyColor = FLinearColor(1.f, 0.6f, 0.36f);
	SunriseLook.KeyIntensity = 0.55f;
	SunriseLook.SkyLightIntensity = 1.1f;
	SunriseLook.Ambient = FLinearColor(0.48f, 0.38f, 0.52f);
	SunriseLook.HazeDensity = 7.f;
	SunriseLook.HazeAlbedo = FLinearColor(1.f, 0.78f, 0.7f);
	SunriseLook.ExposureBias = 0.f;

	// Sunset: hotter and redder than sunrise, more magenta above it.
	SunsetLook = SunriseLook;
	SunsetLook.Zenith = FLinearColor(0.2f, 0.2f, 0.55f);
	SunsetLook.Horizon = FLinearColor(1.f, 0.5f, 0.2f);
	SunsetLook.GlowColor = FLinearColor(1.f, 0.36f, 0.02f);
	SunsetLook.GlowIntensity = 3.4f;
	SunsetLook.GlowFocus = 2.6f;
	SunsetLook.GlowHeight = 0.15f;
	SunsetLook.AfterglowColor = FLinearColor(0.9f, 0.26f, 0.7f);
	SunsetLook.AfterglowIntensity = 0.45f;
	SunsetLook.ShadowColor = FLinearColor(0.34f, 0.2f, 0.6f);
	SunsetLook.ShadowAmount = 0.5f;
	SunsetLook.Rays = 0.5f;
	SunsetLook.SunColor = FLinearColor(1.f, 0.24f, 0.08f);
	SunsetLook.SunSwell = 4.5f;
	SunsetLook.KeyColor = FLinearColor(1.f, 0.5f, 0.28f);
	SunsetLook.KeyIntensity = 0.5f;
	SunsetLook.Ambient = FLinearColor(0.5f, 0.34f, 0.54f);
	SunsetLook.HazeAlbedo = FLinearColor(1.f, 0.7f, 0.68f);

	// The blue hour: violet sky, the last of the glow low under where the sun went.
	TwilightLook.Zenith = FLinearColor(0.08f, 0.09f, 0.32f);
	TwilightLook.Horizon = FLinearColor(0.42f, 0.3f, 0.62f);
	TwilightLook.Ground = FLinearColor(0.04f, 0.04f, 0.09f);
	TwilightLook.GlowColor = FLinearColor(1.f, 0.32f, 0.3f);
	TwilightLook.GlowIntensity = 1.1f;
	TwilightLook.GlowHeight = 0.12f;
	TwilightLook.GlowFocus = 2.2f;
	TwilightLook.AfterglowColor = FLinearColor(0.6f, 0.26f, 0.7f);
	TwilightLook.AfterglowIntensity = 0.6f;
	TwilightLook.ShadowColor = FLinearColor(0.12f, 0.1f, 0.36f);
	TwilightLook.ShadowAmount = 0.5f;
	TwilightLook.Rays = 0.25f;
	TwilightLook.SpaceVisibility = 0.08f;
	TwilightLook.SunColor = FLinearColor(1.f, 0.3f, 0.2f);
	TwilightLook.SunSwell = 3.f;
	TwilightLook.KeyColor = FLinearColor(0.62f, 0.52f, 0.9f);
	TwilightLook.KeyIntensity = 0.12f;
	TwilightLook.SkyLightIntensity = 1.5f;
	TwilightLook.Ambient = FLinearColor(0.26f, 0.22f, 0.46f);
	TwilightLook.HazeDensity = 9.f;
	TwilightLook.HazeAlbedo = FLinearColor(0.62f, 0.55f, 0.95f);
	TwilightLook.ExposureBias = 0.35f;

	// Night: not dark. A lit indigo sky fills the shade, the moon keys it, blue-violet haze takes the distance.
	NightLook.Zenith = FLinearColor(0.02f, 0.025f, 0.1f);
	NightLook.Horizon = FLinearColor(0.09f, 0.08f, 0.26f);
	NightLook.SpaceVisibility = 0.25f;
	NightLook.Ground = FLinearColor(0.03f, 0.035f, 0.08f);
	NightLook.GlowColor = FLinearColor(0.4f, 0.3f, 0.8f);
	NightLook.GlowIntensity = 0.f;
	NightLook.SunColor = FLinearColor(1.f, 0.3f, 0.2f);
	NightLook.KeyColor = FLinearColor(0.56f, 0.64f, 1.f);
	NightLook.KeyIntensity = 0.22f;
	NightLook.SkyLightIntensity = 2.2f;
	NightLook.Ambient = FLinearColor(0.16f, 0.17f, 0.38f);
	NightLook.HazeDensity = 10.f;
	NightLook.HazeAlbedo = FLinearColor(0.45f, 0.5f, 0.95f);
	NightLook.ExposureBias = -0.25f;

	CurrentLook = DayLook;
}

UMobDayCycleComponent* UMobDayCycleComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UMobSkySubsystem* Subsystem = World ? World->GetSubsystem<UMobSkySubsystem>() : nullptr;
	return Subsystem ? Subsystem->GetDayCycle() : nullptr;
}

void UMobDayCycleComponent::OnRegister()
{
	Super::OnRegister();

	if (UWorld* World = GetWorld())
	{
		if (UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>())
		{
			Subsystem->RegisterDayCycle(this);
		}
	}

	if (AActor* Owner = GetOwner())
	{
		Exposure = Owner->FindComponentByClass<UPostProcessComponent>();
	}

	LastHour = FMath::FloorToInt(TimeOfDay);
	Apply();
	Phase = ComputePhase();
}

void UMobDayCycleComponent::OnUnregister()
{
	if (UMobSkyComponent* Sky = DrivenSky.Get())
	{
		Sky->ClearDrive();
	}
	DrivenSky.Reset();

	if (UWorld* World = GetWorld())
	{
		if (UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>())
		{
			Subsystem->UnregisterDayCycle(this);
		}
	}

	Super::OnUnregister();
}

void UMobDayCycleComponent::BeginPlay()
{
	Super::BeginPlay();

	if (ADirectionalLight* Light = ResolveKeyLight())
	{
		// A light that is not movable cannot turn with the sun.
		if (ULightComponent* Component = Light->GetLightComponent(); Component && Component->Mobility != EComponentMobility::Movable)
		{
			UE_LOG(LogMobTime, Warning, TEXT("%s is not movable; the day cycle made it movable for play. Set it in the level."),
				*Light->GetActorNameOrLabel());
			Component->SetMobility(EComponentMobility::Movable);
		}
	}

	LastHour = FMath::FloorToInt(TimeOfDay);
	Apply();
	Phase = ComputePhase();
}

#if WITH_EDITOR
void UMobDayCycleComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UMobDayCycleComponent, KeyLight))
	{
		ResolvedKeyLight.Reset();
	}
	if (PropertyChangedEvent.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UMobDayCycleComponent, SkyLight))
	{
		ResolvedSkyLight.Reset();
		bSkyLightSearched = false;
	}
	Apply();
}
#endif

void UMobDayCycleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobDayCycleComponent::TickComponent);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const UWorld* World = GetWorld();
	if (World && (World->IsGameWorld() || bRunInEditor))
	{
		Advance(DeltaTime);
	}
	Apply();
	DriveSkyLight(DrivenLook, DeltaTime);
	ShowDebug();
}

void UMobDayCycleComponent::Advance(float DeltaTime)
{
	const double Now = Day * 24.0 + TimeOfDay;

	if (bTravelling)
	{
		TravelElapsed += DeltaTime;
		const float Alpha = Smooth01(TravelElapsed / FMath::Max(TravelSeconds, 1e-3f));
		SetAbsoluteHours(TravelFrom + (TravelTarget - TravelFrom) * Alpha);
		if (TravelElapsed >= TravelSeconds)
		{
			bTravelling = false;
			OnTravelFinished.Broadcast();
		}
		return;
	}

	const float GameSecondsPerSecond = GetEffectiveRate();
	if (GameSecondsPerSecond > 0.f)
	{
		SetAbsoluteHours(Now + DeltaTime * GameSecondsPerSecond / 3600.0);
	}
}

void UMobDayCycleComponent::SetAbsoluteHours(double Hours)
{
	Hours = FMath::Max(Hours, 0.0);
	const int32 NewDay = FMath::FloorToInt32(Hours / 24.0);
	TimeOfDay = static_cast<float>(Hours - NewDay * 24.0);

	const bool bNewDay = NewDay != Day;
	Day = NewDay;

	const int32 Hour = FMath::FloorToInt32(TimeOfDay);
	const bool bNewHour = Hour != LastHour;
	LastHour = Hour;

	// The sun moves before the phase is read, so a listener asking about the sun gets the new one.
	UpdateSun();

	if (bNewDay)
	{
		OnDayChanged.Broadcast(Day);
	}
	if (bNewHour)
	{
		OnHourChanged.Broadcast(Hour);
	}
	if (const EMobDayPhase NewPhase = ComputePhase(); NewPhase != Phase)
	{
		const EMobDayPhase OldPhase = Phase;
		Phase = NewPhase;
		OnPhaseChanged.Broadcast(NewPhase, OldPhase);
	}
}

void UMobDayCycleComponent::SetTimeOfDay(float Hours)
{
	bTravelling = false;
	SetAbsoluteHours(Day * 24.0 + FMath::Fmod(FMath::Fmod(Hours, 24.f) + 24.f, 24.f));
	Apply();
}

void UMobDayCycleComponent::TravelTo(float Hours, float Seconds, int32 ExtraDays)
{
	TravelBy(GetHoursUntil(Hours) + 24.f * FMath::Max(ExtraDays, 0), Seconds);
}

void UMobDayCycleComponent::TravelBy(float Hours, float Seconds)
{
	const double Now = Day * 24.0 + TimeOfDay;
	if (Hours <= 0.f)
	{
		OnTravelFinished.Broadcast();
		return;
	}
	if (Seconds <= 0.f)
	{
		bTravelling = false;
		SetAbsoluteHours(Now + Hours);
		Apply();
		OnTravelFinished.Broadcast();
		return;
	}

	bTravelling = true;
	TravelFrom = Now;
	TravelTarget = Now + Hours;
	TravelSeconds = Seconds;
	TravelElapsed = 0.f;
}

void UMobDayCycleComponent::CancelTravel()
{
	bTravelling = false;
}

void UMobDayCycleComponent::Freeze(FName Reason)
{
	FreezeReasons.Add(Reason);
}

void UMobDayCycleComponent::Unfreeze(FName Reason)
{
	FreezeReasons.Remove(Reason);
}

float UMobDayCycleComponent::GetDaylight() const
{
	return Smooth01((SunElevation + 6.f) / 16.f);
}

float UMobDayCycleComponent::GetDarkness() const
{
	// The moon lights a quarter as well as the sun, as the night look keys it; a new moon would be darker.
	const float Moon = 0.25f * Smooth01((MoonElevation + 2.f) / 12.f);
	return 1.f - FMath::Max(GetDaylight(), Moon);
}

bool UMobDayCycleComponent::IsTimeBetween(float From, float To) const
{
	return From <= To
		? TimeOfDay >= From && TimeOfDay < To
		: TimeOfDay >= From || TimeOfDay < To;
}

float UMobDayCycleComponent::GetHoursUntil(float Hours) const
{
	return FMath::Fmod(FMath::Fmod(Hours - TimeOfDay, 24.f) + 24.f, 24.f);
}

float UMobDayCycleComponent::GetEffectiveRate() const
{
	return IsFrozen() ? 0.f : Rate * GetHorizonRateScale();
}

float UMobDayCycleComponent::GetHorizonRateScale() const
{
	constexpr float Ease = 3.f;
	const float Inside = Smooth01((SunElevation - (HorizonWindow.X - Ease)) / Ease)
		* (1.f - Smooth01((SunElevation - HorizonWindow.Y) / Ease));
	return FMath::Lerp(1.f, IsMorning() ? SunriseRate : SunsetRate, Inside);
}

FString UMobDayCycleComponent::GetClockText() const
{
	const int32 Minutes = FMath::FloorToInt32(TimeOfDay * 60.f);
	return FString::Printf(TEXT("%02d:%02d"), (Minutes / 60) % 24, Minutes % 60);
}

bool UMobDayCycleComponent::IsMorning() const
{
	const float FromNoon = FMath::Fmod(TimeOfDay - SolarNoon + 36.f, 24.f) - 12.f;
	return FromNoon < 0.f;
}

FVector UMobDayCycleComponent::BodyDirection(float Hours, float DeclinationScale) const
{
	const float HourAngle = FMath::DegreesToRadians((Hours - SolarNoon) * 15.f);
	const float Lat = FMath::DegreesToRadians(Latitude);
	const float Dec = FMath::DegreesToRadians(Declination * DeclinationScale);

	// East, north and up, from the sun's hour angle and declination at this latitude.
	const float East = -FMath::Cos(Dec) * FMath::Sin(HourAngle);
	const float North = FMath::Sin(Dec) * FMath::Cos(Lat) - FMath::Cos(Dec) * FMath::Cos(HourAngle) * FMath::Sin(Lat);
	const float Up = FMath::Sin(Dec) * FMath::Sin(Lat) + FMath::Cos(Dec) * FMath::Cos(HourAngle) * FMath::Cos(Lat);

	const FVector NorthAxis = FRotator(0.f, NorthYaw, 0.f).Vector();
	const FVector EastAxis = FRotator(0.f, NorthYaw + 90.f, 0.f).Vector();
	return (NorthAxis * North + EastAxis * East + FVector::UpVector * Up).GetSafeNormal();
}

FMobDayLook UMobDayCycleComponent::BlendLook() const
{
	const FMobDayLook& Golden = IsMorning() ? SunriseLook : SunsetLook;
	const float E = SunElevation;
	const FVector4f K(LookElevations);

	if (E <= K.X)
	{
		return NightLook;
	}
	if (E <= K.Y)
	{
		return FMobDayLook::Lerp(NightLook, TwilightLook, Smooth01((E - K.X) / FMath::Max(K.Y - K.X, 1e-3f)));
	}
	if (E <= K.Z)
	{
		return FMobDayLook::Lerp(TwilightLook, Golden, Smooth01((E - K.Y) / FMath::Max(K.Z - K.Y, 1e-3f)));
	}
	if (E <= K.W)
	{
		return FMobDayLook::Lerp(Golden, DayLook, Smooth01((E - K.Z) / FMath::Max(K.W - K.Z, 1e-3f)));
	}
	return DayLook;
}

EMobDayPhase UMobDayCycleComponent::ComputePhase() const
{
	if (SunElevation < static_cast<float>(LookElevations.X) * 0.5f)
	{
		return EMobDayPhase::Night;
	}
	if (SunElevation < static_cast<float>(LookElevations.Z) * 2.f)
	{
		return IsMorning() ? EMobDayPhase::Dawn : EMobDayPhase::Dusk;
	}
	return EMobDayPhase::Day;
}

void UMobDayCycleComponent::UpdateSun()
{
	SunDirection = BodyDirection(TimeOfDay, 1.f);
	MoonDirection = BodyDirection(TimeOfDay + MoonOffset / 15.f, -1.f);
	SunElevation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(SunDirection.Z), -1.f, 1.f)));
	MoonElevation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(MoonDirection.Z), -1.f, 1.f)));
}

void UMobDayCycleComponent::Apply()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobDayCycleComponent::Apply);

	UpdateSun();
	CurrentLook = BlendLook();
	FMobDayLook Look = CurrentLook;
	Look.GlowIntensity *= Drama;
	Look.GlowHeight *= FMath::Sqrt(FMath::Max(Drama, 0.f));
	Look.AfterglowIntensity *= Drama;
	Look.Rays = FMath::Clamp(Look.Rays * Drama, 0.f, 1.f);
	Look.SunSwell = 1.f + (Look.SunSwell - 1.f) * Drama;
	ApplyWeather(Look);
	DrivenLook = Look;

	DriveKeyLight(Look);
	DriveSky(Look);
	DriveExposure(Look);
}

void UMobDayCycleComponent::ApplyWeather(FMobDayLook& Look) const
{
	const UMobWeatherComponent* Weather = UMobWeatherComponent::Get(this);
	if (!Weather)
	{
		return;
	}
	const FMobWeatherState State = Weather->GetState();

	// Cloud between the world and the sun: no sunset glow through it. The key is dimmed where the light is
	// driven, in its intensity, so the clouds' sunlit tops keep the full sun.
	Look.GlowIntensity *= State.Sun;
	Look.AfterglowIntensity *= State.Sun;
	Look.Rays *= State.Sun * State.Sun;
	Look.SpaceVisibility *= State.Sun;

	// Toward the grey of the same brightness, a little blue, as an overcast sky is.
	const auto Grey = [&State](FLinearColor& Colour)
	{
		const float Luma = Colour.GetLuminance();
		Colour = FMath::Lerp(Colour, FLinearColor(Luma * 0.92f, Luma * 0.96f, Luma * 1.06f), State.SkyGrey);
	};
	Grey(Look.Zenith);
	Grey(Look.Horizon);
	Grey(Look.Ambient);
	Grey(Look.KeyColor);
	// What the sun no longer gives, the sky light partly makes up: overcast light is soft, not dark.
	Look.SkyLightIntensity *= FMath::Lerp(1.f, 1.35f, State.SkyGrey);

	Look.HazeDensity *= State.Haze;
	Look.HazeAlbedo *= State.HazeTint;
	Look.ExposureBias += State.Exposure;

	// Lightning lights the whole sky and everything under it, white-violet, for a moment.
	if (const float Flash = Weather->GetFlash(); Flash > 0.f)
	{
		const FLinearColor Bolt(0.75f, 0.8f, 1.f);
		Look.Zenith += Bolt * Flash * 0.6f;
		Look.Horizon += Bolt * Flash * 0.8f;
		Look.Ambient += Bolt * Flash * 0.5f;
		Look.SkyLightIntensity += Flash * 1.5f;
	}
}

ADirectionalLight* UMobDayCycleComponent::ResolveKeyLight()
{
	if (ADirectionalLight* Light = ResolvedKeyLight.Get())
	{
		return Light;
	}

	ADirectionalLight* Found = KeyLight.Get();
	if (!Found)
	{
		UWorld* World = GetWorld();
		float Best = -1.f;
		for (TActorIterator<ADirectionalLight> It(World); World && It; ++It)
		{
			const ULightComponent* Component = It->GetLightComponent();
			if (Component && Component->Intensity > Best)
			{
				Best = Component->Intensity;
				Found = *It;
			}
		}
	}
	ResolvedKeyLight = Found;
	return Found;
}

USkyLightComponent* UMobDayCycleComponent::ResolveSkyLight()
{
	if (USkyLightComponent* Found = ResolvedSkyLight.Get())
	{
		return Found;
	}
	if (bSkyLightSearched)
	{
		return nullptr;
	}
	bSkyLightSearched = true;

	if (const ASkyLight* Actor = SkyLight.Get())
	{
		ResolvedSkyLight = Actor->GetLightComponent();
		return ResolvedSkyLight.Get();
	}
	UWorld* World = GetWorld();
	for (TActorIterator<ASkyLight> It(World); World && It; ++It)
	{
		ResolvedSkyLight = It->GetLightComponent();
		break;
	}
	return ResolvedSkyLight.Get();
}

void UMobDayCycleComponent::DriveSkyLight(const FMobDayLook& Look, float DeltaTime)
{
	USkyLightComponent* Component = ResolveSkyLight();
	if (!Component)
	{
		return;
	}

	const float Intensity = SkyLightBaseIntensity * Look.SkyLightIntensity;
	if (!FMath::IsNearlyEqual(Component->Intensity, Intensity, 1e-3f))
	{
		Component->SetIntensity(Intensity);
	}

	// The sky it captures changes colour with the sun. Rate limited, because a clock running fast would
	// otherwise capture every frame.
	SinceSkyLightCapture += DeltaTime;
	if (Component->SourceType == SLS_CapturedScene && !Component->bRealTimeCapture && SinceSkyLightCapture >= 0.25f
		&& FVector::DotProduct(SunDirection, SkyLightCapturedSun) < 0.9998f)
	{
		SinceSkyLightCapture = 0.f;
		SkyLightCapturedSun = SunDirection;
		Component->RecaptureSky();
	}
}

void UMobDayCycleComponent::DriveKeyLight(const FMobDayLook& Look)
{
	ADirectionalLight* Light = ResolveKeyLight();
	ULightComponent* Component = Light ? Light->GetLightComponent() : nullptr;
	if (!Component)
	{
		return;
	}

	// The sun keys until it is well down, then the moon. The light dims to nothing at the handover so the
	// shadows jump while there is too little light to show it.
	KeyIsSun = SunElevation > MoonHandover ? 1.f : 0.f;
	const float Handover = Smooth01(FMath::Abs(SunElevation - MoonHandover) / 2.5f);
	const FVector Towards = RaiseTo(KeyIsSun > 0.5f ? SunDirection : MoonDirection, MinLightElevation);

	const FRotator Rotation = (-Towards).Rotation();
	if (!Light->GetActorRotation().Equals(Rotation, 0.01f))
	{
		Light->SetActorRotation(Rotation);
	}

	// The time of day's dimming goes into the light's colour rather than its intensity, because the fog and
	// the clouds read the key's colour alone: a moon keyed at a fifth of the sun has to light them at a fifth
	// too, not glow them white. The weather's goes into the intensity: cloud shades the ground, not itself.
	const UMobWeatherComponent* Weather = UMobWeatherComponent::Get(this);
	const float WeatherSun = Weather ? Weather->GetState().Sun : 1.f;
	const float Intensity = SunIntensity * FMath::Max(Look.KeyIntensity, 1.f) * WeatherSun * Handover;
	const FLinearColor Colour = Look.KeyColor * FMath::Clamp(Look.KeyIntensity, 0.f, 1.f);
	if (!FMath::IsNearlyEqual(Component->Intensity, Intensity, 1e-3f))
	{
		Component->SetIntensity(Intensity);
	}
	if (!Component->GetLightColor().Equals(Colour, 2e-3f))
	{
		Component->SetLightColor(Colour);
	}
}

void UMobDayCycleComponent::DriveSky(const FMobDayLook& Look)
{
	const UWorld* World = GetWorld();
	const UMobSkySubsystem* Subsystem = World ? World->GetSubsystem<UMobSkySubsystem>() : nullptr;
	UMobSkyComponent* Sky = Subsystem ? Subsystem->GetSky() : nullptr;
	if (Sky != DrivenSky.Get())
	{
		if (UMobSkyComponent* Old = DrivenSky.Get())
		{
			Old->ClearDrive();
		}
		DrivenSky = Sky;
	}
	if (!Sky)
	{
		return;
	}

	FMobSkyDrive Drive;
	Drive.Zenith = Look.Zenith;
	Drive.Horizon = Look.Horizon;
	Drive.Ground = Look.Ground;
	Drive.Glow = Look.GlowColor;
	Drive.GlowIntensity = Look.GlowIntensity;
	Drive.GlowHeight = Look.GlowHeight;
	Drive.GlowFocus = Look.GlowFocus;
	Drive.Afterglow = Look.AfterglowColor;
	Drive.AfterglowIntensity = Look.AfterglowIntensity;
	Drive.Shadow = Look.ShadowColor;
	Drive.ShadowAmount = Look.ShadowAmount;
	Drive.Rays = Look.Rays;
	Drive.SunColor = Look.SunColor;
	Drive.SunSwell = Look.SunSwell;
	Drive.SpaceVisibility = Look.SpaceVisibility;
	Drive.SunDirection = SunDirection;
	Drive.MoonDirection = MoonDirection;
	Drive.MoonRadius = MoonRadius;
	// Pale by day, as the real one is.
	Drive.MoonColor = MoonColor * FMath::Lerp(1.f, 0.25f, GetDaylight());
	Drive.MoonHalo = MoonHalo;
	Drive.Ambient = Look.Ambient;
	Drive.SkyLightIntensity = Look.SkyLightIntensity;
	Drive.HazeDensity = Look.HazeDensity;
	Drive.HazeAlbedo = Look.HazeAlbedo;
	// Gone before the sun reaches the horizon, where the sky draws it as a red disc the flare would bleach.
	Drive.FlareScale = KeyIsSun * Smooth01((SunElevation - 2.f) / 8.f);
	Sky->SetDrive(Drive);
}

void UMobDayCycleComponent::DriveExposure(const FMobDayLook& Look)
{
	if (!Exposure)
	{
		return;
	}
	FPostProcessSettings& Settings = Exposure->Settings;
	Settings.bOverride_AutoExposureBias = bDrivesExposure;
	Settings.AutoExposureBias = Look.ExposureBias;
}

void UMobDayCycleComponent::Describe(TArray<FString>& OutLines) const
{
	OutLines.Add(FString::Printf(TEXT("Day %d  %s  %s%s%s"), Day, *GetClockText(), *PhaseName(Phase),
		IsFrozen() ? TEXT("  FROZEN") : TEXT(""), bTravelling ? TEXT("  TRAVELLING") : TEXT("")));

	const float Effective = GetEffectiveRate();
	const FString PerHour = Effective > 0.f ? FString::Printf(TEXT("%.1f real min per game hour"), 60.f / Effective) : TEXT("stopped");
	OutLines.Add(FString::Printf(TEXT("Rate %.1f x horizon %.2f = %.1f game s/s (%s)  sunrise %.2f  sunset %.2f"),
		Rate, GetHorizonRateScale(), Effective, *PerHour, SunriseRate, SunsetRate));

	if (bTravelling)
	{
		OutLines.Add(FString::Printf(TEXT("Travel %.2f of %.2f s, to day %d %02d:%02d"), TravelElapsed, TravelSeconds,
			FMath::FloorToInt32(TravelTarget / 24.0), FMath::FloorToInt32(FMath::Fmod(TravelTarget, 24.0)),
			FMath::FloorToInt32(FMath::Fmod(TravelTarget * 60.0, 60.0))));
	}

	if (IsFrozen())
	{
		TArray<FString> Reasons;
		for (const FName& Reason : FreezeReasons)
		{
			Reasons.Add(Reason.ToString());
		}
		OutLines.Add(TEXT("Held by ") + FString::Join(Reasons, TEXT(", ")));
	}

	OutLines.Add(FString::Printf(TEXT("Sun %.1f deg  Moon %.1f deg  key %s  daylight %.2f  darkness %.2f  drama %.2f"),
		SunElevation, MoonElevation, KeyIsSun > 0.5f ? TEXT("sun") : TEXT("moon"), GetDaylight(), GetDarkness(), Drama));

	const FMobDayLook& L = CurrentLook;
	OutLines.Add(FString::Printf(TEXT("Key %.2f lux (%.2f %.2f %.2f)  sky light %.2f  haze %.1f  exposure %+.2f"),
		SunIntensity * L.KeyIntensity, L.KeyColor.R, L.KeyColor.G, L.KeyColor.B, L.SkyLightIntensity, L.HazeDensity, L.ExposureBias));
	OutLines.Add(FString::Printf(TEXT("Glow %.2f  afterglow %.2f  shadow %.2f  rays %.2f  swell %.2f"),
		L.GlowIntensity, L.AfterglowIntensity, L.ShadowAmount, L.Rays, L.SunSwell));

	const ADirectionalLight* Light = ResolvedKeyLight.Get();
	OutLines.Add(FString::Printf(TEXT("Driving light %s, sky %s, exposure %s"),
		Light ? *Light->GetActorNameOrLabel() : TEXT("NONE"),
		DrivenSky.IsValid() ? TEXT("yes") : TEXT("NONE"),
		Exposure && bDrivesExposure ? TEXT("yes") : TEXT("no")));
}

void UMobDayCycleComponent::ShowDebug() const
{
	if (CVarTimeDebug.GetValueOnGameThread() == 0 || !GEngine)
	{
		return;
	}

	TArray<FString> Lines;
	Describe(Lines);
	// Keys are fixed per line so each line is replaced in place rather than stacking up.
	const uint64 BaseKey = 0x4D6F6254696D6500ull;
	for (int32 Index = Lines.Num() - 1; Index >= 0; --Index)
	{
		GEngine->AddOnScreenDebugMessage(BaseKey + Index, 0.f, FColor(200, 180, 255), Lines[Index]);
	}
}

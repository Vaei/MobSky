// Copyright (c) Jared Taylor

#include "MobWeatherComponent.h"

#include "MobCloudComponent.h"
#include "MobDayCycleComponent.h"
#include "MobSkyComponent.h"
#include "MobSkySubsystem.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Sound/SoundBase.h"
#include "CollisionQueryParams.h"

DEFINE_LOG_CATEGORY_STATIC(LogMobWeather, Log, All);

// Named rather than anonymous: the module builds in unity files beside the day cycle's own helpers.
namespace MobWeatherDetail
{
	TAutoConsoleVariable<int32> CVarWeatherDebug(
		TEXT("mob.Weather.Debug"),
		0,
		TEXT("Shows the weather on screen: what it is and is turning to, the schedule, rain, wind, wetness and visibility."),
		ECVF_Cheat);

	const FName WetnessName(TEXT("Wetness"));
	const FName PuddleName(TEXT("PuddleAmount"));
	const FName RainParam(TEXT("Rain"));
	const FName WindParam(TEXT("Wind"));
	const FName IntensityParam(TEXT("Intensity"));
	const FName FallParam(TEXT("Fall"));
	const FName SheetDriftParam(TEXT("SheetDrift"));
	const FName GroundParam(TEXT("Ground"));
	const FName StreakRateParam(TEXT("StreakRate"));
	const FName SplashRateParam(TEXT("SplashRate"));
	const FName SheetRateParam(TEXT("SheetRate"));

	constexpr int32 WeatherCount = static_cast<int32>(EMobWeatherType::Count);

	float EaseWeather(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}

	const TCHAR* WeatherName(EMobWeatherType Weather)
	{
		switch (Weather)
		{
		case EMobWeatherType::Clear: return TEXT("Clear");
		case EMobWeatherType::Hazy: return TEXT("Hazy");
		case EMobWeatherType::Overcast: return TEXT("Overcast");
		case EMobWeatherType::Rain: return TEXT("Rain");
		case EMobWeatherType::Storm: return TEXT("Storm");
		default: return TEXT("?");
		}
	}

	bool ParseWeather(const FString& Text, EMobWeatherType& Out)
	{
		for (int32 Index = 0; Index < WeatherCount; ++Index)
		{
			if (Text.Equals(WeatherName(static_cast<EMobWeatherType>(Index)), ESearchCase::IgnoreCase))
			{
				Out = static_cast<EMobWeatherType>(Index);
				return true;
			}
		}
		if (Text.IsNumeric())
		{
			Out = static_cast<EMobWeatherType>(FMath::Clamp(FCString::Atoi(*Text), 0, WeatherCount - 1));
			return true;
		}
		return false;
	}

	/** Which kinds may follow which: weather builds and clears in steps rather than jumping. */
	bool MayFollow(EMobWeatherType From, EMobWeatherType To)
	{
		if (From == To)
		{
			return false;
		}
		switch (From)
		{
		case EMobWeatherType::Clear: return To == EMobWeatherType::Hazy || To == EMobWeatherType::Overcast;
		case EMobWeatherType::Hazy: return To == EMobWeatherType::Clear || To == EMobWeatherType::Overcast;
		case EMobWeatherType::Overcast: return To == EMobWeatherType::Clear || To == EMobWeatherType::Hazy || To == EMobWeatherType::Rain;
		case EMobWeatherType::Rain: return To == EMobWeatherType::Overcast || To == EMobWeatherType::Storm;
		case EMobWeatherType::Storm: return To == EMobWeatherType::Rain;
		default: return false;
		}
	}

	UMobWeatherComponent* FindWeather(UWorld* World)
	{
		UMobWeatherComponent* Weather = UMobWeatherComponent::Get(World);
		if (!Weather)
		{
			UE_LOG(LogMobWeather, Warning, TEXT("No weather in this world. Place one from Sky -> Place -> Weather."));
		}
		return Weather;
	}

	void PrintStatus(const UMobWeatherComponent& Weather)
	{
		TArray<FString> Lines;
		Weather.Describe(Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogMobWeather, Display, TEXT("%s"), *Line);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdStatus(
		TEXT("mob.Weather"),
		TEXT("Prints the weather's state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const UMobWeatherComponent* Weather = FindWeather(World))
			{
				PrintStatus(*Weather);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSet(
		TEXT("mob.Weather.Set"),
		TEXT("mob.Weather.Set <Clear|Hazy|Overcast|Rain|Storm> [seconds=10]: turns to a weather. 0 seconds cuts to it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			EMobWeatherType Weather;
			UMobWeatherComponent* Component = FindWeather(World);
			if (!Component || Args.Num() == 0 || !ParseWeather(Args[0], Weather))
			{
				UE_LOG(LogMobWeather, Warning, TEXT("mob.Weather.Set Clear|Hazy|Overcast|Rain|Storm [seconds]"));
				return;
			}
			Component->SetWeather(Weather, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 10.f);
			PrintStatus(*Component);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdAuto(
		TEXT("mob.Weather.Auto"),
		TEXT("mob.Weather.Auto [1|0]: lets the scheduler pick the weather, or holds the current one."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UMobWeatherComponent* Weather = FindWeather(World))
			{
				Weather->bAutoSchedule = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Weather->bAutoSchedule;
				UE_LOG(LogMobWeather, Display, TEXT("Scheduler %s"), Weather->bAutoSchedule ? TEXT("on") : TEXT("off"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdNext(
		TEXT("mob.Weather.Next"),
		TEXT("Moves on to the scheduler's next pick now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UMobWeatherComponent* Weather = FindWeather(World))
			{
				Weather->Advance();
				PrintStatus(*Weather);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdStrike(
		TEXT("mob.Weather.Strike"),
		TEXT("A lightning strike now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UMobWeatherComponent* Weather = FindWeather(World))
			{
				Weather->Strike();
			}
		}));
}

using namespace MobWeatherDetail;

FMobWeatherState FMobWeatherState::Lerp(const FMobWeatherState& A, const FMobWeatherState& B, float Alpha)
{
	FMobWeatherState Out;
	Out.CloudCoverage = FMath::Lerp(A.CloudCoverage, B.CloudCoverage, Alpha);
	Out.CloudDensity = FMath::Lerp(A.CloudDensity, B.CloudDensity, Alpha);
	Out.CloudTowers = FMath::Lerp(A.CloudTowers, B.CloudTowers, Alpha);
	Out.CloudGloom = FMath::Lerp(A.CloudGloom, B.CloudGloom, Alpha);
	Out.WindSpeed = FMath::Lerp(A.WindSpeed, B.WindSpeed, Alpha);
	Out.Gusts = FMath::Lerp(A.Gusts, B.Gusts, Alpha);
	Out.Rain = FMath::Lerp(A.Rain, B.Rain, Alpha);
	Out.Lightning = FMath::Lerp(A.Lightning, B.Lightning, Alpha);
	Out.Haze = FMath::Lerp(A.Haze, B.Haze, Alpha);
	Out.HazeTint = A.HazeTint + (B.HazeTint - A.HazeTint) * Alpha;
	Out.Sun = FMath::Lerp(A.Sun, B.Sun, Alpha);
	Out.SkyGrey = FMath::Lerp(A.SkyGrey, B.SkyGrey, Alpha);
	Out.Exposure = FMath::Lerp(A.Exposure, B.Exposure, Alpha);
	return Out;
}

UMobWeatherComponent::UMobWeatherComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Before the day cycle, which reads the state this writes.
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bTickInEditor = true;

	Presets.SetNum(WeatherCount);
	Odds.SetNum(WeatherCount);

	FMobWeatherState& Clear = Presets[static_cast<int32>(EMobWeatherType::Clear)];
	Clear.CloudCoverage = -0.15f;
	Clear.CloudTowers = -0.1f;
	Clear.WindSpeed = 3.f;
	Clear.Haze = 1.f;

	// The heatwave: little cloud, a washed-out white sky, distance gone pale and warm.
	FMobWeatherState& Hazy = Presets[static_cast<int32>(EMobWeatherType::Hazy)];
	Hazy.CloudCoverage = -0.25f;
	Hazy.CloudTowers = 0.1f;
	Hazy.WindSpeed = 1.5f;
	Hazy.Gusts = 0.1f;
	Hazy.Haze = 3.f;
	Hazy.HazeTint = FLinearColor(1.f, 0.95f, 0.86f);
	Hazy.Sun = 0.9f;
	Hazy.SkyGrey = 0.25f;

	// Heavy cumulus with towers and dark undersides, broken by gaps of blue.
	FMobWeatherState& Overcast = Presets[static_cast<int32>(EMobWeatherType::Overcast)];
	Overcast.CloudCoverage = 0.22f;
	Overcast.CloudDensity = 1.3f;
	Overcast.CloudTowers = 0.35f;
	Overcast.CloudGloom = 0.35f;
	Overcast.WindSpeed = 5.f;
	Overcast.Gusts = 0.3f;
	Overcast.Haze = 1.6f;
	Overcast.HazeTint = FLinearColor(0.92f, 0.95f, 1.f);
	Overcast.Sun = 0.6f;
	Overcast.SkyGrey = 0.3f;

	FMobWeatherState& Rainy = Presets[static_cast<int32>(EMobWeatherType::Rain)];
	Rainy.CloudCoverage = 0.45f;
	Rainy.CloudDensity = 1.6f;
	Rainy.CloudTowers = -0.1f;
	Rainy.CloudGloom = 0.7f;
	Rainy.WindSpeed = 8.f;
	Rainy.Gusts = 0.4f;
	Rainy.Rain = 0.55f;
	Rainy.Lightning = 0.2f;
	Rainy.Haze = 3.5f;
	Rainy.HazeTint = FLinearColor(0.85f, 0.9f, 1.f);
	Rainy.Sun = 0.25f;
	Rainy.SkyGrey = 0.65f;
	Rainy.Exposure = 0.3f;

	// Typhoon grade.
	FMobWeatherState& Storm = Presets[static_cast<int32>(EMobWeatherType::Storm)];
	Storm.CloudCoverage = 0.6f;
	Storm.CloudDensity = 2.f;
	Storm.CloudTowers = 0.4f;
	Storm.CloudGloom = 1.f;
	Storm.WindSpeed = 28.f;
	Storm.Gusts = 0.8f;
	Storm.Rain = 1.f;
	Storm.Lightning = 4.f;
	Storm.Haze = 6.f;
	Storm.HazeTint = FLinearColor(0.75f, 0.82f, 0.95f);
	Storm.Sun = 0.1f;
	Storm.SkyGrey = 0.8f;
	Storm.Exposure = 0.5f;

	// August 1994 is a heatwave: hazy and clear most of the time, rain now and then, a typhoon rarely.
	Odds[static_cast<int32>(EMobWeatherType::Clear)] = { 3.f, FVector2D(4.f, 10.f) };
	Odds[static_cast<int32>(EMobWeatherType::Hazy)] = { 4.f, FVector2D(4.f, 12.f) };
	Odds[static_cast<int32>(EMobWeatherType::Overcast)] = { 2.f, FVector2D(2.f, 6.f) };
	Odds[static_cast<int32>(EMobWeatherType::Rain)] = { 1.5f, FVector2D(1.f, 4.f) };
	Odds[static_cast<int32>(EMobWeatherType::Storm)] = { 0.35f, FVector2D(2.f, 5.f) };

	WetnessCollections.Add(TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/MobMaterials/MPC_MobWeather.MPC_MobWeather"))));
	RainSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/MobSky/Weather/NS_MobRain.NS_MobRain")));
}

UMobWeatherComponent* UMobWeatherComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UMobSkySubsystem* Subsystem = World ? World->GetSubsystem<UMobSkySubsystem>() : nullptr;
	return Subsystem ? Subsystem->GetWeather() : nullptr;
}

void UMobWeatherComponent::OnRegister()
{
	Super::OnRegister();

	if (UWorld* World = GetWorld())
	{
		if (UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>())
		{
			Subsystem->RegisterWeather(this);
		}
	}

	Source = Target = StartWeather;
	Blend = 1.f;
	Current = Presets.IsValidIndex(static_cast<int32>(Target)) ? Presets[static_cast<int32>(Target)] : FMobWeatherState();
	From = Current;
	DriveClouds();
}

void UMobWeatherComponent::OnUnregister()
{
	if (UWorld* World = GetWorld())
	{
		if (UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>())
		{
			for (const TWeakObjectPtr<UMobCloudComponent>& Cloud : Subsystem->GetClouds())
			{
				if (UMobCloudComponent* Layer = Cloud.Get())
				{
					Layer->ClearWeather();
				}
			}
			Subsystem->UnregisterWeather(this);
		}
	}

	Super::OnUnregister();
}

void UMobWeatherComponent::BeginPlay()
{
	Super::BeginPlay();

	Wetness = Puddles = Current.Rain > 0.f ? 1.f : 0.f;
	ScheduleNext(Target);
}

void UMobWeatherComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UActorComponent* Component : { static_cast<UActorComponent*>(Rain), static_cast<UActorComponent*>(RainAudio),
		static_cast<UActorComponent*>(WindAudio) })
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	Rain = nullptr;
	RainAudio = nullptr;
	WindAudio = nullptr;

	Super::EndPlay(EndPlayReason);
}

#if WITH_EDITOR
void UMobWeatherComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	// The editor previews StartWeather, and any change to a preset shows at once.
	const UWorld* World = GetWorld();
	if (World && !World->IsGameWorld())
	{
		Source = Target = StartWeather;
		Blend = 1.f;
	}
	if (Presets.IsValidIndex(static_cast<int32>(Target)))
	{
		Current = Blend >= 1.f ? Presets[static_cast<int32>(Target)] : Current;
	}
	DriveClouds();
}
#endif

double UMobWeatherComponent::GetClockHours() const
{
	if (const UMobDayCycleComponent* Cycle = UMobDayCycleComponent::Get(this))
	{
		return Cycle->GetDay() * 24.0 + Cycle->GetTimeOfDay();
	}
	const UWorld* World = GetWorld();
	// Without a day cycle, a day passes in 48 real minutes.
	return World ? World->GetTimeSeconds() * 30.0 / 3600.0 : 0.0;
}

float UMobWeatherComponent::GetHoursPerSecond() const
{
	if (const UMobDayCycleComponent* Cycle = UMobDayCycleComponent::Get(this))
	{
		return Cycle->GetEffectiveRate() / 3600.f;
	}
	return 30.f / 3600.f;
}

void UMobWeatherComponent::SetWeather(EMobWeatherType NewWeather, float Seconds)
{
	if (!Presets.IsValidIndex(static_cast<int32>(NewWeather)))
	{
		return;
	}

	const EMobWeatherType Old = Target;
	From = Current;
	Source = Old;
	Target = NewWeather;
	BlendSeconds = FMath::Max(Seconds, 0.f);
	Blend = BlendSeconds > 0.f ? 0.f : 1.f;
	if (Blend >= 1.f)
	{
		Current = Presets[static_cast<int32>(Target)];
	}
	ScheduleNext(Target);

	if (Old != NewWeather)
	{
		OnWeatherChanged.Broadcast(NewWeather, Old);
	}
}

void UMobWeatherComponent::Freeze(FName Reason)
{
	FreezeReasons.Add(Reason);
}

void UMobWeatherComponent::Unfreeze(FName Reason)
{
	FreezeReasons.Remove(Reason);
}

void UMobWeatherComponent::Advance()
{
	const float HoursPerSecond = GetHoursPerSecond();
	const float Seconds = HoursPerSecond > 0.f ? TransitionHours / HoursPerSecond : 10.f;
	SetWeather(PickNext(), FMath::Clamp(Seconds, 1.f, 600.f));
}

EMobWeatherType UMobWeatherComponent::PickNext() const
{
	float Total = 0.f;
	for (int32 Index = 0; Index < WeatherCount; ++Index)
	{
		if (MayFollow(Target, static_cast<EMobWeatherType>(Index)) && Odds.IsValidIndex(Index))
		{
			Total += FMath::Max(Odds[Index].Weight, 0.f);
		}
	}
	if (Total <= 0.f)
	{
		return Target;
	}

	float Roll = FMath::FRand() * Total;
	for (int32 Index = 0; Index < WeatherCount; ++Index)
	{
		if (MayFollow(Target, static_cast<EMobWeatherType>(Index)) && Odds.IsValidIndex(Index))
		{
			Roll -= FMath::Max(Odds[Index].Weight, 0.f);
			if (Roll <= 0.f)
			{
				return static_cast<EMobWeatherType>(Index);
			}
		}
	}
	return Target;
}

void UMobWeatherComponent::ScheduleNext(EMobWeatherType After)
{
	const int32 Index = static_cast<int32>(After);
	const FVector2D Hours = Odds.IsValidIndex(Index) ? Odds[Index].Hours : FVector2D(2.f, 6.f);
	NextChangeHours = GetClockHours() + FMath::FRandRange(Hours.X, FMath::Max(Hours.X, Hours.Y));
}

void UMobWeatherComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobWeatherComponent::TickComponent);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const UWorld* World = GetWorld();
	const bool bGame = World && World->IsGameWorld();

	if (Blend < 1.f)
	{
		Blend = FMath::Min(Blend + DeltaTime / FMath::Max(BlendSeconds, 1e-3f), 1.f);
	}
	if (Presets.IsValidIndex(static_cast<int32>(Target)))
	{
		Current = FMobWeatherState::Lerp(From, Presets[static_cast<int32>(Target)], EaseWeather(Blend));
	}

	if (bGame && bAutoSchedule && FreezeReasons.IsEmpty() && Blend >= 1.f && GetClockHours() >= NextChangeHours)
	{
		Advance();
	}

	// Gusts: two incommensurate swells, so they never settle into a beat.
	GustPhase += DeltaTime;
	const float Swell = 0.5f + 0.3f * FMath::Sin(GustPhase * 0.37f) + 0.2f * FMath::Sin(GustPhase * 1.13f + 1.7f);
	Gust = Current.Gusts * FMath::Clamp(Swell, 0.f, 1.f);

	if (bGame)
	{
		TickLightning(DeltaTime);
	}
	DriveClouds();
	DriveWetness(DeltaTime);

	FVector View;
	if (bGame && GetViewLocation(View))
	{
		DriveRain(View);
		DriveAudio();
	}
	ShowDebug();
}

void UMobWeatherComponent::TickLightning(float DeltaTime)
{
	// Strikes arrive at random, Lightning a minute on average.
	if (Current.Lightning > 0.f && FMath::FRand() < Current.Lightning / 60.f * DeltaTime)
	{
		Strike();
	}

	if (FlashAge >= 0.f)
	{
		FlashAge += DeltaTime;
		// A bright first stroke, a flicker, and a second return stroke that fades slower.
		const float First = 3.f * FMath::Exp(-FlashAge * 14.f);
		const float Second = FlashAge > 0.16f ? 2.2f * FMath::Exp(-(FlashAge - 0.16f) * 7.f) : 0.f;
		Flash = First + Second;
		if (FlashAge > 1.2f)
		{
			FlashAge = -1.f;
			Flash = 0.f;
		}
	}

	for (int32 Index = Thunder.Num() - 1; Index >= 0; --Index)
	{
		FPendingThunder& Pending = Thunder[Index];
		Pending.Delay -= DeltaTime;
		if (Pending.Delay > 0.f)
		{
			continue;
		}
		if (USoundBase* Sound = ThunderSound.LoadSynchronous())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, Pending.Location, Pending.Loudness);
		}
		Thunder.RemoveAtSwap(Index);
	}
}

void UMobWeatherComponent::Strike()
{
	FVector View;
	if (!GetViewLocation(View))
	{
		return;
	}

	const float Distance = FMath::FRandRange(StrikeRange.X, FMath::Max(StrikeRange.X, StrikeRange.Y));
	const FVector Bearing = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
	const FVector Location(View.X + Bearing.X * Distance, View.Y + Bearing.Y * Distance, 0.f);

	// Sound travels 343 m a second; a near strike flashes brighter.
	const float Delay = Distance / 34300.f;
	const float Near = 1.f - FMath::Clamp((Distance - StrikeRange.X) / FMath::Max(StrikeRange.Y - StrikeRange.X, 1.f), 0.f, 1.f);
	FlashAge = 0.f;
	Flash = 3.f;
	Thunder.Add({ Delay, Location, FMath::Lerp(0.4f, 1.f, Near) });

	OnLightning.Broadcast(Location, Distance, Delay);
}

void UMobWeatherComponent::DriveClouds()
{
	const UWorld* World = GetWorld();
	const UMobSkySubsystem* Subsystem = World ? World->GetSubsystem<UMobSkySubsystem>() : nullptr;
	if (!Subsystem)
	{
		return;
	}

	FMobCloudWeather Overlay;
	Overlay.CoverageOffset = Current.CloudCoverage;
	Overlay.DensityScale = Current.CloudDensity;
	Overlay.VarietyOffset = Current.CloudTowers;
	Overlay.Gloom = Current.CloudGloom;
	Overlay.WindScale = Current.WindSpeed * (1.f + Gust * 0.3f) / FMath::Max(CloudWindReference, 0.1f);

	for (const TWeakObjectPtr<UMobCloudComponent>& Cloud : Subsystem->GetClouds())
	{
		if (UMobCloudComponent* Layer = Cloud.Get())
		{
			Layer->SetWeather(Overlay);
		}
	}
}

void UMobWeatherComponent::DriveRain(const FVector& View)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobWeatherComponent::DriveRain);

	if (!Rain && Current.Rain > 0.01f)
	{
		if (UNiagaraSystem* System = RainSystem.LoadSynchronous())
		{
			Rain = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, View, FRotator::ZeroRotator,
				FVector::OneVector, false, true, ENCPoolMethod::None, true);
		}
	}
	if (!Rain)
	{
		return;
	}

	// The splashes land on whatever is under the camera, within reach; a street, a roof, a car's bonnet.
	FVector Ground = View - FVector(0.f, 0.f, 170.f);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MobRainGround), false);
	if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController(); Controller && Controller->GetPawn())
	{
		Query.AddIgnoredActor(Controller->GetPawn());
	}
	if (GetWorld()->LineTraceSingleByChannel(Hit, View, View - FVector(0.f, 0.f, 5000.f), ECC_Visibility, Query))
	{
		Ground = Hit.ImpactPoint;
	}

	const float Amount = Current.Rain;
	const FVector Wind = GetWindVelocity();
	Rain->SetWorldLocation(View);
	Rain->SetVariableFloat(RainParam, Amount);
	Rain->SetVariableVec3(WindParam, Wind);
	Rain->SetVariableVec3(FallParam, Wind + FVector(0.f, 0.f, -1300.f));
	Rain->SetVariableVec3(SheetDriftParam, Wind * 1.2f + FVector(0.f, 0.f, -300.f));
	Rain->SetVariableVec3(GroundParam, FVector(0.f, 0.f, Ground.Z - View.Z));
	Rain->SetVariableFloat(StreakRateParam, Amount * 2400.f);
	Rain->SetVariableFloat(SplashRateParam, Amount * 900.f);
	// Sheets only come with heavy rain, and come quickly as it gets heavier.
	Rain->SetVariableFloat(SheetRateParam, Amount * Amount * 25.f);

	if (Amount <= 0.01f && Rain->IsActive())
	{
		Rain->Deactivate();
	}
	else if (Amount > 0.01f && !Rain->IsActive())
	{
		Rain->Activate(true);
	}
}

void UMobWeatherComponent::DriveWetness(float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (World->IsGameWorld())
	{
		// Wet fast and dry slowly, in game hours, so a time skip dries the streets with it. Never slower than
		// the default 48 minute day: rain falling on screen wets the street even while story holds the clock.
		const float Hours = DeltaTime * FMath::Max(GetHoursPerSecond(), 30.f / 3600.f);
		const float Soaked = FMath::Clamp(Current.Rain * 1.5f, 0.f, 1.f);
		Wetness = Soaked > Wetness
			? FMath::Min(Soaked, Wetness + WetAndDryRate.X * FMath::Max(Current.Rain, 0.1f) * Hours)
			: FMath::Max(Soaked, Wetness - WetAndDryRate.Y * Hours);
		// Puddles gather after the ground is soaked and last longer.
		const float PuddleTarget = FMath::Clamp((Wetness - 0.5f) * 2.f, 0.f, 1.f);
		Puddles = FMath::FInterpConstantTo(Puddles, PuddleTarget, Hours, PuddleTarget > Puddles ? 1.5f : 0.4f);
	}
	else
	{
		// The editor shows the weather's settled state.
		Wetness = FMath::Clamp(Current.Rain * 1.5f, 0.f, 1.f);
		Puddles = FMath::Clamp((Wetness - 0.5f) * 2.f, 0.f, 1.f);
	}

	for (const TSoftObjectPtr<UMaterialParameterCollection>& Soft : WetnessCollections)
	{
		if (UMaterialParameterCollection* Collection = Soft.LoadSynchronous())
		{
			UKismetMaterialLibrary::SetScalarParameterValue(this, Collection, WetnessName, Wetness);
			UKismetMaterialLibrary::SetScalarParameterValue(this, Collection, PuddleName, Puddles);
		}
	}
}

void UMobWeatherComponent::DriveAudio()
{
	auto Loop = [this](TObjectPtr<UAudioComponent>& Audio, const TSoftObjectPtr<USoundBase>& Sound, float Intensity)
	{
		if (!Audio && Intensity > 0.01f)
		{
			if (USoundBase* Asset = Sound.LoadSynchronous())
			{
				Audio = UGameplayStatics::SpawnSound2D(this, Asset, 1.f, 1.f, 0.f, nullptr, true, false);
			}
		}
		if (Audio)
		{
			Audio->SetFloatParameter(IntensityParam, Intensity);
			Audio->SetVolumeMultiplier(FMath::Max(Intensity, 0.001f));
		}
	};
	Loop(RainAudio, RainSound, Current.Rain);
	Loop(WindAudio, WindSound, FMath::Clamp(GetWindVelocity().Size() / 3000.f, 0.f, 1.f));
}

bool UMobWeatherComponent::GetViewLocation(FVector& Out) const
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return false;
	}
	Out = Controller->PlayerCameraManager->GetCameraLocation();
	return true;
}

float UMobWeatherComponent::GetVisibility() const
{
	// The haze the look asks for, as the day cycle drives it, times the weather's.
	float Base = 4.f;
	if (const UMobDayCycleComponent* Cycle = UMobDayCycleComponent::Get(this))
	{
		Base = Cycle->GetCurrentLook().HazeDensity;
	}
	else if (const UWorld* World = GetWorld())
	{
		if (const UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>(); Subsystem && Subsystem->GetSky())
		{
			Base = Subsystem->GetSky()->HazeDensity;
		}
	}

	// MobSky's haze density 1 sees about 100 km, 4 about 35 and 20 about 8: a power law through them.
	const float Haze = FMath::Max(Base * Current.Haze, 0.05f);
	const float Kilometres = 100.f / FMath::Pow(Haze, 0.757f) / (1.f + 8.f * Current.Rain * Current.Rain);
	return Kilometres * 100000.f;
}

FVector UMobWeatherComponent::GetWindVelocity() const
{
	// From WindYaw, so towards the opposite way.
	const FVector Towards = -FRotator(0.f, WindYaw, 0.f).Vector();
	return Towards * Current.WindSpeed * 100.f * (1.f + Gust);
}

void UMobWeatherComponent::Describe(TArray<FString>& OutLines) const
{
	OutLines.Add(FString::Printf(TEXT("Weather %s%s%s"), WeatherName(Target),
		Blend < 1.f ? *FString::Printf(TEXT(" (from %s, %.0f%%)"), WeatherName(Source), Blend * 100.f) : TEXT(""),
		FreezeReasons.Num() > 0 ? TEXT("  HELD") : TEXT("")));
	OutLines.Add(FString::Printf(TEXT("Scheduler %s, next change in %.1f game hours"),
		bAutoSchedule ? TEXT("on") : TEXT("off"), static_cast<float>(NextChangeHours - GetClockHours())));
	OutLines.Add(FString::Printf(TEXT("Rain %.2f  wet %.2f  puddles %.2f  lightning %.1f/min  flash %.2f"),
		Current.Rain, Wetness, Puddles, Current.Lightning, Flash));
	OutLines.Add(FString::Printf(TEXT("Wind %.1f m/s gust %.2f  visibility %.1f km  haze x%.1f"),
		GetWindVelocity().Size() / 100.f, Gust, GetVisibility() / 100000.f, Current.Haze));
	OutLines.Add(FString::Printf(TEXT("Clouds coverage %+.2f density x%.2f towers %+.2f gloom %.2f  sun %.2f grey %.2f"),
		Current.CloudCoverage, Current.CloudDensity, Current.CloudTowers, Current.CloudGloom, Current.Sun, Current.SkyGrey));
}

void UMobWeatherComponent::ShowDebug() const
{
	if (CVarWeatherDebug.GetValueOnGameThread() == 0 || !GEngine)
	{
		return;
	}

	TArray<FString> Lines;
	Describe(Lines);
	const uint64 BaseKey = 0x4D6F625765617400ull;
	for (int32 Index = Lines.Num() - 1; Index >= 0; --Index)
	{
		GEngine->AddOnScreenDebugMessage(BaseKey + Index, 0.f, FColor(150, 210, 255), Lines[Index]);
	}
}

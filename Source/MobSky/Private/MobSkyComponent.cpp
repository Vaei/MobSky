// Copyright (c) Jared Taylor

#include "MobSkyComponent.h"

#include "MobCloudTypes.h"
#include "MobSkySettings.h"
#include "MobSkySubsystem.h"
#include "Components/SceneCaptureComponentCube.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/TextureRenderTargetCube.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/UObjectIterator.h"

namespace
{
	// Air thins roughly exponentially with height, so most of it is gone well before the top.
	constexpr float AirFalloff = 4.f;

	TAutoConsoleVariable<int32> CVarBake(
		TEXT("mob.Sky.Bake"),
		1,
		TEXT("Bakes space into a cube at BeginPlay. 0 marches it live every frame, which is the A and B of what the bake saves."),
		ECVF_Cheat);
}

UMobSkyComponent::UMobSkyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	Mobility = EComponentMobility::Movable;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionProfileName(TEXT("NoCollision"));
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	bCastStaticShadow = false;
	bAffectDistanceFieldLighting = false;
	bAffectDynamicIndirectLighting = false;
	bUseAsOccluder = false;
	bReceivesDecals = false;
	bVisibleInRayTracing = false;
	bNeverDistanceCull = true;

	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);

	// Behind every other translucent thing, clouds included.
	TranslucencySortPriority = -1000;

	Nebulae.Add(FMobSkyNebula());

	FMobSkyNebula Second;
	Second.Yaw = 140.f;
	Second.Pitch = -15.f;
	Second.Radius = 8.f;
	Second.ColorA = FLinearColor(0.2f, 0.9f, 0.6f);
	Second.ColorB = FLinearColor(0.9f, 0.6f, 0.2f);
	Second.Brightness = 1.f;
	Second.Seed = 17.f;
	Nebulae.Add(Second);
}

void UMobSkyComponent::OnRegister()
{
	Super::OnRegister();
	RefreshSky();

	if (UWorld* World = GetWorld())
	{
		if (UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>())
		{
			Subsystem->RegisterSky(this);
		}
	}
}

void UMobSkyComponent::OnUnregister()
{
	if (UWorld* World = GetWorld())
	{
		if (UMobSkySubsystem* Subsystem = World->GetSubsystem<UMobSkySubsystem>())
		{
			Subsystem->UnregisterSky(this);
		}
	}

	Super::OnUnregister();
}

void UMobSkyComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bBakeSpace && CVarBake.GetValueOnGameThread() != 0)
	{
		BakeSpace();
	}
	SetupEnvironment();
}

void UMobSkyComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Capture)
	{
		Capture->DestroyComponent();
		Capture = nullptr;
	}
	if (SpaceDome)
	{
		SpaceDome->DestroyComponent();
		SpaceDome = nullptr;
	}
	if (SkyLight)
	{
		SkyLight->DestroyComponent();
		SkyLight = nullptr;
	}
	if (PanoramaCapture)
	{
		PanoramaCapture->DestroyComponent();
		PanoramaCapture = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

#if WITH_EDITOR
void UMobSkyComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshSky();
}
#endif

UMaterialInstanceDynamic* UMobSkyComponent::MakeInstance(UMaterialInterface* Parent)
{
	return Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
}

void UMobSkyComponent::RefreshSky()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobSkyComponent::RefreshSky);

	if (UStaticMesh* Mesh = UMobSkySettings::GetProxyMesh(); Mesh && Mesh != GetStaticMesh())
	{
		SetStaticMesh(Mesh);
	}
	SetWorldScale3D(FVector(DomeRadius));

	// Keeps the baked instance once a bake has made one; everything else starts on the live march.
	if (!Instance)
	{
		Instance = MakeInstance(GetDefault<UMobSkySettings>()->SkyMaterial.LoadSynchronous());
	}

	if (Instance && GetMaterial(0) != Instance)
	{
		SetMaterial(0, Instance);
	}

	LastState = FLinearColor(-1.f, -1.f, -1.f, -1.f);
	ApplyParameters(Instance);
	ApplyDrive(Instance);

	if (SpaceInstance)
	{
		ApplyParameters(SpaceInstance);
		BakeRetakes = Capture ? 8 : 0;
		BakeClock = 0.f;
	}
}

void UMobSkyComponent::BakeSpace()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobSkyComponent::BakeSpace);

	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	const UMobSkySettings* Settings = GetDefault<UMobSkySettings>();
	UMaterialInterface* SpaceParent = Settings->SpaceMaterial.LoadSynchronous();
	UMaterialInterface* BakedParent = Settings->SkyBakedMaterial.LoadSynchronous();
	if (!World || !World->IsGameWorld() || !Owner || !SpaceParent || !BakedParent)
	{
		return;
	}

	if (!SpaceTarget)
	{
		SpaceTarget = NewObject<UTextureRenderTargetCube>(this);
		SpaceTarget->Init(BakeResolution, PF_FloatRGBA);
		SpaceTarget->UpdateResource();
	}

	if (!SpaceDome)
	{
		SpaceInstance = MakeInstance(SpaceParent);

		// Seen only by the capture, so it never draws in the game view.
		SpaceDome = NewObject<UStaticMeshComponent>(Owner, TEXT("MobSkySpaceDome"), RF_Transient);
		SpaceDome->SetStaticMesh(GetStaticMesh());
		SpaceDome->SetMaterial(0, SpaceInstance);
		SpaceDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SpaceDome->CastShadow = false;
		SpaceDome->bVisibleInSceneCaptureOnly = true;
		SpaceDome->bVisibleInReflectionCaptures = false;
		SpaceDome->bNeverDistanceCull = true;
		SpaceDome->SetUsingAbsoluteLocation(true);
		SpaceDome->SetUsingAbsoluteRotation(true);
		SpaceDome->SetUsingAbsoluteScale(true);
		SpaceDome->SetWorldLocationAndRotation(GetComponentLocation(), FQuat::Identity);
		SpaceDome->SetWorldScale3D(FVector(DomeRadius));
		SpaceDome->RegisterComponent();
	}
	ApplyParameters(SpaceInstance);

	if (!Capture)
	{
		Capture = NewObject<USceneCaptureComponentCube>(Owner, TEXT("MobSkySpaceCapture"), RF_Transient);
		Capture->TextureTarget = SpaceTarget;
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Capture->ShowOnlyComponents.Add(SpaceDome);
		Capture->CaptureSource = SCS_SceneColorHDR;
		Capture->ShowFlags.SetFog(false);
		Capture->ShowFlags.SetAtmosphere(false);
		Capture->SetUsingAbsoluteLocation(true);
		Capture->SetWorldLocation(GetComponentLocation());
		Capture->RegisterComponent();
	}
	BakeRetakes = 8;
	BakeClock = 0.f;

	Instance = MakeInstance(BakedParent);
	if (Instance)
	{
		Instance->SetTextureParameterValue(MobSkyParams::SpaceCube, SpaceTarget);
		SetMaterial(0, Instance);
		LastState = FLinearColor(-1.f, -1.f, -1.f, -1.f);
		ApplyParameters(Instance);
		ApplyDrive(Instance);
	}
}

float UMobSkyComponent::GetAirAmount(float WorldZ) const
{
	const float Span = FMath::Max(VacuumZ - GroundZ, 1.f);
	const float Height = FMath::Clamp((WorldZ - GroundZ) / Span, 0.f, 1.f);
	const float Floor = FMath::Exp(-AirFalloff);
	return FMath::Clamp((FMath::Exp(-AirFalloff * Height) - Floor) / (1.f - Floor), 0.f, 1.f);
}

void UMobSkyComponent::PackHaze(float ViewZ, FLinearColor (&Out)[MobSkyParams::HazeVectorCount]) const
{
	// The scattering is authored per kilometre, and the world is in centimetres.
	constexpr float PerCentimetre = 1.e-5f;
	const float Air = bHaze ? AirDensity * AirScatteringScale * PerCentimetre : 0.f;
	const float Density = bDriven ? Drive.HazeDensity : HazeDensity;
	const float Haze = bHaze ? Density * HazeExtinctionScale * PerCentimetre : 0.f;
	const FLinearColor& Albedo = bDriven ? Drive.HazeAlbedo : HazeAlbedo;

	// Driven, the colours are final and z carries the glow's focus, which is never 0, as the sign of it.
	const FLinearColor& Top = bDriven ? Drive.Zenith : Zenith;
	const FLinearColor& Low = bDriven ? Drive.Horizon : Horizon;
	const FLinearColor& Glow = bDriven ? Drive.Glow : Sunset;
	const FLinearColor& Dark = bDriven ? Drive.Zenith : Night;

	Out[0] = FLinearColor(AirScattering.R * Air, AirScattering.G * Air, AirScattering.B * Air, AirHeight);
	Out[1] = FLinearColor(Albedo.R, Albedo.G, Albedo.B, Haze);
	Out[2] = FLinearColor(HazeHeight, HazeAnisotropy, HazeSunScatter, DomeRadius * 0.9f);
	Out[3] = FLinearColor(GroundZ, PlanetRadius, bDriven ? FMath::Max(Drive.GlowFocus, 0.1f) : 0.f, bDriven ? Drive.GlowIntensity : 0.f);
	Out[4] = FLinearColor(Top.R, Top.G, Top.B, HorizonExponent);
	Out[5] = FLinearColor(Low.R, Low.G, Low.B, HaloExponent);
	Out[6] = FLinearColor(Glow.R, Glow.G, Glow.B, HaloIntensity);
	Out[7] = FLinearColor(Dark.R, Dark.G, Dark.B, GetAirAmount(ViewZ));
}

void UMobSkyComponent::SetDrive(const FMobSkyDrive& InDrive)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobSkyComponent::SetDrive);

	Drive = InDrive;
	bDriven = true;
	ApplyDrive(Instance);
}

void UMobSkyComponent::ClearDrive()
{
	if (!bDriven)
	{
		return;
	}
	bDriven = false;
	RefreshSky();
	RecaptureEnvironment();
}

void UMobSkyComponent::ApplyDrive(UMaterialInstanceDynamic* Target) const
{
	if (!Target)
	{
		return;
	}

	using namespace MobSkyParams;

	if (!bDriven)
	{
		Target->SetVectorParameterValue(DaySun, FLinearColor(0.f, 0.f, 1.f, 0.f));
		return;
	}

	const FVector& Sun = Drive.SunDirection;
	const FVector& Moon = Drive.MoonDirection;
	Target->SetVectorParameterValue(SkyZenith, Drive.Zenith);
	Target->SetVectorParameterValue(SkyHorizon, Drive.Horizon);
	Target->SetVectorParameterValue(SkySunset, Drive.Glow);
	Target->SetVectorParameterValue(SkyNight, Drive.Zenith * 0.3f);
	Target->SetVectorParameterValue(SkyGround, Drive.Ground);
	Target->SetVectorParameterValue(DaySun, FLinearColor(Sun.X, Sun.Y, Sun.Z, 1.f));
	Target->SetVectorParameterValue(DaySunColor, FLinearColor(Drive.SunColor.R, Drive.SunColor.G, Drive.SunColor.B, Drive.SunSwell));
	Target->SetVectorParameterValue(DayGlow, FLinearColor(Drive.GlowIntensity, Drive.GlowHeight, Drive.GlowFocus, Drive.Rays));
	Target->SetVectorParameterValue(DayAfterglow, FLinearColor(Drive.Afterglow.R, Drive.Afterglow.G, Drive.Afterglow.B, Drive.AfterglowIntensity));
	Target->SetVectorParameterValue(DayShadow, FLinearColor(Drive.Shadow.R, Drive.Shadow.G, Drive.Shadow.B, Drive.ShadowAmount));
	Target->SetVectorParameterValue(DayMoon, FLinearColor(Moon.X, Moon.Y, Moon.Z, FMath::Cos(FMath::DegreesToRadians(Drive.MoonRadius))));
	Target->SetVectorParameterValue(DayMoonColor, FLinearColor(Drive.MoonColor.R, Drive.MoonColor.G, Drive.MoonColor.B, Drive.MoonHalo));
	Target->SetVectorParameterValue(DayNight, FLinearColor(Drive.SpaceVisibility, 0.f, 0.f, 0.f));
}

void UMobSkyComponent::ApplyParameters(UMaterialInstanceDynamic* Target) const
{
	if (!Target)
	{
		return;
	}

	using namespace MobSkyParams;

	Target->SetVectorParameterValue(SkyZenith, Zenith);
	Target->SetVectorParameterValue(SkyHorizon, Horizon);
	Target->SetVectorParameterValue(SkySunset, Sunset);
	Target->SetVectorParameterValue(SkyNight, Night);
	Target->SetVectorParameterValue(SkyGround, Ground);
	Target->SetVectorParameterValue(SunA, FLinearColor(
		FMath::Cos(FMath::DegreesToRadians(SunRadius)), SunIntensity, HaloExponent, HaloIntensity));
	Target->SetVectorParameterValue(AtmosA, FLinearColor(HorizonExponent, LimbWidth, LimbIntensity, 0.f));
	Target->SetVectorParameterValue(MobSkyParams::SunStyle, FLinearColor(SunSoftness, SunShimmer, SunBands, SunMilk));
	Target->SetVectorParameterValue(MobSkyParams::MoonStyle, FLinearColor(MoonSoftness, MoonShimmer, 0.f, MoonMilk));

	Target->SetVectorParameterValue(StarsA, FLinearColor(FaintStarCells, FaintStarChance, BrightStarCells, BrightStarChance));
	Target->SetVectorParameterValue(StarsB, FLinearColor(StarBrightness, StarMagnitude, Twinkle, 0.f));

	const FQuat Frame = FQuat(FRotator(0.f, GalaxyYaw, 0.f))
		* FQuat(FVector::XAxisVector, FMath::DegreesToRadians(GalaxyTilt))
		* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(GalaxySpin));
	const FVector AxisA = Frame.RotateVector(FVector::XAxisVector);
	const FVector AxisB = Frame.RotateVector(FVector::YAxisVector);
	const FVector Normal = Frame.RotateVector(FVector::ZAxisVector);
	Target->SetVectorParameterValue(GalaxyAxisA, FLinearColor(AxisA.X, AxisA.Y, AxisA.Z, 0.f));
	Target->SetVectorParameterValue(GalaxyAxisB, FLinearColor(AxisB.X, AxisB.Y, AxisB.Z, 0.f));
	Target->SetVectorParameterValue(GalaxyNormal, FLinearColor(Normal.X, Normal.Y, Normal.Z, 0.f));
	Target->SetVectorParameterValue(GalaxyB, FLinearColor(GalaxyBrightness, GalaxyDust, GalaxyArms, GalaxyArmTightness));
	Target->SetVectorParameterValue(GalaxyC, FLinearColor(GalaxyBulge, static_cast<float>(GalaxySteps), 0.f, 0.f));
	Target->SetVectorParameterValue(MobSkyParams::GalaxyDiscColor, GalaxyDiscColor);
	Target->SetVectorParameterValue(MobSkyParams::GalaxyBulgeColor, GalaxyBulgeColor);
	Target->SetVectorParameterValue(DistantA, FLinearColor(DistantGalaxyCells, DistantGalaxyChance,
		DistantGalaxyBrightness, FMath::DegreesToRadians(DistantGalaxySize)));

	for (int32 Index = 0; Index < MaxNebulae; ++Index)
	{
		const FMobSkyNebula* Nebula = Nebulae.IsValidIndex(Index) && Nebulae[Index].bEnabled ? &Nebulae[Index] : nullptr;
		const FVector Dir = Nebula ? FRotator(Nebula->Pitch, Nebula->Yaw, 0.f).Vector() : FVector::XAxisVector;

		Target->SetVectorParameterValue(MobSkyParams::Nebula(Index, TEXT("Placement")), FLinearColor(Dir.X, Dir.Y, Dir.Z,
			Nebula ? FMath::DegreesToRadians(Nebula->Radius) : 0.1f));
		Target->SetVectorParameterValue(MobSkyParams::Nebula(Index, TEXT("ColorA")), Nebula ? Nebula->ColorA : FLinearColor::Black);
		// Alpha carries the distance, which the dome marches the nebula from.
		Target->SetVectorParameterValue(MobSkyParams::Nebula(Index, TEXT("ColorB")), Nebula
			? FLinearColor(Nebula->ColorB.R, Nebula->ColorB.G, Nebula->ColorB.B, Nebula->Distance) : FLinearColor::Black);
		Target->SetVectorParameterValue(MobSkyParams::Nebula(Index, TEXT("Params")), Nebula
			? FLinearColor(Nebula->Brightness, Nebula->Dust, Nebula->NoiseScale, Nebula->Seed)
			: FLinearColor(0.f, 0.f, 1.f, 0.f));
	}

	Target->SetVectorParameterValue(SkyState, FLinearColor(1.f, 0.f, PlanetRadius, FMath::DegreesToRadians(SpaceYaw)));
}

void UMobSkyComponent::TickBake(float DeltaTime)
{
	if (!Capture || !SpaceInstance || BakeRetakes <= 0)
	{
		return;
	}

	// Shaders compile on demand where they are not cooked, and only once the capture first draws the
	// dome, so the first capture can come back empty. It is taken a few times over the first seconds,
	// and once more whenever a compile finishes.
	const bool bCompiling = SpaceInstance->IsCompiling();
	const bool bFinishedCompiling = bWasCompiling && !bCompiling;
	bWasCompiling = bCompiling;

	BakeClock -= DeltaTime;
	if (BakeClock > 0.f && !bFinishedCompiling)
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(MobSkyComponent::TickBake);

	Capture->CaptureSceneDeferred();
	BakeClock = 0.5f;
	--BakeRetakes;
}

void UMobSkyComponent::FollowView(const FVector& ViewLocation)
{
	if (!GetComponentLocation().Equals(ViewLocation, 1.f))
	{
		SetWorldLocation(ViewLocation);
	}

	const float Air = GetAirAmount(ViewLocation.Z);
	const FLinearColor State(Air, ViewLocation.Z - GroundZ, PlanetRadius, FMath::DegreesToRadians(SpaceYaw));
	if (Instance && !State.Equals(LastState, 1e-4f))
	{
		LastState = State;
		Instance->SetVectorParameterValue(MobSkyParams::SkyState, State);
	}
}

void UMobSkyComponent::SetupEnvironment()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobSkyComponent::SetupEnvironment);

	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !World->IsGameWorld() || !Owner)
	{
		return;
	}

	if (bDrivesSkyLight && !SkyLight)
	{
		bool bWorldHasSkyLight = false;
		for (TObjectIterator<USkyLightComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered())
			{
				bWorldHasSkyLight = true;
				break;
			}
		}
		if (!bWorldHasSkyLight)
		{
			SkyLight = NewObject<USkyLightComponent>(Owner, TEXT("MobSkyLight"), RF_Transient);
			SkyLight->SetMobility(EComponentMobility::Movable);
			SkyLight->SourceType = SLS_CapturedScene;
			SkyLight->bCaptureEmissiveOnly = true;
			SkyLight->bLowerHemisphereIsBlack = false;
			// Everything nearer than this is left out of the capture, which leaves the dome alone in it: no
			// ship, cockpit or world geometry becomes part of the sky.
			SkyLight->SkyDistanceThreshold = DomeRadius * 0.9f;
			SkyLight->Intensity = SkyLightIntensity;
			SkyLight->SetUsingAbsoluteLocation(true);
			SkyLight->SetWorldLocation(GetComponentLocation());
			SkyLight->RegisterComponent();
		}
	}

	const UMobSkySettings* Settings = GetDefault<UMobSkySettings>();
	UMaterialInterface* PanoramaParent = Settings->PanoramaMaterial.LoadSynchronous();
	if (bDrivesPanorama && !PanoramaCapture && PanoramaParent && Settings->PanoramaTarget.LoadSynchronous())
	{
		PanoramaCube = NewObject<UTextureRenderTargetCube>(this);
		PanoramaCube->Init(PanoramaCaptureResolution, PF_FloatRGBA);
		PanoramaCube->UpdateResource();

		PanoramaCapture = NewObject<USceneCaptureComponentCube>(Owner, TEXT("MobSkyPanoramaCapture"), RF_Transient);
		PanoramaCapture->TextureTarget = PanoramaCube;
		PanoramaCapture->bCaptureEveryFrame = false;
		PanoramaCapture->bCaptureOnMovement = false;
		PanoramaCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		PanoramaCapture->ShowOnlyComponents.Add(this);
		PanoramaCapture->CaptureSource = SCS_SceneColorHDR;
		PanoramaCapture->ShowFlags.SetFog(false);
		PanoramaCapture->ShowFlags.SetAtmosphere(false);
		PanoramaCapture->SetUsingAbsoluteLocation(true);
		PanoramaCapture->SetWorldLocation(GetComponentLocation());
		PanoramaCapture->RegisterComponent();

		PanoramaInstance = MakeInstance(PanoramaParent);
		if (PanoramaInstance)
		{
			PanoramaInstance->SetTextureParameterValue(MobSkyParams::PanoramaSky, PanoramaCube);
			if (UTextureCube* Cubemap = PanoramaCubemap.LoadSynchronous())
			{
				PanoramaInstance->SetTextureParameterValue(MobSkyParams::PanoramaCubemap, Cubemap);
			}
		}
	}

	RecaptureEnvironment();
}

void UMobSkyComponent::RecaptureEnvironment()
{
	CapturedAir = -1.f;
	// The dome's shaders and the space bake can take the first seconds to arrive, so the first captures
	// are retaken a few times rather than trusted.
	EnvironmentRetakes = 6;
	EnvironmentClock = 0.f;
}

void UMobSkyComponent::TickEnvironment(float DeltaTime, const FVector& ViewLocation, const FVector& KeyDirection)
{
	if (!SkyLight && !PanoramaCapture)
	{
		return;
	}

	// Where shaders are not cooked they compile on demand, and a capture taken meanwhile draws the default
	// material, so one more is taken whenever a compile finishes.
	const bool bCompiling = (Instance && Instance->IsCompiling()) || (PanoramaInstance && PanoramaInstance->IsCompiling());
	const bool bFinishedCompiling = bEnvironmentWasCompiling && !bCompiling;
	bEnvironmentWasCompiling = bCompiling;

	const float Air = GetAirAmount(ViewLocation.Z);
	EnvironmentClock -= DeltaTime;
	SinceCapture += DeltaTime;
	const bool bRetake = EnvironmentRetakes > 0 && EnvironmentClock <= 0.f;
	// A driven sky changes colour as the sun moves, under a key light that may be the moon. Rate limited,
	// because a day cycle running fast would otherwise capture every frame.
	const bool bSunMoved = bDriven && SinceCapture >= 0.25f
		&& FVector::DotProduct(Drive.SunDirection, CapturedSun) < 0.9998f;
	const bool bChanged = bFinishedCompiling || CapturedAir < 0.f || FMath::Abs(Air - CapturedAir) >= RecaptureAirStep
		|| FVector::DotProduct(KeyDirection, CapturedKey) < 0.9995f || bSunMoved;
	if (!bRetake && !bChanged)
	{
		return;
	}
	SinceCapture = 0.f;
	CapturedSun = bDriven ? Drive.SunDirection : FVector::ZeroVector;
	if (bRetake)
	{
		--EnvironmentRetakes;
		EnvironmentClock = 0.5f;
	}
	CapturedAir = Air;
	CapturedKey = KeyDirection;
	CaptureEnvironment(ViewLocation);
}

void UMobSkyComponent::CaptureEnvironment(const FVector& ViewLocation)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MobSkyComponent::CaptureEnvironment);

	if (SkyLight)
	{
		SkyLight->SetWorldLocation(ViewLocation);
		SkyLight->SetIntensity(SkyLightIntensity * (bDriven ? Drive.SkyLightIntensity : 1.f));
		SkyLight->RecaptureSky();
	}

	UTextureRenderTarget2D* Target = GetDefault<UMobSkySettings>()->PanoramaTarget.Get();
	if (!PanoramaCapture || !PanoramaInstance || !Target)
	{
		return;
	}
	PanoramaCapture->SetWorldLocation(ViewLocation);
	// Taken now rather than deferred, so the panorama below is drawn from this capture and not the last.
	PanoramaCapture->CaptureScene();

	PanoramaInstance->SetScalarParameterValue(MobSkyParams::PanoramaBlend, PanoramaCubemap.Get() ? CapturedAir : 0.f);
	PanoramaInstance->SetScalarParameterValue(MobSkyParams::PanoramaIntensity, PanoramaCubemapIntensity);
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Target, PanoramaInstance);
}

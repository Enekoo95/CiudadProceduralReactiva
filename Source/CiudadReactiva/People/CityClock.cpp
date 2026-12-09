// Fill out your copyright notice in the Description page of Project Settings.


#include "People/CityClock.h"
#include "Components/SceneComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"

// Sets default values
ACityClock::ACityClock()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;


	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

}

void ACityClock::Configure(float InDayDuration, float InStartHour)
{
	DayDuration = FMath::Max(1.0f, InDayDuration);
	StartHour = FMath::Clamp(InStartHour, 0.0f, 24.0f);
	Hour = StartHour;
	Day = 1;
}

void ACityClock::BeginPlay()
{
	Super::BeginPlay();

	if (!bDriveSun || !GetWorld())
	{
		return;
	}
	// Se usa como sol la DirectionalLight mas intensa del nivel.
	float BestIntensity = -1.f;
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		ULightComponent* L = It->GetLightComponent();
		if (L && L->Intensity > BestIntensity)
		{
			BestIntensity = L->Intensity;
			Sun = *It;
		}
	}
	if (Sun.IsValid())
	{
		ULightComponent* L = Sun->GetLightComponent();
		if (L->Mobility != EComponentMobility::Movable)
		{
			UE_LOG(LogTemp, Warning, TEXT("CityClock: la DirectionalLight '%s' no es Movable; no se puede animar el sol."), *Sun->GetName());
			Sun.Reset();
		}
		else
		{
			SunBaseIntensity = L->Intensity;
			SunBaseColor = L->GetLightColor();
			SunBaseRotation = Sun->GetActorRotation();
		}
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		Sky = *It;
		if (USkyLightComponent* S = It->GetLightComponent())
		{
			SkyBaseIntensity = S->Intensity;
		}
		break;
	}
	UpdateSun();
}

void ACityClock::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Sun.IsValid())
	{
		Sun->SetActorRotation(SunBaseRotation);
		Sun->GetLightComponent()->SetIntensity(SunBaseIntensity);
		Sun->GetLightComponent()->SetLightColor(SunBaseColor);
	}
	if (Sky.IsValid() && Sky->GetLightComponent())
	{
		Sky->GetLightComponent()->SetIntensity(SkyBaseIntensity);
	}
	Super::EndPlay(EndPlayReason);
}

void ACityClock::UpdateSun()
{
	if (!Sun.IsValid())
	{
		return;
	}
	// Dia: el sol recorre el cielo de -0 a -180 de pitch entre SunriseHour y SunriseHour+12.
	const float DayT = (Hour - SunriseHour) / 12.0f;
	const bool bDay = DayT > 0.f && DayT < 1.f;
	const float Elevation = bDay ? FMath::Sin(DayT * PI) : 0.f;   // 0..1
	const float Daylight = FMath::Clamp(Elevation * 3.f, 0.f, 1.f);  // sube rapido al amanecer y baja al atardecer

	const float Pitch = bDay ? -FMath::Clamp(DayT * 180.f, 6.f, 174.f) : -35.f;  // de noche, "luna" fija
	Sun->SetActorRotation(FRotator(Pitch, SunBaseRotation.Yaw, 0.f));

	ULightComponent* L = Sun->GetLightComponent();
	L->SetIntensity(SunBaseIntensity * FMath::Lerp(NightLightFraction, 1.f, Daylight));
	L->SetLightColor(FMath::Lerp(FLinearColor(0.45f, 0.55f, 1.0f), FLinearColor(1.0f, 0.95f, 0.88f), Daylight));

	if (Sky.IsValid() && Sky->GetLightComponent())
	{
		Sky->GetLightComponent()->SetIntensity(SkyBaseIntensity * FMath::Lerp(0.15f, 1.f, Daylight));
	}
}

void ACityClock::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float HourPerSecond = 24.0f / FMath::Max(DayDuration, 1.0f);
	Hour += HourPerSecond * DeltaTime;
	while (Hour >= 24.0f)
	{
		Hour -= 24.0f;
		Day++;
	}

	UpdateSun();

	if (bShowClock && GEngine)
	{
		const int32 H = FMath::FloorToInt(Hour);
		const int32 M = FMath::FloorToInt((Hour - H) * 60.0f);
		GEngine->AddOnScreenDebugMessage(-1, 0.0f, FColor::Green, FString::Printf(TEXT("Day: %d, Time: %02d:%02d"), Day, H, M));
	}
}

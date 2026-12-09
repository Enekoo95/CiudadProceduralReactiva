// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityClock.generated.h"

class USceneComponent;
class ADirectionalLight;
class ASkyLight;

UCLASS()
class CIUDADREACTIVA_API ACityClock : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ACityClock();

	void Configure( float DayDuration, float StartHour);

	float getHour() const { return Hour; }

	UPROPERTY(VisibleAnywhere, Category = "Clock")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "1"))
	float DayDuration = 240.0f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24"))
	float StartHour = 6.0f;

	UPROPERTY(EditAnywhere, Category = "Clock")
	bool bShowClock = true;

	/** El sol (DirectionalLight del nivel) sale a las 6, se pone a las 18 y de noche queda una luz azulada de luna. */
	UPROPERTY(EditAnywhere, Category = "Clock|DayNight")
	bool bDriveSun = true;

	/** Fraccion de la luz del sol que queda de noche (0 = oscuridad total). */
	UPROPERTY(EditAnywhere, Category = "Clock|DayNight", meta = (EditCondition = "bDriveSun", ClampMin = "0", ClampMax = "1"))
	float NightLightFraction = 0.06f;

	/** Hora a la que sale el sol; se pone 12 horas despues. */
	UPROPERTY(EditAnywhere, Category = "Clock|DayNight", meta = (EditCondition = "bDriveSun", ClampMin = "0", ClampMax = "12"))
	float SunriseHour = 6.0f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateSun();

	float Hour = 0.0f;
	int32 Day = 1;

	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> Sky;
	float SunBaseIntensity = 10.f;
	float SkyBaseIntensity = 1.f;
	FLinearColor SunBaseColor = FLinearColor::White;
	FRotator SunBaseRotation = FRotator::ZeroRotator;
public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

};

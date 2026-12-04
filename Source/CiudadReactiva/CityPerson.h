// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "CityPerson.generated.h"

class ACityBuilding;
class UStaticMeshComponent;
class ACityClock;
class ACityCrossings;
class USceneComponent;
class USkeletalMesh;
class UAnimSequence;

UCLASS()
class CIUDADREACTIVA_API ACityPerson : public ACharacter
{
	GENERATED_BODY()

public:

	ACityPerson();

	/** RouteToWork: puntos (mundo) por las aceras, de la fachada de casa a la fachada del trabajo. La vuelta es la misma ruta al reves. */
	void SetRoute(ACityBuilding* InHome, ACityBuilding* InWork, ACityClock* InClock, const TArray<FVector>& InRouteToWork,
		const TArray<uint8>& InCrossAxis, ACityCrossings* InCrossings);

	virtual void Tick(float DeltaTime) override;

	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

protected:

	virtual void BeginPlay() override;

	/** Torso. El resto del cuerpo (cabeza, brazos, piernas) cuelga de la capsula; se animan al andar. */
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<UStaticMeshComponent> Head;

	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<USceneComponent> HipL;
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<USceneComponent> HipR;
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<USceneComponent> ShoulderL;
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<USceneComponent> ShoulderR;

	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<UStaticMeshComponent> LegL;
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<UStaticMeshComponent> LegR;
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<UStaticMeshComponent> ArmL;
	UPROPERTY(VisibleAnywhere, Category = "Person")
	TObjectPtr<UStaticMeshComponent> ArmR;

	/** cm/s. 260 = paso ligero (la animacion de andar del Manny esta hecha para ~150; sube/baja WalkAnimSpeed si patinan los pies). Cada persona varia +-15%. */
	UPROPERTY(EditAnywhere, Category = "Person")
	float WalkSpeed = 260.0f;

	/** Distancia a un punto de la ruta para darlo por alcanzado. */
	UPROPERTY(EditAnywhere, Category = "Person")
	float WaypointRadius = 70.0f;

	/** Segundos sin avanzar antes de saltar al siguiente punto de la ruta (atasco). */
	UPROPERTY(EditAnywhere, Category = "Person", meta = (ClampMin = "0.5"))
	float StuckTime = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24"))
	float WorkStartTime = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24"))
	float WorkEndTime = 17.0f;

	/** Cada persona sale +-estas horas respecto al horario base. */
	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "4"))
	float ScheduleVariation = 1.0f;

	/** Mesh con esqueleto del personaje (por defecto el Manny de la plantilla Third Person, si esta en el proyecto). Si no hay, se usa la figura de formas basicas. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<USkeletalMesh> PersonMesh;

	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> WalkAnim;

	/** Velocidad (cm/s) a la que la animacion de caminar se ve natural a velocidad 1. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh", meta = (ClampMin = "10"))
	float WalkAnimSpeed = 200.0f;

	/** Giro (yaw) del mesh respecto a la capsula: el Manny mira a +Y, por eso -90. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	float MeshYaw = -90.0f;

	/** Margen sobre el tiempo de camino calculado (1.15 = 15% extra) para llegar puntual. */
	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "1"))
	float CommuteMargin = 1.15f;

private:
	void AnimateWalk(float DeltaTime);
	void ApplyEngineMesh();
	bool bUsingSkeletal = false;
	bool bPlayingWalk = false;
	void BeginTrip(bool bToWork);
	void Arrive();

	UPROPERTY(Transient)
	TObjectPtr<ACityBuilding> Home;

	UPROPERTY(Transient)
	TObjectPtr<ACityBuilding> Work;

	UPROPERTY(Transient)
	TObjectPtr<ACityClock> Clock;

	TArray<FVector> RouteToWork;
	TArray<FVector> RouteToHome;
	TArray<uint8> CrossAxisToWork;
	TArray<uint8> CrossAxisToHome;
	const TArray<uint8>* CurrentAxis = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<ACityCrossings> Crossings;

	bool bCrossCommitted = false;
	float WalkPhase = 0.f;
	float MyDepartToWork = 7.5f;  // hora a la que sale de casa para entrar a MyWorkStart
	const TArray<FVector>* CurrentRoute = nullptr;
	int32 WaypointIndex = 0;

	bool bInside = true;          // dentro de un edificio (oculta)
	bool bHeadingToWork = false;  // ultimo destino pedido
	float MyWorkStart = 8.0f;
	float MyWorkEnd = 17.0f;

	FVector LastPos = FVector::ZeroVector;
	float StuckTimer = 0.0f;
};

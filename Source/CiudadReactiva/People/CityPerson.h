// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "CityPerson.generated.h"

class ACityBuilding;
class ACityClock;
class ACityCrossings;
class ACityTraffic;
class USkeletalMesh;
class UAnimSequence;

UCLASS()
class CIUDADREACTIVA_API ACityPerson : public ACharacter
{
	GENERATED_BODY()

public:
	/** Distancia (cm) delante del asiento a la que se para antes de sentarse: la pelvis de pie del primer frame de MM_Sit_Down. */
	static constexpr float SitStandDistance = 40.0f;
	/** Distancia (cm) delante del asiento a la que acaba la ruta: deja la capsula libre del banco (el asiento sobresale 25 cm). */
	static constexpr float BenchApproachDistance = 70.0f;


	ACityPerson();

	/** RouteToWork: puntos (mundo) por las aceras, de la fachada de casa a la fachada del trabajo. La vuelta es la misma ruta al reves. */
	void SetRoute(ACityBuilding* InHome, ACityBuilding* InWork, ACityClock* InClock, const TArray<FVector>& InRouteToWork,
		const TArray<uint8>& InCrossAxis, ACityCrossings* InCrossings);

	/** Rutina extra: al salir del trabajo va a un banco (se sienta) o a casa de un vecino (entra) y vuelve a casa tras StayHours horas del reloj. */
	void SetParkVisit(const TArray<FVector>& InToPark, const TArray<uint8>& InAxisToPark,
		const TArray<FVector>& InParkToHome, const TArray<uint8>& InAxisParkToHome, const FVector& InFacing, float InStayHours, bool bInStopIsBuilding = false);

	/** Persona sin trabajo que va a sentarse a un banco: la ruta (casa -> delante del banco) se pasa a SetRoute con Work = Home. */
	void SetParkGoer(const FVector& InFacing);

	/** Cambia el horario: llega al destino a ArriveHour y sale de el a LeaveHour (horas del reloj). Llamar despues de SetRoute. */
	void SetSchedule(float ArriveHour, float LeaveHour, bool bCanBeLate);

	/** Le da un coche (aparcado cerca de casa): ira en coche al trabajo y volvera en coche. */
	void SetCar(ACityTraffic* InTraffic, int32 InCarId);

	/** Lo llama el trafico cuando el coche aparca junto al destino: se baja en DoorWorld (acera) y camina hasta la puerta. */
	void OnCarParked(const FVector& DoorWorld);

	bool IsDriver() const { return CarId >= 0; }
	/** Va sentado conduciendo (no es un peaton para los coches). */
	bool IsDrivingCar() const { return DrivePhase == EDrive::Driving; }

	virtual void Tick(float DeltaTime) override;

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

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

	/** Mesh con esqueleto del personaje (por defecto el Manny de la plantilla Third Person). */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<USkeletalMesh> PersonMesh;

	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> WalkAnim;

	/** Animacion de correr (MF_Unarmed_Jog_Fwd). Si no existe en el proyecto, corre con la de andar acelerada. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> JogAnim;

	/** Animacion de estar sentado (opcional). Si no existe, se sienta bajando el mesh con la pose de reposo. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> SitAnim;

	/** Transicion de pie -> sentado (MM_Sit_Down, hecha en Blender). Empieza de pie SitStandDistance delante del asiento. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> SitDownAnim;

	/** Transicion sentado -> de pie (MM_Stand_Up). Acaba de pie SitStandDistance delante del asiento. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	TObjectPtr<UAnimSequence> StandUpAnim;

	/** Subirse al coche (AS_Car_Driver_GetIn de la Free Animation Library copiada al esqueleto del proyecto). Al bajarse se reproduce al reves. */
	UPROPERTY(EditAnywhere, Category = "Person|Anim")
	TObjectPtr<UAnimSequence> CarGetInAnim;

	/** Altura (cm) de la cadera sobre el suelo al acabar CarGetInAnim. La animacion es de un vehiculo alto: se baja al personaje
	 *  lo necesario para que la cadera quede en el asiento de cada coche y no asome por el techo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Car")
	float CarAnimSeatHeight = 119.0f;

	/** Donde empieza la animacion respecto al coche (cm, ejes del coche: X al morro, Y a la derecha). Al acabar, la animacion lo
	 *  lleva ~2 m a su derecha y 0,5 m atras: el asiento del conductor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Car")
	FVector CarAnimStartOffset = FVector(31.f, -233.f, 0.f);

	/** Segundos que tarda en girarse hacia el parque delante del banco antes de sentarse. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh", meta = (ClampMin = "0.05"))
	float SitTurnTime = 0.7f;

	/** Velocidad (cm/s) a la que la animacion de correr se ve natural a velocidad 1. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh", meta = (ClampMin = "10"))
	float JogAnimSpeed = 375.0f;

	/** Cuanto se sube el mesh al sentarse con animacion de sentado (cm). 0 = la raiz de la animacion queda a la altura del asiento. */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	float SitLift = 0.0f;

	/** Cuanto se baja el mesh al sentarse si no hay animacion de sentado (cm). */
	UPROPERTY(EditAnywhere, Category = "Person|Mesh")
	float SitDrop = 28.0f;

	/** Multiplicador de velocidad al correr (cuando llega tarde al trabajo). */
	UPROPERTY(EditAnywhere, Category = "Person", meta = (ClampMin = "1"))
	float RunSpeedFactor = 2.0f;

	/** Probabilidad de que hoy salga tarde de casa (y tenga que correr). */
	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "1"))
	float LateChance = 0.25f;

	/** Distancia (cm) a la que empieza a rodear a una persona parada. */
	UPROPERTY(EditAnywhere, Category = "Person", meta = (ClampMin = "0"))
	float AvoidDistance = 200.0f;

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
	enum class EPlace : uint8 { Home, Work, Park };

	void AnimateWalk();
	void UpdateRunning();
	void FaceTowards(const FVector& WorldPoint, float DeltaTime);
	FVector AvoidPeople(const FVector& Dir, const FVector& Goal) const;
	void SitDown(const FVector& StandSpot);
	void StandUp();
	bool IsStill() const;
	void ApplyEngineMesh();
	int32 AnimState = -1; // 0 reposo, 1 andar, 2 correr, 3 sentado
	bool bRunning = false;
	bool bMayRun = true;        // solo los que van a trabajar corren cuando llegan tarde
	bool bWorkIsPark = false;
	bool bStopIsBuilding = false; // la parada extra es la casa de un vecino (entra) y no un banco (se sienta)   // su destino diario es un banco, no un edificio
	float TravelHours = 0.5f;   // horas de reloj que tarda en llegar al destino
	bool bSitting = false;
	FVector SitStandPos = FVector::ZeroVector;
	// Fases de sentarse: girarse delante del banco, sentarse, sentado, levantarse.
	enum class ESitPhase : uint8 { None, Turning, SittingDown, Seated, StandingUp };
	ESitPhase SitPhase = ESitPhase::None;
	float SitTimer = 0.f;
	float SitPhaseLength = 0.f;
	FVector SitTurnFrom = FVector::ZeroVector;
	float SitYawFrom = 0.f;
	void UpdateSit(float DeltaTime);
	void StartStandUp();
	void PlaySitAnim(UAnimSequence* Anim, bool bLoop, int32 State);
	void SetSitLift(float Alpha);
	float JogSpeedValue = 0.f;
	float RunSpeedValue = 0.f;
	static TArray<ACityPerson*> AllPeople;
	void BeginTrip(EPlace Dest);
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
	float MyDepartToWork = 7.5f;  // hora a la que sale de casa para entrar a MyWorkStart
	const TArray<FVector>* CurrentRoute = nullptr;
	int32 WaypointIndex = 0;

	bool bInside = true;          // dentro de un edificio (oculta)
	EPlace Target = EPlace::Home;     // ultimo destino pedido
	EPlace LastPlace = EPlace::Home;  // ultimo sitio al que llego

	// Visita al parque (opcional)
	bool bVisitsPark = false;
	bool bAtPark = false;      // ya esta en su banco
	bool bParkDone = false;    // hoy ya ha ido
	float ParkStayHours = 2.f;
	float ParkArrivalHour = 0.f;
	FVector ParkFacing = FVector::ForwardVector;
	TArray<FVector> RouteToPark;
	TArray<FVector> RouteParkToHome;
	TArray<uint8> CrossAxisToPark;
	TArray<uint8> CrossAxisParkToHome;
	float MyWorkStart = 8.0f;
	float MyWorkEnd = 17.0f;

	// Coche (opcional): andar hasta el coche -> conducir (oculto) -> bajarse y andar hasta la puerta.
	enum class EDrive : uint8 { None, WalkToCar, GettingIn, Driving, GettingOut, WalkFromCar };
	float CarAnimTimer = 0.f;
	void StartCarAnim(bool bGetIn, const FVector& DoorWorld, float Yaw);
	void UpdateCarAnim(float DeltaTime);
	void PlayCarClip(bool bGetIn);
	/** Conduciendo: sentado en el asiento del coche, viaja con el. */
	void UpdateDriveSeat();
	/** Cuanto hay que bajar al personaje para que la cadera quede en el asiento de su coche. */
	float ComputeSeatDrop() const;
	bool bCarClipForward = true;
	float CarSeatDrop = 0.f;
	float LaneOffset = 0.f;         // desplazamiento propio (cm) respecto al centro de la acera
	bool bCarAligning = false;      // ultimos pasos y giro hacia la puerta antes de subir
	float CarAlignTime = 0.f;
	float CarAlignDuration = 0.5f;
	FVector CarAlignFrom = FVector::ZeroVector;
	FVector CarAlignTo = FVector::ZeroVector;
	float CarAlignFromYaw = 0.f;
	float CarAlignToYaw = 0.f;
	bool BuildCarAccessRoute(TArray<FVector>& OutPath, float& OutYaw) const;
	EDrive DrivePhase = EDrive::None;
	TWeakObjectPtr<ACityTraffic> Traffic;
	int32 CarId = -1;
	TArray<FVector> DriveRoute;
	TArray<uint8> DriveAxis;
	FVector DriveDestDoor = FVector::ZeroVector;
	bool bSkipCarOnce = false;

	FVector LastPos = FVector::ZeroVector;
	float StuckTimer = 0.0f;
};

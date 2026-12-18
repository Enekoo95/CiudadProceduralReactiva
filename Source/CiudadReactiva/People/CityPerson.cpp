#include "People/CityPerson.h"
#include "Buildings/CityBuilding.h"
#include "People/CityClock.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Streets/CityCrossings.h"
#include "Streets/CityTraffic.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/KismetMathLibrary.h"

TArray<ACityPerson*> ACityPerson::AllPeople;


ACityPerson::ACityPerson()
{
	PrimaryActorTick.bCanEverTick = true;

	// Se mantiene el AIController: el CharacterMovement solo simula si tiene controlador.
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;
	// Las personas no se empujan entre si (se atascaban): se esquivan girando, ver AvoidPeople.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 280.f, 0.f);
	// Arranque y parada suaves, como una persona, no un coche.
	GetCharacterMovement()->MaxAcceleration = 450.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 700.f;
	GetCharacterMovement()->GroundFriction = 6.f;
	// La acera mide 50 cm: debe poder subir el bordillo.
	GetCharacterMovement()->MaxStepHeight = 70.0f;

	// Manny de la plantilla Third Person (el proyecto lleva una copia en Content/Characters/Mannequins).
	static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> MannyMesh(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> MannyIdle(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> MannyWalk(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
	// Opcionales: si no estan en el proyecto simplemente no se usan.
	JogAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd.MF_Unarmed_Jog_Fwd"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	// Sentado: solo la de la Free Animation Library (copiada al esqueleto del proyecto). Sin transiciones: se sienta y se levanta directamente.
	SitAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Sit/MM_Sit_Library.MM_Sit_Library"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	CarGetInAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Car/MM_Car_GetIn.MM_Car_GetIn"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	PersonMesh = MannyMesh.Get();
	IdleAnim = MannyIdle.Get();
	WalkAnim = MannyWalk.Get();
}

void ACityPerson::ApplyEngineMesh()
{
	if (!PersonMesh || !GetMesh())
	{
		return;
	}
	USkeletalMeshComponent* Sk = GetMesh();
	Sk->SetSkeletalMesh(PersonMesh);
	Sk->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	Sk->SetRelativeRotation(FRotator(0.f, MeshYaw, 0.f));
	Sk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sk->SetCanEverAffectNavigation(false);
	Sk->SetVisibility(true);
	if (IdleAnim || WalkAnim)
	{
		Sk->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Sk->PlayAnimation(IdleAnim ? IdleAnim.Get() : WalkAnim.Get(), true);
		AnimState = IdleAnim ? 0 : 1;
	}
}

void ACityPerson::AnimateWalk()
{
	USkeletalMeshComponent* Sk = GetMesh();
	if (!Sk || !(IdleAnim || WalkAnim))
	{
		return;
	}

	if (bSitting)
	{
		return; // UpdateSit elige las animaciones de sentarse
	}
	if (DrivePhase == EDrive::GettingIn || DrivePhase == EDrive::GettingOut || (DrivePhase == EDrive::Driving && !IsHidden()))
	{
		return; // subiendo, bajando o sentado en el coche: la postura la lleva UpdateCarAnim / UpdateDriveSeat
	}

	int32 Wanted = 0;
	UAnimSequence* Anim = IdleAnim ? IdleAnim.Get() : WalkAnim.Get();
	if (GetVelocity().Size2D() > 20.f && WalkAnim)
	{
		if (bRunning && JogAnim)
		{
			Wanted = 2;
			Anim = JogAnim.Get();
		}
		else
		{
			Wanted = 1;
			Anim = WalkAnim.Get();
		}
	}
	if (Wanted != AnimState || Sk->GetSingleNodeInstance() == nullptr)
	{
		Sk->PlayAnimation(Anim, true);
		AnimState = Wanted;
	}
	if (Wanted == 1 || Wanted == 2)
	{
		const float Ref = (Wanted == 2) ? JogAnimSpeed : WalkAnimSpeed;
		Sk->SetPlayRate(FMath::Clamp(GetVelocity().Size2D() / FMath::Max(Ref, 1.f), 0.5f, 4.f));
	}
	else
	{
		Sk->SetPlayRate(1.f);
	}
}

bool ACityPerson::IsStill() const
{
	return !bInside && !bSitting && GetVelocity().SizeSquared2D() < FMath::Square(25.f);
}

void ACityPerson::UpdateRunning()
{
	bool bShouldRun = false;
	if (bMayRun && Target == EPlace::Work && CurrentRoute && Clock && !bInside)
	{
		// Longitud que le queda y cruces por delante.
		float Length = FVector::Dist2D(GetActorLocation(), (*CurrentRoute)[FMath::Clamp(WaypointIndex, 0, CurrentRoute->Num() - 1)]);
		int32 NumCross = 0;
		for (int32 I = WaypointIndex; I < CurrentRoute->Num(); ++I)
		{
			if (I > WaypointIndex)
			{
				Length += FVector::Dist2D((*CurrentRoute)[I - 1], (*CurrentRoute)[I]);
			}
			if (CurrentAxis && CurrentAxis->IsValidIndex(I - 1) && (*CurrentAxis)[I - 1] != 0)
			{
				++NumCross;
			}
		}
		const float WaitPerCross = Crossings ? Crossings->AverageWait() * 0.5f : 0.f;
		const float NeedSeconds = Length / FMath::Max(WalkSpeed, 1.f) + NumCross * WaitPerCross;
		const float HoursPerSecond = 24.f / FMath::Max(Clock->DayDuration, 1.f);
		float LeftHours = FMath::Fmod(MyWorkStart - Clock->getHour() + 24.f, 24.f);
		if (LeftHours > 12.f)
		{
			LeftHours -= 24.f; // ya ha pasado la hora de entrada
		}
		// Corre solo si va justo de tiempo (llega tarde de verdad), no si el dia ya va muy avanzado al empezar la simulacion.
		bShouldRun = LeftHours > -0.5f && NeedSeconds > LeftHours / HoursPerSecond;
	}
	bRunning = bShouldRun;
	GetCharacterMovement()->MaxWalkSpeed = bRunning ? WalkSpeed * RunSpeedFactor : WalkSpeed;
}

void ACityPerson::FaceTowards(const FVector& WorldPoint, float DeltaTime)
{
	FVector D = WorldPoint - GetActorLocation();
	D.Z = 0.f;
	if (D.IsNearlyZero())
	{
		return;
	}
	const FRotator Target2 = FRotator(0.f, D.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Target2, DeltaTime, 360.f));
}

FVector ACityPerson::AvoidPeople(const FVector& Dir, const FVector& Goal) const
{
	const FVector Me = GetActorLocation();
	if (FVector::Dist2D(Me, Goal) < 150.f)
	{
		return Dir; // ya llega: no se desvia
	}
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
	float Push = 0.f;
	for (const ACityPerson* O : AllPeople)
	{
		if (!O || O == this || O->bInside || O->bSitting)
		{
			continue;
		}
		const FVector To = O->GetActorLocation() - Me;
		if (To.SizeSquared2D() > FMath::Square(AvoidDistance))
		{
			continue;
		}
		const float Fwd = FVector::DotProduct(To, Dir);
		const float Lat = FVector::DotProduct(To, Right);
		if (Fwd <= 0.f || FMath::Abs(Lat) >= 100.f)
		{
			continue;
		}
		const float Closeness = 1.f - Fwd / AvoidDistance + 0.5f;
		if (O->IsStill())
		{
			// Persona parada: la rodea por el lado contrario al que esta (si esta justo delante, por un lado fijo segun la persona).
			const float Side = (FMath::Abs(Lat) < 8.f) ? ((GetUniqueID() & 1) ? 1.f : -1.f) : -FMath::Sign(Lat);
			Push += Side * Closeness;
		}
		else
		{
			// Otra persona en marcha: como al conducir, cada uno se aparta hacia su derecha (se cruzan sin chocar).
			Push += 0.8f * Closeness;
		}
	}
	if (FMath::IsNearlyZero(Push))
	{
		return Dir;
	}
	return (Dir + Right * FMath::Clamp(Push, -1.5f, 1.5f)).GetSafeNormal();
}

void ACityPerson::SitDown(const FVector& StandSpot)
{
	if (bSitting)
	{
		return;
	}
	// La ruta acaba BenchApproachDistance delante del asiento. Ya sin colision, da un paso atras hasta SitStandDistance
	// mientras se gira hacia el parque (el banco a la espalda); despues se sienta con MM_Sit_Down.
	const FVector Seat = StandSpot - ParkFacing * BenchApproachDistance;
	SitStandPos = FVector(Seat.X, Seat.Y, GetActorLocation().Z) + ParkFacing * SitStandDistance;
	bSitting = true;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	SitTurnFrom = GetActorLocation();
	SitYawFrom = GetActorRotation().Yaw;
	SitPhase = ESitPhase::Turning;
	SitTimer = 0.f;
	SitPhaseLength = SitTurnTime;
	PlaySitAnim(IdleAnim ? IdleAnim.Get() : nullptr, true, 4);
	UE_LOG(LogTemp, Verbose, TEXT("CityPerson %s: llega a su banco en %s"), *GetName(), *SitStandPos.ToCompactString());
}

void ACityPerson::PlaySitAnim(UAnimSequence* Anim, bool bLoop, int32 State)
{
	USkeletalMeshComponent* Sk = GetMesh();
	if (!Sk || !Anim)
	{
		return;
	}
	Sk->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Sk->PlayAnimation(Anim, bLoop);
	Sk->SetPlayRate(1.f);
	AnimState = State;
}

void ACityPerson::SetSitLift(float Alpha)
{
	if (GetMesh())
	{
		// Con animacion de sentado, un poco arriba para que la pelvis no se hunda en el asiento; sin ella, se baja el mesh.
		const float Lift = SitAnim ? SitLift : -SitDrop;
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Lift * Alpha));
	}
}

void ACityPerson::UpdateSit(float DeltaTime)
{
	SitTimer += DeltaTime;
	const float Alpha = FMath::Clamp(SitTimer / FMath::Max(SitPhaseLength, 0.01f), 0.f, 1.f);
	const FVector Seat = SitStandPos - ParkFacing * SitStandDistance;
	const float FacingYaw = ParkFacing.Rotation().Yaw;

	switch (SitPhase)
	{
	case ESitPhase::Turning:
	{
		// Pasos cortos hasta el punto exacto y giro hasta dar la espalda al banco.
		const float E = FMath::SmoothStep(0.f, 1.f, Alpha);
		SetActorLocation(FMath::Lerp(SitTurnFrom, SitStandPos, E));
		SetActorRotation(FRotator(0.f, SitYawFrom + FMath::FindDeltaAngleDegrees(SitYawFrom, FacingYaw) * E, 0.f));
		if (Alpha >= 1.f)
		{
			// MM_Sit_Down tiene la raiz en el asiento y empieza de pie SitStandDistance por delante: el actor pasa al asiento sin salto visible.
			SetActorLocation(Seat);
			SetActorRotation(FRotator(0.f, FacingYaw, 0.f));
			SitTimer = 0.f;
			if (SitDownAnim)
			{
				SitPhase = ESitPhase::SittingDown;
				SitPhaseLength = SitDownAnim->GetPlayLength();
				PlaySitAnim(SitDownAnim.Get(), false, 5);
			}
			else
			{
				SitPhase = ESitPhase::Seated;
				SetSitLift(1.f);
				PlaySitAnim(SitAnim ? SitAnim.Get() : IdleAnim.Get(), true, 3);
			}
		}
		break;
	}
	case ESitPhase::SittingDown:
		SetSitLift(FMath::SmoothStep(0.5f, 1.f, Alpha)); // el ajuste de altura solo cuenta cuando ya apoya en el asiento
		if (Alpha >= 1.f)
		{
			SitPhase = ESitPhase::Seated;
			SitTimer = 0.f;
			SetSitLift(1.f);
			PlaySitAnim(SitAnim ? SitAnim.Get() : IdleAnim.Get(), true, 3);
		}
		break;
	case ESitPhase::StandingUp:
		SetSitLift(1.f - FMath::SmoothStep(0.f, 0.5f, Alpha));
		if (Alpha >= 1.f)
		{
			StandUp();
		}
		break;
	default:
		break;
	}
}

void ACityPerson::StartStandUp()
{
	if (!bSitting || SitPhase == ESitPhase::StandingUp)
	{
		return;
	}
	if (!StandUpAnim || SitPhase == ESitPhase::Turning)
	{
		StandUp(); // aun no se habia sentado, o no hay animacion: se levanta de golpe
		return;
	}
	SitPhase = ESitPhase::StandingUp;
	UE_LOG(LogTemp, Verbose, TEXT("CityPerson %s: se levanta del banco"), *GetName());
	SitTimer = 0.f;
	SitPhaseLength = StandUpAnim->GetPlayLength();
	PlaySitAnim(StandUpAnim.Get(), false, 6);
}

void ACityPerson::StandUp()
{
	if (!bSitting)
	{
		return;
	}
	// MM_Stand_Up acaba de pie SitStandDistance delante del asiento: justo en SitStandPos.
	bSitting = false;
	SitPhase = ESitPhase::None;
	SetActorLocation(SitStandPos);
	SetActorEnableCollision(true);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SetSitLift(0.f);
	AnimState = -1; // AnimateWalk vuelve a elegir reposo/andar
	AnimateWalk();
}

void ACityPerson::BeginPlay()
{
	Super::BeginPlay();
	ApplyEngineMesh();
	AllPeople.AddUnique(this);
	WalkSpeed *= FMath::FRandRange(0.85f, 1.15f); // cada persona anda a su ritmo
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MaxStepHeight = FMath::Max(GetCharacterMovement()->MaxStepHeight, 70.0f);
}

void ACityPerson::EndPlay(const EEndPlayReason::Type Reason)
{
	AllPeople.Remove(this);
	Super::EndPlay(Reason);
}

void ACityPerson::SetRoute(ACityBuilding* InHome, ACityBuilding* InWork, ACityClock* InClock, const TArray<FVector>& InRouteToWork,
	const TArray<uint8>& InCrossAxis, ACityCrossings* InCrossings)
{
	Home = InHome;
	Work = InWork;
	Clock = InClock;
	Crossings = InCrossings;
	{
		// Franja propia en la acera: entre 1,2 m a un lado y 1,2 m al otro de la linea central de la acera.
		FRandomStream LaneRng(static_cast<int32>(GetUniqueID() * 7919u + 13u));
		LaneOffset = 0.f; // las rutas ya van libres por la manzana (FindFreePath); sin franja fija
		(void)LaneRng;
	}

	CrossAxisToWork = InCrossAxis;
	CrossAxisToHome.Reset();
	for (int32 I = CrossAxisToWork.Num() - 1; I >= 0; --I)
	{
		CrossAxisToHome.Add(CrossAxisToWork[I]);
	}

	RouteToWork = InRouteToWork;
	RouteToHome.Reset();
	for (int32 I = RouteToWork.Num() - 1; I >= 0; --I)
	{
		RouteToHome.Add(RouteToWork[I]);
	}

	MyWorkStart = WorkStartTime + FMath::FRandRange(-ScheduleVariation, ScheduleVariation);
	MyWorkEnd = WorkEndTime + FMath::FRandRange(-ScheduleVariation, ScheduleVariation);

	// Tiempo de viaje: longitud de la ruta / velocidad (+ margen) + espera media en cada cruce, pasado a horas del reloj.
	float Length = 0.f;
	for (int32 I = 1; I < RouteToWork.Num(); ++I)
	{
		Length += FVector::Dist2D(RouteToWork[I - 1], RouteToWork[I]);
	}
	int32 NumCross = 0;
	for (uint8 A : CrossAxisToWork) { if (A) { ++NumCross; } }
	const float WaitPerCross = Crossings ? Crossings->AverageWait() * 0.5f : 0.f;
	const float TravelSeconds = Length / FMath::Max(WalkSpeed, 1.f) * CommuteMargin + NumCross * WaitPerCross;
	const float HoursPerSecond = 24.f / FMath::Max(Clock ? Clock->DayDuration : 240.f, 1.f);
	TravelHours = FMath::Min(TravelSeconds * HoursPerSecond, 9.f);
	float Oversleep = 0.f;
	if (FMath::FRand() < LateChance)
	{
		Oversleep = FMath::FRandRange(0.25f, 0.6f) * TravelHours; // se queda dormido: tendra que correr
	}
	MyDepartToWork = FMath::Fmod(MyWorkStart - TravelHours + Oversleep + 24.f, 24.f);

	// Empieza dentro de casa.
	Target = EPlace::Home;
	LastPlace = EPlace::Home;
	bVisitsPark = false;
	bStopIsBuilding = false;
	bAtPark = false;
	bParkDone = false;
	bRunning = false;
	bMayRun = true;
	bWorkIsPark = false;
	CurrentRoute = nullptr;
	WaypointIndex = 0;
	StuckTimer = 0.f;
	bInside = true;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ACityPerson::SetParkGoer(const FVector& InFacing)
{
	bWorkIsPark = true;
	ParkFacing = InFacing.GetSafeNormal2D();
}

void ACityPerson::SetSchedule(float ArriveHour, float LeaveHour, bool bCanBeLate)
{
	bMayRun = bCanBeLate;
	MyWorkStart = FMath::Fmod(ArriveHour + 24.f, 24.f);
	MyWorkEnd = FMath::Fmod(LeaveHour + 24.f, 24.f);
	MyDepartToWork = FMath::Fmod(MyWorkStart - TravelHours + 24.f, 24.f);
	if (bCanBeLate && FMath::FRand() < LateChance)
	{
		MyDepartToWork = FMath::Fmod(MyDepartToWork + FMath::FRandRange(0.25f, 0.6f) * TravelHours, 24.f);
	}
}

void ACityPerson::SetParkVisit(const TArray<FVector>& InToPark, const TArray<uint8>& InAxisToPark,
	const TArray<FVector>& InParkToHome, const TArray<uint8>& InAxisParkToHome, const FVector& InFacing, float InStayHours, bool bInStopIsBuilding)
{
	if (InToPark.Num() < 2 || InParkToHome.Num() < 2)
	{
		return;
	}
	RouteToPark = InToPark;
	CrossAxisToPark = InAxisToPark;
	RouteParkToHome = InParkToHome;
	CrossAxisParkToHome = InAxisParkToHome;
	ParkFacing = InFacing.GetSafeNormal2D();
	ParkStayHours = FMath::Max(InStayHours, 0.1f);
	bVisitsPark = true;
	bStopIsBuilding = bInStopIsBuilding;
}

void ACityPerson::BeginTrip(EPlace Dest)
{
	if (DrivePhase == EDrive::Driving)
	{
		return; // va dentro del coche: el cambio de planes espera a que aparque
	}
	DrivePhase = EDrive::None;
	StandUp();
	UE_LOG(LogTemp, Verbose, TEXT("DBGSIT %s BeginTrip %d park=%d"), *GetName(), (int32)Dest, bWorkIsPark ? 1 : 0);
	Target = Dest;
	bAtPark = false;
	if (Dest == EPlace::Work)
	{
		bParkDone = false; // nuevo dia
	}
	else if (Dest == EPlace::Home && LastPlace == EPlace::Park)
	{
		bParkDone = true;
	}

	const TArray<FVector>* RoutePtr = &RouteToHome;
	const TArray<uint8>* AxisPtr = &CrossAxisToHome;
	if (Dest == EPlace::Work)
	{
		RoutePtr = &RouteToWork;
		AxisPtr = &CrossAxisToWork;
	}
	else if (Dest == EPlace::Park)
	{
		RoutePtr = &RouteToPark;
		AxisPtr = &CrossAxisToPark;
	}
	else if (LastPlace == EPlace::Park)
	{
		RoutePtr = &RouteParkToHome;
		AxisPtr = &CrossAxisParkToHome;
	}
	const TArray<FVector>& Route = *RoutePtr;
	if (Route.Num() < 2)
	{
		return;
	}
	CurrentRoute = &Route;
	CurrentAxis = AxisPtr;
	bCrossCommitted = false;
	StuckTimer = 0.f;

	// Conductor: ida al trabajo y vuelta del trabajo a casa en coche (sale del edificio, anda hasta el coche y se sube).
	const bool bCarTrip = CarId >= 0 && Traffic.IsValid() && bInside && !bSkipCarOnce
		&& (Dest == EPlace::Work || (Dest == EPlace::Home && LastPlace == EPlace::Work));
	bSkipCarOnce = false;
	if (bCarTrip)
	{
		DriveDestDoor = Route.Last();
		// Hasta la puerta del conductor: acera junto al coche, delante del coche y junto a la puerta (lado de la calzada).
		TArray<FVector> Access;
		float AccessYaw = 0.f;
		DriveRoute = { Route[0] };
		if (BuildCarAccessRoute(Access, AccessYaw)) { DriveRoute.Append(Access); }
		else { DriveRoute.Add(Traffic->GetCarDoorWorld(CarId)); }
		DriveAxis.Init(0, DriveRoute.Num() - 1);
		CurrentRoute = &DriveRoute;
		CurrentAxis = &DriveAxis;
		DrivePhase = EDrive::WalkToCar;
		SetActorLocation(Route[0] + FVector(0.f, 0.f, 100.f));
		SetActorHiddenInGame(false);
		SetActorEnableCollision(true);
		bInside = false;
		WaypointIndex = 1;
		LastPos = GetActorLocation();
		UpdateRunning();
		return;
	}

	if (bInside)
	{
		// Sale del edificio por la fachada.
		SetActorLocation(Route[0] + FVector(0.f, 0.f, 100.f));
		SetActorHiddenInGame(false);
		SetActorEnableCollision(true);
		bInside = false;
		WaypointIndex = 1;
	}
	else
	{
		// Cambio de planes por la calle: sigue por el punto de la nueva ruta mas cercano (sin esperar semaforo).
		bCrossCommitted = true;
		float Best = TNumericLimits<float>::Max();
		WaypointIndex = 1;
		for (int32 I = 1; I < Route.Num(); ++I)
		{
			const float D = FVector::DistSquared2D(Route[I], GetActorLocation());
			if (D < Best)
			{
				Best = D;
				WaypointIndex = I;
			}
		}
	}
	LastPos = GetActorLocation();
	UpdateRunning();
}

void ACityPerson::Arrive()
{
	if (DrivePhase == EDrive::WalkToCar)
	{
		// Junto a la puerta del conductor: se sube con la animacion; al acabar desaparece y el coche arranca.
		CurrentRoute = nullptr;
		CurrentAxis = nullptr;
		bRunning = false;
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
		TArray<FVector> Access;
		float AccessYaw = 0.f;
		if (CarGetInAnim && BuildCarAccessRoute(Access, AccessYaw))
		{
			StartCarAnim(true, Access.Last(), AccessYaw);
			return;
		}
		bInside = true;
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		if (Traffic.IsValid() && Traffic->StartDrive(CarId, DriveDestDoor, this))
		{
			DrivePhase = EDrive::Driving;
			return;
		}
		// No hay plaza libre: va andando desde casa como siempre.
		DrivePhase = EDrive::None;
		bSkipCarOnce = true;
		const EPlace Dest = Target;
		Target = LastPlace;
		BeginTrip(Dest);
		return;
	}
	if (DrivePhase == EDrive::WalkFromCar)
	{
		DrivePhase = EDrive::None; // ya en la puerta: entra como siempre
	}
	UE_LOG(LogTemp, Verbose, TEXT("DBGSIT %s Arrive target=%d park=%d"), *GetName(), (int32)Target, bWorkIsPark ? 1 : 0);
	LastPlace = Target;
	// Punto exacto donde acaba la ruta (delante del banco): se llega con cierto margen y se corrige al sentarse.
	const FVector RouteEnd = (CurrentRoute && CurrentRoute->Num() > 0) ? CurrentRoute->Last() : GetActorLocation();
	CurrentRoute = nullptr;
	CurrentAxis = nullptr;
	bRunning = false;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	if (Target == EPlace::Work && bWorkIsPark)
	{
		SitDown(RouteEnd); // su destino es un banco: se sienta y se queda hasta la hora de volver
		return;
	}

	if (Target == EPlace::Park)
	{
		bAtPark = true;
		ParkArrivalHour = Clock ? Clock->getHour() : 0.f;
		if (!bStopIsBuilding)
		{
			SitDown(RouteEnd); // se sienta en su banco, mirando al parque
			return;
		}
		// Casa de un vecino: entra y sale pasado su rato (cae al codigo de entrar en un edificio).
	}

	bInside = true;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ACityPerson::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	AnimateWalk();

	if (DrivePhase == EDrive::GettingIn || DrivePhase == EDrive::GettingOut)
	{
		UpdateCarAnim(DeltaTime);
		return;
	}
	if (DrivePhase == EDrive::Driving)
	{
		UpdateDriveSeat(); // va sentado en el coche hasta que aparca (OnCarParked)
		return;
	}

	if (!Home || !Work || !Clock)
	{
		return;
	}

	const float Hour = Clock->getHour();
	// Sale de casa MyDepartToWork (calculada para llegar a MyWorkStart) y vuelve a salir del trabajo a MyWorkEnd.
	const bool bWrap = MyDepartToWork > MyWorkEnd;
	const bool bWorkTime = bWrap ? (Hour >= MyDepartToWork || Hour < MyWorkEnd) : (Hour >= MyDepartToWork && Hour < MyWorkEnd);
	EPlace Desired = bWorkTime ? EPlace::Work : EPlace::Home;
	if (!bWorkTime && bVisitsPark && !bParkDone)
	{
		if (Target == EPlace::Park)
		{
			// Va hacia el banco, o ya esta en el: vuelve a casa cuando ha pasado su rato.
			const float Elapsed = FMath::Fmod(Hour - ParkArrivalHour + 24.f, 24.f);
			Desired = (bAtPark && Elapsed >= ParkStayHours) ? EPlace::Home : EPlace::Park;
		}
		else if (Target == EPlace::Work && LastPlace == EPlace::Work && bInside)
		{
			Desired = EPlace::Park; // acaba de salir del trabajo
		}
	}
	if (bSitting)
	{
		UpdateSit(DeltaTime);
	}
	if (Desired != Target)
	{
		if (bSitting)
		{
			StartStandUp(); // primero se levanta (MM_Stand_Up); cuando acaba, sale en el siguiente tick
		}
		else
		{
			BeginTrip(Desired);
		}
	}

	if (bSitting || bInside || !CurrentRoute || !CurrentRoute->IsValidIndex(WaypointIndex))
	{
		return;
	}

	const FVector Goal = (*CurrentRoute)[WaypointIndex];
	const bool bLast = (WaypointIndex == CurrentRoute->Num() - 1);

	// Cada persona va por su propia franja de la acera (no todas por el mismo hilo junto al bordillo): el punto al que
	// apunta se desplaza LaneOffset a la derecha del tramo. No en el primer/ultimo tramo (puertas) ni yendo al coche.
	const int32 SegIdx = WaypointIndex - 1;
	const bool bHasPrev = CurrentRoute->IsValidIndex(SegIdx);
	const bool bCrossSeg = CurrentAxis && CurrentAxis->IsValidIndex(SegIdx) && (*CurrentAxis)[SegIdx] != 0;
	const bool bLaneSeg = bHasPrev && SegIdx >= 1 && !bLast && !bCrossSeg && DrivePhase == EDrive::None;
	FVector SegRight = FVector::ZeroVector;
	if (bHasPrev)
	{
		FVector SegDir = Goal - (*CurrentRoute)[SegIdx];
		SegDir.Z = 0.f;
		SegRight = FVector::CrossProduct(FVector::UpVector, SegDir.GetSafeNormal());
	}
	const FVector Aim = bLaneSeg ? Goal + SegRight * LaneOffset : Goal;
	FVector ToGoal = Aim - GetActorLocation();
	ToGoal.Z = 0.f;

	if (ToGoal.SizeSquared() < FMath::Square(bLast ? WaypointRadius * 0.7f : WaypointRadius))
	{
		++WaypointIndex;
		StuckTimer = 0.f;
		bCrossCommitted = false;
		if (WaypointIndex >= CurrentRoute->Num())
		{
			Arrive();
		}
		else
		{
			UpdateRunning();
		}
		return;
	}

	// Paso de cebra: espera en el bordillo hasta que su semaforo este en verde y le de tiempo a cruzar.
	const int32 Seg = WaypointIndex - 1;
	if (!bCrossCommitted && CurrentAxis && CurrentAxis->IsValidIndex(Seg) && (*CurrentAxis)[Seg] != 0)
	{
		const float CrossSeconds = FVector::Dist2D((*CurrentRoute)[Seg], Goal) / FMath::Max(GetCharacterMovement()->MaxWalkSpeed, 1.f);
		if (!Crossings || Crossings->CanCross((*CurrentAxis)[Seg], CrossSeconds, (*CurrentRoute)[Seg]))
		{
			bCrossCommitted = true;
		}
		else
		{
			StuckTimer = 0.f;
			LastPos = GetActorLocation();
			// Espera mirando al semaforo del otro lado (si no lo encuentra, mira hacia donde va a cruzar).
			FVector Pole;
			FaceTowards((Crossings && Crossings->GetNearestPoleWorld(Goal, 600.f, Pole)) ? Pole : Goal, DeltaTime);
			return;
		}
	}

	FVector Move = AvoidPeople(ToGoal.GetSafeNormal(), Goal);
	if (bHasPrev && !SegRight.IsNearlyZero())
	{
		// Al apartarse para no chocar con alguien no se sale de su franja: nunca hacia la calzada ni fuera de la cebra.
		const float Off = FVector::DotProduct(GetActorLocation() - (*CurrentRoute)[SegIdx], SegRight);
		const float MaxOff = bCrossSeg ? 90.f : 130.f;
		const float Side = FVector::DotProduct(Move, SegRight);
		if (FMath::Abs(Off) > MaxOff && Side * Off > 0.f)
		{
			const FVector Kept = Move - SegRight * Side;
			Move = Kept.IsNearlyZero() ? ToGoal.GetSafeNormal() : Kept.GetSafeNormal();
		}
	}
	AddMovementInput(Move, 1.0f);

	// Atasco: si casi no avanza, salta al siguiente punto de la ruta para no quedarse bloqueado.
	StuckTimer += DeltaTime;
	if (StuckTimer >= StuckTime)
	{
		if (FVector::DistSquared2D(GetActorLocation(), LastPos) < FMath::Square(30.0f))
		{
			SetActorLocation(Goal + FVector(0.f, 0.f, 100.f));
		}
		LastPos = GetActorLocation();
		StuckTimer = 0.f;
	}
}

void ACityPerson::SetCar(ACityTraffic* InTraffic, int32 InCarId)
{
	Traffic = InTraffic;
	CarId = InTraffic ? InCarId : -1;
	if (InTraffic) { AddTickPrerequisiteActor(InTraffic); } // el coche se mueve antes y el conductor va sentado en su sitio
	DrivePhase = EDrive::None;
}

void ACityPerson::OnCarParked(const FVector& DoorWorld)
{
	if (DrivePhase != EDrive::Driving)
	{
		return;
	}
	// Se baja por la puerta del conductor (la animacion de subir, al reves) y luego va andando hasta la puerta del edificio.
	TArray<FVector> Access;
	float AccessYaw = 0.f;
	if (CarGetInAnim && BuildCarAccessRoute(Access, AccessYaw))
	{
		DriveRoute = { Access[2], Access[1], Access[0], DriveDestDoor };
		SetActorHiddenInGame(false);
		bInside = false;
		StartCarAnim(false, Access.Last(), AccessYaw);
		return;
	}
	DrivePhase = EDrive::WalkFromCar;
	DriveRoute = { DoorWorld, DriveDestDoor };
	DriveAxis = { 0 };
	CurrentRoute = &DriveRoute;
	CurrentAxis = &DriveAxis;
	SetActorLocation(DoorWorld + FVector(0.f, 0.f, 100.f));
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	bInside = false;
	bCrossCommitted = true;
	WaypointIndex = 1;
	StuckTimer = 0.f;
	LastPos = GetActorLocation();
	UpdateRunning();
}

bool ACityPerson::BuildCarAccessRoute(TArray<FVector>& OutPath, float& OutYaw) const
{
	return Traffic.IsValid() && Traffic->GetCarAccess(CarId, OutPath, OutYaw) && OutPath.Num() == 3;
}

void ACityPerson::StartCarAnim(bool bGetIn, const FVector& DoorWorld, float Yaw)
{
	// De pie junto a la puerta, mirando al morro: la animacion lleva al personaje hasta el asiento (o, al reves, del asiento a aqui).
	DrivePhase = bGetIn ? EDrive::GettingIn : EDrive::GettingOut;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	SetActorEnableCollision(false);
	AnimState = -1;
	CarAlignTo = DoorWorld + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	CarAlignToYaw = Yaw;
	CarSeatDrop = ComputeSeatDrop();

	if (bGetIn)
	{
		// Primero se coloca: da los ultimos pasos hasta la puerta y se gira hacia el coche sin saltos.
		CarAlignFrom = GetActorLocation();
		CarAlignFromYaw = GetActorRotation().Yaw;
		const float Dist = FVector::Dist2D(CarAlignFrom, CarAlignTo);
		const float Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(CarAlignFromYaw, CarAlignToYaw));
		CarAlignDuration = FMath::Clamp(Dist / 140.f + Turn / 260.f, 0.25f, 1.4f);
		CarAlignTime = 0.f;
		bCarAligning = true;
		if (USkeletalMeshComponent* Sk = GetMesh())
		{
			UAnimSequence* Step = (Dist > 25.f && WalkAnim) ? WalkAnim.Get() : (IdleAnim ? IdleAnim.Get() : WalkAnim.Get());
			if (Step)
			{
				Sk->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				Sk->PlayAnimation(Step, true);
				Sk->SetPlayRate(Step == WalkAnim ? FMath::Clamp(Dist / CarAlignDuration / FMath::Max(WalkAnimSpeed, 1.f), 0.4f, 1.2f) : 1.f);
			}
		}
		return;
	}
	PlayCarClip(false);
}

void ACityPerson::PlayCarClip(bool bGetIn)
{
	bCarAligning = false;
	bCarClipForward = bGetIn;
	SetActorLocation(CarAlignTo - FVector(0.f, 0.f, bGetIn ? 0.f : CarSeatDrop));
	SetActorRotation(FRotator(0.f, CarAlignToYaw, 0.f));
	CarAnimTimer = CarGetInAnim->GetPlayLength();
	if (USkeletalMeshComponent* Sk = GetMesh())
	{
		Sk->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Sk->PlayAnimation(CarGetInAnim.Get(), false);
		if (!bGetIn)
		{
			Sk->SetPosition(CarAnimTimer, false);
			Sk->SetPlayRate(-1.f);
		}
		else
		{
			Sk->SetPlayRate(1.f);
		}
	}
}

void ACityPerson::UpdateCarAnim(float DeltaTime)
{
	if (bCarAligning)
	{
		CarAlignTime += DeltaTime;
		const float A = FMath::Clamp(CarAlignTime / FMath::Max(CarAlignDuration, 0.01f), 0.f, 1.f);
		const float E = A * A * (3.f - 2.f * A); // arranca y llega suave
		SetActorLocation(FMath::Lerp(CarAlignFrom, CarAlignTo, E));
		SetActorRotation(FRotator(0.f, CarAlignFromYaw + FMath::FindDeltaAngleDegrees(CarAlignFromYaw, CarAlignToYaw) * E, 0.f));
		if (A >= 1.f) { PlayCarClip(true); }
		return;
	}
	CarAnimTimer -= DeltaTime;
	{
		// La animacion sube al personaje 68 cm (es de un vehiculo alto): se le va bajando a la vez que se sube,
		// para que acabe con la cadera en el asiento y la cabeza dentro del coche.
		const float Len = FMath::Max(CarGetInAnim->GetPlayLength(), 0.01f);
		const float ClipPos = bCarClipForward ? Len - FMath::Max(CarAnimTimer, 0.f) : FMath::Max(CarAnimTimer, 0.f);
		const float F = FMath::SmoothStep(0.25f, 0.62f, ClipPos / Len);
		SetActorLocation(CarAlignTo - FVector(0.f, 0.f, CarSeatDrop * F));
	}
	if (CarAnimTimer > 0.f)
	{
		return;
	}

	if (DrivePhase == EDrive::GettingIn)
	{
		// Ya sentado: se queda en el asiento (ultima postura de la animacion) y el coche arranca hacia una plaza junto al destino.
		bInside = true;
		if (Traffic.IsValid() && Traffic->StartDrive(CarId, DriveDestDoor, this))
		{
			DrivePhase = EDrive::Driving;
			if (USkeletalMeshComponent* Sk = GetMesh())
			{
				Sk->SetPosition(CarGetInAnim->GetPlayLength(), false);
				Sk->SetPlayRate(0.f);
			}
			UpdateDriveSeat();
			return;
		}
		// No hay plaza libre: se baja y va andando como siempre.
		if (USkeletalMeshComponent* Sk = GetMesh()) { Sk->SetPlayRate(1.f); }
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		SetActorHiddenInGame(true);
		DrivePhase = EDrive::None;
		bSkipCarOnce = true;
		const EPlace Dest = Target;
		Target = LastPlace;
		BeginTrip(Dest);
		return;
	}
	if (USkeletalMeshComponent* Sk = GetMesh()) { Sk->SetPlayRate(1.f); }
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SetActorLocation(CarAlignTo);

	// Ya fuera del coche: va andando hasta la puerta del edificio.
	DrivePhase = EDrive::WalkFromCar;
	DriveAxis.Init(0, DriveRoute.Num() - 1);
	CurrentRoute = &DriveRoute;
	CurrentAxis = &DriveAxis;
	SetActorEnableCollision(true);
	bCrossCommitted = true;
	WaypointIndex = 1;
	StuckTimer = 0.f;
	LastPos = GetActorLocation();
	UpdateRunning();
}

float ACityPerson::ComputeSeatDrop() const
{
	FVector Ground;
	float Yaw = 0.f, SeatH = 55.f;
	if (Traffic.IsValid()) { Traffic->GetCarSeat(CarId, Ground, Yaw, SeatH); }
	return FMath::Max(CarAnimSeatHeight - SeatH, 0.f);
}

void ACityPerson::UpdateDriveSeat()
{
	FVector Ground;
	float Yaw = 0.f, SeatH = 55.f;
	if (!CarGetInAnim || !Traffic.IsValid() || !Traffic->GetCarSeat(CarId, Ground, Yaw, SeatH)) { return; }
	// Mismo sitio relativo al coche en el que acaba la animacion de subir: la postura final lo deja en el asiento del conductor.
	const FRotator Rot(0.f, Yaw, 0.f);
	const float Drop = FMath::Max(CarAnimSeatHeight - SeatH, 0.f);
	const FVector Loc = Ground + Rot.RotateVector(CarAnimStartOffset)
		+ FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Drop);
	SetActorLocationAndRotation(Loc, Rot);
	SetActorHiddenInGame(false);
}

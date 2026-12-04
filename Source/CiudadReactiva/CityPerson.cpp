#include "CityPerson.h"
#include "CityBuilding.h"
#include "CityClock.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "CityCrossings.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"


ACityPerson::ACityPerson()
{
	PrimaryActorTick.bCanEverTick = true;

	// Se mantiene el AIController: el CharacterMovement solo simula si tiene controlador.
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;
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
		bPlayingWalk = !IdleAnim;
	}
}

void ACityPerson::AnimateWalk()
{
	USkeletalMeshComponent* Sk = GetMesh();
	if (!Sk || !(IdleAnim || WalkAnim))
	{
		return;
	}

	const float Speed = GetVelocity().Size2D();
	const bool bWalk = Speed > 20.f && WalkAnim;
	UAnimSequence* Wanted = bWalk ? WalkAnim.Get() : (IdleAnim ? IdleAnim.Get() : WalkAnim.Get());
	if (bWalk != bPlayingWalk || Sk->GetSingleNodeInstance() == nullptr)
	{
		Sk->PlayAnimation(Wanted, true);
		bPlayingWalk = bWalk;
	}
	if (bWalk)
	{
		Sk->SetPlayRate(FMath::Clamp(Speed / FMath::Max(WalkAnimSpeed, 1.f), 0.5f, 4.f));
	}
}

void ACityPerson::BeginPlay()
{
	Super::BeginPlay();
	ApplyEngineMesh();
	WalkSpeed *= FMath::FRandRange(0.85f, 1.15f); // cada persona anda a su ritmo
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MaxStepHeight = FMath::Max(GetCharacterMovement()->MaxStepHeight, 70.0f);
}

void ACityPerson::SetRoute(ACityBuilding* InHome, ACityBuilding* InWork, ACityClock* InClock, const TArray<FVector>& InRouteToWork,
	const TArray<uint8>& InCrossAxis, ACityCrossings* InCrossings)
{
	Home = InHome;
	Work = InWork;
	Clock = InClock;
	Crossings = InCrossings;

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
	const float TravelHours = FMath::Min(TravelSeconds * HoursPerSecond, 9.f);
	MyDepartToWork = FMath::Fmod(MyWorkStart - TravelHours + 24.f, 24.f);

	// Empieza dentro de casa.
	bHeadingToWork = false;
	CurrentRoute = nullptr;
	WaypointIndex = 0;
	StuckTimer = 0.f;
	bInside = true;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ACityPerson::BeginTrip(bool bToWork)
{
	bHeadingToWork = bToWork;
	const TArray<FVector>& Route = bToWork ? RouteToWork : RouteToHome;
	if (Route.Num() < 2)
	{
		return;
	}
	CurrentRoute = &Route;
	CurrentAxis = bToWork ? &CrossAxisToWork : &CrossAxisToHome;
	bCrossCommitted = false;
	StuckTimer = 0.f;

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
}

void ACityPerson::Arrive()
{
	bInside = true;
	CurrentRoute = nullptr;
	CurrentAxis = nullptr;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ACityPerson::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	AnimateWalk();

	if (!Home || !Work || !Clock)
	{
		return;
	}

	const float Hour = Clock->getHour();
	// Sale de casa MyDepartToWork (calculada para llegar a MyWorkStart) y vuelve a salir del trabajo a MyWorkEnd.
	const bool bWrap = MyDepartToWork > MyWorkEnd;
	const bool bWorkTime = bWrap ? (Hour >= MyDepartToWork || Hour < MyWorkEnd) : (Hour >= MyDepartToWork && Hour < MyWorkEnd);
	if (bWorkTime != bHeadingToWork)
	{
		BeginTrip(bWorkTime);
	}

	if (bInside || !CurrentRoute || !CurrentRoute->IsValidIndex(WaypointIndex))
	{
		return;
	}

	const FVector Goal = (*CurrentRoute)[WaypointIndex];
	FVector ToGoal = Goal - GetActorLocation();
	ToGoal.Z = 0.f;

	const bool bLast = (WaypointIndex == CurrentRoute->Num() - 1);
	if (ToGoal.SizeSquared() < FMath::Square(bLast ? WaypointRadius * 0.7f : WaypointRadius))
	{
		++WaypointIndex;
		StuckTimer = 0.f;
		bCrossCommitted = false;
		if (WaypointIndex >= CurrentRoute->Num())
		{
			Arrive();
		}
		return;
	}

	// Paso de cebra: espera en el bordillo hasta que su semaforo este en verde y le de tiempo a cruzar.
	const int32 Seg = WaypointIndex - 1;
	if (!bCrossCommitted && CurrentAxis && CurrentAxis->IsValidIndex(Seg) && (*CurrentAxis)[Seg] != 0)
	{
		const float CrossSeconds = FVector::Dist2D((*CurrentRoute)[Seg], Goal) / FMath::Max(WalkSpeed, 1.f);
		if (!Crossings || Crossings->CanCross((*CurrentAxis)[Seg], CrossSeconds))
		{
			bCrossCommitted = true;
		}
		else
		{
			StuckTimer = 0.f;
			LastPos = GetActorLocation();
			return;
		}
	}

	AddMovementInput(ToGoal.GetSafeNormal(), 1.0f);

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

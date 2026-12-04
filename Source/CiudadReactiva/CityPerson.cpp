#include "CityPerson.h"
#include "CityBuilding.h"
#include "CityClock.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "CityCrossings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Components/SceneComponent.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	// Manny de la plantilla Third Person (si no esta en el proyecto, no pasa nada: se queda la figura basica).
	static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> MannyMesh(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> MannyIdle(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> MannyWalk(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
	PersonMesh = MannyMesh.Get();
	IdleAnim = MannyIdle.Get();
	WalkAnim = MannyWalk.Get();

	USceneComponent* Capsule = GetCapsuleComponent();

	auto MakePart = [&](const TCHAR* Name, USceneComponent* Parent, UStaticMesh* PartMesh, const FVector& Loc, const FVector& Scale) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* P = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		P->SetupAttachment(Parent);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetCanEverAffectNavigation(false);
		P->SetCastShadow(true);
		P->SetRelativeLocation(Loc);
		P->SetRelativeScale3D(Scale);
		if (PartMesh) { P->SetStaticMesh(PartMesh); }
		return P;
	};
	auto MakePivot = [&](const TCHAR* Name, const FVector& Loc) -> USceneComponent*
	{
		USceneComponent* P = CreateDefaultSubobject<USceneComponent>(Name);
		P->SetupAttachment(Capsule);
		P->SetRelativeLocation(Loc);
		return P;
	};

	UStaticMesh* Cyl = CylinderMesh.Succeeded() ? CylinderMesh.Object : nullptr;
	UStaticMesh* Cube = CubeMesh.Succeeded() ? CubeMesh.Object : nullptr;
	UStaticMesh* Sphere = SphereMesh.Succeeded() ? SphereMesh.Object : nullptr;

	// Figura humana (~1.7 m) montada con formas basicas; la capsula mide 88 de radio vertical, los pies estan en z=-88.
	Body = MakePart(TEXT("Body"), Capsule, Cube, FVector(0.f, 0.f, 25.f), FVector(0.25f, 0.42f, 0.65f));
	Head = MakePart(TEXT("Head"), Capsule, Sphere, FVector(0.f, 0.f, 72.f), FVector(0.23f));
	HipL = MakePivot(TEXT("HipL"), FVector(0.f, -11.f, -8.f));
	HipR = MakePivot(TEXT("HipR"), FVector(0.f, 11.f, -8.f));
	ShoulderL = MakePivot(TEXT("ShoulderL"), FVector(0.f, -27.f, 52.f));
	ShoulderR = MakePivot(TEXT("ShoulderR"), FVector(0.f, 27.f, 52.f));
	LegL = MakePart(TEXT("LegL"), HipL, Cyl, FVector(0.f, 0.f, -40.f), FVector(0.17f, 0.17f, 0.8f));
	LegR = MakePart(TEXT("LegR"), HipR, Cyl, FVector(0.f, 0.f, -40.f), FVector(0.17f, 0.17f, 0.8f));
	ArmL = MakePart(TEXT("ArmL"), ShoulderL, Cyl, FVector(0.f, 0.f, -26.f), FVector(0.11f, 0.11f, 0.55f));
	ArmR = MakePart(TEXT("ArmR"), ShoulderR, Cyl, FVector(0.f, 0.f, -26.f), FVector(0.11f, 0.11f, 0.55f));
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
	bUsingSkeletal = true;

	// Se oculta la figura de formas basicas.
	for (UStaticMeshComponent* P : { Body.Get(), Head.Get(), LegL.Get(), LegR.Get(), ArmL.Get(), ArmR.Get() })
	{
		if (P) { P->SetVisibility(false); }
	}
}

void ACityPerson::AnimateWalk(float DeltaTime)
{
	if (bUsingSkeletal)
	{
		USkeletalMeshComponent* Sk = GetMesh();
		const float Speed = GetVelocity().Size2D();
		const bool bWalk = Speed > 20.f && WalkAnim;
		if (Sk && (IdleAnim || WalkAnim))
		{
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
		return;
	}

	const float Speed = GetVelocity().Size2D();
	const float Alpha = FMath::Clamp(Speed / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
	WalkPhase += Speed * DeltaTime * 0.025f;
	const float Swing = FMath::Sin(WalkPhase) * 38.f * Alpha;
	if (HipL) { HipL->SetRelativeRotation(FRotator(Swing, 0.f, 0.f)); }
	if (HipR) { HipR->SetRelativeRotation(FRotator(-Swing, 0.f, 0.f)); }
	if (ShoulderL) { ShoulderL->SetRelativeRotation(FRotator(-Swing * 0.8f, 0.f, 0.f)); }
	if (ShoulderR) { ShoulderR->SetRelativeRotation(FRotator(Swing * 0.8f, 0.f, 0.f)); }
}

void ACityPerson::BeginPlay()
{
	Super::BeginPlay();
	ApplyEngineMesh();
	WalkSpeed *= FMath::FRandRange(0.85f, 1.15f); // cada persona anda a su ritmo
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MaxStepHeight = FMath::Max(GetCharacterMovement()->MaxStepHeight, 70.0f);

	// Colores al azar (camiseta, pantalon, piel) con el material de la ciudad, que tiene el parametro "Color".
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Building.M_Building")))
	{
		auto Tint = [&](UStaticMeshComponent* Comp, const FLinearColor& Col)
		{
			if (!Comp) { return; }
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
			M->SetVectorParameterValue(TEXT("Color"), Col);
			Comp->SetMaterial(0, M);
		};
		const FLinearColor Shirts[] = { FLinearColor(0.8f, 0.1f, 0.1f), FLinearColor(0.1f, 0.3f, 0.8f), FLinearColor(0.1f, 0.6f, 0.2f),
			FLinearColor(0.9f, 0.7f, 0.1f), FLinearColor(0.6f, 0.2f, 0.7f), FLinearColor(0.9f, 0.9f, 0.9f), FLinearColor(0.95f, 0.4f, 0.1f) };
		const FLinearColor Pants[] = { FLinearColor(0.05f, 0.07f, 0.2f), FLinearColor(0.1f, 0.1f, 0.1f), FLinearColor(0.25f, 0.18f, 0.1f), FLinearColor(0.3f, 0.3f, 0.32f) };
		const FLinearColor Skins[] = { FLinearColor(0.8f, 0.6f, 0.45f), FLinearColor(0.55f, 0.37f, 0.25f), FLinearColor(0.9f, 0.75f, 0.62f), FLinearColor(0.35f, 0.22f, 0.15f) };
		const FLinearColor Shirt = Shirts[FMath::RandRange(0, UE_ARRAY_COUNT(Shirts) - 1)];
		const FLinearColor Pant = Pants[FMath::RandRange(0, UE_ARRAY_COUNT(Pants) - 1)];
		const FLinearColor Skin = Skins[FMath::RandRange(0, UE_ARRAY_COUNT(Skins) - 1)];
		Tint(Body, Shirt);
		Tint(ArmL, Shirt);
		Tint(ArmR, Shirt);
		Tint(LegL, Pant);
		Tint(LegR, Pant);
		Tint(Head, Skin);
	}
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

	AnimateWalk(DeltaTime);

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

void ACityPerson::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
}

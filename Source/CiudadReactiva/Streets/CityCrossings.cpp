#include "Streets/CityCrossings.h"
#include "Sidewalk/CitySidewalk.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void Setup(UInstancedStaticMeshComponent* C, USceneComponent* Root, UStaticMesh* Mesh)
	{
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		if (Mesh) { C->SetStaticMesh(Mesh); }
	}

	void Paint(TObjectPtr<UMaterialInstanceDynamic>& MID, UPrimitiveComponent* Comp, const FLinearColor& Color)
	{
		if (!Comp) { return; }
		if (!MID || Comp->GetMaterial(0) != MID.Get())
		{
			MID = Comp->CreateAndSetMaterialInstanceDynamic(0);
		}
		if (MID) { MID->SetVectorParameterValue(TEXT("Color"), Color); }
	}
}

ACityCrossings::ACityCrossings()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> BaseMaterial(TEXT("/Game/Materials/M_Building.M_Building"));

	Stripes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Stripes"));
	Underlay = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Underlay"));
	Poles = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Poles"));
	LampsX = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LampsX"));
	LampsY = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LampsY"));

	UStaticMesh* Cube = CubeMesh.Succeeded() ? CubeMesh.Object : nullptr;
	UStaticMesh* Cyl = CylinderMesh.Succeeded() ? CylinderMesh.Object : nullptr;
	Setup(Stripes, Root, Cube);
	Setup(Underlay, Root, Cube);
	Setup(Poles, Root, Cyl);
	Setup(LampsX, Root, Cube);
	Setup(LampsY, Root, Cube);

	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	ColorMaterial = BaseMaterial.Get();
	if (ColorMaterial)
	{
		for (UInstancedStaticMeshComponent* C : { Stripes.Get(), Poles.Get(), LampsX.Get(), LampsY.Get() })
		{
			C->SetMaterial(0, ColorMaterial);
		}
	}
	// Las marcas del suelo usan el material basico del motor (parametro "Color"), que siempre funciona con instancias.
	if (UMaterialInterface* Shape = ShapeMaterial.Get())
	{
		Stripes->SetMaterial(0, Shape);
		Underlay->SetMaterial(0, Shape);
	}
}

void ACityCrossings::Build(const FCitySidewalkNetwork& Network, float WalkInset, float SidewalkHeight, float MarkHeight)
{
	Stripes->ClearInstances();
	Underlay->ClearInstances();
	Poles->ClearInstances();
	PoleSpots.Reset();
	LampsX->ClearInstances();
	LampsY->ClearInstances();

	TArray<FCitySidewalkNetwork::FCrossing> Crossings;
	Network.GetCrossings(Crossings);

	const float BarWidth = 50.f;
	const float BarPitch = 100.f;
	const float BandLen = 220.f;                      // largo de las barras: corto para no invadir el cruce de calles
	const float PoleSide = 0.5f * BandLen + 70.f;      // el poste va a un lado de la cebra (hacia dentro de la manzana, lejos de la esquina), no en su centro
	const float PoleBack = 40.f;                      // el poste se retira un poco de la linea por la que camina la gente
	const float PoleHeight = 330.f;

	for (const FCitySidewalkNetwork::FCrossing& C : Crossings)
	{
		const FVector2D Dir = (C.B - C.A).GetSafeNormal();
		if (Dir.IsNearlyZero()) { continue; }
		const FVector2D Perp(-Dir.Y, Dir.X);
		const float Dist = FVector2D::Distance(C.A, C.B);
		const float RoadLen = FMath::Max(Dist - 2.f * WalkInset, 100.f); // de bordillo a bordillo
		const FVector2D Mid = (C.A + C.B) * 0.5f;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));

		// Cebra: barras largas en el sentido del trafico (perpendiculares a la marcha del peaton) y repetidas a lo ancho de la calzada.
		const int32 NumAcross = FMath::Max(1, FMath::FloorToInt((RoadLen - BarPitch) / BarPitch));
		// Base de asfalto oscuro bajo la cebra (la calzada es muy clara y el blanco se perderia).
		Underlay->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(Mid.X, Mid.Y, MarkHeight),
			FVector((NumAcross * BarPitch + 20.f) / 100.f, (BandLen + 40.f) / 100.f, 0.04f)));
		for (int32 K = 0; K < NumAcross; ++K)
		{
			const float Off = (K - 0.5f * (NumAcross - 1)) * BarPitch;
			const FVector2D P = Mid + Dir * Off;
			Stripes->AddInstance(FTransform(FRotator(0.f, Yaw + 90.f, 0.f), FVector(P.X, P.Y, MarkHeight + 3.f),
				FVector(BandLen / 100.f, BarWidth / 100.f, 0.04f)));
		}

		// Linea de parada de los coches que llegan desde el interior de la calle (el lado del cruce de calles no lleva).
		{
			const FVector2D P = Mid + C.Inward * (0.5f * BandLen + 120.f);
			Stripes->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, MarkHeight),
				FVector(RoadLen * 0.92f / 100.f, 0.35f, 0.04f)));
			Underlay->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, MarkHeight - 3.f),
				FVector(RoadLen * 0.94f / 100.f, 0.55f, 0.04f)));
		}

		// Semaforo peatonal en cada extremo, en la acera.
		for (int32 EndIdx = 0; EndIdx < 2; ++EndIdx)
		{
			// Extremo del cruce.
			const FVector2D End = (EndIdx == 0) ? C.A : C.B;
			const FVector2D ToRoad = (EndIdx == 0) ? Dir : -Dir;
			// Junto al borde de la cebra, del lado de dentro de la manzana, lejos de la esquina.
			const FVector2D P = End - ToRoad * PoleBack + C.Inward * PoleSide;
			PoleSpots.Add(P);
			Poles->AddInstance(FTransform(FRotator::ZeroRotator, FVector(P.X, P.Y, SidewalkHeight + PoleHeight * 0.5f),
				FVector(0.15f, 0.15f, PoleHeight / 100.f)));
			UInstancedStaticMeshComponent* Lamps = (C.Axis == 1) ? LampsX.Get() : LampsY.Get();
			Lamps->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, SidewalkHeight + PoleHeight + 25.f),
				FVector(0.3f, 0.3f, 0.5f)));
		}
	}

	UE_LOG(LogTemp, Log, TEXT("CityCrossings: %d cruces, %d marcas, %d postes"), Crossings.Num(), Stripes->GetInstanceCount(), Poles->GetInstanceCount());
	Paint(UnderlayMID, Underlay, FLinearColor(0.04f, 0.04f, 0.045f));
	Paint(StripeMID, Stripes, FLinearColor(1.6f, 1.6f, 1.6f));
	Paint(PoleMID, Poles, FLinearColor(0.08f, 0.08f, 0.08f));
	LastState = -1;
	UpdateLamps();
}

bool ACityCrossings::IsGreen(uint8 Axis, float& OutRemaining) const
{
	const UWorld* World = GetWorld();
	const float Half = GreenTime + ClearTime;
	const float Cycle = 2.f * Half;
	const float T = FMath::Fmod(World ? World->GetTimeSeconds() : 0.f, Cycle);
	const float Start = (Axis == 1) ? 0.f : Half;
	const float Local = T - Start;
	if (Local >= 0.f && Local < GreenTime)
	{
		OutRemaining = GreenTime - Local;
		return true;
	}
	OutRemaining = 0.f;
	return false;
}

bool ACityCrossings::GetNearestPoleWorld(const FVector& WorldPos, float MaxDist, FVector& OutPole) const
{
	const FTransform T = GetActorTransform();
	float Best = FMath::Square(MaxDist);
	bool bFound = false;
	for (const FVector2D& P : PoleSpots)
	{
		const FVector W = T.TransformPosition(FVector(P.X, P.Y, 0.f));
		const float D = FVector::DistSquared2D(W, WorldPos);
		if (D < Best)
		{
			Best = D;
			OutPole = W;
			bFound = true;
		}
	}
	return bFound;
}

bool ACityCrossings::CanCross(uint8 Axis, float CrossSeconds) const
{
	float Remaining = 0.f;
	if (!IsGreen(Axis, Remaining))
	{
		return false;
	}
	// No salir en los ultimos segundos del verde si no da tiempo a cruzar.
	return Remaining >= FMath::Min(CrossSeconds, GreenTime * 0.6f);
}

void ACityCrossings::UpdateLamps()
{
	float R = 0.f;
	const bool bX = IsGreen(1, R);
	const bool bY = IsGreen(2, R);
	const int32 State = (bX ? 1 : 0) | (bY ? 2 : 0);
	if (State == LastState) { return; }
	LastState = State;
	const FLinearColor Green(0.f, 1.f, 0.1f), Red(1.f, 0.05f, 0.02f);
	Paint(LampXMID, LampsX, bX ? Green : Red);
	Paint(LampYMID, LampsY, bY ? Green : Red);
}

void ACityCrossings::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateLamps();
}

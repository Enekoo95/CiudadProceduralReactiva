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

void ACityCrossings::Build(const FCitySidewalkNetwork& Network, float WalkInset, float SidewalkHeight, float MarkHeight,
	const TFunction<float(const FVector2D&)>& HeightFn)
{
	auto ZAt = [&HeightFn](const FVector2D& P) { return HeightFn ? HeightFn(P) : 0.f; };
	// Inclinacion del suelo en P (para que las marcas pintadas sigan la pendiente de la calle).
	auto TiltAt = [&HeightFn](const FVector2D& P)
	{
		if (!HeightFn) { return FQuat::Identity; }
		const float D = 100.f;
		const float DX = (HeightFn(P + FVector2D(D, 0.f)) - HeightFn(P - FVector2D(D, 0.f))) / (2.f * D);
		const float DY = (HeightFn(P + FVector2D(0.f, D)) - HeightFn(P - FVector2D(0.f, D))) / (2.f * D);
		return FQuat::FindBetweenNormals(FVector::UpVector, FVector(-DX, -DY, 1.f).GetSafeNormal());
	};

	Stripes->ClearInstances();
	Underlay->ClearInstances();
	Poles->ClearInstances();
	PoleSpots.Reset();
	PoleAxes.Reset();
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
	const float MinCrosswalkSpacing = 600.f;          // distancia minima entre dos pasos de cebra del mismo eje (6 m)
	const float MinPoleSpacing = 250.f;               // distancia minima entre dos postes (2,5 m): solo se comparten los que casi coinciden

	TArray<FVector2D> PaintedMid[2];

	for (const FCitySidewalkNetwork::FCrossing& C : Crossings)
	{
		const FVector2D Dir = (C.B - C.A).GetSafeNormal();
		if (Dir.IsNearlyZero()) { continue; }
		const FVector2D Perp(-Dir.Y, Dir.X);
		const float Dist = FVector2D::Distance(C.A, C.B);
		const float RoadLen = FMath::Max(Dist - 2.f * WalkInset, 100.f); // de bordillo a bordillo
		const FVector2D Mid = (C.A + C.B) * 0.5f;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));

		// Si hay otra cebra del mismo eje a menos de MinCrosswalkSpacing (calles estrechas: las de cada lado del cruce quedan pegadas),
		// no se pinta una segunda: se queda una sola. Los postes y lamparas se siguen colocando abajo.
		bool bDuplicateCrosswalk = false;
		for (const FVector2D& Other : PaintedMid[FMath::Clamp(C.Axis, 0, 1)])
		{
			if (FVector2D::DistSquared(Other, Mid) < MinCrosswalkSpacing * MinCrosswalkSpacing) { bDuplicateCrosswalk = true; break; }
		}
		if (!bDuplicateCrosswalk)
		{
			PaintedMid[FMath::Clamp(C.Axis, 0, 1)].Add(Mid);
			// Cebra: barras largas en el sentido del trafico (perpendiculares a la marcha del peaton) y repetidas a lo ancho de la calzada.
			const int32 NumAcross = FMath::Max(1, FMath::FloorToInt((RoadLen - BarPitch) / BarPitch));
			// Base de asfalto oscuro bajo la cebra (la calzada es muy clara y el blanco se perderia).
			Underlay->AddInstance(FTransform(TiltAt(Mid) * FRotator(0.f, Yaw, 0.f).Quaternion(), FVector(Mid.X, Mid.Y, ZAt(Mid) + MarkHeight),
				FVector((NumAcross * BarPitch + 20.f) / 100.f, (BandLen + 40.f) / 100.f, 0.04f)));
			for (int32 K = 0; K < NumAcross; ++K)
			{
				const float Off = (K - 0.5f * (NumAcross - 1)) * BarPitch;
				const FVector2D P = Mid + Dir * Off;
				Stripes->AddInstance(FTransform(TiltAt(P) * FRotator(0.f, Yaw + 90.f, 0.f).Quaternion(), FVector(P.X, P.Y, ZAt(P) + MarkHeight + 3.f),
					FVector(BandLen / 100.f, BarWidth / 100.f, 0.04f)));
			}

			// Linea de parada de los coches que llegan desde el interior de la calle (el lado del cruce de calles no lleva).
			{
				const FVector2D P = Mid + C.Inward * (0.5f * BandLen + 120.f);
				Stripes->AddInstance(FTransform(TiltAt(P) * FRotator(0.f, Yaw, 0.f).Quaternion(), FVector(P.X, P.Y, ZAt(P) + MarkHeight),
					FVector(RoadLen * 0.92f / 100.f, 0.35f, 0.04f)));
				Underlay->AddInstance(FTransform(TiltAt(P) * FRotator(0.f, Yaw, 0.f).Quaternion(), FVector(P.X, P.Y, ZAt(P) + MarkHeight - 3.f),
					FVector(RoadLen * 0.94f / 100.f, 0.55f, 0.04f)));
			}

		}

		// Semaforo peatonal en cada extremo, en la acera.
		for (int32 EndIdx = 0; EndIdx < 2; ++EndIdx)
		{
			// Extremo del cruce.
			const FVector2D End = (EndIdx == 0) ? C.A : C.B;
			const FVector2D ToRoad = (EndIdx == 0) ? Dir : -Dir;
			// Junto al borde de la cebra, del lado de dentro de la manzana, lejos de la esquina.
			const FVector2D P = End - ToRoad * PoleBack + C.Inward * PoleSide;
			UInstancedStaticMeshComponent* Lamps = (C.Axis == 1) ? LampsX.Get() : LampsY.Get();

			// Si ya hay un poste muy cerca (aceras cortas, esquinas, calles estrechas) no se pone otro: se comparte,
			// y solo se le añade la lampara de este cruce si ese eje aun no la tiene (cada cruce necesita su propio color).
			int32 Existing = INDEX_NONE;
			for (int32 I = 0; I < PoleSpots.Num(); ++I)
			{
				if (FVector2D::DistSquared(PoleSpots[I], P) < MinPoleSpacing * MinPoleSpacing) { Existing = I; break; }
			}
			if (Existing == INDEX_NONE)
			{
				Existing = PoleSpots.Add(P);
				PoleAxes.Add(0);
				Poles->AddInstance(FTransform(FRotator::ZeroRotator, FVector(P.X, P.Y, ZAt(P) + SidewalkHeight + PoleHeight * 0.5f),
					FVector(0.15f, 0.15f, PoleHeight / 100.f)));
			}
			const int32 AxisBit = 1 << FMath::Clamp(C.Axis, 0, 1);
			if (!(PoleAxes[Existing] & AxisBit))
			{
				PoleAxes[Existing] |= AxisBit;
				const FVector2D LampPos = PoleSpots[Existing];
				// Con dos lamparas en un poste, cada una se adelanta un poco hacia su cruce para que no se solapen.
				const FVector2D Shift = (PoleAxes[Existing] == 3) ? ToRoad * 25.f : FVector2D::ZeroVector;
				Lamps->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(LampPos.X + Shift.X, LampPos.Y + Shift.Y, ZAt(LampPos) + SidewalkHeight + PoleHeight + 25.f),
					FVector(0.3f, 0.3f, 0.5f)));
			}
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

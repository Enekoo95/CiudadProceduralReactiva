#include "Props/CityBenches.h"

#include "Layout/CityLayout.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ACityBenches::ACityBenches()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

UInstancedStaticMeshComponent* ACityBenches::MakeISM(const FLinearColor& Color)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Building.M_Building"));
	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Comp->SetStaticMesh(Cube);
	Comp->SetupAttachment(Root);
	Comp->RegisterComponent();
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Mat)
	{
		UMaterialInstanceDynamic* MID = Comp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat);
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
	return Comp;
}

void ACityBenches::AddBench(const FVector& Pos, float YawDeg)
{
	// Marco local: +X = hacia donde mira quien se sienta, Y = a lo largo del banco, Z = arriba.
	const FTransform Bench(FRotator(0.f, YawDeg, 0.f), Pos);
	const float SeatH = 45.f;

	auto AddPart = [&](UInstancedStaticMeshComponent* Comp, const FVector& Local, const FVector& SizeCm)
	{
		const FTransform Part(FRotator::ZeroRotator, Local, SizeCm / 100.f);
		Comp->AddInstance(Part * Bench, /*bWorldSpace=*/false);
	};

	AddPart(Wood, FVector(0.f, 0.f, SeatH), FVector(50.f, 180.f, 6.f));            // asiento
	AddPart(Wood, FVector(-22.f, 0.f, SeatH + 28.f), FVector(6.f, 180.f, 34.f));    // respaldo
	AddPart(Metal, FVector(0.f, -78.f, SeatH * 0.5f), FVector(44.f, 7.f, SeatH));   // pata izq
	AddPart(Metal, FVector(0.f, 78.f, SeatH * 0.5f), FVector(44.f, 7.f, SeatH));    // pata der
	AddPart(Metal, FVector(-22.f, -78.f, SeatH + 20.f), FVector(6.f, 7.f, 40.f));   // soporte respaldo izq
	AddPart(Metal, FVector(-22.f, 78.f, SeatH + 20.f), FVector(6.f, 7.f, 40.f));    // soporte respaldo der
}

int32 ACityBenches::Build(const FCityLayout& Layout, int32 Seed, float SidewalkHeight, float Spacing, float EdgeOffset, float CornerClearance,
	const TFunction<float(const FVector2D&)>& HeightFn)
{
	Wood = MakeISM(FLinearColor(0.32f, 0.17f, 0.07f));
	Metal = MakeISM(FLinearColor(0.05f, 0.05f, 0.055f));

	Spots.Reset();
	Spacing = FMath::Max(Spacing, 300.f);
	int32 Count = 0;

	for (const FCityBlock& Block : Layout.Blocks)
	{
		if (!Block.bPark)
		{
			continue;
		}

		const FVector2D Half = Block.Size * 0.5f;
		FRandomStream Rng(static_cast<int32>(HashCombine(GetTypeHash(Seed), GetTypeHash(Block.X * 100 + Block.Y + 7))));

		// Cuatro lados: normal hacia dentro, eje a lo largo del lado y su longitud.
		struct FSide { FVector2D Inward; FVector2D Along; float Length; FVector2D Mid; };
		const FSide Sides[4] = {
			{ FVector2D(-1, 0), FVector2D(0, 1), Block.Size.Y, FVector2D(Block.Center.X + Half.X, Block.Center.Y) },
			{ FVector2D(1, 0), FVector2D(0, 1), Block.Size.Y, FVector2D(Block.Center.X - Half.X, Block.Center.Y) },
			{ FVector2D(0, -1), FVector2D(1, 0), Block.Size.X, FVector2D(Block.Center.X, Block.Center.Y + Half.Y) },
			{ FVector2D(0, 1), FVector2D(1, 0), Block.Size.X, FVector2D(Block.Center.X, Block.Center.Y - Half.Y) },
		};

		for (const FSide& S : Sides)
		{
			const float Usable = S.Length - 2.f * CornerClearance;
			if (Usable < 200.f)
			{
				continue;
			}
			const int32 Num = FMath::Max(1, FMath::FloorToInt(Usable / Spacing));
			const float Step = Usable / Num;
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(S.Inward.Y, S.Inward.X));
			for (int32 i = 0; i < Num; ++i)
			{
				const float T = -Usable * 0.5f + Step * (i + 0.5f) + Rng.FRandRange(-0.1f, 0.1f) * Step;
				const FVector2D P = S.Mid + S.Along * T + S.Inward * EdgeOffset;
				AddBench(FVector(P.X, P.Y, SidewalkHeight + (HeightFn ? HeightFn(P) : 0.f)), Yaw);
				FCityBenchSpot& Spot = Spots.AddDefaulted_GetRef();
				Spot.Pos = P;
				Spot.Inward = S.Inward;
				Spot.BlockX = Block.X;
				Spot.BlockY = Block.Y;
				++Count;
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("CityBenches: %d bancos"), Count);
	return Count;
}

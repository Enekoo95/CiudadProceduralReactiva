#include "Scene/CityScene.h"

#include "Props/CityBenches.h"
#include "Buildings/CityBuilding.h"
#include "People/CityClock.h"
#include "Streets/CityCrossings.h"
#include "Buildings/CityInstances.h"
#include "People/CityPerson.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MaterialShared.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPoissonDisk.h"
#include "PCGStreetSurfaceSettings.h"
#include "Math/RandomStream.h"
#include "Blueprint/UserWidget.h"
#include "UObject/UObjectIterator.h"

namespace
{

	const FLinearColor HomeColors[] = {
		FLinearColor(0.95f, 0.78f, 0.55f), FLinearColor(0.85f, 0.45f, 0.38f), FLinearColor(0.60f, 0.78f, 0.90f),
		FLinearColor(0.70f, 0.88f, 0.62f), FLinearColor(0.95f, 0.90f, 0.55f), FLinearColor(0.88f, 0.68f, 0.82f),
		FLinearColor(0.98f, 0.70f, 0.60f), FLinearColor(0.55f, 0.75f, 0.72f) };
	const FLinearColor WorkColor(0.62f, 0.78f, 1.0f);

	// Reparte un rectangulo en baldosas para que la textura se repita (el cubo solo tiene un UV 0-1 por cara).
	void AddTiledSlab(UInstancedStaticMeshComponent* Target, const FVector2D& Center, const FVector2D& Size, float Bottom, float Height, float Tile)
	{
		const int32 NX = FMath::Max(1, FMath::RoundToInt(Size.X / Tile));
		const int32 NY = FMath::Max(1, FMath::RoundToInt(Size.Y / Tile));
		const float TX = Size.X / NX;
		const float TY = Size.Y / NY;
		TArray<FTransform> Batch;
		Batch.Reserve(NX * NY);
		for (int32 IX = 0; IX < NX; ++IX)
		{
			for (int32 IY = 0; IY < NY; ++IY)
			{
				const FVector Loc(Center.X - Size.X * 0.5f + TX * (IX + 0.5f), Center.Y - Size.Y * 0.5f + TY * (IY + 0.5f), Bottom + Height * 0.5f);
				Batch.Add(FTransform(FRotator::ZeroRotator, Loc, FVector(TX / 100.f, TY / 100.f, Height / 100.f)));
			}
		}
		// Una sola llamada: evita reconstruir el arbol del ISM por cada baldosa.
		Target->AddInstances(Batch, /*bShouldReturnIndices=*/false);
	}

	void EnsureInstancedUsage(UMaterialInterface* M)
	{
		if (M)
		{
			M->CheckMaterialUsage(MATUSAGE_InstancedStaticMeshes);
		}
	}


	// Crea el MID una sola vez y lo reutiliza; si el slot de material cambio, lo recrea.
	void ApplyColor(TObjectPtr<UMaterialInstanceDynamic>& MID, UPrimitiveComponent* Comp, const FLinearColor& Color)
	{
		if (!Comp)
		{
			return;
		}
		if (!MID || Comp->GetMaterial(0) != MID.Get())
		{
			MID = Comp->CreateAndSetMaterialInstanceDynamic(0);
		}
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
}

ACityScene::ACityScene()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickInterval = 0.5f; // solo vigila el terreno en el editor

	BuildingClass = ACityBuilding::StaticClass();
	PersonClass = ACityPerson::StaticClass();

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BaseMaterial(TEXT("/Game/Materials/M_Building.M_Building"));

	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);

	BlockSlabs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BlockSlabs"));
	BlockSlabs->SetupAttachment(Root);

	ParkSlabs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ParkSlabs"));
	ParkSlabs->SetupAttachment(Root);

	RoadTiles = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoadTiles"));
	RoadTiles->SetupAttachment(Root);

	PCG = CreateDefaultSubobject<UPCGComponent>(TEXT("PCG"));
	PCG->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;

	// Assets de CARLA. FObjectFinderOptional no da error si todavia no existen en el proyecto.
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh1(TEXT("/Game/Carla/Static/Building/Houses/SM_House17_A.SM_House17_A"));
	if (UStaticMesh* M = Mesh1.Get()) { HouseMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh2(TEXT("/Game/Carla/Static/Building/Houses/SM_House17_B.SM_House17_B"));
	if (UStaticMesh* M = Mesh2.Get()) { HouseMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh3(TEXT("/Game/Carla/Static/Building/Houses/SM_House18_C.SM_House18_C"));
	if (UStaticMesh* M = Mesh3.Get()) { HouseMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh4(TEXT("/Game/Carla/Static/Building/Houses/SM_House18_E.SM_House18_E"));
	if (UStaticMesh* M = Mesh4.Get()) { HouseMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh5(TEXT("/Game/Carla/Static/Building/Buildings/BuildingComplete/SM_Apt32_A.SM_Apt32_A"));
	if (UStaticMesh* M = Mesh5.Get()) { ApartmentMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh7(TEXT("/Game/Carla/Static/Building/Buildings/BuildingComplete/SM_Apt33_A.SM_Apt33_A"));
	if (UStaticMesh* M = Mesh7.Get()) { ApartmentMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh8(TEXT("/Game/Carla/Static/Building/Buildings/BuildingComplete/SM_Apt34_A.SM_Apt34_A"));
	if (UStaticMesh* M = Mesh8.Get()) { ApartmentMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh9(TEXT("/Game/Carla/Static/Building/Buildings/BuildingComplete/SM_Apt35_A.SM_Apt35_A"));
	if (UStaticMesh* M = Mesh9.Get()) { ApartmentMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh10(TEXT("/Game/Carla/Static/Vegetation/Trees/SM_AcerSaccharum01_A.SM_AcerSaccharum01_A"));
	if (UStaticMesh* M = Mesh10.Get()) { TreeMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh11(TEXT("/Game/Carla/Static/Vegetation/Trees/SM_Cypress02_A.SM_Cypress02_A"));
	if (UStaticMesh* M = Mesh11.Get()) { TreeMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Mesh12(TEXT("/Game/Carla/Static/Vegetation/Trees/SM_Pine03_A.SM_Pine03_A"));
	if (UStaticMesh* M = Mesh12.Get()) { TreeMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> W2(TEXT("/Game/Carla/Static/Static/Town_C/Building/SM_SIAC_Building.SM_SIAC_Building"));
	if (UStaticMesh* M = W2.Get()) { WorkMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> W3(TEXT("/Game/Carla/Static/Static/Town_C/Building/SM_SorlHotel.SM_SorlHotel"));
	if (UStaticMesh* M = W3.Get()) { WorkMeshes.Add(M); }
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> RoadMat(TEXT("/Game/Carla/Static/Road/RoadsTown07/Asphalt1_Road.Asphalt1_Road"));
	RoadMaterial = RoadMat.Get();
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> SidewalkMat(TEXT("/Game/Carla/Static/SideWalk/M_SideWalk_d2.M_SideWalk_d2"));
	SidewalkMaterial = SidewalkMat.Get();
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> GrassMaterial(TEXT("/Game/Carla/Static/Road/RoadsTown10HD/Grass1_Ground.Grass1_Ground"));
	ParkMaterial = GrassMaterial.Get();

	if (CubeMesh.Succeeded())
	{
		Ground->SetStaticMesh(CubeMesh.Object);
		BlockSlabs->SetStaticMesh(CubeMesh.Object);
		ParkSlabs->SetStaticMesh(CubeMesh.Object);
		RoadTiles->SetStaticMesh(CubeMesh.Object);
	}
	if (BaseMaterial.Succeeded())
	{
		Ground->SetMaterial(0, BaseMaterial.Object);
		BlockSlabs->SetMaterial(0, BaseMaterial.Object);
		ParkSlabs->SetMaterial(0, BaseMaterial.Object);
	}
}

// ---------------------------------------------------------------------------
// Layout (la logica vive en el plugin EnekoMartinTools: FCityLayoutBuilder)
// ---------------------------------------------------------------------------

FCityLayoutParams ACityScene::GetCityLayoutParams() const
{
	FCityLayoutParams P;
	P.BlocksX = BlocksX;
	P.BlocksY = BlocksY;
	P.StreetWidth = StreetWidth;
	P.BlockSizeX = MinBlockSize;
	P.BlockSizeY = MaxBlockSize;
	P.TargetLotSize = TargetLotSize;
	P.MinFootprint = MinFootprint;
	P.MaxFootprint = MaxFootprint;
	P.MinBuildingHeight = MinBuildingHeight;
	P.MaxBuildingHeight = MaxBuildingHeight;
	P.SurfaceHeight = SidewalkHeight;
	P.bUsePerlinNoise = bUsePerlinNoise;
	P.ParkNoiseScale = ParkNoiseScale;
	P.ParkThreshold = ParkThreshold;
	P.HeightNoiseScale = HeightNoiseScale;
	P.ParkChance = ParkChance;
	P.Seed = Seed;
	return P;
}

void ACityScene::SanitizeParams()
{
	// Mismos limites que el plugin (CityLimits): una sola fuente de verdad.
	FCityLayoutParams P = FCityLayoutBuilder::Sanitize(GetCityLayoutParams());
	BlocksX = P.BlocksX;
	BlocksY = P.BlocksY;
	StreetWidth = P.StreetWidth;
	TargetLotSize = P.TargetLotSize;
	MinBlockSize = P.BlockSizeX;
	MaxBlockSize = P.BlockSizeY;
	MinFootprint = P.MinFootprint;
	MaxFootprint = P.MaxFootprint;
	MinBuildingHeight = P.MinBuildingHeight;
	MaxBuildingHeight = P.MaxBuildingHeight;
	ParkNoiseScale = P.ParkNoiseScale;
	HeightNoiseScale = P.HeightNoiseScale;
	ParkThreshold = P.ParkThreshold;
	ParkChance = P.ParkChance;
}

void ACityScene::SnapToGround()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float HalfX = Layout.TotalSize.X * 0.5f;
	const float HalfY = Layout.TotalSize.Y * 0.5f;
	const FVector Base = GetActorLocation();
	const FVector2D Offsets[] = { FVector2D(0, 0), FVector2D(-HalfX, -HalfY), FVector2D(HalfX, -HalfY), FVector2D(-HalfX, HalfY), FVector2D(HalfX, HalfY) };

	FCollisionQueryParams Query(SCENE_QUERY_STAT(CitySnap), false, this);
	// Ignora los actores de la propia ciudad (edificios, arboles) para no apoyarse sobre ellos.
	TArray<AActor*> Own;
	UGameplayStatics::GetAllActorsWithTag(World, GetOwnTag(), Own);
	Query.AddIgnoredActors(Own);

	bool bHit = false;
	float BestZ = -TNumericLimits<float>::Max();
	for (const FVector2D& O : Offsets)
	{
		FHitResult Hit;
		const FVector From(Base.X + O.X, Base.Y + O.Y, Base.Z + 50000.f);
		const FVector To(Base.X + O.X, Base.Y + O.Y, Base.Z - 50000.f);
		if (World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Query))
		{
			bHit = true;
			BestZ = FMath::Max(BestZ, Hit.ImpactPoint.Z);
		}
	}
	if (bHit)
	{
		// Se apoya en el punto mas alto bajo la ciudad: nunca queda enterrada.
		SetActorLocation(FVector(Base.X, Base.Y, BestZ));
	}
}

// ---------------------------------------------------------------------------
// Terreno: la ciudad se adapta al relieve que haya debajo
// ---------------------------------------------------------------------------

void ACityScene::SampleTerrain()
{
	TerrainGrid.Reset();
	TerrainNX = TerrainNY = 0;
	bTerrainFlat = true;

	UWorld* World = GetWorld();
	if (!bConformToTerrain || !World)
	{
		return;
	}

	const float SizeX = Layout.TotalSize.X;
	const float SizeY = Layout.TotalSize.Y;
	// Como mucho ~60000 mediciones, aunque la ciudad sea enorme.
	const float Step = FMath::Max3(TerrainGridStep, 100.f, FMath::Sqrt((SizeX * SizeY) / 60000.f));
	const int32 NX = FMath::Max(2, FMath::CeilToInt(SizeX / Step) + 1);
	const int32 NY = FMath::Max(2, FMath::CeilToInt(SizeY / Step) + 1);
	const FVector2D StepV(SizeX / (NX - 1), SizeY / (NY - 1));
	const FVector2D Half(SizeX * 0.5f, SizeY * 0.5f);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(CityTerrain), false, this);
	TArray<AActor*> Own;
	UGameplayStatics::GetAllActorsWithTag(World, GetOwnTag(), Own);
	Query.AddIgnoredActors(Own);

	const FTransform T = GetActorTransform();
	const float BaseZ = GetActorLocation().Z;
	TArray<float> Grid;
	Grid.SetNumUninitialized(NX * NY);
	float MinH = TNumericLimits<float>::Max();
	float MaxH = -TNumericLimits<float>::Max();
	for (int32 IY = 0; IY < NY; ++IY)
	{
		for (int32 IX = 0; IX < NX; ++IX)
		{
			const FVector W = T.TransformPosition(FVector(-Half.X + IX * StepV.X, -Half.Y + IY * StepV.Y, 0.f));
			FHitResult Hit;
			float H = 0.f;
			if (World->LineTraceSingleByChannel(Hit, FVector(W.X, W.Y, BaseZ + 50000.f), FVector(W.X, W.Y, BaseZ - 50000.f), ECC_Visibility, Query))
			{
				H = Hit.ImpactPoint.Z - BaseZ;
			}
			Grid[IY * NX + IX] = H;
			MinH = FMath::Min(MinH, H);
			MaxH = FMath::Max(MaxH, H);
		}
	}

	// Suelo llano (menos de 10 cm de desnivel): se genera como siempre.
	bTerrainFlat = (MaxH - MinH) < 10.f;
	if (!bTerrainFlat)
	{
		TerrainGrid = MoveTemp(Grid);
		TerrainNX = NX;
		TerrainNY = NY;
		TerrainStep = StepV;
		TerrainHalf = Half;
		UE_LOG(LogTemp, Log, TEXT("CityScene: terreno con relieve (%.0f cm de desnivel): la ciudad se adapta."), MaxH - MinH);
	}
}

float ACityScene::TerrainOffsetAt(const FVector2D& Local) const
{
	if (TerrainGrid.IsEmpty())
	{
		return 0.f;
	}
	const float FX = FMath::Clamp((Local.X + TerrainHalf.X) / TerrainStep.X, 0.f, static_cast<float>(TerrainNX - 1));
	const float FY = FMath::Clamp((Local.Y + TerrainHalf.Y) / TerrainStep.Y, 0.f, static_cast<float>(TerrainNY - 1));
	const int32 X0 = FMath::Min(FMath::FloorToInt(FX), TerrainNX - 2);
	const int32 Y0 = FMath::Min(FMath::FloorToInt(FY), TerrainNY - 2);
	const float AX = FX - X0;
	const float AY = FY - Y0;
	const float H00 = TerrainGrid[Y0 * TerrainNX + X0];
	const float H10 = TerrainGrid[Y0 * TerrainNX + X0 + 1];
	const float H01 = TerrainGrid[(Y0 + 1) * TerrainNX + X0];
	const float H11 = TerrainGrid[(Y0 + 1) * TerrainNX + X0 + 1];
	return FMath::Lerp(FMath::Lerp(H00, H10, AX), FMath::Lerp(H01, H11, AX), AY);
}

float ACityScene::SurfaceZ(const FVector2D& Local) const
{
	return TerrainGrid.IsEmpty() ? 0.f : TerrainOffsetAt(Local) + TerrainLift;
}

void ACityScene::AddConformSlab(UInstancedStaticMeshComponent* Target, const FVector2D& Center, const FVector2D& Size, float Top, float Thickness, float Tile) const
{
	const int32 NX = FMath::Max(1, FMath::RoundToInt(Size.X / Tile));
	const int32 NY = FMath::Max(1, FMath::RoundToInt(Size.Y / Tile));
	const float TX = Size.X / NX;
	const float TY = Size.Y / NY;
	TArray<FTransform> Batch;
	Batch.Reserve(NX * NY);
	for (int32 IX = 0; IX < NX; ++IX)
	{
		for (int32 IY = 0; IY < NY; ++IY)
		{
			const FVector2D P(Center.X - Size.X * 0.5f + TX * (IX + 0.5f), Center.Y - Size.Y * 0.5f + TY * (IY + 0.5f));
			// Plano del terreno en la baldosa: normal a partir de la pendiente en X e Y.
			const float DX = (TerrainOffsetAt(P + FVector2D(TX * 0.5f, 0.f)) - TerrainOffsetAt(P - FVector2D(TX * 0.5f, 0.f))) / TX;
			const float DY = (TerrainOffsetAt(P + FVector2D(0.f, TY * 0.5f)) - TerrainOffsetAt(P - FVector2D(0.f, TY * 0.5f))) / TY;
			const FVector N = FVector(-DX, -DY, 1.f).GetSafeNormal();
			const FVector TopPoint(P.X, P.Y, SurfaceZ(P) + Top);
			// Un poco mas grande (2%) para que no queden rendijas entre baldosas vecinas inclinadas.
			Batch.Add(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, N), TopPoint - N * (Thickness * 0.5f),
				FVector(TX * 1.02f / 100.f, TY * 1.02f / 100.f, Thickness / 100.f)));
		}
	}
	Target->AddInstances(Batch, /*bShouldReturnIndices=*/false);
}

void ACityScene::AddBuildingPlinth(const FCityLot& Lot, float TopZ)
{
	if (!BlockSlabs)
	{
		return;
	}
	const FRotator Yaw(0.f, Lot.Yaw, 0.f);
	const FVector2D Center(Lot.Location.X, Lot.Location.Y);
	const float HD = Lot.Depth * 0.5f * 0.9f;
	const float HW = Lot.Width * 0.5f * 0.9f;
	float MinH = TerrainOffsetAt(Center);
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector Corner = Yaw.RotateVector(FVector((I & 1) ? HD : -HD, (I & 2) ? HW : -HW, 0.f));
		MinH = FMath::Min(MinH, TerrainOffsetAt(Center + FVector2D(Corner.X, Corner.Y)));
	}
	const float Bottom = MinH - 40.f;
	if (TopZ - Bottom < 50.f)
	{
		return;
	}
	BlockSlabs->AddInstance(FTransform(Yaw, FVector(Center.X, Center.Y, (Bottom + TopZ) * 0.5f),
		FVector(HD * 2.f / 100.f, HW * 2.f / 100.f, (TopZ - Bottom) / 100.f)));
}

uint32 ACityScene::ComputeTerrainSignature() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CityTerrainSig), false, this);
	TArray<AActor*> Own;
	UGameplayStatics::GetAllActorsWithTag(World, GetOwnTag(), Own);
	Query.AddIgnoredActors(Own);

	const int32 N = 24;
	const FTransform T = GetActorTransform();
	const float BaseZ = GetActorLocation().Z;
	uint32 Hash = 0;
	for (int32 IY = 0; IY < N; ++IY)
	{
		for (int32 IX = 0; IX < N; ++IX)
		{
			const FVector W = T.TransformPosition(FVector(Layout.TotalSize.X * (IX / float(N - 1) - 0.5f), Layout.TotalSize.Y * (IY / float(N - 1) - 0.5f), 0.f));
			FHitResult Hit;
			int32 H = MIN_int32;
			if (World->LineTraceSingleByChannel(Hit, FVector(W.X, W.Y, BaseZ + 50000.f), FVector(W.X, W.Y, BaseZ - 50000.f), ECC_Visibility, Query))
			{
				H = FMath::RoundToInt(Hit.ImpactPoint.Z);
			}
			Hash = HashCombine(Hash, GetTypeHash(H));
		}
	}
	return Hash;
}

void ACityScene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

#if WITH_EDITOR
	// Solo en el editor: si cambia el terreno (esculpir, mover una malla) y se queda quieto 1 s, se regenera la ciudad sobre el nuevo relieve.
	UWorld* World = GetWorld();
	if (!bAutoAdaptToTerrain || !bConformToTerrain || !bGenerated || !World || World->IsGameWorld())
	{
		return;
	}
	TerrainTimer += DeltaSeconds;
	if (TerrainTimer < 0.5f)
	{
		return;
	}
	TerrainTimer = 0.f;

	const uint32 Sig = ComputeTerrainSignature();
	if (Sig != LastTerrainSig)
	{
		LastTerrainSig = Sig;
		bTerrainDirty = true;
		TerrainDirtyTime = 0.f;
	}
	else if (bTerrainDirty)
	{
		TerrainDirtyTime += 0.5f;
		if (TerrainDirtyTime >= 1.0f)
		{
			bTerrainDirty = false;
			ClearScene();
			BuildLayout(); // misma seed y parametros: solo cambia la altura
		}
	}
#endif
}

FName ACityScene::GetOwnTag() const
{
	return FName(*FString::Printf(TEXT("CityOf_%s"), *GetName()));
}

void ACityScene::ClearGround(bool bAlsoPCG)
{
	bGenerated = false;
	if (Ground) { Ground->SetVisibility(false); Ground->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
	if (BlockSlabs) { BlockSlabs->ClearInstances(); }
	if (ParkSlabs) { ParkSlabs->ClearInstances(); }
	if (RoadTiles) { RoadTiles->ClearInstances(); }
	if (bAlsoPCG && PCG) { PCG->CleanupLocal(/*bRemoveComponents=*/true); }
}

void ACityScene::RebuildGround()
{
	bGenerated = true;
	if (Ground) { Ground->SetVisibility(true); Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); }
	SanitizeParams();
	Layout = FCityLayoutBuilder::Build(GetCityLayoutParams());

	// Zona: si la ciudad no cabe, se quitan bloques hasta que quepa.
	if (bFitToZone)
	{
		for (int32 Guard = 0; Guard < 100 && (Layout.TotalSize.X > ZoneSize.X || Layout.TotalSize.Y > ZoneSize.Y); ++Guard)
		{
			if (Layout.TotalSize.X > ZoneSize.X && BlocksX > 1) { --BlocksX; }
			else if (Layout.TotalSize.Y > ZoneSize.Y && BlocksY > 1) { --BlocksY; }
			else { break; }
			Layout = FCityLayoutBuilder::Build(GetCityLayoutParams());
		}
	}

	SetActorScale3D(FVector::OneVector);

	SampleTerrain();
#if WITH_EDITOR
	LastTerrainSig = bConformToTerrain ? ComputeTerrainSignature() : 0;
	bTerrainDirty = false;
#endif
	if (!bTerrainFlat && Ground)
	{
		// Con relieve no hay cubo plano de base: calles y aceras siguen el terreno.
		Ground->SetVisibility(false);
		Ground->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// El cubo gigante de antes solo sirve de base oscura; las calles se pintan con baldosas para que la textura se repita.
	Ground->SetRelativeScale3D(FVector(Layout.TotalSize.X / 100.f, Layout.TotalSize.Y / 100.f, 1.0f));
	Ground->SetRelativeLocation(FVector(0.f, 0.f, -52.f));

	// Las losas son miles de instancias: fuera del navmesh (el cubo Ground ya da la superficie transitable).
	BlockSlabs->SetCanEverAffectNavigation(false);
	ParkSlabs->SetCanEverAffectNavigation(false);
	RoadTiles->SetCanEverAffectNavigation(false);
	BlockSlabs->SetRelativeScale3D(FVector::OneVector);
	ParkSlabs->SetRelativeScale3D(FVector::OneVector);
	RoadTiles->SetRelativeScale3D(FVector::OneVector);
	BlockSlabs->ClearInstances();
	ParkSlabs->ClearInstances();
	RoadTiles->ClearInstances();

	// Con ciudades enormes las baldosas se agrandan para no pasar de MaxGroundTiles (si no, el editor se queda sin memoria).
	const float MinTileForBudget = FMath::Sqrt((Layout.TotalSize.X * Layout.TotalSize.Y) / FMath::Max(MaxGroundTiles, 1000));
	const float Tile = FMath::Max3(GroundTileSize, 100.f, MinTileForBudget);
	if (bTerrainFlat)
	{
		AddTiledSlab(RoadTiles, FVector2D(0.f, 0.f), FVector2D(Layout.TotalSize.X, Layout.TotalSize.Y), -50.f, 50.f, Tile); // la calzada acaba en z=0; las manzanas suben SidewalkHeight por encima = bordillo
	}
	else
	{
		AddConformSlab(RoadTiles, FVector2D(0.f, 0.f), FVector2D(Layout.TotalSize.X, Layout.TotalSize.Y), 0.f, 50.f + TerrainFoundation, Tile);
	}

	const bool bPCGSurfaces = bUsePCGStreets && CityGraph != nullptr && bTerrainFlat;

	for (const FCityBlock& Block : Layout.Blocks)
	{
		// La acera siempre existe como losa. Con PCG, el grafo dibuja la suya encima: la losa queda 2 cm mas baja y mas estrecha
		// para quedar oculta debajo (sin parpadeo) y para que, si el grafo no genera aceras, se siga viendo la acera.
		const float Inset = bPCGSurfaces ? 4.f : 0.f;
		const float Lower = bPCGSurfaces ? 2.f : 0.f;
		UInstancedStaticMeshComponent* Target = Block.bPark ? ParkSlabs.Get() : BlockSlabs.Get();
		const FVector2D BlockCenter(Block.Center.X, Block.Center.Y);
		const FVector2D BlockSize(FMath::Max(Block.Size.X - Inset, 1.f), FMath::Max(Block.Size.Y - Inset, 1.f));
		if (bTerrainFlat)
		{
			AddTiledSlab(Target, BlockCenter, BlockSize, 0.f, SidewalkHeight - Lower, Tile);
		}
		else
		{
			AddConformSlab(Target, BlockCenter, BlockSize, SidewalkHeight - Lower, SidewalkHeight - Lower + TerrainFoundation, Tile);
		}
	}

	ApplyColor(GroundMID, Ground.Get(), FLinearColor(0.02f, 0.02f, 0.02f));

	if (RoadMaterial)
	{
		EnsureInstancedUsage(RoadMaterial);
		RoadTiles->SetMaterial(0, RoadMaterial);
	}
	if (SidewalkMaterial)
	{
		EnsureInstancedUsage(SidewalkMaterial);
		BlockSlabs->SetMaterial(0, SidewalkMaterial);
	}
	else
	{
		ApplyColor(BlockMID, BlockSlabs.Get(), FLinearColor(0.25f, 0.25f, 0.25f));
	}
	if (ParkMaterial)
	{
		EnsureInstancedUsage(ParkMaterial);
		ParkSlabs->SetMaterial(0, ParkMaterial);
	}
	else
	{
		ApplyColor(ParkMID, ParkSlabs.Get(), FLinearColor(0.05f, 0.35f, 0.07f));
	}

}

void ACityScene::BuildTrees(const FTransform& SceneTransform)
{
	UWorld* World = GetWorld();
	TArray<UStaticMesh*> Meshes;
	for (UStaticMesh* M : TreeMeshes)
	{
		if (M) { Meshes.Add(M); }
	}
	if (!World || Meshes.IsEmpty())
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

	// Los arboles viven en su propio actor (no en la CityScene): ClearScene lo destruye con el resto.
	ACityInstances* Trees = World->SpawnActor<ACityInstances>(ACityInstances::StaticClass(), SceneTransform, Params);
	if (!Trees)
	{
		return;
	}
	Trees->Tags.Add(GetOwnTag());
	Trees->SetCollisionEnabledForAll(false);
#if WITH_EDITOR
	Trees->SetFolderPath(TEXT("City/Arboles"));
	Trees->SetActorLabel(TEXT("Arboles"));
#endif

	const float Spacing = FMath::Max(TreeSpacing, 100.f);
	for (const FCityBlock& Block : Layout.Blocks)
	{
		if (!Block.bPark)
		{
			continue;
		}

		FRandomStream Rng(static_cast<int32>(HashCombine(GetTypeHash(Seed), GetTypeHash(Block.X * 100 + Block.Y))));
		const float Margin = FMath::Min(150.f, FMath::Min(Block.Size.X, Block.Size.Y) * 0.2f);
		const float HalfX = Block.Size.X * 0.5f - Margin;
		const float HalfY = Block.Size.Y * 0.5f - Margin;
		if (HalfX <= 0.f || HalfY <= 0.f)
		{
			continue;
		}

		// Posiciones con Poisson Disk (el mismo muestreo que el nodo PCG "Poisson Disk Sampler" del plugin): separacion minima TreeSpacing.
		const FBox2D Area(FVector2D(Block.Center.X - HalfX, Block.Center.Y - HalfY), FVector2D(Block.Center.X + HalfX, Block.Center.Y + HalfY));
		TArray<FVector2D> Points;
		PoissonDisk::Sample2D(Area, Spacing, 30, static_cast<int32>(HashCombine(GetTypeHash(Seed), GetTypeHash(Block.X * 100 + Block.Y))), Points);

		for (const FVector2D& Point : Points)
		{
			// Sin arboles encima de bancos ni semaforos (la copa tambien estorba).
			const bool bNearBench = TreeAvoidSpots.ContainsByPredicate([&Point](const FVector2D& Spot) { return FVector2D::DistSquared(Spot, Point) < FMath::Square(250.f); });
			if (bNearBench)
			{
				continue;
			}
			UStaticMesh* TreeMesh = Meshes[Rng.RandRange(0, Meshes.Num() - 1)];
			const FVector Location = LocalSurface(Point);
			const float MeshHeight = FMath::Max(TreeMesh->GetBounds().BoxExtent.Z * 2.f, 1.f);
			const float Scale = (FMath::Max(TreeHeight, 100.f) / MeshHeight) * Rng.FRandRange(0.8f, 1.2f);
			const FTransform Local(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Location, FVector(Scale));
			Trees->AddMeshInstance(TreeMesh, Local * SceneTransform, FLinearColor::White, false);
		}
	}
}

void ACityScene::BuildBenches(const FTransform& SceneTransform)
{
	BenchSpots.Reset();
	BenchList.Reset();
	BenchUse.Reset();
	UWorld* World = GetWorld();
	if (!World || !bSpawnBenches)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

	ACityBenches* Benches = World->SpawnActor<ACityBenches>(ACityBenches::StaticClass(), SceneTransform, Params);
	if (!Benches)
	{
		return;
	}
	Benches->Tags.Add(GetOwnTag());
#if WITH_EDITOR
	Benches->SetFolderPath(TEXT("City/Bancos"));
	Benches->SetActorLabel(TEXT("Bancos"));
#endif
	// Dejamos libres las esquinas: ahi estan los pasos de cebra y los semaforos.
	Benches->Build(Layout, Seed, SidewalkHeight, BenchSpacing, BenchEdgeOffset, 500.f, [this](const FVector2D& P) { return SurfaceZ(P); });
	BenchList = Benches->GetSpots();
	BenchUse.Init(0, BenchList.Num());
	for (const FCityBenchSpot& Spot : BenchList)
	{
		BenchSpots.Add(Spot.Pos);
	}
}

bool ACityScene::IsWorkLot(int32 LotIndex) const
{
	return WorkLots.Contains(LotIndex);
}

UStaticMesh* ACityScene::PickBuildingMesh(const FCityLot& Lot, int32 LotIndex, bool bWork) const
{
	FRandomStream Rng(static_cast<int32>(HashCombine(GetTypeHash(Seed), GetTypeHash(LotIndex))));

	if (bWork)
	{
		return WorkMeshes[Rng.RandRange(0, WorkMeshes.Num() - 1)];
	}

	const float Range = FMath::Max(MaxBuildingHeight - MinBuildingHeight, 1.f);
	const float Alpha = (Lot.Height - MinBuildingHeight) / Range;
	const TArray<TObjectPtr<UStaticMesh>>& Pool =
		(Alpha >= ApartmentHeightThreshold && !ApartmentMeshes.IsEmpty()) ? ApartmentMeshes : HouseMeshes;
	const TArray<TObjectPtr<UStaticMesh>>& Fallback = ApartmentMeshes.IsEmpty() ? HouseMeshes : ApartmentMeshes;
	const TArray<TObjectPtr<UStaticMesh>>& Use = Pool.IsEmpty() ? Fallback : Pool;
	if (Use.IsEmpty())
	{
		return nullptr;
	}
	return Use[Rng.RandRange(0, Use.Num() - 1)];
}

void ACityScene::RebuildStreets()
{
	if (!PCG)
	{
		return;
	}

	if (!bUsePCGStreets || !CityGraph || !bTerrainFlat)
	{
		PCG->CleanupLocal(/*bRemoveComponents=*/true);
		return;
	}

	// El nodo City Layout lee los parametros de este actor (ICityLayoutSource) al ejecutarse.
	// La altura de la acera la manda la CityScene: se copia al nodo Street Surfaces para que calles y edificios nunca se desajusten.
	if (UPCGGraph* Graph = CityGraph->GetMutablePCGGraph())
	{
		for (UPCGNode* Node : Graph->GetNodes())
		{
			if (Node)
			{
				if (UPCGStreetSurfaceSettings* Surface = Cast<UPCGStreetSurfaceSettings>(Node->GetSettings()))
				{
					Surface->SidewalkHeight = SidewalkHeight;
				}
			}
		}
	}

	PCG->SetGraph(CityGraph);
	PCG->GenerateLocal(/*bForce=*/true);
}

void ACityScene::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Nada se genera aqui: el actor nace vacio y el suelo, calles y aceras aparecen solo al pulsar Generate.
	// Si se arrastra el actor sin haber generado, se limpia lo que pudiera haber guardado en el nivel.
	if (!bGenerated)
	{
		ClearGround(false);
	}
}

void ACityScene::BeginPlay()
{
	Super::BeginPlay();

	if (bAutoStart)
	{
		StartScene();
	}
}

void ACityScene::ClearScene()
{
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> ToDestroy;
		UGameplayStatics::GetAllActorsWithTag(World, GetOwnTag(), ToDestroy);
		for (AActor* Actor : ToDestroy)
		{
			if (Actor) { Actor->Destroy(); }
		}
	}

	SpawnedPeople.Empty();
	SpawnedBuildings.Empty();
	BuildingToLot.Empty();
	Clock = nullptr;
	Crossings = nullptr;
	ClearGround(); // Clear deja el actor vacio, como al principio.
}

void ACityScene::BuildLayout()
{
	UWorld* World = GetWorld();
	if (!World || !BuildingClass)
	{
		return;
	}

	// Grafo PCG por defecto (plugin EnekoMartinTools). Se carga aqui, al pulsar Generate, y no en el constructor:
	// cargarlo al construir la clase ejecuta codigo de PCG antes de que su modulo este listo.
	if (!CityGraph)
	{
		CityGraph = LoadObject<UPCGGraphInterface>(nullptr, TEXT("/EnekoMartinTools/PCG_City.PCG_City"));
	}

	// Necesario aqui: desde el widget los parametros cambian sin pasar por OnConstruction.
	RebuildGround();
	if (bSnapToGround && bTerrainFlat)
	{
		SnapToGround();
	}
	RebuildStreets();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient; // no se guardan con el nivel

	const FTransform SceneTransform(GetActorRotation(), GetActorLocation(), FVector::OneVector);

	// Mismas parcelas que recibe el grafo PCG por el pin Lots: calles, aceras y edificios no pueden desalinearse.
	// Los rascacielos (trabajo) son las parcelas mas altas; el resto son casas y apartamentos de los ciudadanos.
	WorkLots.Reset();
	if (!WorkMeshes.IsEmpty() && Layout.Lots.Num() > 1)
	{
		TArray<int32> Order;
		for (int32 I = 0; I < Layout.Lots.Num(); ++I) { Order.Add(I); }
		Order.Sort([this](int32 A, int32 B) { return Layout.Lots[A].Height > Layout.Lots[B].Height; });
		const int32 NumWork = FMath::Clamp(FMath::RoundToInt(Layout.Lots.Num() * WorkRatio), 1, Layout.Lots.Num() - 1);
		for (int32 I = 0; I < NumWork; ++I) { WorkLots.Add(Order[I]); }
	}

	// Un unico actor con un Instanced Static Mesh por cada pareja malla + color: los edificios iguales comparten ISM.
	ACityInstances* BuildingInstances = World->SpawnActor<ACityInstances>(ACityInstances::StaticClass(), SceneTransform, Params);
	if (BuildingInstances)
	{
		BuildingInstances->Tags.Add(GetOwnTag());
#if WITH_EDITOR
		BuildingInstances->SetFolderPath(TEXT("City/Edificios"));
		BuildingInstances->SetActorLabel(TEXT("Edificios"));
#endif
	}

	// Solo hay actor ACityBuilding en un subconjunto repartido por toda la ciudad (los que usan los ciudadanos):
	// miles de actores con componentes y etiquetas eran lo que colgaba el editor con ciudades grandes.
	// El resto de edificios se dibujan unicamente como instancias del ISM compartido.
	const int32 NumLots = Layout.Lots.Num();
	const int32 Stride = FMath::Max(1, FMath::CeilToInt(static_cast<float>(NumLots) / FMath::Max(MaxBuildingActors, 2)));

	int32 LotIndex = 0;
	for (const FCityLot& Lot : Layout.Lots)
	{
		const int32 ThisIndex = LotIndex++;
		const bool bWork = IsWorkLot(ThisIndex);
		// Casas con color propio (pastel segun la parcela); los edificios de trabajo conservan su textura original.
		FRandomStream ColorRng(static_cast<int32>(HashCombine(GetTypeHash(Seed), GetTypeHash(ThisIndex * 31 + 5))));
		const FLinearColor Tint = bWork ? WorkColor : HomeColors[ColorRng.RandRange(0, UE_ARRAY_COUNT(HomeColors) - 1)];
		UStaticMesh* BuildingMesh = PickBuildingMesh(Lot, ThisIndex, bWork);

		// Con relieve, cada edificio se asienta a la altura del terreno bajo su parcela y lleva un zocalo hasta el suelo.
		FVector LotLocation = Lot.Location;
		if (!bTerrainFlat)
		{
			LotLocation.Z += SurfaceZ(FVector2D(Lot.Location.X, Lot.Location.Y));
			AddBuildingPlinth(Lot, LotLocation.Z);
		}
		const FTransform LocalTransform(FRotator(0.f, Lot.Yaw, 0.f), LotLocation, FVector::OneVector);
		const FTransform LotWorld = LocalTransform * SceneTransform;
		const FVector LotSize(Lot.Depth, Lot.Width, Lot.Height);
		const FCityMeshFit Fit = ACityBuilding::ComputeMeshFit(BuildingMesh, LotSize, BuildingMeshYawOffset, 1.0f);

		// Actor solo si toca por el reparto, o si no hay malla valida (entonces el cubo del actor es lo unico que se ve).
		const bool bNeedActor = (ThisIndex % Stride == 0) || !Fit.bValid;
		if (!bNeedActor)
		{
			if (BuildingInstances)
			{
				BuildingInstances->AddMeshInstance(BuildingMesh, FTransform(Fit.Rot, Fit.Location, Fit.Scale) * LotWorld, Tint, true);
			}
			continue;
		}

		ACityBuilding* Building = World->SpawnActor<ACityBuilding>(BuildingClass, LotWorld, Params);
		if (!Building)
		{
			continue;
		}

		const FCityMeshFit ActorFit = Building->SetBuildingMesh(BuildingMesh, LotSize, BuildingMeshYawOffset, 1.0f);
		if (ActorFit.bValid && BuildingInstances)
		{
			BuildingInstances->AddMeshInstance(BuildingMesh, FTransform(ActorFit.Rot, ActorFit.Location, ActorFit.Scale) * Building->GetActorTransform(), Tint, true);
		}
		Building->SetBuildingType(bWork ? EBuildingType::Work : EBuildingType::Home);
		Building->Tags.Add(GetOwnTag());
		Building->Tags.Add(bWork ? FName(TEXT("Trabajo")) : FName(TEXT("Casa")));
#if WITH_EDITOR
		// Sin SetActorLabel: en el editor comprueba nombres unicos contra todos los actores (O(n^2)).
		Building->SetFolderPath(bWork ? TEXT("City/Trabajos") : TEXT("City/Casas"));
#endif
		SpawnedBuildings.Add(Building);
		BuildingToLot.Add(Building, ThisIndex);
	}

	// Aceras + cebras + semaforos y bancos van antes que los arboles: estos esquivan sus posiciones.
	Sidewalks.Build(Layout, SidewalkWalkInset, StreetCrossingCost);
	TreeAvoidSpots.Reset();
	Crossings = World->SpawnActor<ACityCrossings>(ACityCrossings::StaticClass(), SceneTransform, Params);
	if (Crossings)
	{
		Crossings->Tags.Add(GetOwnTag());
		Crossings->Build(Sidewalks, SidewalkWalkInset, SidewalkHeight, CrosswalkHeight, [this](const FVector2D& P) { return SurfaceZ(P); });
		TreeAvoidSpots.Append(Crossings->GetPoleSpots());
	}
	BuildBenches(SceneTransform);
	TreeAvoidSpots.Append(BenchSpots);
	BuildTrees(SceneTransform);
}

void ACityScene::GenerateLayoutInternal()
{
	ClearScene();

	if (!GetWorld() || !BuildingClass)
	{
		return;
	}

	if (bRandomizeSeed)
	{
		Seed = FMath::RandRange(0, MAX_int32 - 1);
	}
	BuildLayout();
}

void ACityScene::SyncFromOpenToolWidget()
{
#if WITH_EDITOR
	// Al generar se leen SIEMPRE los valores que muestra el widget de la tool (no los que quedaron guardados en el actor).
	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		UUserWidget* W = *It;
		if (!W || W->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject | RF_BeingRegenerated))
		{
			continue;
		}
		const FString ClassName = W->GetClass()->GetName();
		if (ClassName == TEXT("EUW_CityGenerator_C"))
		{
			SyncFromWidget(W);
			UE_LOG(LogTemp, Display, TEXT("CityScene: parametros leidos del widget (%d x %d bloques, calle %.0f, lote %.0f, bloque %.0f x %.0f)."),
				BlocksX, BlocksY, StreetWidth, TargetLotSize, MinBlockSize, MaxBlockSize);
			return;
		}
	}
#endif
}

void ACityScene::GenerateLayout()
{
	SyncFromOpenToolWidget();
	GenerateLayoutInternal();
}

void ACityScene::SyncFromWidget(UUserWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	// Se lee por nombre y por reflexion (GetValue) para no depender de la clase exacta del spinbox del editor.
	auto ReadValue = [Widget](const TCHAR* Name, float& Out) -> bool
	{
		UWidget* W = Widget->GetWidgetFromName(FName(Name));
		UFunction* Fn = W ? W->FindFunction(TEXT("GetValue")) : nullptr;
		if (!Fn)
		{
			return false;
		}
		struct { float ReturnValue = 0.f; } Params;
		W->ProcessEvent(Fn, &Params);
		Out = Params.ReturnValue;
		return true;
	};

	float V = 0.f;
	if (ReadValue(TEXT("BlocksBoxX"), V)) { BlocksX = FMath::RoundToInt(V); }
	if (ReadValue(TEXT("BlockBoxY"), V)) { BlocksY = FMath::RoundToInt(V); }
	if (ReadValue(TEXT("StreetWidthSpinBox"), V)) { StreetWidth = V; }
	if (ReadValue(TEXT("LotSizeSpinBox"), V)) { TargetLotSize = V; }
	// Los nombres del widget no son homogeneos (BuildingsBlockSizeMin... / BuildingBlocksSizeMax...): se prueban todas las variantes.
	// 1a casilla = lado X de las manzanas, 2a casilla = lado Y.
	for (const TCHAR* Name : { TEXT("BuildingsBlockSizeMinSpinBox"), TEXT("BuildingBlocksSizeMinSpinBox"), TEXT("BuildingsBlocksSizeMinSpinBox"), TEXT("BuildingBlockSizeMinSpinBox") })
	{
		if (ReadValue(Name, V)) { MinBlockSize = V; break; }
	}
	for (const TCHAR* Name : { TEXT("BuildingBlocksSizeMaxSpinBox"), TEXT("BuildingsBlockSizeMaxSpinBox"), TEXT("BuildingsBlocksSizeMaxSpinBox"), TEXT("BuildingBlockSizeMaxSpinBox") })
	{
		if (ReadValue(Name, V)) { MaxBlockSize = V; break; }
	}
	if (ReadValue(TEXT("ParkNoiseSpinBox"), V)) { ParkNoiseScale = V; }
	if (ReadValue(TEXT("ParkThresholdSpinBox"), V)) { ParkThreshold = V; }
	if (ReadValue(TEXT("HeightNoiseSpinBox"), V)) { HeightNoiseScale = V; }
	if (ReadValue(TEXT("SeedSpinBox"), V)) { Seed = FMath::RoundToInt(V); }
	SanitizeParams();
}

/** Rato en un banco (horas de reloj): casi siempre entre 20 y 60 minutos, a veces hasta unas 2 horas. */
static float ParkStayHours(FRandomStream& Rng)
{
	return 0.33f + FMath::Square(Rng.FRand()) * 1.7f;
}

bool ACityScene::PickBench(const FVector& NearLocation, const FTransform& SceneTransform, FRandomStream& Rng, FCityBenchSpot& OutSeat) const
{
	if (BenchList.IsEmpty())
	{
		return false;
	}
	if (BenchUse.Num() != BenchList.Num())
	{
		BenchUse.Init(0, BenchList.Num());
	}
	// Entre los 4 bancos mas cercanos, el que tiene menos gente asignada (empates al azar).
	TArray<int32> Order;
	for (int32 I = 0; I < BenchList.Num(); ++I) { Order.Add(I); }
	Order.Sort([&](int32 A, int32 B)
	{
		const FVector PA = SceneTransform.TransformPosition(FVector(BenchList[A].Pos.X, BenchList[A].Pos.Y, 0.f));
		const FVector PB = SceneTransform.TransformPosition(FVector(BenchList[B].Pos.X, BenchList[B].Pos.Y, 0.f));
		return FVector::DistSquared2D(PA, NearLocation) < FVector::DistSquared2D(PB, NearLocation);
	});
	const int32 NumNear = FMath::Min(4, Order.Num());
	int32 MinUse = MAX_int32;
	for (int32 I = 0; I < NumNear; ++I)
	{
		MinUse = FMath::Min(MinUse, BenchUse[Order[I]]);
	}
	TArray<int32> Candidates;
	for (int32 I = 0; I < NumNear; ++I)
	{
		if (BenchUse[Order[I]] == MinUse)
		{
			Candidates.Add(Order[I]);
		}
	}
	const int32 Index = Candidates[Rng.RandRange(0, Candidates.Num() - 1)];

	// Plaza dentro del banco (el asiento mide 180 cm): centro, izquierda, derecha... asi no se sientan unos encima de otros.
	const int32 Seats = FMath::Clamp(SeatsPerBench, 1, 3);
	const int32 Slot = BenchUse[Index] % Seats;
	BenchUse[Index]++;
	static const float Offsets3[] = { 0.f, -55.f, 55.f };
	static const float Offsets2[] = { -40.f, 40.f };
	const float Offset = (Seats == 3) ? Offsets3[Slot] : (Seats == 2 ? Offsets2[Slot] : 0.f);

	OutSeat = BenchList[Index];
	const FVector2D Along(-OutSeat.Inward.Y, OutSeat.Inward.X);
	OutSeat.Pos += Along * Offset;
	return true;
}

FCityLot ACityScene::MakeBenchLot(const FCityBenchSpot& Bench)
{
	// Pseudo-parcela en el borde del parque, mirando a la calle: sirve para pedir la ruta por las aceras hasta ese lado.
	FCityLot ParkLot;
	ParkLot.BlockX = Bench.BlockX;
	ParkLot.BlockY = Bench.BlockY;
	ParkLot.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Bench.Inward.Y, -Bench.Inward.X));
	ParkLot.Location = FVector(Bench.Pos.X, Bench.Pos.Y, 0.f);
	return ParkLot;
}

void ACityScene::AppendBenchApproach(TArray<FVector2D>& Route, TArray<uint8>& Axis, const FCityBenchSpot& Bench)
{
	// Desde la acera del parque hasta delante del banco, rodeandolo (el banco esta entre la acera y el punto donde se queda).
	const FVector2D Along(-Bench.Inward.Y, Bench.Inward.X);
	Route.Add(Route.Last() + Along * 140.f);
	Route.Add(Bench.Pos + Along * 140.f + Bench.Inward * ACityPerson::BenchApproachDistance);
	Route.Add(Bench.Pos + Bench.Inward * ACityPerson::BenchApproachDistance);
	Axis.Add(0); Axis.Add(0); Axis.Add(0);
}

bool ACityScene::BuildParkGoerRoute(const FCityLot& HomeLot, const FVector& HomeLocation, const FTransform& SceneTransform, FRandomStream& Rng,
	TArray<FVector>& OutRoute, TArray<uint8>& OutAxis, FVector& OutFacing) const
{
	FCityBenchSpot Seat;
	if (!PickBench(HomeLocation, SceneTransform, Rng, Seat))
	{
		return false;
	}
	const FCityBenchSpot* Bench = &Seat;
	TArray<FVector2D> Path;
	if (!Sidewalks.FindRoute(HomeLot, MakeBenchLot(*Bench), Path, &OutAxis) || Path.IsEmpty())
	{
		return false;
	}
	AppendBenchApproach(Path, OutAxis, *Bench);
	OutRoute.Reset();
	for (const FVector2D& P : Path)
	{
		OutRoute.Add(SceneTransform.TransformPosition(LocalSurface(P)));
	}
	OutFacing = SceneTransform.TransformVector(FVector(Bench->Inward.X, Bench->Inward.Y, 0.f));
	return true;
}

bool ACityScene::SetupAfterWork(ACityPerson* Person, const FCityLot& HomeLot, const FCityLot& WorkLot, const FVector& WorkLocation,
	const TArray<ACityBuilding*>& Homes, ACityBuilding* OwnHome, const FTransform& SceneTransform, FRandomStream& Rng)
{
	if (!Person || Rng.FRand() >= ParkVisitChance)
	{
		return false;
	}

	// Al salir del trabajo: visitar a un vecino (casa cercana al trabajo) o sentarse en un banco.
	const bool bFriend = BenchList.IsEmpty() || Rng.FRand() >= AfterWorkBenchChance;
	if (bFriend)
	{
		TArray<ACityBuilding*> Candidates = Homes;
		Candidates.Remove(OwnHome);
		if (Candidates.IsEmpty())
		{
			return false;
		}
		Candidates.Sort([&WorkLocation](const ACityBuilding& A, const ACityBuilding& B)
		{
			return FVector::DistSquared2D(A.GetActorLocation(), WorkLocation) < FVector::DistSquared2D(B.GetActorLocation(), WorkLocation);
		});
		ACityBuilding* Friend = Candidates[Rng.RandRange(0, FMath::Min(5, Candidates.Num() - 1))];
		const int32* FriendLot = BuildingToLot.Find(Friend);
		TArray<FVector2D> ToFriend, ToHome;
		TArray<uint8> AxisToFriend, AxisToHome;
		if (!FriendLot || !Sidewalks.FindRoute(WorkLot, Layout.Lots[*FriendLot], ToFriend, &AxisToFriend)
			|| !Sidewalks.FindRoute(Layout.Lots[*FriendLot], HomeLot, ToHome, &AxisToHome) || ToFriend.IsEmpty() || ToHome.IsEmpty())
		{
			return false;
		}
		auto ToWorldF = [&](const TArray<FVector2D>& In)
		{
			TArray<FVector> Out;
			for (const FVector2D& P : In)
			{
				Out.Add(SceneTransform.TransformPosition(LocalSurface(P)));
			}
			return Out;
		};
		Person->SetParkVisit(ToWorldF(ToFriend), AxisToFriend, ToWorldF(ToHome), AxisToHome, FVector::ForwardVector, Rng.FRandRange(1.f, 3.f), true);
		return false;
	}

	FCityBenchSpot Bench;
	if (!PickBench(WorkLocation, SceneTransform, Rng, Bench))
	{
		return false;
	}
	const FCityLot ParkLot = MakeBenchLot(Bench);

	TArray<FVector2D> ToPark, ToHome;
	TArray<uint8> AxisToPark, AxisToHome;
	if (!Sidewalks.FindRoute(WorkLot, ParkLot, ToPark, &AxisToPark) || !Sidewalks.FindRoute(ParkLot, HomeLot, ToHome, &AxisToHome)
		|| ToPark.IsEmpty() || ToHome.IsEmpty())
	{
		return false;
	}

	AppendBenchApproach(ToPark, AxisToPark, Bench);

	// Vuelta: del banco a la acera (mismos tres puntos al reves) y de ahi a casa.
	TArray<FVector2D> Back;
	for (int32 I = ToPark.Num() - 1; I >= ToPark.Num() - 3; --I) { Back.Add(ToPark[I]); }
	Back.Append(ToHome);
	TArray<uint8> AxisBack = { 0, 0, 0 };
	AxisBack.Append(AxisToHome);

	auto ToWorld = [&](const TArray<FVector2D>& In)
	{
		TArray<FVector> Out;
		for (const FVector2D& P : In)
		{
			Out.Add(SceneTransform.TransformPosition(LocalSurface(P)));
		}
		return Out;
	};
	const FVector FacingWorld = SceneTransform.TransformVector(FVector(Bench.Inward.X, Bench.Inward.Y, 0.f));
	Person->SetParkVisit(ToWorld(ToPark), AxisToPark, ToWorld(Back), AxisBack, FacingWorld, ParkStayHours(Rng));
	return true;
}

void ACityScene::StartScene()
{
	ClearScene();

	UWorld* World = GetWorld();
	if (!World || !BuildingClass || !PersonClass)
	{
		return;
	}

	if (bRandomizeSeed)
	{
		Seed = FMath::RandRange(0, MAX_int32 - 1);
	}
	FRandomStream Rng(Seed);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

	BuildLayout();

	const int32 NumBuildings = SpawnedBuildings.Num();
	if (NumBuildings < 2)
	{
		return;
	}

	// El tipo (casa/trabajo) ya lo fijo BuildLayout segun la malla: oficinas = trabajo, casas y pisos = casa.
	TArray<ACityBuilding*> Homes;
	TArray<ACityBuilding*> Works;
	for (ACityBuilding* Building : SpawnedBuildings)
	{
		(Building->GetBuildingType() == EBuildingType::Work ? Works : Homes).Add(Building);
	}
	if (Homes.IsEmpty() || Works.IsEmpty())
	{
		return;
	}
	for (int32 I = Homes.Num() - 1; I > 0; --I)
	{
		Homes.Swap(I, Rng.RandRange(0, I));
	}

	Clock = World->SpawnActor<ACityClock>(ACityClock::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, Params);
	if (!Clock)
	{
		return;
	}
	Clock->Tags.Add(GetOwnTag());
	Clock->Configure(DayDuration, StartHour);

	const int32 NumCitizens = FMath::Min(FMath::CeilToInt(Homes.Num() * CitizenFraction), MaxCitizens);

	// Red de aceras de la ciudad: las rutas van de fachada a fachada por las aceras y solo cruzan la calle por las esquinas.
	const FTransform SceneTransform(GetActorRotation(), GetActorLocation(), FVector::OneVector);
	int32 NumParkGoers = 0;
	int32 NumAfterWorkSitters = 0;

	for (int32 I = 0; I < NumCitizens; ++I)
	{
		ACityBuilding* Home = Homes[I];
		const int32* HomeLot = BuildingToLot.Find(Home);
		if (!HomeLot)
		{
			continue;
		}

		// Tipo de ciudadano: va a un banco, visita a un vecino o va a trabajar.
		const float TypeRoll = Rng.FRand();
		if (!BenchList.IsEmpty() && TypeRoll < ParkGoerFraction)
		{
			TArray<FVector> ParkRoute;
			TArray<uint8> ParkAxis;
			FVector Facing;
			if (BuildParkGoerRoute(Layout.Lots[*HomeLot], Home->GetActorLocation(), SceneTransform, Rng, ParkRoute, ParkAxis, Facing))
			{
				ACityPerson* Goer = World->SpawnActor<ACityPerson>(PersonClass, ParkRoute[0] + FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
				if (Goer)
				{
					const float Arrive = Rng.FRandRange(9.f, 19.f);
					Goer->Tags.Add(GetOwnTag());
					Goer->SetRoute(Home, Home, Clock, ParkRoute, ParkAxis, Crossings);
					Goer->SetParkGoer(Facing);
					Goer->SetSchedule(Arrive, Arrive + ParkStayHours(Rng), false);
					SpawnedPeople.Add(Goer);
					++NumParkGoers;
				}
				continue;
			}
		}
		const bool bVisitor = TypeRoll >= ParkGoerFraction && TypeRoll < ParkGoerFraction + VisitorFraction && Homes.Num() > 1;

		// Destino cercano: uno al azar entre los NearestWorkChoices mas proximos (un trabajo, o la casa de un vecino si visita).
		TArray<ACityBuilding*> NearWorks = bVisitor ? Homes : Works;
		if (bVisitor)
		{
			NearWorks.Remove(Home);
		}
		const FVector HomeLoc = Home->GetActorLocation();
		NearWorks.Sort([&HomeLoc](const ACityBuilding& A, const ACityBuilding& B)
		{
			return FVector::DistSquared2D(A.GetActorLocation(), HomeLoc) < FVector::DistSquared2D(B.GetActorLocation(), HomeLoc);
		});
		const int32 Pool = (Rng.FRand() < FarTripChance) ? NearWorks.Num() : FMath::Clamp(NearestWorkChoices, 1, NearWorks.Num());
		ACityBuilding* Work = NearWorks[Rng.RandRange(0, Pool - 1)];
		const int32* WorkLot = BuildingToLot.Find(Work);
		if (!WorkLot)
		{
			continue;
		}

		TArray<FVector2D> Path2D;
		TArray<uint8> CrossAxis;
		if (!Sidewalks.FindRoute(Layout.Lots[*HomeLot], Layout.Lots[*WorkLot], Path2D, &CrossAxis))
		{
			continue;
		}
		TArray<FVector> RouteToWork;
		for (const FVector2D& P : Path2D)
		{
			RouteToWork.Add(SceneTransform.TransformPosition(LocalSurface(P)));
		}

		ACityPerson* Person = World->SpawnActor<ACityPerson>(PersonClass, RouteToWork[0] + FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
		if (Person)
		{
			Person->Tags.Add(GetOwnTag());
			Person->SetRoute(Home, Work, Clock, RouteToWork, CrossAxis, Crossings);
			if (bVisitor)
			{
				const float Arrive = Rng.FRandRange(10.f, 15.f);
				Person->SetSchedule(Arrive, Arrive + Rng.FRandRange(1.f, 3.f), false);
			}
			else
			{
				if (SetupAfterWork(Person, Layout.Lots[*HomeLot], Layout.Lots[*WorkLot], Work->GetActorLocation(), Homes, Home, SceneTransform, Rng))
				{
					++NumAfterWorkSitters;
				}
			}
			SpawnedPeople.Add(Person);
		}
	}

	UE_LOG(LogTemp, Display, TEXT("CityScene: %d ciudadanos, %d pasan el dia en un banco, %d se sientan al salir del trabajo (%d bancos)."),
		SpawnedPeople.Num(), NumParkGoers, NumAfterWorkSitters, BenchList.Num());

}
#include "Streets/CityTraffic.h"
#include "Streets/CityCrossings.h"
#include "People/CityPerson.h"
#include "Layout/CityLayout.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float Accel = 450.f;   // cm/s^2
	constexpr float Brake = 700.f;   // cm/s^2 (frenada comoda; se permite el doble en emergencia)
	constexpr float BigDist = 1.0e9f;

	void SetupComp(UInstancedStaticMeshComponent* C, USceneComponent* Root, UStaticMesh* Mesh, UMaterialInterface* Mat)
	{
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(true);
		if (Mesh) { C->SetStaticMesh(Mesh); }
		if (Mat) { C->SetMaterial(0, Mat); }
	}

	UMaterialInstanceDynamic* Tint(UPrimitiveComponent* Comp, const FLinearColor& Color)
	{
		UMaterialInstanceDynamic* MID = Comp ? Comp->CreateAndSetMaterialInstanceDynamic(0) : nullptr;
		if (MID) { MID->SetVectorParameterValue(TEXT("Color"), Color); }
		return MID;
	}

	// Rumbos en la cuadricula: 0 = +X, 1 = -X, 2 = +Y, 3 = -Y
	int32 HeadingOf(uint8 Axis, int8 Dir) { return Axis == 0 ? (Dir > 0 ? 0 : 1) : (Dir > 0 ? 2 : 3); }
	float YawOf(uint8 Axis, int8 Dir) { return Axis == 0 ? (Dir > 0 ? 0.f : 180.f) : (Dir > 0 ? 90.f : -90.f); }
}

ACityTraffic::ACityTraffic()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UStaticMesh* Cube = CubeMesh.Succeeded() ? CubeMesh.Object : nullptr;
	UStaticMesh* Cyl = CylinderMesh.Succeeded() ? CylinderMesh.Object : nullptr;
	UMaterialInterface* Mat = ShapeMaterial.Get();

	MarkWhite = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MarkWhite"));
	Cabins = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cabins"));
	Wheels = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Wheels"));
	SetupComp(MarkWhite, Root, Cube, Mat);
	MarkWhite->SetCastShadow(false);
	SetupComp(Cabins, Root, Cube, Mat);
	SetupComp(Wheels, Root, Cyl, Mat);
	for (int32 G = 0; G < BodyGroups; ++G)
	{
		UInstancedStaticMeshComponent* B = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Body%d"), G));
		SetupComp(B, Root, Cube, Mat);
		Bodies.Add(B);
	}
}

FVector2D ACityTraffic::StreetPoint(uint8 Axis, int32 Street, float T, float Off) const
{
	const float Center = Streets[Axis][Street];
	return Axis == 0 ? FVector2D(T, Center + Off) : FVector2D(Center + Off, T);
}

FVector2D ACityTraffic::SlotXY(const FSlot& S) const
{
	return StreetPoint(S.Axis, S.Street, S.Pos, S.Sign * (DriveW * 0.5f + Cfg.ParkingStripWidth * 0.5f));
}

float ACityTraffic::SlotYaw(const FSlot& S) const
{
	return YawOf(S.Axis, SlotDir(S));
}

FVector2D ACityTraffic::CarXY(const FCar& C) const
{
	if (!C.bDriving && Slots.IsValidIndex(C.Slot)) { return SlotXY(Slots[C.Slot]); }
	// Circulacion por la derecha: la derecha de (1,0) es (0,1) y la de (0,1) es (-1,0).
	const float Off = (C.Lane + 0.5f) * LaneW;
	return StreetPoint(C.Axis, C.Street, C.Pos, C.Axis == 0 ? C.Dir * Off : -C.Dir * Off);
}

int32 ACityTraffic::AddCar(int32 SlotIndex, bool bOwned)
{
	FCar C;
	const FSlot& S = Slots[SlotIndex];
	C.Axis = S.Axis;
	C.Street = S.Street;
	C.Dir = SlotDir(S);
	C.Pos = S.Pos;
	C.Slot = SlotIndex;
	C.bOwned = bOwned;
	C.Yaw = SlotYaw(S);
	C.SpeedFactor = Rand.FRandRange(0.85f, 1.05f);
	C.Group = Rand.RandRange(0, BodyGroups - 1);
	const int32 Id = Cars.Add(C);
	Slots[SlotIndex].Car = Id;

	Bodies[C.Group]->AddInstance(FTransform::Identity);
	GroupCars[C.Group].Add(Id);
	Cabins->AddInstance(FTransform::Identity);
	for (int32 W = 0; W < 4; ++W) { Wheels->AddInstance(FTransform::Identity); }
	bDirty = true;
	return Id;
}

void ACityTraffic::Build(const FCityLayout& Layout, const FCityTrafficParams& Params, float StreetWidth, float MarkHeight, ACityCrossings* InCrossings,
	const TFunction<float(const FVector2D&)>& HeightFn)
{
	Cfg = Params;
	Crossings = InCrossings;
	Height = HeightFn;
	StreetW = FMath::Max(StreetWidth, 100.f);
	MarkH = MarkHeight;
	Rand.Initialize(Params.Seed);
	Cars.Reset();
	Slots.Reset();
	Streets[0].Reset();
	Streets[1].Reset();
	for (TArray<int32>& G : GroupCars) { G.Reset(); }
	MarkWhite->ClearInstances();
	Cabins->ClearInstances();
	Wheels->ClearInstances();
	for (UInstancedStaticMeshComponent* B : Bodies) { B->ClearInstances(); }

	auto ZAt = [this](const FVector2D& P) { return GroundZ(P); };
	auto TiltAt = [this](const FVector2D& P)
	{
		if (!Height) { return FQuat::Identity; }
		const float D = 100.f;
		const float DX = (Height(P + FVector2D(D, 0.f)) - Height(P - FVector2D(D, 0.f))) / (2.f * D);
		const float DY = (Height(P + FVector2D(0.f, D)) - Height(P - FVector2D(0.f, D))) / (2.f * D);
		return FQuat::FindBetweenNormals(FVector::UpVector, FVector(-DX, -DY, 1.f).GetSafeNormal());
	};
	auto AddMark = [&](const FVector2D& A, const FVector2D& B, float Width)
	{
		const FVector2D Mid = (A + B) * 0.5f;
		const float Len = (B - A).Size();
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
		MarkWhite->AddInstance(FTransform(TiltAt(Mid) * FRotator(0.f, Yaw, 0.f).Quaternion(), FVector(Mid.X, Mid.Y, ZAt(Mid) + MarkH),
			FVector(Len / 100.f, Width / 100.f, 0.04f)));
	};

	// ---- Calles: las verticales ocupan todo el alto; las horizontales son tiras entre manzanas ----
	for (const FCityRect& R : Layout.Roads)
	{
		const bool bVertical = R.Size.Y > Layout.TotalSize.Y * 0.99f;
		TArray<float>& List = Streets[bVertical ? 1 : 0];
		const float C = bVertical ? R.Center.X : R.Center.Y;
		bool bKnown = false;
		for (float V : List) { if (FMath::Abs(V - C) < 1.f) { bKnown = true; break; } }
		if (!bKnown) { List.Add(C); }
	}
	Streets[0].Sort();
	Streets[1].Sort();
	if (Streets[0].Num() < 2 || Streets[1].Num() < 2) { Streets[0].Reset(); Streets[1].Reset(); return; }

	// ---- Reparto del ancho: plazas a cada lado (si caben con al menos un carril minimo por sentido) y carriles en medio ----
	const float ParkW = Params.ParkingStripWidth;
	const bool bParking = Params.bStreetParking && (StreetW - 2.f * ParkW) >= 2.f * Params.MinLaneWidth;
	Cfg.ParkingStripWidth = bParking ? ParkW : 0.f;
	DriveW = StreetW - 2.f * Cfg.ParkingStripWidth;
	const int32 MaxByWidth = FMath::Max(1, FMath::FloorToInt(DriveW / (2.f * FMath::Max(Params.MinLaneWidth, 100.f))));
	LaneCount = FMath::Clamp(FMath::RoundToInt(DriveW / (2.f * FMath::Max(Params.TargetLaneWidth, 100.f))), 1,
		FMath::Min(FMath::Max(Params.MaxLanesPerDirection, 1), MaxByWidth));
	LaneW = DriveW / (2.f * LaneCount);
	CarWid = FMath::Min(185.f, FMath::Min(LaneW, bParking ? ParkW : LaneW) * 0.82f);
	CarLen = CarWid * 2.35f;

	for (uint8 Axis = 0; Axis < 2; ++Axis)
	{
		const TArray<float>& Cross = Streets[1 - Axis];
		for (int32 Street = 0; Street < Streets[Axis].Num(); ++Street)
		{
			auto Pt = [&](float T, float Off) { return StreetPoint(Axis, Street, T, Off); };
			for (int32 J = 0; J + 1 < Cross.Num(); ++J)
			{
				const float A = Cross[J] + StreetW * 0.5f + Params.EndGap;
				const float B = Cross[J + 1] - StreetW * 0.5f - Params.EndGap;
				if (B - A < 150.f) { continue; }

				if (Params.bMarkings)
				{
					// Todo en blanco. Continua: tramos de 3 m (siguen el terreno). Discontinua: 3 m pintado + 3 m libre.
					auto Solid = [&](float From, float To, float Off, float W)
					{
						for (float T = From; T < To - 1.f; T += 300.f) { AddMark(Pt(T, Off), Pt(FMath::Min(T + 300.f, To), Off), W); }
					};
					auto Dashed = [&](float From, float To, float Off, float W)
					{
						for (float T = From; T + 50.f < To; T += 600.f) { AddMark(Pt(T, Off), Pt(FMath::Min(T + 300.f, To), Off), W); }
					};
					// Lado de la calle (Sign) -> extremo por el que llegan sus coches al cruce (ahi la linea pasa a continua).
					auto ApproachAtB = [Axis](float Sign) { return Axis == 0 ? Sign > 0.f : Sign < 0.f; };
					const float SolidRun = FMath::Min(500.f, (B - A) * 0.35f);

					// Separacion de sentidos: doble continua con varios carriles; con uno, discontinua y continua junto a los cruces.
					if (LaneCount >= 2)
					{
						Solid(A, B, -15.f, 12.f);
						Solid(A, B, 15.f, 12.f);
					}
					else
					{
						Solid(A, A + SolidRun, 0.f, 14.f);
						Dashed(A + SolidRun + 150.f, B - SolidRun - 150.f, 0.f, 14.f);
						Solid(B - SolidRun, B, 0.f, 14.f);
					}

					for (const float Sign : { -1.f, 1.f })
					{
						for (int32 K = 1; K < LaneCount; ++K)
						{
							const float Off = Sign * K * LaneW;
							if (ApproachAtB(Sign)) { Dashed(A, B - SolidRun - 150.f, Off, 12.f); Solid(B - SolidRun, B, Off, 12.f); }
							else { Solid(A, A + SolidRun, Off, 12.f); Dashed(A + SolidRun + 150.f, B, Off, 12.f); }
						}
						// Linea continua que separa la calzada de la banda de aparcamiento (o del bordillo si no hay plazas).
						Solid(A, B, Sign * (bParking ? DriveW * 0.5f : DriveW * 0.5f - 25.f), 12.f);
					}
				}

				if (bParking)
				{
					const float SlotLen = Params.ParkingSlotLength;
					const int32 Count = FMath::FloorToInt((B - A) / SlotLen);
					const float Start = (A + B - Count * SlotLen) * 0.5f;
					for (const int8 Sign : { (int8)-1, (int8)1 })
					{
						const float Edge = DriveW * 0.5f;
						if (Params.bMarkings)
						{
							for (int32 K = 0; K <= Count; ++K)
							{
								const float T = Start + K * SlotLen;
								AddMark(Pt(T, Sign * Edge), Pt(T, Sign * (Edge + ParkW * 0.85f)), 12.f);
							}
						}
						for (int32 K = 0; K < Count; ++K)
						{
							FSlot S;
							S.Axis = Axis;
							S.Street = Street;
							S.Seg = J;
							S.Sign = Sign;
							S.Pos = Start + (K + 0.5f) * SlotLen;
							Slots.Add(S);
						}
					}
				}
			}
		}
	}

	// Coches aparcados de decorado
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		if (Rand.FRand() < Params.ParkedCarRatio) { AddCar(I, false); }
	}

	Mids.Reset();
	static const FLinearColor Colors[BodyGroups] = {
		FLinearColor(0.65f, 0.03f, 0.03f), FLinearColor(0.05f, 0.18f, 0.6f), FLinearColor(0.55f, 0.55f, 0.58f),
		FLinearColor(0.9f, 0.9f, 0.88f), FLinearColor(0.1f, 0.35f, 0.15f) };
	for (int32 G = 0; G < BodyGroups; ++G) { Mids.Add(Tint(Bodies[G], Colors[G])); }
	Mids.Add(Tint(Cabins, FLinearColor(0.02f, 0.03f, 0.05f)));
	Mids.Add(Tint(Wheels, FLinearColor(0.015f, 0.015f, 0.015f)));
	Mids.Add(Tint(MarkWhite, FLinearColor(1.f, 1.f, 0.97f)));

	UE_LOG(LogTemp, Log, TEXT("CityTraffic: %d carriles por sentido (%.0f cm), %d plazas en cordon, %d coches aparcados"),
		LaneCount, LaneW, Slots.Num(), Cars.Num());
	bDirty = true;
	UpdateInstances();
}

int32 ACityTraffic::ClaimCarNear(const FVector& WorldPos)
{
	const FVector L = GetActorTransform().InverseTransformPosition(WorldPos);
	const FVector2D P(L.X, L.Y);
	int32 Best = -1;
	float BestD = BigDist;
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		const int32 CarId = Slots[I].Car;
		if (CarId >= 0 && (Cars[CarId].bOwned || Cars[CarId].bDriving)) { continue; } // ya tiene dueno o esta reservada
		const float D = FVector2D::DistSquared(SlotXY(Slots[I]), P);
		if (D < BestD) { BestD = D; Best = I; }
	}
	if (Best < 0) { return -1; }
	if (Slots[Best].Car >= 0)
	{
		Cars[Slots[Best].Car].bOwned = true;
		return Slots[Best].Car;
	}
	const int32 Id = AddCar(Best, true);
	UpdateInstances();
	return Id;
}

FVector ACityTraffic::GetCarDoorWorld(int32 CarId) const
{
	if (!Cars.IsValidIndex(CarId) || !Slots.IsValidIndex(Cars[CarId].Slot)) { return GetActorLocation(); }
	const FSlot& S = Slots[Cars[CarId].Slot];
	// En la acera, a la altura de la plaza.
	const FVector2D P = StreetPoint(S.Axis, S.Street, S.Pos, S.Sign * (StreetW * 0.5f + 80.f));
	return GetActorTransform().TransformPosition(FVector(P.X, P.Y, Cfg.SidewalkHeight + GroundZ(P)));
}

bool ACityTraffic::StartDrive(int32 CarId, const FVector& DestWorld, ACityPerson* Driver)
{
	if (!Cars.IsValidIndex(CarId) || Cars[CarId].bDriving || !Slots.IsValidIndex(Cars[CarId].Slot)) { return false; }
	const FVector L = GetActorTransform().InverseTransformPosition(DestWorld);
	const FVector2D P(L.X, L.Y);
	int32 Best = -1;
	float BestD = BigDist;
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		if (Slots[I].Car >= 0) { continue; }
		const float D = FVector2D::DistSquared(SlotXY(Slots[I]), P);
		if (D < BestD) { BestD = D; Best = I; }
	}
	if (Best < 0) { return false; }

	FCar& C = Cars[CarId];
	const FVector2D Old = CarXY(C) + C.Blend;
	const FSlot& From = Slots[C.Slot];
	Slots[C.Slot].Car = -1;
	C.Slot = -1;
	C.Axis = From.Axis;
	C.Street = From.Street;
	C.Dir = SlotDir(From);
	C.Pos = From.Pos;
	C.Lane = LaneCount - 1;
	C.Speed = 0.f;
	C.bDriving = true;
	C.Target = Best;
	C.Driver = Driver;
	C.Blend = Old - CarXY(C);
	Slots[Best].Car = CarId; // reservada
	bDirty = true;
	return true;
}

int32 ACityTraffic::ChooseHeading(int32 IX, int32 IY, int32 HeadingIn, const FSlot& Goal) const
{
	// Busqueda en anchura sobre (cruce, rumbo de llegada): devuelve el primer rumbo del camino mas corto que entra en el tramo
	// de la plaza por el lado correcto. Sin cambios de sentido (no hay giros de 180 grados).
	const int32 NX = Streets[1].Num(), NY = Streets[0].Num();
	const int8 GDir = SlotDir(Goal);
	const int32 GoalHeading = HeadingOf(Goal.Axis, GDir);
	const int32 EX = Goal.Axis == 0 ? (GDir > 0 ? Goal.Seg : Goal.Seg + 1) : Goal.Street;
	const int32 EY = Goal.Axis == 0 ? Goal.Street : (GDir > 0 ? Goal.Seg : Goal.Seg + 1);
	static const int32 DX[4] = { 1, -1, 0, 0 };
	static const int32 DY[4] = { 0, 0, 1, -1 };

	struct FNode { int32 X, Y, In, First; };
	TArray<FNode> Queue;
	TBitArray<> Seen(false, NX * NY * 4);
	Queue.Add({ IX, IY, HeadingIn, -1 });
	int32 Fallback = -1;
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FNode N = Queue[Head];
		for (int32 H = 0; H < 4; ++H)
		{
			if (H == (N.In ^ 1)) { continue; }
			const int32 X = N.X + DX[H], Y = N.Y + DY[H];
			if (X < 0 || Y < 0 || X >= NX || Y >= NY) { continue; }
			const int32 First = N.First < 0 ? H : N.First;
			if (Fallback < 0) { Fallback = First; }
			if (N.X == EX && N.Y == EY && H == GoalHeading) { return First; }
			const int32 Key = (Y * NX + X) * 4 + H;
			if (Seen[Key]) { continue; }
			Seen[Key] = true;
			Queue.Add({ X, Y, H, First });
		}
	}
	return Fallback >= 0 ? Fallback : HeadingIn;
}

void ACityTraffic::StepCar(int32 Index, float Dt)
{
	FCar& C = Cars[Index];
	const TArray<float>& Cross = Streets[1 - C.Axis];

	int32 Next = -1;
	float Best = BigDist;
	for (int32 J = 0; J < Cross.Num(); ++J)
	{
		const float D = (Cross[J] - C.Pos) * C.Dir;
		if (D > 0.f && D < Best) { Best = D; Next = J; }
	}

	const float MaxV = Cfg.MaxSpeed * C.SpeedFactor;
	float Limit = MaxV;

	// ¿Esta ya en el tramo de su plaza, con la plaza por delante?
	const FSlot* Goal = Slots.IsValidIndex(C.Target) ? &Slots[C.Target] : nullptr;
	const float ToGoal = Goal ? (Goal->Pos - C.Pos) * C.Dir : -BigDist;
	const bool bApproach = Goal && Goal->Axis == C.Axis && Goal->Street == C.Street && SlotDir(*Goal) == C.Dir && ToGoal > -60.f
		&& (Next < 0 || (Cross[Next] - Goal->Pos) * C.Dir > 0.f);

	if (bApproach)
	{
		if (C.Lane != LaneCount - 1)
		{
			const FVector2D Old = CarXY(C) + C.Blend;
			C.Lane = LaneCount - 1;
			C.Blend = Old - CarXY(C);
		}
		if (ToGoal <= 25.f)
		{
			// Aparca: se mete en la plaza y avisa al conductor para que se baje.
			const FVector2D Old = CarXY(C) + C.Blend;
			C.bDriving = false;
			C.Slot = C.Target;
			C.Target = -1;
			C.Speed = 0.f;
			C.Pos = Slots[C.Slot].Pos;
			C.Blend = Old - SlotXY(Slots[C.Slot]);
			bDirty = true;
			if (ACityPerson* Driver = C.Driver.Get()) { Driver->OnCarParked(GetCarDoorWorld(Index)); }
			C.Driver = nullptr;
			return;
		}
		Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * ToGoal) + 40.f);
	}
	else if (Next >= 0)
	{
		// Semaforo (misma fase que el de peatones de ese eje)
		const float StopD = Best - (StreetW * 0.5f + Cfg.EndGap + CarLen * 0.5f);
		const bool bGreen = !Crossings.IsValid() || Crossings->IsGreenForCars(C.Axis == 0 ? 1 : 2);
		if (!bGreen && StopD > -30.f)
		{
			const float BrakeDist = C.Speed * C.Speed / (2.f * Brake);
			if (StopD >= BrakeDist * 0.7f - 5.f || C.Speed < 80.f)
			{
				Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * FMath::Max(StopD, 0.f)));
			}
		}
	}

	// Coche de delante en el mismo carril
	float Ahead = BigDist;
	for (int32 J = 0; J < Cars.Num(); ++J)
	{
		const FCar& O = Cars[J];
		if (J == Index || !O.bDriving || O.Axis != C.Axis || O.Street != C.Street || O.Dir != C.Dir || O.Lane != C.Lane) { continue; }
		const float D = (O.Pos - C.Pos) * C.Dir;
		if (D > 0.f && D < Ahead) { Ahead = D; }
	}
	if (Ahead < BigDist)
	{
		Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * FMath::Max(Ahead - CarLen - 80.f, 0.f)));
	}

	if (Limit > C.Speed) { C.Speed = FMath::Min(Limit, C.Speed + Accel * Dt); }
	else { C.Speed = FMath::Max(Limit, C.Speed - Brake * 2.f * Dt); }

	C.Pos += C.Dir * C.Speed * Dt;

	// Centro del cruce: elegir rumbo hacia la plaza
	if (Next >= 0 && (Cross[Next] - C.Pos) * C.Dir <= 0.f && Goal)
	{
		const int32 IX = C.Axis == 0 ? Next : C.Street;
		const int32 IY = C.Axis == 0 ? C.Street : Next;
		const int32 In = HeadingOf(C.Axis, C.Dir);
		const int32 Out = ChooseHeading(IX, IY, In, *Goal);
		const uint8 NewAxis = Out < 2 ? 0 : 1;
		if (NewAxis != C.Axis)
		{
			const FVector2D Old = CarXY(C) + C.Blend;
			const float NewPos = Streets[C.Axis][C.Street];
			const int8 NewDir = (Out % 2 == 0) ? 1 : -1;
			// Giro a la derecha -> carril exterior; a la izquierda -> carril interior.
			const bool bRight = C.Axis == 0 ? (NewDir == C.Dir) : (NewDir != C.Dir);
			C.Axis = NewAxis;
			C.Street = Next;
			C.Dir = NewDir;
			C.Lane = bRight ? LaneCount - 1 : 0;
			C.Pos = NewPos + NewDir * 20.f;
			C.Speed = FMath::Min(C.Speed, MaxV * 0.55f);
			C.Blend = Old - CarXY(C);
		}
	}
}

void ACityTraffic::UpdateInstances()
{
	const float WheelR = CarWid * 0.19f;
	const float WheelW = CarWid * 0.13f;
	const float Ride = WheelR * 0.7f;
	const float BodyH = CarWid * 0.34f;
	const float CabH = CarWid * 0.3f;
	const FQuat WheelQ(FVector::ForwardVector, UE_HALF_PI); // cilindro tumbado: eje a lo largo de Y del coche

	TArray<FTransform> BodyT[BodyGroups];
	TArray<FTransform> CabinT;
	TArray<FTransform> WheelT;
	CabinT.SetNum(Cars.Num());
	WheelT.SetNum(Cars.Num() * 4);
	TArray<FTransform> PerCarBody;
	PerCarBody.SetNum(Cars.Num());

	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		const FCar& C = Cars[I];
		const FVector2D P = CarXY(C) + C.Blend;
		const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(C.Yaw)), FMath::Sin(FMath::DegreesToRadians(C.Yaw)));
		float Pitch = 0.f, Z = 0.f;
		if (Height)
		{
			const float ZF = Height(P + Fwd * CarLen * 0.5f);
			const float ZB = Height(P - Fwd * CarLen * 0.5f);
			Pitch = FMath::RadiansToDegrees(FMath::Atan2(ZF - ZB, CarLen));
			Z = (ZF + ZB) * 0.5f;
		}
		const FQuat Rot = FRotator(Pitch, C.Yaw, 0.f).Quaternion();
		const FVector Ground(P.X, P.Y, Z + 1.f);
		PerCarBody[I] = FTransform(Rot, Ground + Rot.RotateVector(FVector(0.f, 0.f, Ride + BodyH * 0.5f)), FVector(CarLen / 100.f, CarWid / 100.f, BodyH / 100.f));
		CabinT[I] = FTransform(Rot, Ground + Rot.RotateVector(FVector(-CarLen * 0.06f, 0.f, Ride + BodyH + CabH * 0.5f)),
			FVector(CarLen * 0.52f / 100.f, CarWid * 0.84f / 100.f, CabH / 100.f));
		int32 W = 0;
		for (const float X : { -0.32f, 0.32f })
		{
			for (const float Y : { -0.45f, 0.45f })
			{
				WheelT[I * 4 + W++] = FTransform(Rot * WheelQ, Ground + Rot.RotateVector(FVector(X * CarLen, Y * CarWid, WheelR)),
					FVector(2.f * WheelR / 100.f, 2.f * WheelR / 100.f, WheelW / 100.f));
			}
		}
	}
	for (int32 G = 0; G < BodyGroups; ++G)
	{
		for (int32 Id : GroupCars[G]) { BodyT[G].Add(PerCarBody[Id]); }
		if (BodyT[G].Num() > 0) { Bodies[G]->BatchUpdateInstancesTransforms(0, BodyT[G], false, true, true); }
	}
	if (CabinT.Num() > 0)
	{
		Cabins->BatchUpdateInstancesTransforms(0, CabinT, false, true, true);
		Wheels->BatchUpdateInstancesTransforms(0, WheelT, false, true, true);
	}
}

void ACityTraffic::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	if (Dt <= 0.f || Cars.Num() == 0) { return; }

	bool bMoving = bDirty;
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		FCar& C = Cars[I];
		if (C.bDriving)
		{
			StepCar(I, Dt);
			bMoving = true;
		}
		if (!C.Blend.IsZero())
		{
			C.Blend *= FMath::Exp(-4.f * Dt);
			if (C.Blend.SizeSquared() < 1.f) { C.Blend = FVector2D::ZeroVector; }
			bMoving = true;
		}
		const float TargetYaw = YawOf(C.Axis, C.Dir);
		if (!FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(C.Yaw, TargetYaw), 0.f, 0.1f))
		{
			C.Yaw = FMath::FindDeltaAngleDegrees(0.f, FMath::FixedTurn(C.Yaw, TargetYaw, 240.f * Dt));
			bMoving = true;
		}
	}
	if (bMoving)
	{
		UpdateInstances();
		bDirty = false;
	}
}

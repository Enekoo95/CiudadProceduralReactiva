#include "Streets/CityTraffic.h"
#include "Streets/CityCrossings.h"
#include "People/CityPerson.h"

namespace
{
	constexpr float Accel = 450.f;   // cm/s^2
	constexpr float Brake = 700.f;   // cm/s^2 (frenada comoda; se permite el doble en emergencia)
}

ACityTraffic::ACityTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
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
			// Solo por calles que existen (entre manzanas unidas no hay calle).
			const bool bOpen = H == 0 ? HasSegment(0, N.Y, N.X) : H == 1 ? HasSegment(0, N.Y, N.X - 1)
				: H == 2 ? HasSegment(1, N.X, N.Y) : HasSegment(1, N.X, N.Y - 1);
			if (!bOpen) { continue; }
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
			if (ACityPerson* Driver = Cast<ACityPerson>(C.Driver.Get())) { Driver->OnCarParked(GetCarDoorWorld(Index)); }
			C.Driver = nullptr;
			return;
		}
		Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * ToGoal) + 40.f);
	}
	else if (Next >= 0)
	{
		// Semaforo (misma fase que el de peatones de ese eje)
		const float StopD = Best - (StreetW * 0.5f + Cfg.EndGap + CarLen * 0.5f);
		const bool bGreen = !Crossings.IsValid() || !HasCrossStreet(C.Axis, C.Street, Next) || Crossings->IsGreenForCars(C.Axis == 0 ? 1 : 2);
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

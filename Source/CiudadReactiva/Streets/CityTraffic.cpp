#include "Streets/CityTraffic.h"
#include "Streets/CityCrossings.h"
#include "People/CityPerson.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"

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

bool ACityTraffic::GetCarAccess(int32 CarId, TArray<FVector>& OutPath, float& OutYaw) const
{
	OutPath.Reset();
	if (!Cars.IsValidIndex(CarId) || Cars[CarId].bDriving || !Slots.IsValidIndex(Cars[CarId].Slot)) { return false; }
	const FSlot& S = Slots[Cars[CarId].Slot];
	const int8 Dir = SlotDir(S);
	const float Yaw = SlotYaw(S);
	const FVector2D Center = SlotXY(S);
	const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	const FVector2D Right(-Fwd.Y, Fwd.X); // derecha del coche (hacia la acera)
	const FTransform T = GetActorTransform();

	// 1) Acera a la altura del morro. 2) Calzada, delante del coche. 3) Junto a la puerta del conductor (lado de la calzada).
	// MM_Car_GetIn mueve al personaje ~2 m a su derecha y 0,5 m hacia atras hasta el asiento: empieza 2,3 m a la izquierda
	// del centro del coche y un poco adelantado, mirando hacia el morro.
	const FVector2D Curb = StreetPoint(S.Axis, S.Street, S.Pos + Dir * (CarLen * 0.5f + 90.f), S.Sign * (StreetW * 0.5f + 80.f));
	const FVector2D Front = Center + Fwd * (CarLen * 0.5f + 90.f);
	const FVector2D Door = Center - Right * 233.f + Fwd * 31.f;
	OutPath.Add(T.TransformPosition(FVector(Curb.X, Curb.Y, Cfg.SidewalkHeight + GroundZ(Curb))));
	OutPath.Add(T.TransformPosition(FVector(Front.X, Front.Y, Cfg.RoadTopZ + GroundZ(Front))));
	OutPath.Add(T.TransformPosition(FVector(Door.X, Door.Y, Cfg.RoadTopZ + GroundZ(Door))));
	OutYaw = T.GetRotation().Rotator().Yaw + Yaw;
	return true;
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
	C.Lane = LaneCount - 1;
	C.Speed = 0.f;
	C.bDriving = true;
	C.Target = Best;
	C.Driver = Driver;
	C.Blend = FVector2D::ZeroVector;
	C.Wait = 0.8f; // arranca el motor, mira por el retrovisor...
	C.PlanKey = -1;
	// Sale de la plaza en una curva suave hasta el carril de la derecha, 6,5 m mas adelante.
	const FVector2D Fwd = HeadingVec(HeadingOf(C.Axis, C.Dir));
	C.Man = 0;
	C.Pos = From.Pos + C.Dir * 650.f;
	const FVector2D LaneP = CarXY(C);
	StartManeuver(C, 4, Old, Fwd, LaneP, Fwd, C.Pos, 0.25f, 0.45f);
	Slots[Best].Car = CarId; // reservada
	bDirty = true;
	return true;
}

bool ACityTraffic::CrossTrafficNear(int32 IX, int32 IY, uint8 MyAxis, int32 Self) const
{
	// ¿Viene (o esta dentro del cruce) algun coche por la otra calle? Se mira hasta 25 m antes del cruce.
	const uint8 Other = 1 - MyAxis;
	const int32 Street = Other == 0 ? IY : IX;     // calle del otro eje que pasa por el cruce
	const float CrossPos = Other == 0 ? Streets[1][IX] : Streets[0][IY]; // coordenada del cruce a lo largo de esa calle
	for (int32 J = 0; J < Cars.Num(); ++J)
	{
		const FCar& O = Cars[J];
		if (J == Self || !O.bDriving || O.Axis != Other || O.Street != Street) { continue; }
		const float Ahead = (CrossPos - O.Pos) * O.Dir; // > 0: aun no ha llegado
		if (Ahead > -StreetW * 0.5f && Ahead < 2500.f) { return true; }
	}
	return false;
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

FVector2D ACityTraffic::HeadingVec(int32 Heading)
{
	static const FVector2D V[4] = { FVector2D(1.f, 0.f), FVector2D(-1.f, 0.f), FVector2D(0.f, 1.f), FVector2D(0.f, -1.f) };
	return V[FMath::Clamp(Heading, 0, 3)];
}

void ACityTraffic::StartManeuver(FCar& C, uint8 Kind, const FVector2D& P0, const FVector2D& D0, const FVector2D& P3, const FVector2D& D3,
	float EndPos, float K0, float K3)
{
	const float Dist = (P3 - P0).Size();
	C.MP[0] = P0;
	C.MP[1] = P0 + D0 * (Dist * K0);
	C.MP[2] = P3 - D3 * (Dist * K3);
	C.MP[3] = P3;
	float Len = Dist;
	BezierParam(C.MP, 1.f, &Len);
	C.MLen = FMath::Max(Len, 1.f);
	C.MEnd = EndPos;
	C.Pos = EndPos - C.Dir * C.MLen;
	C.Man = Kind;
	C.Blend = FVector2D::ZeroVector;
	bDirty = true;
}

void ACityTraffic::CancelManeuver(FCar& C)
{
	if (C.Man == 0) { return; }
	const FVector2D Seen = CarXY(C) + C.Blend;
	C.Man = 0;
	C.SkipCross = -1;
	C.Blend = Seen - CarXY(C); // se disuelve en unas decimas
}

void ACityTraffic::StartLaneChange(FCar& C, int32 NewLane, float Length)
{
	const FVector2D Seen = CarXY(C) + C.Blend;
	const FVector2D Fwd = HeadingVec(HeadingOf(C.Axis, C.Dir));
	const float From = C.Pos;
	C.Man = 0;
	C.Lane = NewLane;
	C.Pos = From + C.Dir * Length;
	const FVector2D P3 = CarXY(C);
	StartManeuver(C, 1, Seen, Fwd, P3, Fwd, C.Pos, 0.4f, 0.4f);
}

void ACityTraffic::StepCar(int32 Index, float Dt)
{
	FCar& C = Cars[Index];
	if (C.Wait > 0.f) { C.Wait -= Dt; return; }

	const TArray<float>& Cross = Streets[1 - C.Axis];
	const float Half = StreetW * 0.5f;
	constexpr float TurnV = 450.f;   // ~16 km/h dentro del cruce
	constexpr float ParkV = 300.f;   // ~11 km/h al meterse en la plaza

	int32 Next = -1;
	float Best = BigDist;
	for (int32 J = 0; J < Cross.Num(); ++J)
	{
		if (C.Man == 2 && J == C.SkipCross) { continue; } // el cruce del que esta saliendo
		const float D = (Cross[J] - C.Pos) * C.Dir;
		if (D > 0.f && D < Best) { Best = D; Next = J; }
	}

	const float MaxV = Cfg.MaxSpeed * C.SpeedFactor;
	float Limit = MaxV;

	// ¿Esta ya en el tramo de su plaza, con la plaza por delante?
	const FSlot* Goal = Slots.IsValidIndex(C.Target) ? &Slots[C.Target] : nullptr;
	const float ToGoal = Goal ? (Goal->Pos - C.Pos) * C.Dir : -BigDist;
	const bool bApproach = Goal && Goal->Axis == C.Axis && Goal->Street == C.Street && SlotDir(*Goal) == C.Dir && ToGoal > -150.f
		&& (Next < 0 || (Cross[Next] - Goal->Pos) * C.Dir > 0.f);

	// Rumbo en el proximo cruce (se calcula una vez por cruce): para frenar antes de girar y ponerse en el carril bueno.
	bool bTurnAhead = false, bTurnRight = false;
	int32 PlanOut = -1;
	if (Goal && Next >= 0 && !bApproach)
	{
		const int32 IX = C.Axis == 0 ? Next : C.Street;
		const int32 IY = C.Axis == 0 ? C.Street : Next;
		const int32 In = HeadingOf(C.Axis, C.Dir);
		const int32 Key = (IX * 1000 + IY) * 4 + In;
		if (C.PlanKey != Key) { C.PlanKey = Key; C.PlanOut = ChooseHeading(IX, IY, In, *Goal); }
		PlanOut = C.PlanOut;
		bTurnAhead = PlanOut >= 0 && (PlanOut < 2 ? 0 : 1) != C.Axis;
		if (bTurnAhead)
		{
			const int8 NewDir = (PlanOut % 2 == 0) ? 1 : -1;
			bTurnRight = C.Axis == 0 ? (NewDir == C.Dir) : (NewDir != C.Dir);
		}
	}

	if (bApproach)
	{
		if (C.Man == 0 && C.Lane != LaneCount - 1)
		{
			// Al carril de la derecha para poder aparcar.
			if (ToGoal > 900.f) { StartLaneChange(C, LaneCount - 1, FMath::Min(1000.f, ToGoal - 750.f)); }
			else
			{
				const FVector2D Seen = CarXY(C) + C.Blend;
				C.Lane = LaneCount - 1;
				C.Blend = Seen - CarXY(C);
			}
		}
		if (C.Man == 0 && C.Lane == LaneCount - 1 && ToGoal <= 750.f && ToGoal > 120.f)
		{
			// Se mete en la plaza en una curva suave.
			const FVector2D Seen = CarXY(C) + C.Blend;
			const FVector2D Fwd = HeadingVec(HeadingOf(C.Axis, C.Dir));
			StartManeuver(C, 3, Seen, Fwd, SlotXY(*Goal), Fwd, Goal->Pos, 0.45f, 0.3f);
		}
		const float ToGoalNow = (Goal->Pos - C.Pos) * C.Dir;
		if (ToGoalNow <= 25.f && (C.Speed < 120.f || ToGoalNow < -20.f))
		{
			// Aparcado: se queda en la plaza y, un momento despues, se baja el conductor.
			const FVector2D Seen = CarXY(C) + C.Blend;
			C.bDriving = false;
			C.Man = 0;
			C.Slot = C.Target;
			C.Target = -1;
			C.Speed = 0.f;
			C.Pos = Slots[C.Slot].Pos;
			C.Blend = Seen - SlotXY(Slots[C.Slot]);
			C.ExitWait = 0.6f;
			bDirty = true;
			return;
		}
		Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * 0.6f * FMath::Max(ToGoalNow - 5.f, 0.f)) + 15.f);
		if (C.Man == 3) { Limit = FMath::Min(Limit, ParkV); }
		else if (ToGoalNow < 2500.f) { Limit = FMath::Min(Limit, MaxV * 0.6f); }
	}
	else if (Next >= 0)
	{
		// Antes de girar: ponerse en el carril del lado del giro y frenar a velocidad de curva.
		if (bTurnAhead)
		{
			const int32 Want = bTurnRight ? LaneCount - 1 : 0;
			const float ToEdge = Best - Half;
			if (C.Man == 0 && C.Lane != Want && ToEdge > 900.f) { StartLaneChange(C, Want, FMath::Min(1100.f, ToEdge - 250.f)); }
			Limit = FMath::Min(Limit, FMath::Sqrt(TurnV * TurnV + 2.f * Brake * 0.8f * FMath::Max(ToEdge, 0.f)));
		}

		if (Crossings.IsValid())
		{
			// Regla del cruce que viene: semaforo, STOP, ceda el paso o via preferente.
			const int32 IX = C.Axis == 0 ? Next : C.Street;
			const int32 IY = C.Axis == 0 ? C.Street : Next;
			const float StopD = Best - (Half + GetStopGap(C.Axis, C.Street, Next, C.Dir) + CarLen * 0.5f);
			const ECityCarRule Rule = HasCrossStreet(C.Axis, C.Street, Next) ? Crossings->GetCarRule(IX, IY, C.Axis) : ECityCarRule::Go;
			const int32 Key = IX * 1000 + IY;
			auto HoldAtLine = [&]() { Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * FMath::Max(StopD, 0.f))); };

			if (Rule == ECityCarRule::Light && StopD > -30.f)
			{
				// Verde: pasa. Ambar: para si le da para frenar con comodidad (si no, ya no puede y pasa).
				// Rojo: para siempre en la linea (antes de cruzar). Todos los semaforos van sincronizados, sin dos verdes a la vez.
				const ECityLight Light = Crossings->GetCarLight(C.Axis == 0 ? 1 : 2);
				const float BrakeDist = C.Speed * C.Speed / (2.f * Brake);
				if (Light == ECityLight::Red || (Light == ECityLight::Amber && (StopD >= BrakeDist * 0.8f || C.Speed < 150.f)))
				{
					HoldAtLine();
				}
			}
			else if ((Rule == ECityCarRule::Stop || Rule == ECityCarRule::Yield) && StopD > -30.f)
			{
				const bool bClear = !CrossTrafficNear(IX, IY, C.Axis, Index);
				if (Rule == ECityCarRule::Stop && C.StopKey != Key)
				{
					// STOP: parar del todo en la linea, esperar un momento y salir solo si no viene nadie por la otra calle.
					HoldAtLine();
					if (StopD < 60.f && C.Speed < 30.f)
					{
						C.StopWait += Dt;
						if (C.StopWait > 1.2f && bClear) { C.StopKey = Key; C.StopWait = 0.f; }
					}
				}
				else if (!bClear)
				{
					HoldAtLine(); // ceda el paso (o STOP ya hecho) con alguien cruzando: esperar
				}
				else if (Rule == ECityCarRule::Yield && StopD < 1500.f)
				{
					Limit = FMath::Min(Limit, MaxV * 0.45f); // ceda el paso: entrar despacio
				}
			}
		}
	}
	if (C.Man == 2) { Limit = FMath::Min(Limit, TurnV); }
	if (C.Man == 4) { Limit = FMath::Min(Limit, ParkV * 1.3f); }

	// Peatones en la calzada por delante (cruzando una cebra, subiendo a su coche...): frenar y esperar a que pasen.
	{
		const FVector2D Seen = CarXY(C) + C.Blend;
		const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(C.Yaw)), FMath::Sin(FMath::DegreesToRadians(C.Yaw)));
		const FVector2D Side(-Fwd.Y, Fwd.X);
		float PedAhead = BigDist;
		for (const FPedOnRoad& Ped : PedsOnRoad)
		{
			const FVector2D Rel = Ped.Pos - Seen;
			const float D = FVector2D::DotProduct(Rel, Fwd);
			if (D <= 0.f || D > 2000.f) { continue; }
			// Distancia lateral ahora y dentro de 1,5 s (si va hacia el carril del coche, ya cuenta).
			const float Lat = FVector2D::DotProduct(Rel, Side);
			const float LatSoon = Lat + FVector2D::DotProduct(Ped.Vel, Side) * 1.5f;
			const float Near = (Lat * LatSoon <= 0.f) ? 0.f : FMath::Min(FMath::Abs(Lat), FMath::Abs(LatSoon));
			if (Near < 230.f) { PedAhead = FMath::Min(PedAhead, D); }
		}
		if (PedAhead < BigDist)
		{
			const float Gap = PedAhead - CarLen * 0.5f - 150.f;
			Limit = FMath::Min(Limit, FMath::Sqrt(2.f * Brake * FMath::Max(Gap, 0.f)));
			if (Gap < 60.f) { C.Speed = FMath::Min(C.Speed, 20.f); } // encima: frenazo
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

	// Acelera y frena con suavidad (sin saltos de velocidad).
	if (Limit > C.Speed) { C.Speed = FMath::Min(Limit, C.Speed + Accel * Dt); }
	else { C.Speed = FMath::Max(Limit, C.Speed - Brake * 1.6f * Dt); }

	C.Pos += C.Dir * C.Speed * Dt;

	// Fin de la maniobra en curva: sigue recto por su carril.
	if (C.Man != 0 && C.Man != 3 && (C.MEnd - C.Pos) * C.Dir <= 0.f)
	{
		C.Man = 0;
		C.SkipCross = -1;
	}

	// Entrada en el cruce: si gira, describe una curva desde su carril hasta el carril de la calle nueva.
	if (bTurnAhead && Next >= 0 && (Cross[Next] - C.Pos) * C.Dir <= Half)
	{
		if (C.Man == 1 || C.Man == 4) { CancelManeuver(C); }
		if (C.Man == 0)
		{
			const FVector2D Seen = CarXY(C) + C.Blend;
			const FVector2D DIn = HeadingVec(HeadingOf(C.Axis, C.Dir));
			const uint8 OldAxis = C.Axis;
			const int32 OldStreet = C.Street;
			const int8 NewDir = (PlanOut % 2 == 0) ? 1 : -1;
			C.Axis = PlanOut < 2 ? 0 : 1;
			C.Street = Next;
			C.Dir = NewDir;
			C.Lane = bTurnRight ? LaneCount - 1 : 0;
			C.PlanKey = -1;
			const float ExitPos = Streets[OldAxis][OldStreet] + NewDir * Half;
			C.Pos = ExitPos;
			const FVector2D P3 = CarXY(C);
			StartManeuver(C, 2, Seen, DIn, P3, HeadingVec(PlanOut), ExitPos, 0.39f, 0.39f);
			C.SkipCross = OldStreet;
			C.Speed = FMath::Min(C.Speed, TurnV);
		}
	}
}

void ACityTraffic::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	if (Dt <= 0.f || Cars.Num() == 0) { return; }

	// Peatones que pisan la calzada ahora mismo (no los de la acera ni los que van sentados conduciendo).
	PedsOnRoad.Reset();
	{
		const FTransform T = GetActorTransform();
		const float FeetLimit = (Cfg.RoadTopZ + Cfg.SidewalkHeight) * 0.5f;
		for (TActorIterator<ACityPerson> It(GetWorld()); It; ++It)
		{
			ACityPerson* P = *It;
			if (!P || P->IsHidden() || P->IsDrivingCar()) { continue; }
			const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
			const FVector L = T.InverseTransformPosition(P->GetActorLocation() - FVector(0.f, 0.f, Half));
			if (L.Z - GroundZ(FVector2D(L.X, L.Y)) > FeetLimit) { continue; } // en la acera
			const FVector V = T.InverseTransformVector(P->GetVelocity());
			PedsOnRoad.Add({ FVector2D(L.X, L.Y), FVector2D(V.X, V.Y) });
		}
	}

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
		if (!C.bDriving && C.ExitWait > 0.f)
		{
			C.ExitWait -= Dt;
			if (C.ExitWait <= 0.f)
			{
				C.ExitWait = -1.f;
				if (ACityPerson* Driver = Cast<ACityPerson>(C.Driver.Get())) { Driver->OnCarParked(GetCarDoorWorld(I)); }
				C.Driver = nullptr;
			}
		}
		if (C.Man != 0)
		{
			// En curva: el coche mira hacia donde va la curva.
			const FVector2D Tan = BezierTangent(C.MP, BezierParam(C.MP, ManeuverFrac(C)));
			if (!Tan.IsNearlyZero())
			{
				const float Want = FMath::RadiansToDegrees(FMath::Atan2(Tan.Y, Tan.X));
				C.Yaw = FMath::FindDeltaAngleDegrees(0.f, C.Yaw + FMath::FindDeltaAngleDegrees(C.Yaw, Want) * FMath::Min(1.f, 18.f * Dt));
			}
			bMoving = true;
			continue;
		}
		const float TargetYaw = YawOf(C.Axis, C.Dir);
		if (!FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(C.Yaw, TargetYaw), 0.f, 0.1f))
		{
			C.Yaw = FMath::FindDeltaAngleDegrees(0.f, FMath::FixedTurn(C.Yaw, TargetYaw, 120.f * Dt));
			bMoving = true;
		}
	}
	if (bMoving)
	{
		UpdateInstances();
		bDirty = false;
	}
}

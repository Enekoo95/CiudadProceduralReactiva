#include "Scene/CityScene.h"

#include "Buildings/CityBuilding.h"
#include "Props/CityBenches.h"
#include "Streets/CityCrossings.h"
#include "Streets/CityTraffic.h"
#include "People/CityClock.h"
#include "People/CityPerson.h"
#include "Engine/World.h"
#include "Math/RandomStream.h"

ACityScene::ACityScene()
{
	PersonClass = ACityPerson::StaticClass();
	RoadsClass = ACityTraffic::StaticClass(); // la calzada del plugin + circulacion de coches con conductor
}

void ACityScene::ClearScene()
{
	Super::ClearScene(); // destruye todo lo etiquetado con esta ciudad (gente y reloj incluidos)
	SpawnedPeople.Empty();
	Clock = nullptr;
}

/** Rato en un banco (horas de reloj): casi siempre entre 20 y 60 minutos, a veces hasta unas 2 horas. */
static float ParkStayHours(FRandomStream& Rng)
{
	return 0.33f + FMath::Square(Rng.FRand()) * 1.7f;
}

const FCityBenchSpot* ACityScene::PickBench(const FVector& NearLocation, const FTransform& SceneTransform, FRandomStream& Rng) const
{
	if (BenchList.IsEmpty())
	{
		return nullptr;
	}
	// Un banco al azar entre los 4 mas cercanos.
	TArray<int32> Order;
	for (int32 I = 0; I < BenchList.Num(); ++I) { Order.Add(I); }
	Order.Sort([&](int32 A, int32 B)
	{
		const FVector PA = SceneTransform.TransformPosition(FVector(BenchList[A].Pos.X, BenchList[A].Pos.Y, 0.f));
		const FVector PB = SceneTransform.TransformPosition(FVector(BenchList[B].Pos.X, BenchList[B].Pos.Y, 0.f));
		return FVector::DistSquared2D(PA, NearLocation) < FVector::DistSquared2D(PB, NearLocation);
	});
	return &BenchList[Order[Rng.RandRange(0, FMath::Min(3, Order.Num() - 1))]];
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
	Route.Add(Bench.Pos + Along * 140.f + Bench.Inward * 70.f);
	Route.Add(Bench.Pos + Bench.Inward * 70.f);
	Axis.Add(0); Axis.Add(0); Axis.Add(0);
}

bool ACityScene::BuildParkGoerRoute(const FCityLot& HomeLot, const FVector& HomeLocation, const FTransform& SceneTransform, FRandomStream& Rng,
	TArray<FVector>& OutRoute, TArray<uint8>& OutAxis, FVector& OutFacing) const
{
	const FCityBenchSpot* Bench = PickBench(HomeLocation, SceneTransform, Rng);
	if (!Bench)
	{
		return false;
	}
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

void ACityScene::SetupAfterWork(ACityPerson* Person, const FCityLot& HomeLot, const FCityLot& WorkLot, const FVector& WorkLocation,
	const TArray<ACityBuilding*>& Homes, ACityBuilding* OwnHome, const FTransform& SceneTransform, FRandomStream& Rng)
{
	if (!Person || Rng.FRand() >= ParkVisitChance)
	{
		return;
	}

	// Al salir del trabajo: visitar a un vecino (casa cercana al trabajo) o sentarse en un banco.
	const bool bFriend = BenchList.IsEmpty() || Rng.FRand() < 0.4f;
	if (bFriend)
	{
		TArray<ACityBuilding*> Candidates = Homes;
		Candidates.Remove(OwnHome);
		if (Candidates.IsEmpty())
		{
			return;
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
			return;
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
		return;
	}

	const FCityBenchSpot& Bench = *PickBench(WorkLocation, SceneTransform, Rng);
	const FCityLot ParkLot = MakeBenchLot(Bench);

	TArray<FVector2D> ToPark, ToHome;
	TArray<uint8> AxisToPark, AxisToHome;
	if (!Sidewalks.FindRoute(WorkLot, ParkLot, ToPark, &AxisToPark) || !Sidewalks.FindRoute(ParkLot, HomeLot, ToHome, &AxisToHome)
		|| ToPark.IsEmpty() || ToHome.IsEmpty())
	{
		return;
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
}

void ACityScene::StartScene()
{
	// Primero la ciudad (plugin): suelo, calles, edificios, parques, semaforos, calzada...
	Super::StartScene();

	UWorld* World = GetWorld();
	if (!World || !BuildingClass || !PersonClass)
	{
		return;
	}
	FRandomStream Rng(Seed);
	ACityTraffic* Traffic = Cast<ACityTraffic>(Roads);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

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

	// Entre MinCitizensPerHome y MaxCitizensPerHome personas en cada casa con gente (cada una con su propio trabajo y horario).
	TArray<ACityBuilding*> Residents;
	{
		const int32 InhabitedHomes = FMath::Clamp(FMath::CeilToInt(Homes.Num() * CitizenFraction), 0, Homes.Num());
		const int32 MinPer = FMath::Max(1, MinCitizensPerHome);
		const int32 MaxPer = FMath::Max(MinPer, MaxCitizensPerHome);
		for (int32 H = 0; H < InhabitedHomes && Residents.Num() < MaxCitizens; ++H)
		{
			const int32 Count = Rng.RandRange(MinPer, MaxPer);
			for (int32 K = 0; K < Count && Residents.Num() < MaxCitizens; ++K) { Residents.Add(Homes[H]); }
		}
	}
	const int32 NumCitizens = Residents.Num();

	// Red de aceras de la ciudad: las rutas van de fachada a fachada por las aceras y solo cruzan la calle por las esquinas.
	const FTransform SceneTransform(GetActorRotation(), GetActorLocation(), FVector::OneVector);

	for (int32 I = 0; I < NumCitizens; ++I)
	{
		ACityBuilding* Home = Residents[I];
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
				// Con coche: va y vuelve conduciendo (sin paradas despues del trabajo, el coche se queda junto al trabajo hasta volver).
				const int32 CarId = (Traffic && Rng.FRand() < DriverRatio) ? Traffic->ClaimCarNear(RouteToWork[0]) : -1;
				if (CarId >= 0)
				{
					Person->SetCar(Traffic, CarId);
				}
				else
				{
					SetupAfterWork(Person, Layout.Lots[*HomeLot], Layout.Lots[*WorkLot], Work->GetActorLocation(), Homes, Home, SceneTransform, Rng);
				}
			}
			SpawnedPeople.Add(Person);
		}
	}

}

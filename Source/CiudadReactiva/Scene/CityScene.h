#pragma once

#include "CoreMinimal.h"
#include "City/CityGenerator.h"
#include "CityScene.generated.h"

class ACityPerson;
class ACityClock;
class ACityBuilding;

/**
 * Ciudad viva (proyecto): la genera ACityGenerator (plugin EnekoMartinTools) y esta clase le anade la SIMULACION:
 * reloj de dia/noche, ciudadanos con sus rutinas (trabajo, parque, visitas) y conductores que usan los coches de ACityTraffic.
 */
UCLASS()
class CIUDADREACTIVA_API ACityScene : public ACityGenerator
{
	GENERATED_BODY()

public:
	ACityScene();

	/** Genera la ciudad y la llena de ciudadanos con su reloj. */
	virtual void StartScene() override;
	virtual void ClearScene() override;

	/** Probabilidad (0-1) de que un ciudadano, al salir del trabajo, pare a otra cosa antes de volver a casa: sentarse en un banco o visitar a un vecino. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkVisitChance = 0.4f;

	/** Fraccion de ciudadanos sin trabajo que van a sentarse a un banco del parque (0-1). El resto de tipos: ver VisitorFraction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkGoerFraction = 0.2f;

	/** Fraccion de ciudadanos sin trabajo que pasan el dia visitando a un vecino (0-1). El resto trabaja. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float VisitorFraction = 0.15f;

	UPROPERTY(EditAnywhere, Category = "Scene")
	TSubclassOf<ACityPerson> PersonClass;

	/** Fraccion de las casas que tienen un ciudadano que sale a la calle (0-1): a mas casas, mas gente. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float CitizenFraction = 0.6f;

	/** Personas en cada casa con gente: un numero al azar entre Min y Max (cada una con su trabajo, horario y ruta). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MinCitizensPerHome = 2;
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MaxCitizensPerHome = 5;

	/** Tope de ciudadanos (cada uno es un personaje con IA: miles ralentizan el juego). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0"))
	int32 MaxCitizens = 1200;

	/** Cada casa elige su trabajo al azar entre los N edificios de trabajo mas cercanos (asi nadie cruza una ciudad enorme). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "1", ClampMax = "50"))
	int32 NearestWorkChoices = 10;

	/** Probabilidad (0-1) de que el destino del dia (trabajo o casa de un vecino) sea cualquiera de la ciudad y no uno de los mas cercanos. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float FarTripChance = 0.15f;

	/** Fraccion de los trabajadores que tienen coche: andan hasta el, conducen hasta una plaza junto al trabajo y vuelven igual.
	 *  Solo se mueven los coches con conductor; el resto estan aparcados. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic", meta = (ClampMin = "0", ClampMax = "1"))
	float DriverRatio = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "1"))
	float DayDuration = 240.0f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24"))
	float StartHour = 6.0f;

private:
	const FCityBenchSpot* PickBench(const FVector& NearLocation, const FTransform& SceneTransform, FRandomStream& Rng) const;
	static FCityLot MakeBenchLot(const FCityBenchSpot& Bench);
	/** Anade al final de una ruta por la acera el rodeo hasta el punto delante del banco. */
	static void AppendBenchApproach(TArray<FVector2D>& Route, TArray<uint8>& Axis, const FCityBenchSpot& Bench);
	bool BuildParkGoerRoute(const FCityLot& HomeLot, const FVector& HomeLocation, const FTransform& SceneTransform, FRandomStream& Rng,
		TArray<FVector>& OutRoute, TArray<uint8>& OutAxis, FVector& OutFacing) const;
	void SetupAfterWork(ACityPerson* Person, const FCityLot& HomeLot, const FCityLot& WorkLot, const FVector& WorkLocation,
		const TArray<ACityBuilding*>& Homes, ACityBuilding* OwnHome, const FTransform& SceneTransform, FRandomStream& Rng);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ACityPerson>> SpawnedPeople;

	UPROPERTY(Transient)
	TObjectPtr<ACityClock> Clock;
};

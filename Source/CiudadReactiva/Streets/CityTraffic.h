#pragma once

#include "CoreMinimal.h"
#include "Streets/CityRoads.h"
#include "CityTraffic.generated.h"

class ACityPerson;

/**
 * Circulacion (parte de SIMULACION, proyecto): sobre las calles que genera ACityRoads (plugin), los coches aparcados SOLO se mueven si
 * un ciudadano se sube. ClaimCarNear le asigna un coche cerca de casa; StartDrive lo lleva por la red de calles (camino mas corto,
 * semaforos y coche de delante) hasta una plaza libre junto al destino y alli avisa al conductor (ACityPerson::OnCarParked).
 */
UCLASS()
class CIUDADREACTIVA_API ACityTraffic : public ACityRoads
{
	GENERATED_BODY()

public:
	ACityTraffic();

	virtual void Tick(float DeltaTime) override;

	/** Coche aparcado (o plaza libre, donde se crea uno) mas cercano a WorldPos; queda asignado a un conductor. -1 si no hay plazas. */
	int32 ClaimCarNear(const FVector& WorldPos);

	/**
	 * Como llegar a la puerta del conductor de un coche aparcado (mundo): OutPath = acera junto al coche, punto delante del coche
	 * en la calzada y sitio junto a la puerta del conductor (lado de la calzada, la izquierda del coche) desde el que empieza la
	 * animacion de subirse. OutYaw: hacia donde mira el conductor (el morro del coche).
	 */
	bool GetCarAccess(int32 CarId, TArray<FVector>& OutPath, float& OutYaw) const;

	/** Saca el coche de su plaza y lo lleva a la plaza libre mas cercana a DestWorld. Falso si no puede (coche en marcha, sin plazas...). */
	bool StartDrive(int32 CarId, const FVector& DestWorld, ACityPerson* Driver);

private:
	int32 ChooseHeading(int32 IX, int32 IY, int32 HeadingIn, const FSlot& Goal) const;
	/** ¿Viene algun coche por la otra calle del cruce (IX, IY)? (para STOP y ceda el paso) */
	bool CrossTrafficNear(int32 IX, int32 IY, uint8 MyAxis, int32 Self) const;
	void StepCar(int32 Index, float Dt);
	static FVector2D HeadingVec(int32 Heading);
	/** Empieza una maniobra en curva de P0 (mirando a D0) a P3 (mirando a D3) que acaba cuando Pos llega a EndPos. */
	void StartManeuver(FCar& C, uint8 Kind, const FVector2D& P0, const FVector2D& D0, const FVector2D& P3, const FVector2D& D3,
		float EndPos, float K0, float K3);
	void StartLaneChange(FCar& C, int32 NewLane, float Length);
	void CancelManeuver(FCar& C);

	struct FPedOnRoad { FVector2D Pos; FVector2D Vel; };
	TArray<FPedOnRoad> PedsOnRoad; // se rellena cada tick
};

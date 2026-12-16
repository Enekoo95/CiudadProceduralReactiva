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

	/** Saca el coche de su plaza y lo lleva a la plaza libre mas cercana a DestWorld. Falso si no puede (coche en marcha, sin plazas...). */
	bool StartDrive(int32 CarId, const FVector& DestWorld, ACityPerson* Driver);

private:
	int32 ChooseHeading(int32 IX, int32 IY, int32 HeadingIn, const FSlot& Goal) const;
	void StepCar(int32 Index, float Dt);
};

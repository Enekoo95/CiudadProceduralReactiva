#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityTraffic.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class ACityCrossings;
class ACityPerson;
struct FCityLayout;

/** Parametros del trafico (los rellena ACityScene desde sus propiedades "City|Traffic"). */
struct FCityTrafficParams
{
	bool bMarkings = true;           // pintar marcas viales
	int32 MaxLanesPerDirection = 3;  // carriles maximos por sentido
	float TargetLaneWidth = 300.f;   // ancho de carril deseado (cm); el numero de carriles sale del ancho de la calle
	float MinLaneWidth = 220.f;      // nunca carriles mas estrechos que esto
	bool bStreetParking = true;      // banda de aparcamiento en cordon a cada lado de todas las calles
	float ParkingStripWidth = 200.f;
	float ParkingSlotLength = 600.f;
	float ParkedCarRatio = 0.4f;     // plazas ocupadas por coches que nunca se mueven (decorado)
	float MaxSpeed = 1200.f;         // cm/s (1200 = 43 km/h)
	float EndGap = 380.f;            // distancia (cm) entre las marcas y el borde del cruce (deja libres cebras y linea de stop)
	float SidewalkHeight = 50.f;
	int32 Seed = 1;
};

/**
 * Carriles, aparcamiento en cordon y coches.
 * Cada calle tiene a cada lado una banda de plazas (aparcamiento en linea, como una calle normal) y, en medio, N carriles por sentido
 * (circulacion por la derecha). Marcas blancas: separacion de sentidos, discontinuas entre carriles, continua entre carril y plazas.
 * Los coches estan aparcados y SOLO se mueven si un ciudadano se sube: ClaimCarNear le asigna un coche cerca de casa, StartDrive lo
 * lleva por la red de calles (camino mas corto, semaforos y coche de delante) hasta una plaza libre junto al destino y alli avisa al
 * conductor (ACityPerson::OnCarParked) para que se baje.
 */
UCLASS()
class CIUDADREACTIVA_API ACityTraffic : public AActor
{
	GENERATED_BODY()

public:
	ACityTraffic();

	void Build(const FCityLayout& Layout, const FCityTrafficParams& Params, float StreetWidth, float MarkHeight, ACityCrossings* InCrossings,
		const TFunction<float(const FVector2D&)>& HeightFn = nullptr);

	virtual void Tick(float DeltaTime) override;

	/** Coche aparcado (o plaza libre, donde se crea uno) mas cercano a WorldPos; queda asignado a un conductor. -1 si no hay plazas. */
	int32 ClaimCarNear(const FVector& WorldPos);

	/** Punto de la acera junto a la puerta del coche (mundo): ahi se sube y se baja el conductor. */
	FVector GetCarDoorWorld(int32 CarId) const;

	/** Saca el coche de su plaza y lo lleva a la plaza libre mas cercana a DestWorld. Falso si no puede (coche en marcha, sin plazas...). */
	bool StartDrive(int32 CarId, const FVector& DestWorld, ACityPerson* Driver);

	int32 GetLaneCount() const { return LaneCount; }

private:
	struct FSlot
	{
		uint8 Axis = 0;      // eje de la calle (0 = horizontal, circula en X)
		int32 Street = 0;    // indice en Streets[Axis]
		int32 Seg = 0;       // tramo entre los cruces Seg y Seg+1
		int8 Sign = 1;       // lado de la calle
		float Pos = 0.f;     // coordenada a lo largo del eje
		int32 Car = -1;      // coche aparcado o que la tiene reservada
	};

	struct FCar
	{
		uint8 Axis = 0;
		int8 Dir = 1;
		int32 Street = 0;
		int32 Lane = 0;      // 0 = el mas cercano al centro
		float Pos = 0.f;
		float Speed = 0.f;
		float SpeedFactor = 1.f;
		float Yaw = 0.f;
		FVector2D Blend = FVector2D::ZeroVector; // desfase visual que se disuelve (giros, cambios de carril, aparcar)
		bool bDriving = false;
		bool bOwned = false;
		int32 Slot = -1;     // plaza en la que esta aparcado
		int32 Target = -1;   // plaza a la que va
		int32 Group = 0;     // color
		TWeakObjectPtr<ACityPerson> Driver;
	};

	static constexpr int32 BodyGroups = 5;

	static int8 SlotDir(const FSlot& S) { return S.Axis == 0 ? S.Sign : -S.Sign; }
	FVector2D StreetPoint(uint8 Axis, int32 Street, float T, float Off) const;
	FVector2D SlotXY(const FSlot& S) const;
	float SlotYaw(const FSlot& S) const;
	FVector2D CarXY(const FCar& C) const;
	int32 AddCar(int32 SlotIndex, bool bOwned);
	int32 ChooseHeading(int32 IX, int32 IY, int32 HeadingIn, const FSlot& Goal) const;
	void StepCar(int32 Index, float Dt);
	void UpdateInstances();
	float GroundZ(const FVector2D& P) const { return Height ? Height(P) : 0.f; }

	TArray<float> Streets[2]; // [0]: Y de las calles horizontales, [1]: X de las verticales (ordenadas)
	TArray<FSlot> Slots;
	TArray<FCar> Cars;
	TArray<int32> GroupCars[BodyGroups]; // coches de cada color, en el orden de sus instancias
	int32 LaneCount = 1;
	float LaneW = 300.f;
	float StreetW = 1400.f;
	float DriveW = 1000.f;
	float CarLen = 400.f;
	float CarWid = 180.f;
	float MarkH = 12.f;
	bool bDirty = true;
	FCityTrafficParams Cfg;
	TWeakObjectPtr<ACityCrossings> Crossings;
	TFunction<float(const FVector2D&)> Height;
	FRandomStream Rand;

	UPROPERTY(VisibleAnywhere, Category = "Traffic")
	TObjectPtr<UInstancedStaticMeshComponent> MarkWhite;
	UPROPERTY(VisibleAnywhere, Category = "Traffic")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Bodies;
	UPROPERTY(VisibleAnywhere, Category = "Traffic")
	TObjectPtr<UInstancedStaticMeshComponent> Cabins;
	UPROPERTY(VisibleAnywhere, Category = "Traffic")
	TObjectPtr<UInstancedStaticMeshComponent> Wheels;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
};

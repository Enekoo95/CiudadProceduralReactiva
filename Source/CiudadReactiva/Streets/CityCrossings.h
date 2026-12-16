#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityCrossings.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class FCitySidewalkNetwork;

/**
 * Pasos de cebra y semaforos de la ciudad. Se crea a partir de la red de aceras: cada cruce de calle recibe
 * una cebra y un semaforo peatonal en cada extremo. Los cruces en X y en Y se alternan (ciclo: verde X, todo rojo, verde Y, todo rojo).
 */
UCLASS()
class CIUDADREACTIVA_API ACityCrossings : public AActor
{
	GENERATED_BODY()

public:
	ACityCrossings();

	/** Crea cebras y postes. El actor debe estar ya colocado con la transformacion de la ciudad (todo se dibuja en local). */
	/** HeightFn: altura extra (cm) del terreno en un punto local; las marcas se inclinan con la calle y los postes suben con la acera. */
	void Build(const FCitySidewalkNetwork& Network, float WalkInset, float SidewalkHeight, float MarkHeight = 12.f,
		const TFunction<float(const FVector2D&)>& HeightFn = nullptr);

	/** Posiciones locales de los postes de semaforo (para que los arboles las esquiven). */
	const TArray<FVector2D>& GetPoleSpots() const { return PoleSpots; }

	/** Poste de semaforo mas cercano a una posicion del mundo (para que el peaton lo mire). */
	bool GetNearestPoleWorld(const FVector& WorldPos, float MaxDist, FVector& OutPole) const;

	/** Verdadero si el semaforo de los coches que circulan en el eje Axis (1 = X, 2 = Y) esta en verde (coincide con la fase peatonal de ese eje). */
	bool IsGreenForCars(uint8 Axis) const { float R = 0.f; return IsGreen(Axis, R); }

	/** Verdadero si un peaton que cruza en el eje Axis (1 = X, 2 = Y) y tarda CrossSeconds puede salir ahora. */
	bool CanCross(uint8 Axis, float CrossSeconds) const;

	virtual void Tick(float DeltaTime) override;

	/** Segundos de luz verde por eje. */
	UPROPERTY(EditAnywhere, Category = "Signals", meta = (ClampMin = "2"))
	float GreenTime = 12.0f;

	/** Segundos con todo en rojo entre fases. */
	UPROPERTY(EditAnywhere, Category = "Signals", meta = (ClampMin = "0"))
	float ClearTime = 3.0f;

	/** Espera media de un peaton en un cruce (s), para calcular la hora de salida. */
	float AverageWait() const { return (GreenTime + ClearTime); }

private:
	TArray<FVector2D> PoleSpots;
	TArray<uint8> PoleAxes; // por poste: bit 0 = lampara del eje 0, bit 1 = eje 1

	/** Estado de la fase de un eje: 0 = rojo, 1 = verde. Devuelve tambien los segundos de verde que quedan. */
	bool IsGreen(uint8 Axis, float& OutRemaining) const;
	void UpdateLamps();

	UPROPERTY(VisibleAnywhere, Category = "Crossings")
	TObjectPtr<UInstancedStaticMeshComponent> Stripes;

	UPROPERTY(VisibleAnywhere, Category = "Crossings")
	TObjectPtr<UInstancedStaticMeshComponent> Underlay;

	UPROPERTY(VisibleAnywhere, Category = "Crossings")
	TObjectPtr<UInstancedStaticMeshComponent> Poles;

	UPROPERTY(VisibleAnywhere, Category = "Crossings")
	TObjectPtr<UInstancedStaticMeshComponent> LampsX;

	UPROPERTY(VisibleAnywhere, Category = "Crossings")
	TObjectPtr<UInstancedStaticMeshComponent> LampsY;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StripeMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> UnderlayMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PoleMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LampXMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LampYMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ColorMaterial;

	int32 LastState = -1;
};

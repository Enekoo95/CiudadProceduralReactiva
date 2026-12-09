#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityBenches.generated.h"

class UInstancedStaticMeshComponent;
class USceneComponent;
struct FCityLayout;

/** Un banco colocado: posicion local (espacio de la escena), hacia donde mira y manzana (parque) en la que esta. */
struct FCityBenchSpot
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Inward = FVector2D(1.f, 0.f); // hacia el centro del parque = hacia donde mira quien se sienta
	int32 BlockX = 0;
	int32 BlockY = 0;
};

/**
 * Bancos de parque hechos con formas basicas del motor (asiento, respaldo y patas).
 * Se colocan en el borde de cada parque mirando al centro. Lo crea y destruye la CityScene.
 */
UCLASS()
class CIUDADREACTIVA_API ACityBenches : public AActor
{
	GENERATED_BODY()

public:
	ACityBenches();

	/** Bancos puestos (para que los arboles los esquiven y los ciudadanos vayan a sentarse). */
	const TArray<FCityBenchSpot>& GetSpots() const { return Spots; }

	/** Reparte bancos por el perimetro de los parques. Devuelve cuantos ha puesto. */
	int32 Build(const FCityLayout& Layout, int32 Seed, float SidewalkHeight, float Spacing, float EdgeOffset, float CornerClearance,
		const TFunction<float(const FVector2D&)>& HeightFn = nullptr);

private:
	UPROPERTY(VisibleAnywhere, Category = "Benches")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Wood;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Metal;

	TArray<FCityBenchSpot> Spots;

	UInstancedStaticMeshComponent* MakeISM(const FLinearColor& Color);
	void AddBench(const FVector& Pos, float YawDeg);
};

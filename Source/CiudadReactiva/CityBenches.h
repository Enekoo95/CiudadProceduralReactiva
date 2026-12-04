#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityBenches.generated.h"

class UInstancedStaticMeshComponent;
class USceneComponent;
struct FCityLayout;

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

	/** Posiciones (espacio local de la escena) de los bancos puestos, para que los arboles las eviten. */
	const TArray<FVector2D>& GetSpots() const { return Spots; }

	/** Reparte bancos por el perimetro de los parques. Devuelve cuantos ha puesto. */
	int32 Build(const FCityLayout& Layout, int32 Seed, float SidewalkHeight, float Spacing, float EdgeOffset, float CornerClearance);

private:
	UPROPERTY(VisibleAnywhere, Category = "Benches")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Wood;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Metal;

	TArray<FVector2D> Spots;

	UInstancedStaticMeshComponent* MakeISM(const FLinearColor& Color);
	void AddBench(const FVector& Pos, float YawDeg);
};

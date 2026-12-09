#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityInstances.generated.h"

class USceneComponent;
class UStaticMesh;
class UInstancedStaticMeshComponent;

/**
 * Actor independiente que agrupa instancias de Static Mesh (arboles, edificios del entorno...).
 * Lo crea y destruye la CityScene, asi nada se queda colgado de ella.
 * Hay un Instanced Static Mesh por cada pareja malla + color.
 */
UCLASS()
class CIUDADREACTIVA_API ACityInstances : public AActor
{
	GENERATED_BODY()

public:
	ACityInstances();

	/** Anade una instancia (transform en mundo). Si bApplyMaterials, reasigna los materiales de CARLA y aplica el tinte. */
	void AddMeshInstance(UStaticMesh* Mesh, const FTransform& WorldTransform, const FLinearColor& Tint, bool bApplyMaterials);

	/** Activa o desactiva la colision de todas las instancias (el entorno no la necesita). */
	void SetCollisionEnabledForAll(bool bEnabled);

private:
	UPROPERTY(VisibleAnywhere, Category = "Instances")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Groups;

	bool bCollision = true;
};
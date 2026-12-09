// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityBuilding.generated.h"

class UStaticMeshComponent;
class USceneComponent;
class UStaticMesh;

UENUM(BlueprintType)
enum class EBuildingType : uint8
{
	Home,
	Work
};

struct FCityMeshFit
{
	FVector Scale = FVector::OneVector;
	FRotator Rot = FRotator::ZeroRotator;
	FVector Location = FVector::ZeroVector;
	float HalfDepth = 0.f;
	bool bValid = false;
};

UCLASS()
class CIUDADREACTIVA_API ACityBuilding : public AActor
{
	GENERATED_BODY()

public:
	ACityBuilding();

	static FCityMeshFit ComputeMeshFit(UStaticMesh* InMesh, const FVector& TargetSize, float YawOffset, float MaxUniformScale);

	static void ApplyMaterials(UStaticMeshComponent* Comp, UStaticMesh* InMesh, const FLinearColor& Tint);

	void SetBuildingType(EBuildingType NewType);

	void SetSize(const FVector& NewSize);


	FCityMeshFit SetBuildingMesh(UStaticMesh* InMesh, const FVector& TargetSize, float YawOffset = 0.f, float MaxUniformScale = 1.f);
	EBuildingType GetBuildingType() const { return BuildingType; }

protected:

	UPROPERTY(VisibleAnywhere, Category = "Building")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Building")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditAnywhere, Category = "Building")
	EBuildingType BuildingType = EBuildingType::Home;

	bool bUsesAssetMesh = false;

};

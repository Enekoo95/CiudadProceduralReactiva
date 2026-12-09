#include "Buildings/CityInstances.h"

#include "Buildings/CityBuilding.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"

ACityInstances::ACityInstances()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ACityInstances::AddMeshInstance(UStaticMesh* Mesh, const FTransform& WorldTransform, const FLinearColor& Tint, bool bApplyMaterials)
{
	if (!Mesh)
	{
		return;
	}

	const FString Key = FString::Printf(TEXT("%s|%s"), *Mesh->GetPathName(), *Tint.ToFColor(true).ToHex());
	TObjectPtr<UInstancedStaticMeshComponent>* Found = Groups.Find(Key);
	UInstancedStaticMeshComponent* Comp = Found ? Found->Get() : nullptr;
	if (!Comp)
	{
		Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		Comp->SetStaticMesh(Mesh);
		Comp->SetupAttachment(Root);
		Comp->RegisterComponent();
		// Los edificios/arboles instanciados suman cientos de miles de triangulos: exportarlos al navmesh colgaba el editor con ciudades grandes.
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bApplyMaterials)
		{
			ACityBuilding::ApplyMaterials(Comp, Mesh, Tint);
		}
		Groups.Add(Key, Comp);
	}
	Comp->AddInstance(WorldTransform, /*bWorldSpace=*/true);
}

void ACityInstances::SetCollisionEnabledForAll(bool bEnabled)
{
	bCollision = bEnabled;
	for (TPair<FString, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Groups)
	{
		if (Pair.Value)
		{
			Pair.Value->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
	}
}

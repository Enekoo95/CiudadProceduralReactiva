// Fill out your copyright notice in the Description page of Project Settings.


#include "Buildings/CityBuilding.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "MaterialShared.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/PackageName.h"


namespace
{
	UMaterialInterface* LoadCarlaMaterial(const FString& PathNoExt)
	{
		const FString Name = FPackageName::GetShortName(PathNoExt);
		return LoadObject<UMaterialInterface>(nullptr, *(PathNoExt + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	// Los .uasset de CARLA importados fuera de su proyecto pierden la asignacion de materiales (salen con WorldGridMaterial).
	// Aqui se reasignan buscando el material por familia de malla y por nombre de slot.
	UMaterialInterface* FindMaterialForSlot(const FString& MeshName, const FString& SlotName)
	{
		const FString Houses = TEXT("/Game/Carla/Static/Building/Houses/00_IndividualComponents/");
		const FString Generic = TEXT("/Game/Carla/Static/Building/Buildings/BuildingComplete/00_GenericComponents/Apt32_to_35/");
		const FString Individual = TEXT("/Game/Carla/Static/Building/Buildings/BuildingComplete/00_IndividualComponents/");
		const FString TownC = TEXT("/Game/Carla/Static/Static/Town_C/Building/Material/");
		const FString Slot = SlotName.ToLower();

		// 1) Un material con el mismo nombre que el slot (Town_C usa MI_<edificio>_<parte>).
		if (SlotName.StartsWith(TEXT("MI_")) || SlotName.StartsWith(TEXT("M_")))
		{
			for (const FString& Dir : { TownC, Houses + TEXT("House17/"), Houses + TEXT("House18/"), Generic })
			{
				if (UMaterialInterface* M = LoadCarlaMaterial(Dir + SlotName)) { return M; }
			}
		}

		// 1b) Edificios de Town_C: los slots se llaman SM_windos, M_addpart... y los materiales MI_<Edificio>_<Parte>.
		{
			FString Family;
			if (MeshName.Contains(TEXT("SIAC"))) { Family = TEXT("MI_ShangHaiAutoBuild"); }
			else if (MeshName.Contains(TEXT("SorlHotel"))) { Family = TEXT("MI_RuiLiHotel"); }
			else if (MeshName.Contains(TEXT("AutoMuseum"))) { Family = TEXT("MI_ShangHaiAutoMuseum"); }
			else if (MeshName.Contains(TEXT("ExhibitionCenter"))) { Family = TEXT("MI_ShangHaiAutoShowCenter"); }
			else if (MeshName.Contains(TEXT("Theatre"))) { Family = TEXT("MI_ShanghaiPolyGrandTheatre"); }
			else if (MeshName.Contains(TEXT("YuTian"))) { Family = TEXT("MI_YuTian"); }
			if (!Family.IsEmpty())
			{
				FString Part = SlotName;
				for (const TCHAR* Prefix : { TEXT("MI_"), TEXT("SM_"), TEXT("M_") })
				{
					if (Part.StartsWith(Prefix)) { Part = Part.RightChop(FCString::Strlen(Prefix)); break; }
				}
				const FString Low = Part.ToLower();
				FString Alias;
				if (Low == TEXT("windos")) { Alias = TEXT("Window"); }
				else if (Low == TEXT("metalframe")) { Alias = TEXT("MetalFrame"); }
				else if (Low == TEXT("fulou")) { Alias = TEXT("Fulou"); }
				else if (Low == TEXT("zhuti")) { Alias = TEXT("Zhuti"); }
				else if (Low == TEXT("addpart")) { Alias = TEXT("AddPart"); }
				else if (Low == TEXT("part1")) { Alias = TEXT("Part01"); }
				else if (Low == TEXT("partglass") || Low == TEXT("rlglass")) { Alias = TEXT("Glass"); }
				else if (Low == TEXT("mainoutside")) { Alias = TEXT("MainOutSide"); }
				else if (Low == TEXT("sidebuilding")) { Alias = TEXT("Side"); }
				else if (Low == TEXT("center")) { Alias = FString(); }
				for (const FString& Candidate : { Family + TEXT("_") + Part, Family + TEXT("_") + Alias, Family })
				{
					if (Candidate.EndsWith(TEXT("_"))) { continue; }
					if (UMaterialInterface* M = LoadCarlaMaterial(TownC + Candidate)) { return M; }
				}
			}
		}

		// 2) Por familia de malla.
		if (MeshName.Contains(TEXT("House17"))) { return LoadCarlaMaterial(Houses + TEXT("House17/MI_House17")); }
		if (MeshName.Contains(TEXT("House18"))) { return LoadCarlaMaterial(Houses + TEXT("House18/MI_House18")); }
		if (MeshName.Contains(TEXT("Apt33"))) { return LoadCarlaMaterial(Individual + TEXT("Apt33/MI_Apt33")); }
		if (MeshName.Contains(TEXT("Apt34"))) { return LoadCarlaMaterial(Individual + TEXT("Apt34/MI_Apt34")); }
		if (MeshName.Contains(TEXT("Apt32")) || MeshName.Contains(TEXT("Apt35")))
		{
			if (Slot.Contains(TEXT("brick"))) { return LoadCarlaMaterial(Generic + TEXT("MI_Apt_Bricks")); }
			if (Slot.Contains(TEXT("detail"))) { return LoadCarlaMaterial(Generic + TEXT("MI_Apt_Details_A")); }
			if (Slot.Contains(TEXT("frame"))) { return LoadCarlaMaterial(Generic + TEXT("MI_Apt_Frames")); }
			if (Slot.Contains(TEXT("roof"))) { return LoadCarlaMaterial(Generic + TEXT("MI_Apt_Roof")); }
			return LoadCarlaMaterial(Generic + TEXT("MI_Apt_Wall"));
		}
		return nullptr;
	}

	bool IsUntintedSlot(const FString& SlotName)
	{
		const FString S = SlotName.ToLower();
		return S.Contains(TEXT("glass")) || S.Contains(TEXT("window")) || S.Contains(TEXT("windos")) || S.Contains(TEXT("frame"))
			|| S.Contains(TEXT("roof")) || S.Contains(TEXT("interior")) || S.Contains(TEXT("detail"));
	}

	void ApplyAssetMaterials(UStaticMeshComponent* Comp, UStaticMesh* InMesh, const FLinearColor& Tint)
	{
		UMaterialInterface* TintMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_CityTint.M_CityTint"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (TintMaster) { TintMaster->CheckMaterialUsage(MATUSAGE_InstancedStaticMeshes); }
		const bool bTint = TintMaster && !Tint.Equals(FLinearColor::White);

		const FString MeshName = InMesh->GetName();
		const TArray<FStaticMaterial>& Slots = InMesh->GetStaticMaterials();
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			UMaterialInterface* Current = Slots[I].MaterialInterface;
			const bool bMissing = !Current || Current->GetName().Contains(TEXT("WorldGrid")) || Current->GetName().Contains(TEXT("DefaultMaterial"));
			UMaterialInterface* Found = bMissing ? FindMaterialForSlot(MeshName, Slots[I].MaterialSlotName.ToString()) : nullptr;
			UMaterialInterface* Source = Found ? Found : Current;
			if (Source) { Source->CheckMaterialUsage(MATUSAGE_InstancedStaticMeshes); }

			if (bTint && Source && !IsUntintedSlot(Slots[I].MaterialSlotName.ToString()))
			{
				UTexture* Base = nullptr;
				if (Source->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("BaseColor"))), Base) && Base)
				{
					UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(TintMaster, Comp);
					MID->SetTextureParameterValue(TEXT("BaseColor"), Base);
					UTexture* Normal = nullptr;
					if (Source->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Normal"))), Normal) && Normal)
					{
						MID->SetTextureParameterValue(TEXT("Normal"), Normal);
					}
					MID->SetVectorParameterValue(TEXT("Tint"), Tint);
					Comp->SetMaterial(I, MID);
					continue;
				}
			}
			Comp->SetMaterial(I, Found); // null = material propio de la malla
		}
	}
}

// Sets default values
ACityBuilding::ACityBuilding()
{
	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BuildingMaterial(TEXT("/Game/Materials/M_Building.M_Building"));
	if (BuildingMaterial.Succeeded())
	{
		Mesh->SetMaterial(0, BuildingMaterial.Object);
	}

	SetSize(FVector(300.0f, 300.0f, 500.0f));
}



void ACityBuilding::SetBuildingType(EBuildingType NewType)
{
	BuildingType = NewType;
	const bool bIsHome = (BuildingType == EBuildingType::Home);

	// Con malla de los assets se respetan sus materiales; solo el cubo se tiñe por tipo.
	if (!bUsesAssetMesh)
	{
		if (UMaterialInstanceDynamic* MID = Mesh->CreateAndSetMaterialInstanceDynamic(0))
		{
			MID->SetVectorParameterValue(TEXT("Color"), bIsHome ? FLinearColor::Blue : FLinearColor::Green);
		}
	}
}

void ACityBuilding::SetSize(const FVector& NewSize)
{
	Mesh->SetRelativeScale3D(NewSize / 100.0f);
	Mesh->SetRelativeLocation(FVector(0.0f, 0.0f, NewSize.Z * 0.5f));
}

void ACityBuilding::ApplyMaterials(UStaticMeshComponent* Comp, UStaticMesh* InMesh, const FLinearColor& Tint)
{
	if (Comp && InMesh)
	{
		ApplyAssetMaterials(Comp, InMesh, Tint);
	}
}

FCityMeshFit ACityBuilding::ComputeMeshFit(UStaticMesh* InMesh, const FVector& TargetSize, float YawOffset, float MaxUniformScale)
{
	FCityMeshFit Fit;
	if (!InMesh)
	{
		return Fit;
	}

	const FBoxSphereBounds Bounds = InMesh->GetBounds();
	const FVector Ext = Bounds.BoxExtent;
	if (Ext.X < KINDA_SMALL_NUMBER || Ext.Y < KINDA_SMALL_NUMBER || Ext.Z < KINDA_SMALL_NUMBER)
	{
		return Fit;
	}

	// Escala uniforme que hace caber la huella (sin girar) en la parcela.
	auto FitScale = [&]()
		{
			return FMath::Min(TargetSize.X / (2.f * Ext.X), TargetSize.Y / (2.f * Ext.Y));
		};
	// Sin girar 90 grados: la fachada debe seguir mirando a la calle (y a donde esperan los ciudadanos).
	const float XYScale = FitScale();
	const float Yaw = YawOffset;

	// Escala uniforme (sin deformar la fachada): cabe en la huella y no pasa mucho de la altura de la parcela.
	const float ZLimit = (TargetSize.Z * 1.3f) / (2.f * Ext.Z);
	const float Uniform = FMath::Min(FMath::Min(XYScale, ZLimit), MaxUniformScale);

	Fit.Scale = FVector(Uniform);
	Fit.Rot = FRotator(0.f, Yaw, 0.f);
	// Las mallas de CARLA tienen el origen (Z=0) a la altura de la puerta/planta baja y llevan cimientos por debajo
	// (la caja empieza en Z negativa). Se coloca ese Z=0 sobre la acera: el actor ya esta a la altura de la acera,
	// asi la puerta queda justo donde esperan los ciudadanos y los cimientos quedan enterrados.
	// Si la malla no contiene su Z=0 (origen en la base, sin cimientos), se apoya la base en la acera.
	const float MinZ = Bounds.Origin.Z - Ext.Z;
	const float MaxZ = Bounds.Origin.Z + Ext.Z;
	const float AnchorZ = (MinZ < -1.f && MaxZ > 1.f) ? 0.f : MinZ;
	const FVector Anchor(Bounds.Origin.X, Bounds.Origin.Y, AnchorZ);
	Fit.Location = -Fit.Rot.RotateVector(Anchor * Fit.Scale);
	Fit.HalfDepth = Ext.X * Uniform;
	Fit.bValid = true;
	return Fit;
}

FCityMeshFit ACityBuilding::SetBuildingMesh(UStaticMesh* InMesh, const FVector& TargetSize, float YawOffset, float MaxUniformScale)
{
	const FCityMeshFit Fit = ComputeMeshFit(InMesh, TargetSize, YawOffset, MaxUniformScale);
	if (!Fit.bValid)
	{
		bUsesAssetMesh = false;
		SetSize(TargetSize);
		return Fit;
	}

	// La malla la dibuja el ISM compartido de la CityScene; este componente se queda sin dibujar y sin colision.
	bUsesAssetMesh = true;
	Mesh->SetVisibility(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	return Fit;
}

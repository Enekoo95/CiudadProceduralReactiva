#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityLayout.h"
#include "CitySidewalk.h"
#include "CityScene.generated.h"

class ACityBuilding;
class ACityInstances;
class ACityPerson;
class UUserWidget;
class ACityClock;
class ACityCrossings;
class ACityBenches;
class USceneComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UPCGComponent;
class UPCGGraphInterface;

UCLASS()
class CIUDADREACTIVA_API ACityScene : public AActor, public ICityLayoutSource
{
	GENERATED_BODY()

public:
	ACityScene();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** ICityLayoutSource: el nodo PCG "City Layout" lee los parametros de aqui, asi grafo y edificios siempre coinciden. */
	virtual FCityLayoutParams GetCityLayoutParams() const override;

	UFUNCTION(BlueprintCallable, Category = "Scene")
	void StartScene();

	UFUNCTION(BlueprintCallable, Category = "Scene")
	void ClearScene();

	// ---- La Tool ----

	/** Boton "Generate": ciudad nueva. Si bRandomizeSeed esta activo, usa una seed nueva. */
	UFUNCTION(BlueprintCallable, Category = "City|Tool")
	void GenerateLayout();

	/** Regenera con la seed actual (el mismo "mapa" pero con los parametros nuevos). */
	UFUNCTION(BlueprintCallable, Category = "City|Tool")
	void RegenerateLayout();

	/** Guarda todos los parametros del widget de una vez. NO regenera: usa el boton Generate (GenerateLayout). */
	UFUNCTION(BlueprintCallable, Category = "City|Tool")
	void ApplyParamsAndRegenerate(
		int32 InBlocksX, int32 InBlocksY,
		float InStreetWidth,
		float InMinBlockSize, float InMaxBlockSize,
		float InLotSize,
		float InBlockNoise, float InParkNoise, float InParkThreshold, float InHeightNoise);

	/** Lee los valores ACTUALES de los spinboxes del widget (por nombre) y los copia a la escena. Llamalo justo antes de GenerateLayout:
	 *  asi la ciudad usa siempre lo que muestra el widget, aunque no se haya tocado ningun spinbox. */
	UFUNCTION(BlueprintCallable, Category = "City|Tool")
	void SyncFromWidget(UUserWidget* Widget);

	UFUNCTION(BlueprintPure, Category = "City|Tool")
	int32 GetNumBuildings() const { return SpawnedBuildings.Num(); }

	/** Grafo PCG que genera calles y aceras (nodos City Layout + Street Surfaces del plugin EnekoMartinTools). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Tool")
	TObjectPtr<UPCGGraphInterface> CityGraph;

	/** Si esta activo y hay CityGraph, calles y aceras las genera el plugin. Si no, se usan las losas simples de antes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Tool")
	bool bUsePCGStreets = true;

	// ---- Assets (mallas y materiales) ----

	/** Mallas para edificios bajos. Por defecto, las casas de CARLA. Si estan vacias se usan cubos. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TArray<TObjectPtr<UStaticMesh>> HouseMeshes;

	/** Mallas para edificios altos. Por defecto, los bloques de pisos de CARLA. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TArray<TObjectPtr<UStaticMesh>> ApartmentMeshes;

	/** Por encima de este punto de la altura (0 = minima, 1 = maxima) el edificio es un bloque de pisos y no una casa. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (ClampMin = "0", ClampMax = "1"))
	float ApartmentHeightThreshold = 0.5f;

	/** Giro extra (grados) para que la fachada de la malla mire a la calle. Prueba 90, 180 o 270 si salen de lado. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	float BuildingMeshYawOffset = 0.0f;

	/** Mallas para edificios de TRABAJO (oficinas, hotel, museo...). Las casas y bloques de pisos son siempre de tipo casa. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TArray<TObjectPtr<UStaticMesh>> WorkMeshes;

	/** Material de las calles (por defecto, el asfalto de CARLA). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TObjectPtr<UMaterialInterface> RoadMaterial;

	/** Material de las aceras / manzanas (por defecto, la acera de CARLA). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TObjectPtr<UMaterialInterface> SidewalkMaterial;

	/** Tamaño (cm) de cada baldosa de suelo; la textura se repite una vez por baldosa. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (ClampMin = "100"))
	float GroundTileSize = 400.0f;

	/** Arboles que se plantan dentro de los parques. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TArray<TObjectPtr<UStaticMesh>> TreeMeshes;

	/** Distancia aproximada entre arboles (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (ClampMin = "100"))
	float TreeSpacing = 500.0f;

	/** Pone bancos en el borde de los parques. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	bool bSpawnBenches = true;

	/** Distancia aproximada entre bancos a lo largo de cada lado del parque (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (EditCondition = "bSpawnBenches", ClampMin = "300"))
	float BenchSpacing = 1400.0f;

	/** Distancia del banco al borde del parque (cm). Mas que SidewalkWalkInset para no estorbar a los peatones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (EditCondition = "bSpawnBenches", ClampMin = "60"))
	float BenchEdgeOffset = 150.0f;

	/** Escala de los arboles (los de CARLA miden ~10 m; esta ciudad es pequena). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (ClampMin = "0.05"))
	float TreeScale = 0.35f;

	/** Altura aproximada de los arboles en cm (cada malla se escala a esta altura, con algo de variacion). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (ClampMin = "100"))
	float TreeHeight = 450.0f;

	/** Material de los parques (por defecto, el cesped de CARLA). Si es null se usa un color liso. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	TObjectPtr<UMaterialInterface> ParkMaterial;

	// ---- Escena ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scene")
	bool bAutoStart = true;

	/** Si esta activo, cada Generate usa una seed nueva y la ciudad cambia sola (el valor Seed del widget se ignora). Apagado: misma seed = al cambiar un parametro se ve su efecto. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scene")
	bool bRandomizeSeed = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scene")
	int32 Seed = 12345;

	UPROPERTY(EditAnywhere, Category = "Scene")
	TSubclassOf<ACityBuilding> BuildingClass;

	UPROPERTY(EditAnywhere, Category = "Scene")
	TSubclassOf<ACityPerson> PersonClass;

	// ---- Layout: cuantas manzanas, calles y tamaños ----

	// ---- Zona y entorno ----

	/** Desactivado por defecto: la ciudad usa EXACTAMENTE los bloques que pides. Si se activa, se reducen los bloques X/Y hasta que quepa en ZoneSize. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Zone")
	bool bFitToZone = false;

	/** Tamaño de la zona (cm) donde cabe la ciudad. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Zone", meta = (ClampMin = "1000", EditCondition = "bFitToZone"))
	FVector2D ZoneSize = FVector2D(40000.0, 40000.0);

	/** Al generar, apoya la ciudad sobre el terreno/suelo que haya debajo (centro y esquinas) para adaptarse a cualquier nivel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Zone")
	bool bSnapToGround = true;

	/** Maximo de actores ACityBuilding (los necesarios para ciudadanos). El resto de edificios solo son instancias, sin actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Performance", meta = (ClampMin = "2", ClampMax = "5000"))
	int32 MaxBuildingActors = 300;

	/** Maximo de baldosas de suelo (calles + aceras): si hace falta se agrandan las baldosas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Performance", meta = (ClampMin = "1000", ClampMax = "200000"))
	int32 MaxGroundTiles = 40000;

	/** Altura de la acera. Debe coincidir con SidewalkHeight del nodo Street Surfaces en el grafo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "0", ClampMax = "200"))
	float SidewalkHeight = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "1", ClampMax = "40"))
	int32 BlocksX = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "1", ClampMax = "40"))
	int32 BlocksY = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "200", ClampMax = "2000"))
	float StreetWidth = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "200", ClampMax = "3000"))
	float MinBlockSize = 1200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "400", ClampMax = "6000"))
	float MaxBlockSize = 2800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "800", ClampMax = "3000"))
	float TargetLotSize = 1400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkChance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "0.2", ClampMax = "0.9"))
	float MinFootprint = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "0.2", ClampMax = "0.9"))
	float MaxFootprint = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "100", ClampMax = "20000"))
	float MinBuildingHeight = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "100", ClampMax = "20000"))
	float MaxBuildingHeight = 3000.0f;

	// ---- Perlin ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Perlin")
	bool bUsePerlinNoise = true;

	/** Lo bruscamente que cambia el tamaño de una manzana a la siguiente (bajo = gradual, alto = caotico). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Perlin", meta = (ClampMin = "0.01", ClampMax = "4"))
	float BlockSizeNoiseScale = 0.6f;

	/** Agrupacion de los parques (bajo = zonas grandes de parque, alto = repartidos). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Perlin", meta = (ClampMin = "0.01", ClampMax = "2"))
	float ParkNoiseScale = 0.35f;

	/** Cantidad de parques: 0 = ninguno, 1 = todas las manzanas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Perlin", meta = (ClampMin = "0.01", ClampMax = "2"))
	float ParkThreshold = 0.2f;

	/** Variacion de altura (bajo = zonas grandes altas/bajas, alto = edificio a edificio). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Perlin", meta = (ClampMin = "0.01", ClampMax = "2"))
	float HeightNoiseScale = 0.2f;

	// ---- Gente y reloj ----

	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float WorkRatio = 0.3f;

	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0"))
	int32 MaxCitizens = 8;

	/** Cada casa elige su trabajo al azar entre los N edificios de trabajo mas cercanos (asi nadie cruza una ciudad enorme). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "1", ClampMax = "50"))
	int32 NearestWorkChoices = 4;

	/** Distancia (cm) desde el borde de la manzana a la linea por la que caminan los ciudadanos. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "20", ClampMax = "300"))
	float SidewalkWalkInset = 60.0f;

	/** Altura (cm sobre la calzada, z=0) de las marcas de pasos de cebra y lineas de parada. Subela si no se ven (la calle PCG puede quedar por encima). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "1", ClampMax = "100"))
	float CrosswalkHeight = 12.0f;

	/** Coste (cm equivalentes) de cruzar una calle: mas alto = mas rodeos para cruzar lo menos posible. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0", ClampMax = "20000"))
	float StreetCrossingCost = 1500.0f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "1"))
	float DayDuration = 240.0f;

	UPROPERTY(EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24"))
	float StartHour = 6.0f;

	// ---- Componentes ----

	UPROPERTY(VisibleAnywhere, Category = "Scene")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Scene")
	TObjectPtr<UStaticMeshComponent> Ground;

	UPROPERTY(VisibleAnywhere, Category = "Scene")
	TObjectPtr<UInstancedStaticMeshComponent> BlockSlabs;

	UPROPERTY(VisibleAnywhere, Category = "Scene")
	TObjectPtr<UInstancedStaticMeshComponent> ParkSlabs;

	UPROPERTY(VisibleAnywhere, Category = "Scene")
	TObjectPtr<UInstancedStaticMeshComponent> RoadTiles;

	UPROPERTY(VisibleAnywhere, Category = "Scene")
	TObjectPtr<UPCGComponent> PCG;

protected:
	virtual void BeginPlay() override;

private:
	void SanitizeParams();
	void SnapToGround();
	void SyncFromOpenToolWidget();
	void ClearGround(bool bAlsoPCG = true);

	// Verdadero solo despues de pulsar Generate: antes de eso el actor esta vacio (sin suelo, calles ni aceras).
	UPROPERTY(Transient)
	bool bGenerated = false;

	/** Indice de parcela (en Layout.Lots) de cada edificio con actor. */
	UPROPERTY(Transient)
	TMap<TObjectPtr<ACityBuilding>, int32> BuildingToLot;

	void RebuildGround();
	void RebuildStreets();
	void BuildTrees(const FTransform& SceneTransform);
	void BuildBenches(const FTransform& SceneTransform);

	/** Posiciones locales de los bancos; BuildTrees no planta arboles cerca. */
	TArray<FVector2D> BenchSpots;

	/** Bancos y postes de semaforo: BuildTrees no planta arboles cerca. */
	TArray<FVector2D> TreeAvoidSpots;
	UStaticMesh* PickBuildingMesh(const FCityLot& Lot, int32 LotIndex, bool bWork) const;
	bool IsWorkLot(int32 LotIndex) const;

	/** Indices de las parcelas que son trabajo (las mas altas). */
	TSet<int32> WorkLots;
	void BuildLayout();
	void GenerateLayoutInternal(bool bNewSeed);

	FName GetOwnTag() const;

	/** Layout compartido con el plugin; lo calcula RebuildGround. */
	FCityLayout Layout;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GroundMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BlockMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ParkMID;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ACityBuilding>> SpawnedBuildings;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ACityPerson>> SpawnedPeople;

	UPROPERTY(Transient)
	TObjectPtr<ACityClock> Clock;

	/** Red de aceras (la crea BuildLayout, la usan las rutas de los ciudadanos). */
	FCitySidewalkNetwork Sidewalks;

	/** Cebras y semaforos. */
	UPROPERTY(Transient)
	TObjectPtr<ACityCrossings> Crossings;
};
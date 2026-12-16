#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Layout/CityLayout.h"
#include "Sidewalk/CitySidewalk.h"
#include "Props/CityBenches.h"
#include "Streets/CityTraffic.h"
#include "Math/RandomStream.h"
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

	/** Lee los valores ACTUALES de los spinboxes del widget (por nombre) y los copia a la escena. Llamalo justo antes de GenerateLayout:
	 *  asi la ciudad usa siempre lo que muestra el widget, aunque no se haya tocado ningun spinbox. */
	UFUNCTION(BlueprintCallable, Category = "City|Tool")
	void SyncFromWidget(UUserWidget* Widget);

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

	/** Probabilidad (0-1) de que un ciudadano, al salir del trabajo, pare a otra cosa antes de volver a casa: sentarse en un banco o visitar a un vecino. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkVisitChance = 0.4f;

	/** Fraccion de ciudadanos sin trabajo que van a sentarse a un banco del parque (0-1). El resto de tipos: ver VisitorFraction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkGoerFraction = 0.2f;

	/** Fraccion de ciudadanos sin trabajo que pasan el dia visitando a un vecino (0-1). El resto trabaja. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float VisitorFraction = 0.15f;

	/** Pone bancos en el borde de los parques. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets")
	bool bSpawnBenches = true;

	/** Distancia aproximada entre bancos a lo largo de cada lado del parque (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (EditCondition = "bSpawnBenches", ClampMin = "300"))
	float BenchSpacing = 1400.0f;

	/** Distancia del banco al borde del parque (cm). Mas que SidewalkWalkInset para no estorbar a los peatones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Assets", meta = (EditCondition = "bSpawnBenches", ClampMin = "60"))
	float BenchEdgeOffset = 150.0f;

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

	/** La ciudad se adapta al relieve que haya debajo (montanas, valles): calles y aceras siguen la pendiente y cada edificio se asienta sobre su zona.
	 *  Si el suelo es llano, se genera como siempre (con las calles del grafo PCG). Con relieve las calles y aceras se dibujan con baldosas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Terrain")
	bool bConformToTerrain = true;

	/** Separacion (cm) entre los puntos donde se mide la altura del terreno. Menor = sigue mejor el relieve, pero tarda mas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Terrain", meta = (ClampMin = "100"))
	float TerrainGridStep = 300.0f;

	/** Cuanto (cm) quedan las calles por encima del terreno para que este no las atraviese. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Terrain", meta = (ClampMin = "0"))
	float TerrainLift = 12.0f;

	/** Grosor extra (cm) bajo calles y aceras en pendiente, para que no se vea hueco entre ellas y el terreno. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Terrain", meta = (ClampMin = "0"))
	float TerrainFoundation = 200.0f;

	/** En el editor: si modificas el terreno (esculpir el Landscape, mover una malla...) la ciudad se regenera sola y se adapta. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Terrain")
	bool bAutoAdaptToTerrain = true;

	/** Al generar, apoya la ciudad sobre el terreno/suelo que haya debajo (centro y esquinas) para adaptarse a cualquier nivel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Zone")
	bool bSnapToGround = true;

	/** Maximo de actores ACityBuilding (los necesarios para ciudadanos). El resto de edificios solo son instancias, sin actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Performance", meta = (ClampMin = "2", ClampMax = "5000"))
	int32 MaxBuildingActors = 1200;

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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "1000", ClampMax = "2000"))
	float StreetWidth = 1400.0f; // minimo 10 m: 2 m de plazas a cada lado + un carril de 3 m por sentido

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "800", ClampMax = "3000", DisplayName = "Block Size X"))
	float MinBlockSize = 1400.0f; // lado X de las manzanas (el nombre se conserva porque el grafo del widget lo usa)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Layout", meta = (ClampMin = "800", ClampMax = "3000", DisplayName = "Block Size Y"))
	float MaxBlockSize = 1400.0f; // lado Y de las manzanas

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

	/** Fraccion de las casas que tienen un ciudadano que sale a la calle (0-1): a mas casas, mas gente. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float CitizenFraction = 0.6f;

	/** Tope de ciudadanos (cada uno es un personaje con IA: miles ralentizan el juego). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0"))
	int32 MaxCitizens = 400;

	/** Cada casa elige su trabajo al azar entre los N edificios de trabajo mas cercanos (asi nadie cruza una ciudad enorme). */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "1", ClampMax = "50"))
	int32 NearestWorkChoices = 10;

	/** Probabilidad (0-1) de que el destino del dia (trabajo o casa de un vecino) sea cualquiera de la ciudad y no uno de los mas cercanos. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "0", ClampMax = "1"))
	float FarTripChance = 0.15f;

	/** Distancia (cm) desde el borde de la manzana a la linea por la que caminan los ciudadanos. */
	UPROPERTY(EditAnywhere, Category = "City|People", meta = (ClampMin = "20", ClampMax = "300"))
	float SidewalkWalkInset = 60.0f;

	// ---- Trafico ----
	/** Pinta las marcas viales blancas: separacion de sentidos, discontinuas entre carriles, continuas en bordes y antes de los cruces. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic")
	bool bLaneMarkings = true;

	/** Fraccion de los trabajadores que tienen coche: andan hasta el, conducen hasta una plaza junto al trabajo y vuelven igual.
	 *  Solo se mueven los coches con conductor; el resto estan aparcados. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic", meta = (ClampMin = "0", ClampMax = "1"))
	float DriverRatio = 0.35f;

	/** Carriles maximos por sentido. El numero real sale del ancho de la calle (StreetWidth / (2 * ancho de carril)). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic", meta = (ClampMin = "1", ClampMax = "5"))
	int32 MaxLanesPerDirection = 3;

	/** Ancho de carril deseado (cm). Con calles de 14 m (2 m de plazas a cada lado) salen 2 carriles por sentido. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic", meta = (ClampMin = "200", ClampMax = "600"))
	float LaneWidth = 300.0f;

	/** Aparcamiento en cordon (plazas en linea de 6 m) a ambos lados de todas las calles, entre la calzada y la acera (banda de 2 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic")
	bool bStreetParking = true;

	/** Fraccion de plazas ocupadas por coches aparcados que no son de nadie (decorado, nunca se mueven). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkedCarRatio = 0.4f;

	/** Velocidad maxima de los coches (cm/s; 1200 = 43 km/h). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Traffic", meta = (ClampMin = "200", ClampMax = "3000"))
	float CarMaxSpeed = 1200.0f;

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
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

private:
	void SanitizeParams();
	void SnapToGround();

	// --- Terreno ---
	/** Mide la altura del terreno bajo la ciudad (relativa a la altura del actor). Si es llano, deja el mapa vacio. */
	void SampleTerrain();
	/** Altura del terreno (cm, relativa al actor) en un punto local; 0 si no hay relieve. */
	float TerrainOffsetAt(const FVector2D& Local) const;
	/** Altura de la calle en un punto local: terreno + TerrainLift (0 si el suelo es llano). */
	float SurfaceZ(const FVector2D& Local) const;
	FVector LocalSurface(const FVector2D& Local) const { return FVector(Local.X, Local.Y, SidewalkHeight + SurfaceZ(Local)); }
	/** Como AddTiledSlab, pero cada baldosa sigue la altura y la pendiente del terreno. Top = altura de la cara de arriba sobre la calle. */
	void AddConformSlab(UInstancedStaticMeshComponent* Target, const FVector2D& Center, const FVector2D& Size, float Top, float Thickness, float Tile) const;
	/** Zocalo bajo un edificio para que no quede en el aire en una ladera. */
	void AddBuildingPlinth(const FCityLot& Lot, float TopZ);
	uint32 ComputeTerrainSignature() const;

	TArray<float> TerrainGrid;
	int32 TerrainNX = 0;
	int32 TerrainNY = 0;
	FVector2D TerrainStep = FVector2D::ZeroVector;
	FVector2D TerrainHalf = FVector2D::ZeroVector;
	bool bTerrainFlat = true;
	uint32 LastTerrainSig = 0;
	bool bTerrainDirty = false;
	float TerrainTimer = 0.f;
	float TerrainDirtyTime = 0.f;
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
	const FCityBenchSpot* PickBench(const FVector& NearLocation, const FTransform& SceneTransform, FRandomStream& Rng) const;
	static FCityLot MakeBenchLot(const FCityBenchSpot& Bench);
	/** Anade al final de una ruta por la acera el rodeo hasta el punto delante del banco. */
	static void AppendBenchApproach(TArray<FVector2D>& Route, TArray<uint8>& Axis, const FCityBenchSpot& Bench);
	bool BuildParkGoerRoute(const FCityLot& HomeLot, const FVector& HomeLocation, const FTransform& SceneTransform, FRandomStream& Rng,
		TArray<FVector>& OutRoute, TArray<uint8>& OutAxis, FVector& OutFacing) const;
	void SetupAfterWork(ACityPerson* Person, const FCityLot& HomeLot, const FCityLot& WorkLot, const FVector& WorkLocation,
		const TArray<ACityBuilding*>& Homes, ACityBuilding* OwnHome, const FTransform& SceneTransform, FRandomStream& Rng);

	/** Posiciones locales de los bancos; BuildTrees no planta arboles cerca. */
	TArray<FVector2D> BenchSpots;

	/** Bancos con su orientacion y parque: los ciudadanos que visitan el parque van a uno de ellos. */
	TArray<FCityBenchSpot> BenchList;

	/** Bancos y postes de semaforo: BuildTrees no planta arboles cerca. */
	TArray<FVector2D> TreeAvoidSpots;
	UStaticMesh* PickBuildingMesh(const FCityLot& Lot, int32 LotIndex, bool bWork) const;
	bool IsWorkLot(int32 LotIndex) const;

	/** Indices de las parcelas que son trabajo (las mas altas). */
	TSet<int32> WorkLots;
	void BuildLayout();
	void GenerateLayoutInternal();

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

	/** Carriles, plazas y coches. */
	UPROPERTY(Transient)
	TObjectPtr<ACityTraffic> Traffic;
};
#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LevelRGBMapGeneratorBPLibrary.generated.h"

UCLASS()
class ULevelRGBMapGeneratorBPLibrary : public UBlueprintFunctionLibrary{
	GENERATED_UCLASS_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "RGBMap")
	static void CreateRGBMapFromSelectionAsync(const FString& MaterialNameR, const FString& MaterialNameG, const FString& MaterialNameB, int32 ResolutionX, int32 ResolutionY);
	
	UFUNCTION(BlueprintCallable, Category = "RGBMap")
	static bool IsRGBMapGenerationComplete();
	
	UFUNCTION(BlueprintCallable, Category = "RGBMap")
	static TArray<FColor> GetGeneratedRGBMapData();

private:
	static int32 ResolutionX;
	static int32 ResolutionY;
	static void OnRGBMapTraceComplete(const FTraceHandle& TraceHandle, FTraceDatum& TraceData);
	static void StartNextBatch();
	static void ProcessCurrentBatch();
	static void ApplyAntiAliasing();

	static int32 CurrentBatch;
	static int32 TotalBatches;
	static int32 BatchSize;
	static TArray<FTraceHandle> CurrentBatchHandles;

	static TArray<AStaticMeshActor*> TerrainMeshes;
	static FVector MinBounds;
	static FVector MaxBounds;
	static TArray<AActor*> ActorsToIgnore;
	static TArray<FColor> RGBMapData;
	static TArray<FTraceHandle> TraceHandles;
	static int32 TotalTraces;
	static int32 CompletedTraces;
	static bool bIsGenerating;
	static bool bGenerationComplete;
	static int32 CurrentBatchCompleted;

	static FString MaterialNameR;
	static FString MaterialNameG;
	static FString MaterialNameB;
};
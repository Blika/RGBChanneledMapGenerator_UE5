#include "LevelRGBMapGeneratorBPLibrary.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Math/Color.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/Selection.h"

TArray<AStaticMeshActor*> ULevelRGBMapGeneratorBPLibrary::TerrainMeshes;
FVector ULevelRGBMapGeneratorBPLibrary::MinBounds;
FVector ULevelRGBMapGeneratorBPLibrary::MaxBounds;
TArray<AActor*> ULevelRGBMapGeneratorBPLibrary::ActorsToIgnore;
TArray<FColor> ULevelRGBMapGeneratorBPLibrary::RGBMapData;
TArray<FTraceHandle> ULevelRGBMapGeneratorBPLibrary::TraceHandles;
int32 ULevelRGBMapGeneratorBPLibrary::TotalTraces = 0;
int32 ULevelRGBMapGeneratorBPLibrary::CompletedTraces = 0;
bool ULevelRGBMapGeneratorBPLibrary::bIsGenerating = false;
bool ULevelRGBMapGeneratorBPLibrary::bGenerationComplete = false;
int32 ULevelRGBMapGeneratorBPLibrary::CurrentBatch = 0;
int32 ULevelRGBMapGeneratorBPLibrary::TotalBatches = 0;
int32 ULevelRGBMapGeneratorBPLibrary::BatchSize = 10000;
TArray<FTraceHandle> ULevelRGBMapGeneratorBPLibrary::CurrentBatchHandles;
int32 ULevelRGBMapGeneratorBPLibrary::ResolutionX = 0;
int32 ULevelRGBMapGeneratorBPLibrary::ResolutionY = 0;
int32 ULevelRGBMapGeneratorBPLibrary::CurrentBatchCompleted = 0;
FString ULevelRGBMapGeneratorBPLibrary::MaterialNameR;
FString ULevelRGBMapGeneratorBPLibrary::MaterialNameG;
FString ULevelRGBMapGeneratorBPLibrary::MaterialNameB;

ULevelRGBMapGeneratorBPLibrary::ULevelRGBMapGeneratorBPLibrary(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer){
}

void ULevelRGBMapGeneratorBPLibrary::CreateRGBMapFromSelectionAsync(const FString& MaterialNameR1, const FString& MaterialNameG1, const FString& MaterialNameB1, int32 ResolutionX1, int32 ResolutionY1){
	if(bIsGenerating){
		UE_LOG(LogTemp, Warning, TEXT("RGB Map generation already in progress!"));
		return;
	}

	MaterialNameR = MaterialNameR1;
	MaterialNameG = MaterialNameG1;
	MaterialNameB = MaterialNameB1;
	ResolutionX = ResolutionX1;
	ResolutionY = ResolutionY1;

	bIsGenerating = true;
	bGenerationComplete = false;
	RGBMapData.Empty();
	TraceHandles.Empty();
	TotalTraces = 0;
	CompletedTraces = 0;
	TerrainMeshes.Empty();
	ActorsToIgnore.Empty();

	UE_LOG(LogTemp, Display, TEXT("Starting async RGB map generation..."));
	USelection* SelectedActors = GEditor->GetSelectedActors();
	TArray<AActor*> SelectedActorList;
	SelectedActors->GetSelectedObjects<AActor>(SelectedActorList);
	UE_LOG(LogTemp, Display, TEXT("Selected in editor: %d items"), SelectedActorList.Num());

	for(AActor* Actor : SelectedActorList){
		AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor);
		if(MeshActor && MeshActor->GetStaticMeshComponent()){
			UStaticMeshComponent* MeshComp = MeshActor->GetStaticMeshComponent();
			if(MeshComp->GetNumMaterials() > 0){
				UMaterialInterface* Material = MeshComp->GetMaterial(0);
				if(Material){
					FString MatName = Material->GetName();
					if(MatName.Contains(MaterialNameR) || MatName.Contains(MaterialNameG) || MatName.Contains(MaterialNameB)){
						TerrainMeshes.Add(MeshActor);
					}
				}
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("Found %d terrain meshes"), TerrainMeshes.Num());
	if(TerrainMeshes.Num() == 0){
		UE_LOG(LogTemp, Error, TEXT("No terrain meshes found!"));
		bIsGenerating = false;
		return;
	}

	MinBounds = FVector(FLT_MAX, FLT_MAX, FLT_MAX);
	MaxBounds = FVector(-FLT_MAX, -FLT_MAX, -FLT_MAX);

	for(AStaticMeshActor* Mesh : TerrainMeshes){
		FVector Origin, Extent;
		Mesh->GetActorBounds(false, Origin, Extent);
		MinBounds.X = FMath::Min(MinBounds.X, Origin.X - Extent.X);
		MinBounds.Y = FMath::Min(MinBounds.Y, Origin.Y - Extent.Y);
		MinBounds.Z = FMath::Min(MinBounds.Z, Origin.Z - Extent.Z);
		MaxBounds.X = FMath::Max(MaxBounds.X, Origin.X + Extent.X);
		MaxBounds.Y = FMath::Max(MaxBounds.Y, Origin.Y + Extent.Y);
		MaxBounds.Z = FMath::Max(MaxBounds.Z, Origin.Z + Extent.Z);
	}

	UE_LOG(LogTemp, Display, TEXT("Terrain bounds: %.0f x %.0f units"), MaxBounds.X - MinBounds.X, MaxBounds.Y - MinBounds.Y);
	UE_LOG(LogTemp, Display, TEXT("Using %dx%d resolution"), ResolutionX, ResolutionY);

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if(!World){
		UE_LOG(LogTemp, Error, TEXT("Failed to get editor world!"));
		bIsGenerating = false;
		return;
	}

	TArray<AActor*> AllActors;
	UGameplayStatics::GetAllActorsOfClass(World, AActor::StaticClass(), AllActors);
	for(AActor* Actor : AllActors){
		if(!TerrainMeshes.Contains(Cast<AStaticMeshActor>(Actor))){
			ActorsToIgnore.Add(Actor);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Ignoring %d non-terrain actors"), ActorsToIgnore.Num());

	RGBMapData.SetNum(ResolutionX * ResolutionY);

	FCollisionQueryParams CollisionParams;
	CollisionParams.AddIgnoredActors(ActorsToIgnore);

	TotalTraces = ResolutionX * ResolutionY;
	TraceHandles.Reserve(TotalTraces);
	TotalBatches = FMath::CeilToInt((float)TotalTraces / BatchSize);
	CurrentBatch = 0;

	UE_LOG(LogTemp, Display, TEXT("Processing %d traces in %d batches of %d"), TotalTraces, TotalBatches, BatchSize);
	StartNextBatch();
}

void ULevelRGBMapGeneratorBPLibrary::StartNextBatch(){
	if(CurrentBatch >= TotalBatches){
		//ApplyAntiAliasing(); // i don't really like the result in my game.. but ideally this should be present
		bIsGenerating = false;
		bGenerationComplete = true;
		UE_LOG(LogTemp, Display, TEXT("All batches complete!"));
		return;
	}
	CurrentBatchHandles.Empty();
	CurrentBatchCompleted = 0;

	int32 BatchStart = CurrentBatch * BatchSize;
	int32 BatchEnd = FMath::Min(BatchStart + BatchSize, TotalTraces);
	UE_LOG(LogTemp, Display, TEXT("Starting batch %d/%d (traces %d-%d)"), CurrentBatch + 1, TotalBatches, BatchStart, BatchEnd);

	UWorld* World = GEditor->GetEditorWorldContext().World();
	FCollisionQueryParams CollisionParams;
	CollisionParams.AddIgnoredActors(ActorsToIgnore);

	for(int32 i = BatchStart; i < BatchEnd; i++){
		int32 Y = i / ResolutionX;
		int32 X = i % ResolutionX;

		float WorldX = MinBounds.X + (X / float(ResolutionX - 1)) * (MaxBounds.X - MinBounds.X);
		float WorldY = MinBounds.Y + (Y / float(ResolutionY - 1)) * (MaxBounds.Y - MinBounds.Y);

		FVector Start(WorldX, WorldY, MaxBounds.Z + 10000);
		FVector End(WorldX, WorldY, MinBounds.Z - 10000);

		FTraceDelegate TraceDelegate;
		TraceDelegate.BindStatic(&ULevelRGBMapGeneratorBPLibrary::OnRGBMapTraceComplete);

		FTraceHandle TraceHandle = World->AsyncLineTraceByChannel(
			EAsyncTraceType::Single,
			Start,
			End,
			ECC_Visibility,
			CollisionParams,
			FCollisionResponseParams::DefaultResponseParam,
			&TraceDelegate
		);
		CurrentBatchHandles.Add(TraceHandle);
	}
	CurrentBatch++;
}

void ULevelRGBMapGeneratorBPLibrary::ProcessCurrentBatch(){
	if(!bIsGenerating) return;
	int32 BatchCompleted = 0;
	for(const FTraceHandle& Handle : CurrentBatchHandles){
		if(Handle._Data.FrameNumber != 0){
			BatchCompleted++;
		}
	}
	float BatchProgress = (BatchCompleted / float(CurrentBatchHandles.Num())) * 100.0f;
	float TotalProgress = ((CurrentBatch - 1) * BatchSize + BatchCompleted) / float(TotalTraces) * 100.0f;
	UE_LOG(LogTemp, Display, TEXT("Batch %d: %.1f%% | Total: %.1f%%"), CurrentBatch, BatchProgress, TotalProgress);

	if(BatchCompleted >= CurrentBatchHandles.Num()){
		StartNextBatch();
	}
}

void ULevelRGBMapGeneratorBPLibrary::OnRGBMapTraceComplete(const FTraceHandle& TraceHandle, FTraceDatum& TraceData){
	if(!bIsGenerating) return;
	int32 BatchIndex = -1;
	for(int32 i = 0; i < CurrentBatchHandles.Num(); i++){
		if(CurrentBatchHandles[i] == TraceHandle){
			BatchIndex = i;
			break;
		}
	}
	if(BatchIndex != -1){
		int32 GlobalIndex = (CurrentBatch - 1) * BatchSize + BatchIndex;
		FColor PixelColor(0, 0, 0, 255);

		if(TraceData.OutHits.Num() > 0){
			FHitResult& Hit = TraceData.OutHits[0];
			AActor* HitActor = Hit.GetActor();
			AStaticMeshActor* HitMeshActor = Cast<AStaticMeshActor>(HitActor);

			if(HitMeshActor && TerrainMeshes.Contains(HitMeshActor)){
				UStaticMeshComponent* Comp = HitMeshActor->GetStaticMeshComponent();
				if(Comp && Comp->GetNumMaterials() > 0){
					UMaterialInterface* Mat = Comp->GetMaterial(0);
					if(Mat){
						FString MatName = Mat->GetName();
						if(MatName.Contains(MaterialNameR)){
							PixelColor = FColor(255, 0, 0, 255);
						}else if(MatName.Contains(MaterialNameG)){
							PixelColor = FColor(0, 255, 0, 255);
						}else if(MatName.Contains(MaterialNameB)){
							PixelColor = FColor(0, 0, 255, 255);
						}
					}
				}
			}
		}
		RGBMapData[GlobalIndex] = PixelColor;
	}

	CurrentBatchCompleted++;
	CompletedTraces++;
	if(CompletedTraces % 1000 == 0){
		float Progress = (CompletedTraces / float(TotalTraces)) * 100.0f;
		UE_LOG(LogTemp, Display, TEXT("Progress: %.1f%% (%d/%d)"), Progress, CompletedTraces, TotalTraces);
	}
	if(CurrentBatchCompleted >= CurrentBatchHandles.Num()){
		UE_LOG(LogTemp, Display, TEXT("Batch %d complete!"), CurrentBatch);
		StartNextBatch();
	}
}

void ULevelRGBMapGeneratorBPLibrary::ApplyAntiAliasing(){
	TArray<FColor> SourceData = RGBMapData;
	int32 W = ResolutionX;
	int32 H = ResolutionY;
	int32 DX[] = {-1, 1, 0, 0};
	int32 DY[] = {0, 0, -1, 1};
	for(int32 y = 1; y < H - 1; y++){
		for(int32 x = 1; x < W - 1; x++){
			int32 Idx = y * W + x;
			FColor Current = SourceData[Idx];
			int32 CurP = 0;
			if(Current.R == 255 && Current.G == 0 && Current.B == 0) CurP = 3;
			else if(Current.R == 0 && Current.G == 255 && Current.B == 0) CurP = 2;
			else if(Current.R == 0 && Current.G == 0 && Current.B == 255) CurP = 1;
			if(CurP == 0) continue;
			int32 MaxNeighborP = 0;
			FColor MaxNeighborColor = Current;
			bool bHasDifferent = false;
			for(int32 i = 0; i < 4; i++){
				int32 nx = x + DX[i];
				int32 ny = y + DY[i];
				FColor N = SourceData[ny * W + nx];
				int32 NP = 0;
				if(N.R == 255 && N.G == 0 && N.B == 0) NP = 3;
				else if(N.R == 0 && N.G == 255 && N.B == 0) NP = 2;
				else if(N.R == 0 && N.G == 0 && N.B == 255) NP = 1;
				if(N != Current) bHasDifferent = true;
				if(NP > MaxNeighborP){
					MaxNeighborP = NP;
					MaxNeighborColor = N;
				}
			}
			if(bHasDifferent && CurP < MaxNeighborP){
				uint8 R = (Current.R + MaxNeighborColor.R) / 2;
				uint8 G = (Current.G + MaxNeighborColor.G) / 2;
				uint8 B = (Current.B + MaxNeighborColor.B) / 2;
				RGBMapData[Idx] = FColor(R, G, B, 255);
			}
		}
	}
}

bool ULevelRGBMapGeneratorBPLibrary::IsRGBMapGenerationComplete(){
	return bGenerationComplete;
}

TArray<FColor> ULevelRGBMapGeneratorBPLibrary::GetGeneratedRGBMapData(){
	if(bGenerationComplete){
		bGenerationComplete = false;
		return RGBMapData;
	}
	return TArray<FColor>();
}
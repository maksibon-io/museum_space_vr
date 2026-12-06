// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/GCObject.h"
#include "SnapControllerComponent.h"

class AActor;
class AStaticMeshActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UWorld;

/**
 * FSnapGhostPreviewManager
 * Owns the transient ghost preview actor pool, dynamic/cached ghost materials,
 * mesh-ghost transform alignment, and cylindrical connector ghost rendering.
 * Implements FGCObject so all transient UObject references stay GC-safe.
 */
class FSnapGhostPreviewManager : public FGCObject
{
public:
	FSnapGhostPreviewManager() = default;
	virtual ~FSnapGhostPreviewManager() override { Cleanup(); }

	// FGCObject
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FSnapGhostPreviewManager"); }

	void SetBaseGhostMaterial(UMaterialInterface* InMaterial) { BaseGhostMaterial = InMaterial; }

	/** Pre-warms primary ghost actor and available material */
	void Prewarm(UWorld* World, AActor* OwnerActor, UObject* MaterialOuter);

	/** Renders ghost previews for the ranked candidate slots and hides any unused pooled ghosts */
	void RenderCandidates(
		UWorld* World,
		AActor* OwnerActor,
		UObject* MaterialOuter,
		const TArray<FSnapCandidateSlot>& Candidates,
		bool bShowAllAvailable,
		int32 MaxVisibleGhosts);

	/** Hides all pooled ghost actors */
	void HideAll();

	/** Destroys all pooled ghost actors and clears cached materials */
	void Cleanup();

	/** Returns the primary ghost actor (index 0) if present */
	AStaticMeshActor* GetPrimaryGhostActor() const;

	/** Returns or spawns a pooled ghost actor at Index */
	AStaticMeshActor* GetOrCreateGhostActor(UWorld* World, AActor* OwnerActor, int32 Index);

	/** Positions a ghost actor accounting for any non-root StaticMeshComponent offset on SourceActor */
	void SetGhostActorTransform(AStaticMeshActor* InGhostActor, const FTransform& NewTransform, AActor* SourceActor) const;

	/** Synchronizes static mesh and override material on a mesh ghost actor */
	void UpdateGhostMeshAndMaterials(AStaticMeshActor* InGhostActor, UMaterialInterface* MaterialToUse, AActor* SourceActor) const;

	/** Returns cached cyan/blue material for available docking sockets */
	UMaterialInterface* GetMaterialAvailable(UObject* MaterialOuter);

	/** Returns cached green/ready material for ready-to-snap sockets */
	UMaterialInterface* GetMaterialReady(UObject* MaterialOuter);

	int32 GetPoolSize() const { return GhostActorsPool.Num(); }

private:
	TObjectPtr<UMaterialInterface> BaseGhostMaterial = nullptr;
	TObjectPtr<UMaterialInstanceDynamic> DynamicAvailableMaterial = nullptr;
	TObjectPtr<UMaterialInstanceDynamic> DynamicReadyMaterial = nullptr;
	TObjectPtr<UMaterialInterface> CachedReadyMaterial = nullptr;
	TArray<TObjectPtr<AStaticMeshActor>> GhostActorsPool;
};

// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapGhostPreviewManager.h"
#include "SnapDynamicMeshComponent.h"
#include "SnapSocketComponent.h"
#include "SnapSocketProfile.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

void FSnapGhostPreviewManager::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(BaseGhostMaterial);
	Collector.AddReferencedObject(DynamicAvailableMaterial);
	Collector.AddReferencedObject(DynamicReadyMaterial);
	Collector.AddReferencedObject(CachedReadyMaterial);
	for (TObjectPtr<AStaticMeshActor>& GhostPtr : GhostActorsPool)
	{
		Collector.AddReferencedObject(GhostPtr);
	}
}

void FSnapGhostPreviewManager::Prewarm(UWorld* World, AActor* OwnerActor, UObject* MaterialOuter)
{
	if (!World || !IsValid(OwnerActor))
	{
		return;
	}

	if (AStaticMeshActor* PrimaryGhost = GetOrCreateGhostActor(World, OwnerActor, 0))
	{
		UpdateGhostMeshAndMaterials(PrimaryGhost, GetMaterialAvailable(MaterialOuter), OwnerActor);
		PrimaryGhost->SetActorHiddenInGame(true);
	}
}

AStaticMeshActor* FSnapGhostPreviewManager::GetPrimaryGhostActor() const
{
	return GhostActorsPool.IsValidIndex(0) ? GhostActorsPool[0].Get() : nullptr;
}

AStaticMeshActor* FSnapGhostPreviewManager::GetOrCreateGhostActor(UWorld* World, AActor* OwnerActor, int32 Index)
{
	if (Index < 0 || !World || !IsValid(OwnerActor))
	{
		return nullptr;
	}

	UStaticMeshComponent* RootMesh = Cast<UStaticMeshComponent>(OwnerActor->GetRootComponent());
	if (!RootMesh)
	{
		RootMesh = OwnerActor->FindComponentByClass<UStaticMeshComponent>();
	}

	auto SpawnSingleGhost = [World, OwnerActor, RootMesh]() -> AStaticMeshActor*
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = OwnerActor;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.ObjectFlags |= RF_Transient;

		AStaticMeshActor* NewGhost = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), SpawnParams);
		if (NewGhost)
		{
			NewGhost->SetActorEnableCollision(false);
			NewGhost->SetMobility(EComponentMobility::Movable);
			if (UStaticMeshComponent* GhostMeshComp = NewGhost->GetStaticMeshComponent())
			{
				GhostMeshComp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
				GhostMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				GhostMeshComp->SetGenerateOverlapEvents(false);
				GhostMeshComp->SetCastShadow(false);
				if (RootMesh && RootMesh->GetStaticMesh())
				{
					GhostMeshComp->SetStaticMesh(RootMesh->GetStaticMesh());
				}
			}
			NewGhost->SetActorHiddenInGame(true);
		}
		return NewGhost;
	};

	while (GhostActorsPool.Num() <= Index)
	{
		if (AStaticMeshActor* NewGhost = SpawnSingleGhost())
		{
			GhostActorsPool.Add(NewGhost);
		}
		else
		{
			break;
		}
	}

	if (GhostActorsPool.IsValidIndex(Index))
	{
		if (!IsValid(GhostActorsPool[Index].Get()))
		{
			GhostActorsPool[Index] = SpawnSingleGhost();
		}
		return GhostActorsPool[Index];
	}

	return nullptr;
}

void FSnapGhostPreviewManager::HideAll()
{
	for (TObjectPtr<AStaticMeshActor>& Ghost : GhostActorsPool)
	{
		if (IsValid(Ghost.Get()))
		{
			Ghost->SetActorHiddenInGame(true);
		}
	}
}

void FSnapGhostPreviewManager::Cleanup()
{
	for (TObjectPtr<AStaticMeshActor>& GhostPtr : GhostActorsPool)
	{
		if (IsValid(GhostPtr.Get()))
		{
			GhostPtr->Destroy();
		}
		GhostPtr = nullptr;
	}
	GhostActorsPool.Empty();

	DynamicAvailableMaterial = nullptr;
	DynamicReadyMaterial = nullptr;
	CachedReadyMaterial = nullptr;
}

void FSnapGhostPreviewManager::SetGhostActorTransform(AStaticMeshActor* InGhostActor, const FTransform& NewTransform, AActor* SourceActor) const
{
	if (!IsValid(InGhostActor) || !IsValid(SourceActor))
	{
		return;
	}

	UStaticMeshComponent* RootMesh = Cast<UStaticMeshComponent>(SourceActor->GetRootComponent());
	if (!RootMesh)
	{
		RootMesh = SourceActor->FindComponentByClass<UStaticMeshComponent>();
	}

	if (RootMesh && RootMesh != SourceActor->GetRootComponent())
	{
		const FQuat ActorQuat = SourceActor->GetActorQuat();
		const FVector ActorLoc = SourceActor->GetActorLocation();
		const FVector ActorScale = SourceActor->GetActorScale3D();

		const FQuat MeshRelQuat = (ActorQuat.Inverse() * RootMesh->GetComponentQuat()).GetNormalized();
		const FVector MeshLocalScaledOffset = ActorQuat.UnrotateVector(RootMesh->GetComponentLocation() - ActorLoc);
		const FVector ScaleRatio(
			FMath::IsNearlyZero(ActorScale.X) ? 1.0f : (NewTransform.GetScale3D().X / ActorScale.X),
			FMath::IsNearlyZero(ActorScale.Y) ? 1.0f : (NewTransform.GetScale3D().Y / ActorScale.Y),
			FMath::IsNearlyZero(ActorScale.Z) ? 1.0f : (NewTransform.GetScale3D().Z / ActorScale.Z)
		);

		const FQuat GhostQuat = (NewTransform.GetRotation() * MeshRelQuat).GetNormalized();
		const FVector GhostLoc = NewTransform.GetLocation() + NewTransform.GetRotation().RotateVector(MeshLocalScaledOffset * ScaleRatio);
		const FVector GhostScale = RootMesh->GetComponentScale() * ScaleRatio;

		InGhostActor->SetActorTransform(FTransform(GhostQuat, GhostLoc, GhostScale));
	}
	else
	{
		InGhostActor->SetActorTransform(NewTransform);
	}
}

void FSnapGhostPreviewManager::UpdateGhostMeshAndMaterials(AStaticMeshActor* InGhostActor, UMaterialInterface* MaterialToUse, AActor* SourceActor) const
{
	if (!IsValid(InGhostActor) || !IsValid(SourceActor))
	{
		return;
	}

	InGhostActor->SetActorEnableCollision(false);

	UStaticMeshComponent* RootMesh = Cast<UStaticMeshComponent>(SourceActor->GetRootComponent());
	if (!RootMesh)
	{
		RootMesh = SourceActor->FindComponentByClass<UStaticMeshComponent>();
	}
	if (!RootMesh || !RootMesh->GetStaticMesh())
	{
		return;
	}

	UStaticMeshComponent* GhostMeshComp = InGhostActor->GetStaticMeshComponent();
	if (!GhostMeshComp)
	{
		return;
	}

	if (GhostMeshComp->GetStaticMesh() != RootMesh->GetStaticMesh())
	{
		GhostMeshComp->SetStaticMesh(RootMesh->GetStaticMesh());
	}
	GhostMeshComp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	GhostMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GhostMeshComp->SetCastShadow(false);

	if (MaterialToUse)
	{
		const int32 NumMats = FMath::Max(GhostMeshComp->GetNumMaterials(), 1);
		for (int32 i = 0; i < NumMats; ++i)
		{
			if (GhostMeshComp->GetMaterial(i) != MaterialToUse)
			{
				GhostMeshComp->SetMaterial(i, MaterialToUse);
			}
		}
	}
}

UMaterialInterface* FSnapGhostPreviewManager::GetMaterialAvailable(UObject* MaterialOuter)
{
	if (DynamicAvailableMaterial)
	{
		return DynamicAvailableMaterial;
	}

	UMaterialInterface* BaseMat = BaseGhostMaterial;
	if (!BaseMat)
	{
		BaseMat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/PointSnap/M_SnapGhost")));
	}
	if (!BaseMat)
	{
		BaseMat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleTranslucent")));
	}

	if (BaseMat)
	{
		DynamicAvailableMaterial = UMaterialInstanceDynamic::Create(BaseMat, MaterialOuter);
		if (DynamicAvailableMaterial)
		{
			const FLinearColor AvailableColor(0.0f, 0.75f, 1.0f, 1.0f);
			DynamicAvailableMaterial->SetVectorParameterValue(TEXT("Color"), AvailableColor);
			DynamicAvailableMaterial->SetVectorParameterValue(TEXT("BaseColor"), AvailableColor);
			DynamicAvailableMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), AvailableColor);
			DynamicAvailableMaterial->SetVectorParameterValue(TEXT("bright"), FLinearColor(0.2f, 0.85f, 1.0f, 1.0f));
			DynamicAvailableMaterial->SetVectorParameterValue(TEXT("dark"), FLinearColor(0.0f, 0.25f, 0.6f, 1.0f));
			DynamicAvailableMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.45f);
			return DynamicAvailableMaterial;
		}
		return BaseMat;
	}
	return nullptr;
}

UMaterialInterface* FSnapGhostPreviewManager::GetMaterialReady(UObject* MaterialOuter)
{
	if (CachedReadyMaterial)
	{
		return CachedReadyMaterial;
	}
	if (DynamicReadyMaterial)
	{
		return DynamicReadyMaterial;
	}

	if (UMaterialInterface* SnapReadyAsset = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/PointSnap/MI_SnapReady"))))
	{
		CachedReadyMaterial = SnapReadyAsset;
		return CachedReadyMaterial;
	}

	UMaterialInterface* BaseMat = BaseGhostMaterial;
	if (!BaseMat)
	{
		BaseMat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/PointSnap/M_SnapGhost")));
	}
	if (!BaseMat)
	{
		BaseMat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleTranslucent")));
	}

	if (BaseMat)
	{
		DynamicReadyMaterial = UMaterialInstanceDynamic::Create(BaseMat, MaterialOuter);
		if (DynamicReadyMaterial)
		{
			const FLinearColor ReadyColor(0.05f, 1.0f, 0.2f, 1.0f);
			DynamicReadyMaterial->SetVectorParameterValue(TEXT("Color"), ReadyColor);
			DynamicReadyMaterial->SetVectorParameterValue(TEXT("BaseColor"), ReadyColor);
			DynamicReadyMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), ReadyColor);
			DynamicReadyMaterial->SetVectorParameterValue(TEXT("bright"), FLinearColor(0.3f, 1.0f, 0.4f, 1.0f));
			DynamicReadyMaterial->SetVectorParameterValue(TEXT("dark"), FLinearColor(0.05f, 0.5f, 0.1f, 1.0f));
			DynamicReadyMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.75f);
			return DynamicReadyMaterial;
		}
		return BaseMat;
	}
	return nullptr;
}

void FSnapGhostPreviewManager::RenderCandidates(
	UWorld* World,
	AActor* OwnerActor,
	UObject* MaterialOuter,
	const TArray<FSnapCandidateSlot>& Candidates,
	bool bShowAllAvailable,
	int32 MaxVisibleGhosts)
{
	if (!World || !IsValid(OwnerActor) || Candidates.Num() == 0)
	{
		HideAll();
		return;
	}

	const int32 NumToShow = bShowAllAvailable ? FMath::Min(Candidates.Num(), MaxVisibleGhosts) : 1;
	int32 ActiveGhostCount = 0;

	for (int32 i = 0; i < NumToShow; ++i)
	{
		const FSnapCandidateSlot& Slot = Candidates[i];
		if (Slot.HeldSocket && Slot.HeldSocket->GetGhostMode() == ESnapGhostMode::None)
		{
			continue;
		}

		AStaticMeshActor* Ghost = GetOrCreateGhostActor(World, OwnerActor, ActiveGhostCount);
		if (!Ghost)
		{
			continue;
		}
		++ActiveGhostCount;

		UMaterialInterface* MatToUse = nullptr;
		if (i == 0 && Slot.bCanSnap)
		{
			if (Slot.HeldSocket)
			{
				MatToUse = Slot.HeldSocket->GetReadyToSnapMaterial();
			}
			if (!MatToUse && Slot.TargetSocket)
			{
				MatToUse = Slot.TargetSocket->GetReadyToSnapMaterial();
			}
			if (!MatToUse)
			{
				MatToUse = GetMaterialReady(MaterialOuter);
			}
		}
		else
		{
			if (Slot.HeldSocket)
			{
				MatToUse = Slot.HeldSocket->GetGhostMaterial();
			}
			if (!MatToUse && Slot.TargetSocket)
			{
				MatToUse = Slot.TargetSocket->GetGhostMaterial();
			}
			if (!MatToUse)
			{
				MatToUse = GetMaterialAvailable(MaterialOuter);
			}
		}

		AActor* GhostSourceActor = (Slot.HeldSocket && Slot.HeldSocket->GetOwner()) ? Slot.HeldSocket->GetOwner() : OwnerActor;
		const USnapSocketProfile* ScaleProfile = Slot.HeldSocket
			? Slot.HeldSocket->GetEffectiveProfile()
			: (Slot.TargetSocket ? Slot.TargetSocket->GetEffectiveProfile() : nullptr);

		float GhostScaleMul = ScaleProfile ? ScaleProfile->GhostScale : 1.0f;
		if (ScaleProfile && ScaleProfile->bScaleGhostByProximity)
		{
			const float SlotSnapRadius = (Slot.HeldSocket && Slot.TargetSocket)
				? FMath::Max(Slot.HeldSocket->GetSnapRadius(), Slot.TargetSocket->GetSnapRadius())
				: ScaleProfile->SnapRadius;
			const float SlotProximityAlpha = (SlotSnapRadius > KINDA_SMALL_NUMBER)
				? FMath::Clamp(1.0f - (Slot.Distance / SlotSnapRadius), 0.0f, 1.0f)
				: 0.0f;
			GhostScaleMul = FMath::Lerp(GhostScaleMul, ScaleProfile->GhostProximityMinScale, SlotProximityAlpha);
		}

		FTransform GhostTransform = Slot.GhostTransform;
		GhostTransform.SetScale3D(GhostTransform.GetScale3D() * GhostScaleMul);
		SetGhostActorTransform(Ghost, GhostTransform, GhostSourceActor);

		const ESnapGhostMode GhostMode = Slot.HeldSocket
			? Slot.HeldSocket->GetGhostMode()
			: (Slot.TargetSocket ? Slot.TargetSocket->GetGhostMode() : ESnapGhostMode::MeshGhost);

		TArray<USnapDynamicMeshComponent*> DynMeshes;
		Ghost->GetComponents<USnapDynamicMeshComponent>(DynMeshes);
		USnapDynamicMeshComponent* CylinderGhostMesh = nullptr;
		USnapDynamicMeshComponent* HeldCylinderGhostMesh = nullptr;
		for (USnapDynamicMeshComponent* Dyn : DynMeshes)
		{
			if (!Dyn) continue;
			if (Dyn->GetFName() == TEXT("SnapGhostCylinderHeld"))
			{
				HeldCylinderGhostMesh = Dyn;
			}
			else if (!CylinderGhostMesh)
			{
				CylinderGhostMesh = Dyn;
			}
		}

		if (GhostMode == ESnapGhostMode::Cylinder)
		{
			if (UStaticMeshComponent* StaticGhostComp = Ghost->GetStaticMeshComponent())
			{
				StaticGhostComp->SetVisibility(false);
			}

			if (!CylinderGhostMesh)
			{
				CylinderGhostMesh = NewObject<USnapDynamicMeshComponent>(Ghost, TEXT("SnapGhostCylinder"), RF_Transient);
				if (CylinderGhostMesh)
				{
					CylinderGhostMesh->SetupAttachment(Ghost->GetRootComponent());
					CylinderGhostMesh->RegisterComponent();
				}
			}

			const float CylRadius = Slot.HeldSocket ? Slot.HeldSocket->GetConnectorCylinderRadius()
				: (Slot.TargetSocket ? Slot.TargetSocket->GetConnectorCylinderRadius() : 2.0f);
			const float CylLength = Slot.HeldSocket ? Slot.HeldSocket->GetConnectorCylinderLength()
				: (Slot.TargetSocket ? Slot.TargetSocket->GetConnectorCylinderLength() : 4.0f);

			if (CylinderGhostMesh)
			{
				CylinderGhostMesh->SetUsingAbsoluteScale(true);
				CylinderGhostMesh->SetCylinderParams(CylRadius, CylLength);
				if (MatToUse && CylinderGhostMesh->GetMaterial(0) != MatToUse)
				{
					CylinderGhostMesh->SetMaterial(0, MatToUse);
				}

				if (Slot.TargetSocket)
				{
					FTransform CylTransform = Slot.TargetSocket->GetComponentTransform();
					CylTransform.SetScale3D(FVector(GhostScaleMul));
					CylinderGhostMesh->SetWorldTransform(CylTransform);
				}
				else if (Slot.HeldSocket && GhostSourceActor)
				{
					const FTransform SocketRelToActor = Slot.HeldSocket->GetComponentTransform().GetRelativeTransform(GhostSourceActor->GetActorTransform());
					FTransform CylTransform = SocketRelToActor * Slot.GhostTransform;
					CylTransform.SetScale3D(FVector(GhostScaleMul));
					CylinderGhostMesh->SetWorldTransform(CylTransform);
				}

				CylinderGhostMesh->SetVisibility(true);
			}

			const bool bDualCylinder = (i == 0) && ScaleProfile && ScaleProfile->bShowCylinderGhostOnBothSockets && Slot.HeldSocket != nullptr;
			if (bDualCylinder)
			{
				if (!HeldCylinderGhostMesh)
				{
					HeldCylinderGhostMesh = NewObject<USnapDynamicMeshComponent>(Ghost, TEXT("SnapGhostCylinderHeld"), RF_Transient);
					if (HeldCylinderGhostMesh)
					{
						HeldCylinderGhostMesh->SetupAttachment(Ghost->GetRootComponent());
						HeldCylinderGhostMesh->RegisterComponent();
					}
				}
				if (HeldCylinderGhostMesh)
				{
					HeldCylinderGhostMesh->SetUsingAbsoluteScale(true);
					HeldCylinderGhostMesh->SetCylinderParams(CylRadius, CylLength);
					if (MatToUse && HeldCylinderGhostMesh->GetMaterial(0) != MatToUse)
					{
						HeldCylinderGhostMesh->SetMaterial(0, MatToUse);
					}
					FTransform HeldCylTransform = Slot.HeldSocket->GetComponentTransform();
					HeldCylTransform.SetScale3D(FVector(GhostScaleMul));
					HeldCylinderGhostMesh->SetWorldTransform(HeldCylTransform);
					HeldCylinderGhostMesh->SetVisibility(true);
				}
			}
			else if (HeldCylinderGhostMesh)
			{
				HeldCylinderGhostMesh->SetVisibility(false);
			}
		}
		else
		{
			if (CylinderGhostMesh)
			{
				CylinderGhostMesh->SetVisibility(false);
			}
			if (HeldCylinderGhostMesh)
			{
				HeldCylinderGhostMesh->SetVisibility(false);
			}
			if (UStaticMeshComponent* StaticGhostComp = Ghost->GetStaticMeshComponent())
			{
				StaticGhostComp->SetVisibility(true);
			}
			UpdateGhostMeshAndMaterials(Ghost, MatToUse, GhostSourceActor);
		}

		Ghost->SetActorHiddenInGame(false);
	}

	for (int32 j = ActiveGhostCount; j < GhostActorsPool.Num(); ++j)
	{
		if (IsValid(GhostActorsPool[j].Get()))
		{
			GhostActorsPool[j]->SetActorHiddenInGame(true);
		}
	}
}

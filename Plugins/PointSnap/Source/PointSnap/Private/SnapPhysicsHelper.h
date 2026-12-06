// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/**
 * FSnapPhysicsHelper
 * Internal utility encapsulating Chaos physics state management, compound rigid-body welding,
 * root-component promotion, and non-pawn attachment hierarchy traversal.
 */
class FSnapPhysicsHelper
{
public:
	/** Walks up scene component attachment parents, stopping before APawn / AController */
	static AActor* GetNonPawnAttachmentRootActor(const USceneComponent* InComponent);

	/** Walks up actor attachment parents, stopping before APawn / AController */
	static AActor* GetNonPawnAttachmentRootActor(AActor* InActor);

	/**
	 * If OwnerActor's RootComponent is a non-primitive USceneComponent with a child UPrimitiveComponent,
	 * promotes that UPrimitiveComponent to RootComponent and re-attaches sibling children in world space.
	 */
	static bool PromotePrimitiveToRoot(AActor* OwnerActor);

	/** Restores QueryAndPhysics collision and Chaos welding on all attached descendants of RootActor */
	static void RestoreAssemblyCompoundPhysicsCollision(AActor* RootActor);

	/** Enables or disables physics simulation and collision on InActor */
	static void SetActorPhysicsCollisionState(AActor* InActor, bool bEnablePhysicsSimulationAndCollision);
};

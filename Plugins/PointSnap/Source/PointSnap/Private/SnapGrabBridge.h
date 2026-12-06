// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class UActorComponent;
class USceneComponent;
class UFunction;
class FBoolProperty;
class FObjectProperty;

/**
 * FSnapGrabBridge
 * Encapsulates grab-state detection for both formal ISnapGrabbableInterface implementors
 * and legacy Unreal VR Template BP_GrabComponent (with cached reflection pointers to avoid
 * per-frame FindPropertyByName/FindFunction lookups).
 */
class FSnapGrabBridge
{
public:
	/** Discovers and caches grab components and their reflection descriptors on OwnerActor */
	void Refresh(AActor* OwnerActor, const UActorComponent* IgnoreComponent);

	/** Returns the currently active grab provider (Actor implementing ISnapGrabbableInterface, or active grab component) */
	UObject* GetActiveGrabObject(AActor* OwnerActor) const;

	/** Returns the currently active grab component, if any */
	UActorComponent* GetActiveGrabComponent() const;

	/** Returns true if OwnerActor or any cached component can provide grab state */
	bool HasGrabProvider(const AActor* OwnerActor) const;

	/** Returns true if OwnerActor is currently grabbed */
	bool IsOwnerHeld(AActor* OwnerActor) const;

	/** Detects the hand / input source name currently holding OwnerActor */
	FName DetectHoldingHand(AActor* OwnerActor) const;

	/** Returns the scene component (e.g. MotionController) to re-attach to on detach */
	USceneComponent* GetGrabAttachComponent(AActor* OwnerActor) const;

private:
	struct FCachedGrabEntry
	{
		TWeakObjectPtr<UActorComponent> Component;
		bool bImplementsInterface = false;
		const FBoolProperty* IsHeldProp = nullptr;
		UFunction* GetHeldByHandFunc = nullptr;
		const FObjectProperty* MotionControllerProp = nullptr;
	};

	TArray<FCachedGrabEntry> CachedEntries;

	const FCachedGrabEntry* FindActiveEntry() const;
};

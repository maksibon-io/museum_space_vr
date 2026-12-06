// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "SnapGrabbableInterface.generated.h"

class USceneComponent;

UINTERFACE(MinimalAPI, Blueprintable)
class USnapGrabbableInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * ISnapGrabbableInterface
 * Optional C++ and Blueprint interface for integrating any custom VR, desktop, or physics grab system
 * with PointSnap without relying on VR Template property reflection.
 * Can be implemented directly on the Actor OR on any ActorComponent attached to the Actor.
 */
class POINTSNAP_API ISnapGrabbableInterface
{
	GENERATED_BODY()

public:
	/** Returns true while this actor or component is currently held/grabbed by a player hand or cursor. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="PointSnap|Grab")
	bool IsSnapGrabbed() const;

	/** Returns the identifier of the grabbing hand / input source (e.g. "Left", "Right", "Mouse", or None). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="PointSnap|Grab")
	FName GetSnapGrabbingHand() const;

	/** Optional scene component (e.g. MotionControllerComponent) to re-attach the actor to when detaching from a socket while still held. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="PointSnap|Grab")
	USceneComponent* GetSnapGrabAttachComponent() const;
};

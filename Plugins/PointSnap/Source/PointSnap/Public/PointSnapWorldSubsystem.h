// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PointSnapWorldSubsystem.generated.h"

class USnapSocketComponent;

/**
 * UPointSnapWorldSubsystem
 * Per-world registry of active USnapSocketComponent instances.
 * Replaces static global socket arrays for clean PIE / multi-world isolation
 * and automatic lifecycle cleanup when worlds are unloaded.
 */
UCLASS()
class POINTSNAP_API UPointSnapWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** Registers a game-world socket in this world's registry */
	void RegisterSocket(USnapSocketComponent* Socket);

	/** Removes a socket from this world's registry */
	void UnregisterSocket(USnapSocketComponent* Socket);

	/** Removes any stale/GC'd weak pointers from the registry. Returns the number removed. */
	int32 CompactStaleSockets();

	/** Read-only view of all sockets currently registered in this world */
	const TArray<TWeakObjectPtr<USnapSocketComponent>>& GetRegisteredSockets() const { return RegisteredSockets; }

	/** Returns the count of valid registered sockets */
	UFUNCTION(BlueprintPure, Category="PointSnap")
	int32 GetRegisteredSocketCount() const;

private:
	TArray<TWeakObjectPtr<USnapSocketComponent>> RegisteredSockets;
};

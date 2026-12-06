// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SnapControllerComponent.h"
#include "PointSnapFunctionLibrary.generated.h"

UCLASS()
class POINTSNAP_API UPointSnapFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Calculates the docking actor transform given two snap sockets */
	UFUNCTION(BlueprintPure, Category="PointSnap|Math")
	static FTransform CalculateDockingTransform(const USnapSocketComponent* HeldSocket, const USnapSocketComponent* TargetSocket);

	/** Checks if two snap sockets are compatible and face each other */
	UFUNCTION(BlueprintPure, Category="PointSnap|Math")
	static bool AreSocketsCompatibleAndFacing(const USnapSocketComponent* SocketA, const USnapSocketComponent* SocketB);

	/** Returns all actors connected in this snapped assembly */
	UFUNCTION(BlueprintPure, Category="PointSnap|Assembly")
	static TArray<AActor*> GetAllConnectedAssemblyParts(AActor* AnyPartInAssembly);

	/** Finds the USnapControllerComponent in the assembly tree of the given actor */
	UFUNCTION(BlueprintPure, Category="PointSnap|Assembly")
	static USnapControllerComponent* GetAssemblyController(AActor* AnyPartInAssembly);

	// --- Navigation & Ports ---
	UFUNCTION(BlueprintPure, Category="PointSnap|Graph")
	static AActor* GetConnectedPartAtPort(AActor* SourcePart, FName PortName);

	UFUNCTION(BlueprintPure, Category="PointSnap|Graph")
	static int32 GetConnectionDegree(AActor* Actor);

	// --- Positioning & Hierarchy ---
	UFUNCTION(BlueprintPure, Category="PointSnap|Graph")
	static bool GetMyAssemblyPosition(AActor* PartActor, FSnapPartPositionInfo& OutPosition);

	UFUNCTION(BlueprintPure, Category="PointSnap|Graph")
	static AActor* GetAssemblyRoot(AActor* AnyPartInAssembly);

	UFUNCTION(BlueprintPure, Category="PointSnap|Graph")
	static bool GetAssemblyTree(AActor* AnyPartInAssembly, FSnapAssemblyTree& OutTree);

	// --- Pathfinding ---
	UFUNCTION(BlueprintCallable, Category="PointSnap|Graph")
	static bool FindPathBetween(AActor* StartActor, AActor* TargetActor, TArray<AActor*>& OutPath);

	/** Returns the ordered linear chain of actors from start to tip of the specified branch (for rails and pipes) */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Graph")
	static bool GetLinearChainFromBranch(const FSnapAssemblyTree& Tree, int32 BranchIndex, TArray<AActor*>& OutActors);

	// --- Signal Bus ---
	UFUNCTION(BlueprintCallable, Category="PointSnap|Signal")
	static int32 PropagateAssemblySignal(AActor* StartActor, FName SignalName, float SignalStrength = 1.0f, UObject* Payload = nullptr);
};

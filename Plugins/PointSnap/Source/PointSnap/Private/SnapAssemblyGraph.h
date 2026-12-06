// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "SnapControllerComponent.h"

class AActor;

/**
 * FSnapAssemblyGraph
 * Pure topological graph engine for PointSnap assemblies:
 * BFS connected-component traversal, deterministic logical root resolution,
 * canonical BFS assembly tree construction (with cycle back-edge tracking),
 * part position lookup, and shortest-path queries.
 */
class FSnapAssemblyGraph
{
public:
	/** Returns all actors reachable from StartActor via occupied snap sockets */
	static TArray<AActor*> CollectConnectedParts(AActor* StartActor);

	/** Deterministically resolves the logical Root actor for the connected assembly */
	static AActor* ResolveLogicalRoot(AActor* AnyPartInAssembly);

	/** Builds a canonical BFS assembly tree rooted at ResolveLogicalRoot(AnyPartInAssembly) */
	static FSnapAssemblyTree BuildAssemblyTree(AActor* AnyPartInAssembly);

	/** Populates FSnapPartPositionInfo for PartActor from an already-built FSnapAssemblyTree */
	static bool FillPartPositionFromTree(const FSnapAssemblyTree& Tree, AActor* PartActor, FSnapPartPositionInfo& OutPosition);

	/** Queries the topological position of PartActor within its connected assembly */
	static bool GetPartPosition(AActor* PartActor, FSnapPartPositionInfo& OutPosition);

	/** Finds shortest actor path between StartActor and TargetActor via occupied sockets */
	static bool FindPathBetween(AActor* StartActor, AActor* TargetActor, TArray<AActor*>& OutPath);
};

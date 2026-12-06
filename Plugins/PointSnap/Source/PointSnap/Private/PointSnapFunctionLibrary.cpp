// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "PointSnapFunctionLibrary.h"
#include "PointSnap.h"
#include "SnapAssemblyGraph.h"
#include "SnapAssemblyPartInterface.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

FTransform UPointSnapFunctionLibrary::CalculateDockingTransform(const USnapSocketComponent* HeldSocket, const USnapSocketComponent* TargetSocket)
{
	if (!HeldSocket || !TargetSocket)
	{
		return FTransform::Identity;
	}
	return HeldSocket->CalculateDockingActorTransform(TargetSocket);
}

bool UPointSnapFunctionLibrary::AreSocketsCompatibleAndFacing(const USnapSocketComponent* SocketA, const USnapSocketComponent* SocketB)
{
	if (!SocketA || !SocketB)
	{
		return false;
	}
	return SocketA->IsCompatibleWith(SocketB) && SocketA->IsFacing(SocketB);
}

TArray<AActor*> UPointSnapFunctionLibrary::GetAllConnectedAssemblyParts(AActor* AnyPartInAssembly)
{
	return FSnapAssemblyGraph::CollectConnectedParts(AnyPartInAssembly);
}

USnapControllerComponent* UPointSnapFunctionLibrary::GetAssemblyController(AActor* AnyPartInAssembly)
{
	if (!AnyPartInAssembly)
	{
		return nullptr;
	}

	TArray<AActor*> AllParts = GetAllConnectedAssemblyParts(AnyPartInAssembly);
	for (AActor* Part : AllParts)
	{
		if (Part)
		{
			if (USnapControllerComponent* Ctrl = Part->FindComponentByClass<USnapControllerComponent>())
			{
				if (Ctrl->bEnableAssemblyTracking)
				{
					return Ctrl;
				}
			}
		}
	}

	return AnyPartInAssembly->FindComponentByClass<USnapControllerComponent>();
}

AActor* UPointSnapFunctionLibrary::GetConnectedPartAtPort(AActor* SourcePart, FName PortName)
{
	if (!SourcePart || PortName.IsNone())
	{
		return nullptr;
	}

	TArray<USnapSocketComponent*> Sockets;
	SourcePart->GetComponents(Sockets);
	for (USnapSocketComponent* Sock : Sockets)
	{
		if (Sock && Sock->GetFName() == PortName)
		{
			if (Sock->bIsOccupied && Sock->ConnectedComponent.IsValid())
			{
				return Sock->ConnectedComponent->GetOwner();
			}
			return nullptr;
		}
	}
	return nullptr;
}

int32 UPointSnapFunctionLibrary::GetConnectionDegree(AActor* Actor)
{
	if (!Actor)
	{
		return 0;
	}

	int32 Degree = 0;
	TArray<USnapSocketComponent*> Sockets;
	Actor->GetComponents(Sockets);
	for (USnapSocketComponent* Sock : Sockets)
	{
		if (Sock && Sock->bIsOccupied && Sock->ConnectedComponent.IsValid() && Sock->ConnectedComponent->GetOwner())
		{
			Degree++;
		}
	}
	return Degree;
}

bool UPointSnapFunctionLibrary::GetMyAssemblyPosition(AActor* PartActor, FSnapPartPositionInfo& OutPosition)
{
	if (!PartActor)
	{
		OutPosition = FSnapPartPositionInfo();
		return false;
	}

	USnapControllerComponent* Ctrl = PartActor->FindComponentByClass<USnapControllerComponent>();
	if (Ctrl)
	{
		return Ctrl->GetMyAssemblyPosition(OutPosition);
	}

	int32 Degree = GetConnectionDegree(PartActor);
	if (Degree == 0)
	{
		OutPosition = FSnapPartPositionInfo();
		return false;
	}

	TArray<AActor*> AllParts = GetAllConnectedAssemblyParts(PartActor);
	for (AActor* Part : AllParts)
	{
		if (Part)
		{
			if (USnapControllerComponent* AnyCtrl = Part->FindComponentByClass<USnapControllerComponent>())
			{
				const FSnapAssemblyTree Tree = AnyCtrl->BuildAssemblyTree();
				return FSnapAssemblyGraph::FillPartPositionFromTree(Tree, PartActor, OutPosition);
			}
		}
	}

	OutPosition = FSnapPartPositionInfo();
	return false;
}

AActor* UPointSnapFunctionLibrary::GetAssemblyRoot(AActor* AnyPartInAssembly)
{
	if (!AnyPartInAssembly)
	{
		return nullptr;
	}

	TArray<AActor*> AllParts = GetAllConnectedAssemblyParts(AnyPartInAssembly);
	for (AActor* Part : AllParts)
	{
		if (Part)
		{
			if (USnapControllerComponent* Ctrl = Part->FindComponentByClass<USnapControllerComponent>())
			{
				return Ctrl->ResolveLogicalAssemblyRoot();
			}
		}
	}

	return AnyPartInAssembly;
}

bool UPointSnapFunctionLibrary::GetAssemblyTree(AActor* AnyPartInAssembly, FSnapAssemblyTree& OutTree)
{
	if (!AnyPartInAssembly)
	{
		OutTree = FSnapAssemblyTree();
		return false;
	}

	AActor* RootActor = GetAssemblyRoot(AnyPartInAssembly);
	if (!RootActor)
	{
		OutTree = FSnapAssemblyTree();
		return false;
	}

	USnapControllerComponent* RootCtrl = RootActor->FindComponentByClass<USnapControllerComponent>();
	if (!RootCtrl)
	{
		TArray<AActor*> AllParts = GetAllConnectedAssemblyParts(AnyPartInAssembly);
		for (AActor* Part : AllParts)
		{
			if (Part)
			{
				RootCtrl = Part->FindComponentByClass<USnapControllerComponent>();
				if (RootCtrl)
				{
					break;
				}
			}
		}
	}

	if (RootCtrl)
	{
		OutTree = RootCtrl->BuildAssemblyTree();
		return true;
	}

	OutTree = FSnapAssemblyTree();
	return false;
}

bool UPointSnapFunctionLibrary::FindPathBetween(AActor* StartActor, AActor* TargetActor, TArray<AActor*>& OutPath)
{
	return FSnapAssemblyGraph::FindPathBetween(StartActor, TargetActor, OutPath);
}

bool UPointSnapFunctionLibrary::GetLinearChainFromBranch(const FSnapAssemblyTree& Tree, int32 BranchIndex, TArray<AActor*>& OutActors)
{
	OutActors.Reset();

	if (!Tree.Branches.IsValidIndex(BranchIndex))
	{
		return false;
	}

	const FSnapAssemblyBranch& Branch = Tree.Branches[BranchIndex];
	for (int32 NodeIdx : Branch.SequentialNodeIndices)
	{
		if (Tree.Nodes.IsValidIndex(NodeIdx))
		{
			if (AActor* Part = Tree.Nodes[NodeIdx].PartActor.Get(); IsValid(Part))
			{
				OutActors.Add(Part);
			}
		}
	}

	return OutActors.Num() > 0;
}

int32 UPointSnapFunctionLibrary::PropagateAssemblySignal(AActor* StartActor, FName SignalName, float SignalStrength, UObject* Payload)
{
	if (!IsValid(StartActor))
	{
		return 0;
	}

	// Thread-local re-entrancy / recursion guard prevents infinite loops in cyclic topologies
	static thread_local int32 SignalRecursionDepth = 0;
	constexpr int32 MaxSignalRecursionDepth = 16;

	if (SignalRecursionDepth >= MaxSignalRecursionDepth)
	{
		UE_LOG(LogPointSnap, Warning, TEXT("PropagateAssemblySignal: Max recursion depth (%d) reached for signal '%s'. Aborting recursion."),
			MaxSignalRecursionDepth, *SignalName.ToString());
		return 0;
	}

	TGuardValue<int32> RecursionGuard(SignalRecursionDepth, SignalRecursionDepth + 1);

	TArray<AActor*> AllParts = GetAllConnectedAssemblyParts(StartActor);
	TArray<TWeakObjectPtr<AActor>> WeakParts;
	WeakParts.Reserve(AllParts.Num());
	for (AActor* Part : AllParts)
	{
		if (IsValid(Part))
		{
			WeakParts.Add(Part);
		}
	}

	int32 ReachedCount = 0;

	for (const TWeakObjectPtr<AActor>& WeakPart : WeakParts)
	{
		AActor* Part = WeakPart.Get();
		if (IsValid(Part) && Part->GetClass()->ImplementsInterface(USnapAssemblyPartInterface::StaticClass()))
		{
			ISnapAssemblyPartInterface::Execute_OnReceiveAssemblySignal(Part, SignalName, SignalStrength, Payload);
			ReachedCount++;
		}
	}

	return ReachedCount;
}

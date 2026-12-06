// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapAssemblyGraph.h"
#include "SnapSocketComponent.h"
#include "Algo/Reverse.h"
#include "GameFramework/Actor.h"

namespace
{
	void RecordLoopClosingEdge(FSnapAssemblyTree& Tree, AActor* FromActor, FName FromSocketName, AActor* ToActor, FName ToSocketName)
	{
		FSnapTreeConnection Conn;
		Conn.FromActor = FromActor;
		Conn.FromSocketName = FromSocketName;
		Conn.ToActor = ToActor;
		Conn.ToSocketName = ToSocketName;

		for (const FSnapTreeConnection& Existing : Tree.LoopClosingConnections)
		{
			if ((Existing.FromActor == Conn.FromActor && Existing.ToActor == Conn.ToActor && Existing.FromSocketName == Conn.FromSocketName) ||
				(Existing.FromActor == Conn.ToActor && Existing.ToActor == Conn.FromActor && Existing.FromSocketName == Conn.ToSocketName))
			{
				return;
			}
		}

		Tree.LoopClosingConnections.Add(Conn);
	}
}

TArray<AActor*> FSnapAssemblyGraph::CollectConnectedParts(AActor* StartActor)
{
	TArray<AActor*> Result;
	if (!IsValid(StartActor))
	{
		return Result;
	}

	TArray<AActor*> Frontier;
	Frontier.Add(StartActor);
	Result.Add(StartActor);

	while (Frontier.Num() > 0)
	{
		AActor* Current = Frontier.Pop();
		if (!IsValid(Current))
		{
			continue;
		}

		TArray<USnapSocketComponent*> Sockets;
		Current->GetComponents(Sockets);
		for (USnapSocketComponent* Socket : Sockets)
		{
			if (Socket && Socket->bIsOccupied && Socket->ConnectedComponent.IsValid())
			{
				if (AActor* Neighbor = Socket->ConnectedComponent->GetOwner())
				{
					if (!Result.Contains(Neighbor))
					{
						Result.Add(Neighbor);
						Frontier.Add(Neighbor);
					}
				}
			}
		}
	}

	return Result;
}

AActor* FSnapAssemblyGraph::ResolveLogicalRoot(AActor* AnyPartInAssembly)
{
	const TArray<AActor*> AllParts = CollectConnectedParts(AnyPartInAssembly);
	if (AllParts.Num() == 0)
	{
		return AnyPartInAssembly;
	}
	if (AllParts.Num() == 1)
	{
		return AllParts[0];
	}

	struct FPartCandidate
	{
		AActor* Actor = nullptr;
		bool bAlwaysBase = false;
		bool bTracking = false;
		int32 SocketCount = 0;
		int32 ActiveDegree = 0;
		FString Name;
	};

	TArray<FPartCandidate> Candidates;
	Candidates.Reserve(AllParts.Num());

	for (AActor* Part : AllParts)
	{
		if (!IsValid(Part))
		{
			continue;
		}

		FPartCandidate Cand;
		Cand.Actor = Part;
		Cand.Name = Part->GetName();

		if (const USnapControllerComponent* Ctrl = Part->FindComponentByClass<USnapControllerComponent>())
		{
			Cand.bAlwaysBase = Ctrl->IsEffectivelyBase();
			Cand.bTracking = Ctrl->bEnableAssemblyTracking;
		}

		TArray<USnapSocketComponent*> Sockets;
		Part->GetComponents(Sockets);
		Cand.SocketCount = Sockets.Num();

		for (const USnapSocketComponent* Sock : Sockets)
		{
			if (Sock && Sock->bIsOccupied && Sock->ConnectedComponent.IsValid() && Sock->ConnectedComponent->GetOwner())
			{
				Cand.ActiveDegree++;
			}
		}

		Candidates.Add(Cand);
	}

	if (Candidates.Num() == 0)
	{
		return AnyPartInAssembly;
	}

	// Priority hierarchy:
	// 1. AlwaysBase (true > false)
	// 2. bTracking (true > false)
	// 3. SocketCount (higher > lower)
	// 4. Extremity (ActiveDegree == 1 beats ActiveDegree > 1)
	// 5. Lexical Name tie-breaker
	Candidates.Sort([](const FPartCandidate& A, const FPartCandidate& B)
	{
		if (A.bAlwaysBase != B.bAlwaysBase)
		{
			return A.bAlwaysBase;
		}
		if (A.bTracking != B.bTracking)
		{
			return A.bTracking;
		}
		if (A.SocketCount != B.SocketCount)
		{
			return A.SocketCount > B.SocketCount;
		}
		const bool bAIsExtremity = (A.ActiveDegree == 1);
		const bool bBIsExtremity = (B.ActiveDegree == 1);
		if (bAIsExtremity != bBIsExtremity)
		{
			return bAIsExtremity;
		}
		return A.Name < B.Name;
	});

	return Candidates[0].Actor;
}

FSnapAssemblyTree FSnapAssemblyGraph::BuildAssemblyTree(AActor* AnyPartInAssembly)
{
	FSnapAssemblyTree Tree;
	AActor* RootActor = ResolveLogicalRoot(AnyPartInAssembly);
	if (!IsValid(RootActor))
	{
		return Tree;
	}

	Tree.RootActor = RootActor;
	Tree.TreeRevision = 1;

	FSnapTreeNode RootNode;
	RootNode.PartActor = RootActor;
	RootNode.NodeIndex = 0;
	RootNode.ParentNodeIndex = INDEX_NONE;
	RootNode.Depth = 0;
	RootNode.BranchIndex = INDEX_NONE;
	RootNode.StepInBranch = 0;
	RootNode.bIsLeaf = false;
	Tree.Nodes.Add(RootNode);

	TArray<USnapSocketComponent*> RootSockets;
	RootActor->GetComponents(RootSockets);
	RootSockets.Sort([](const USnapSocketComponent& A, const USnapSocketComponent& B)
	{
		return A.GetFName().LexicalLess(B.GetFName());
	});

	TSet<AActor*> VisitedActors;
	VisitedActors.Add(RootActor);

	struct FQueueItem
	{
		AActor* Actor = nullptr;
		int32 CurrentNodeIndex = INDEX_NONE;
		int32 BranchIndex = INDEX_NONE;
		int32 StepInBranch = 0;
	};
	TArray<FQueueItem> Queue;

	for (USnapSocketComponent* RootSock : RootSockets)
	{
		if (!RootSock || !RootSock->bIsOccupied || !RootSock->ConnectedComponent.IsValid() || !RootSock->ConnectedComponent->GetOwner())
		{
			continue;
		}

		AActor* FirstChildActor = RootSock->ConnectedComponent->GetOwner();
		const int32 BranchIdx = Tree.Branches.Num();

		FSnapAssemblyBranch Branch;
		Branch.BranchIndex = BranchIdx;
		Branch.OriginSocketName = RootSock->GetFName();
		Tree.Branches.Add(Branch);

		if (VisitedActors.Contains(FirstChildActor))
		{
			RecordLoopClosingEdge(Tree, RootActor, RootSock->GetFName(), FirstChildActor, RootSock->ConnectedComponent->GetFName());
			continue;
		}

		VisitedActors.Add(FirstChildActor);

		const int32 ChildNodeIdx = Tree.Nodes.Num();
		FSnapTreeNode ChildNode;
		ChildNode.PartActor = FirstChildActor;
		ChildNode.NodeIndex = ChildNodeIdx;
		ChildNode.ParentNodeIndex = 0;
		ChildNode.Depth = 1;
		ChildNode.BranchIndex = BranchIdx;
		ChildNode.StepInBranch = 0;
		Tree.Nodes.Add(ChildNode);

		Tree.Nodes[0].ChildNodeIndices.Add(ChildNodeIdx);
		Tree.Branches[BranchIdx].SequentialNodeIndices.Add(ChildNodeIdx);

		Queue.Add({ FirstChildActor, ChildNodeIdx, BranchIdx, 0 });
	}

	int32 QueueHead = 0;
	while (QueueHead < Queue.Num())
	{
		const FQueueItem Item = Queue[QueueHead++];
		if (!IsValid(Item.Actor))
		{
			continue;
		}

		TArray<USnapSocketComponent*> Sockets;
		Item.Actor->GetComponents(Sockets);
		Sockets.Sort([](const USnapSocketComponent& A, const USnapSocketComponent& B)
		{
			return A.GetFName().LexicalLess(B.GetFName());
		});

		const AActor* ParentActor = Tree.Nodes[Item.CurrentNodeIndex].ParentNodeIndex != INDEX_NONE
			? Tree.Nodes[Tree.Nodes[Item.CurrentNodeIndex].ParentNodeIndex].PartActor.Get()
			: nullptr;

		for (USnapSocketComponent* Sock : Sockets)
		{
			if (!Sock || !Sock->bIsOccupied || !Sock->ConnectedComponent.IsValid() || !Sock->ConnectedComponent->GetOwner())
			{
				continue;
			}

			AActor* Neighbor = Sock->ConnectedComponent->GetOwner();
			if (Neighbor == ParentActor)
			{
				continue;
			}

			if (VisitedActors.Contains(Neighbor))
			{
				RecordLoopClosingEdge(Tree, Item.Actor, Sock->GetFName(), Neighbor, Sock->ConnectedComponent->GetFName());
				continue;
			}

			VisitedActors.Add(Neighbor);

			const int32 NewNodeIdx = Tree.Nodes.Num();
			FSnapTreeNode NewNode;
			NewNode.PartActor = Neighbor;
			NewNode.NodeIndex = NewNodeIdx;
			NewNode.ParentNodeIndex = Item.CurrentNodeIndex;
			NewNode.Depth = Tree.Nodes[Item.CurrentNodeIndex].Depth + 1;
			NewNode.BranchIndex = Item.BranchIndex;
			NewNode.StepInBranch = Item.StepInBranch + 1;
			Tree.Nodes.Add(NewNode);

			Tree.Nodes[Item.CurrentNodeIndex].ChildNodeIndices.Add(NewNodeIdx);
			Tree.Branches[Item.BranchIndex].SequentialNodeIndices.Add(NewNodeIdx);

			Queue.Add({ Neighbor, NewNodeIdx, Item.BranchIndex, NewNode.StepInBranch });
		}
	}

	for (FSnapAssemblyBranch& Branch : Tree.Branches)
	{
		Branch.NodeCount = Branch.SequentialNodeIndices.Num();
		Branch.TipNodeIndex = Branch.SequentialNodeIndices.Num() > 0 ? Branch.SequentialNodeIndices.Last() : INDEX_NONE;
	}

	for (FSnapTreeNode& Node : Tree.Nodes)
	{
		if (Tree.Nodes.Num() == 1)
		{
			Node.bIsLeaf = true;
		}
		else
		{
			Node.bIsLeaf = (Node.ChildNodeIndices.Num() == 0 && Node.PartActor != Tree.RootActor);
		}
		Tree.MaxDepth = FMath::Max(Tree.MaxDepth, Node.Depth);
	}

	Tree.TotalNodeCount = Tree.Nodes.Num();
	Tree.BranchCount = Tree.Branches.Num();

	return Tree;
}

bool FSnapAssemblyGraph::FillPartPositionFromTree(const FSnapAssemblyTree& Tree, AActor* PartActor, FSnapPartPositionInfo& OutPosition)
{
	if (!IsValid(PartActor) || Tree.Nodes.Num() == 0)
	{
		OutPosition = FSnapPartPositionInfo();
		return false;
	}

	const int32 MyNodeIndex = Tree.Nodes.IndexOfByPredicate([PartActor](const FSnapTreeNode& Node)
	{
		return Node.PartActor.Get() == PartActor;
	});

	if (MyNodeIndex == INDEX_NONE)
	{
		OutPosition = FSnapPartPositionInfo();
		return false;
	}

	const FSnapTreeNode& MyNode = Tree.Nodes[MyNodeIndex];
	OutPosition.RootActor = Tree.RootActor;
	OutPosition.Depth = MyNode.Depth;
	OutPosition.bIsRoot = (MyNode.PartActor.Get() == Tree.RootActor.Get());
	OutPosition.bIsLeaf = MyNode.bIsLeaf;
	OutPosition.BranchIndex = MyNode.BranchIndex;
	OutPosition.StepInBranch = MyNode.StepInBranch;
	OutPosition.SequentialIndex = MyNode.Depth;

	if (MyNode.ParentNodeIndex != INDEX_NONE && Tree.Nodes.IsValidIndex(MyNode.ParentNodeIndex))
	{
		OutPosition.ParentPart = Tree.Nodes[MyNode.ParentNodeIndex].PartActor;
	}
	else
	{
		OutPosition.ParentPart = nullptr;
	}

	OutPosition.ChildParts.Reset();
	for (int32 ChildIdx : MyNode.ChildNodeIndices)
	{
		if (Tree.Nodes.IsValidIndex(ChildIdx))
		{
			OutPosition.ChildParts.Add(Tree.Nodes[ChildIdx].PartActor.Get());
		}
	}

	return true;
}

bool FSnapAssemblyGraph::GetPartPosition(AActor* PartActor, FSnapPartPositionInfo& OutPosition)
{
	if (!IsValid(PartActor))
	{
		OutPosition = FSnapPartPositionInfo();
		return false;
	}

	TArray<USnapSocketComponent*> Sockets;
	PartActor->GetComponents(Sockets);
	bool bHasOccupiedSocket = false;
	for (const USnapSocketComponent* Sock : Sockets)
	{
		if (Sock && Sock->bIsOccupied && Sock->ConnectedComponent.IsValid() && Sock->ConnectedComponent->GetOwner())
		{
			bHasOccupiedSocket = true;
			break;
		}
	}

	if (!bHasOccupiedSocket)
	{
		OutPosition = FSnapPartPositionInfo();
		return false;
	}

	const FSnapAssemblyTree Tree = BuildAssemblyTree(PartActor);
	return FillPartPositionFromTree(Tree, PartActor, OutPosition);
}

bool FSnapAssemblyGraph::FindPathBetween(AActor* StartActor, AActor* TargetActor, TArray<AActor*>& OutPath)
{
	OutPath.Reset();

	if (!IsValid(StartActor) || !IsValid(TargetActor))
	{
		return false;
	}

	if (StartActor == TargetActor)
	{
		OutPath.Add(StartActor);
		return true;
	}

	TMap<AActor*, AActor*> CameFrom;
	TSet<AActor*> Visited;
	TArray<AActor*> Queue;

	Visited.Add(StartActor);
	Queue.Add(StartActor);

	bool bFound = false;
	int32 Head = 0;

	while (Head < Queue.Num())
	{
		AActor* Current = Queue[Head++];
		if (!IsValid(Current))
		{
			continue;
		}

		if (Current == TargetActor)
		{
			bFound = true;
			break;
		}

		TArray<USnapSocketComponent*> Sockets;
		Current->GetComponents(Sockets);
		for (USnapSocketComponent* Sock : Sockets)
		{
			if (Sock && Sock->bIsOccupied && Sock->ConnectedComponent.IsValid() && Sock->ConnectedComponent->GetOwner())
			{
				AActor* Neighbor = Sock->ConnectedComponent->GetOwner();
				if (IsValid(Neighbor) && !Visited.Contains(Neighbor))
				{
					Visited.Add(Neighbor);
					CameFrom.Add(Neighbor, Current);
					Queue.Add(Neighbor);
				}
			}
		}
	}

	if (!bFound)
	{
		return false;
	}

	AActor* Step = TargetActor;
	int32 SafetyCounter = CameFrom.Num() + 2;
	while (Step && --SafetyCounter > 0)
	{
		OutPath.Add(Step);
		if (Step == StartActor)
		{
			break;
		}
		AActor** ParentPtr = CameFrom.Find(Step);
		Step = ParentPtr ? *ParentPtr : nullptr;
	}
	Algo::Reverse(OutPath);

	return OutPath.Num() > 0 && OutPath[0] == StartActor;
}

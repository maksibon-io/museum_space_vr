// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapPhysicsHelper.h"
#include "SnapControllerComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "PhysicsEngine/BodyInstance.h"

AActor* FSnapPhysicsHelper::GetNonPawnAttachmentRootActor(const USceneComponent* InComponent)
{
	if (!InComponent)
	{
		return nullptr;
	}

	AActor* CurrentActor = InComponent->GetOwner();
	const USceneComponent* CurrentComp = InComponent;
	while (CurrentComp && CurrentComp->GetAttachParent())
	{
		const USceneComponent* ParentComp = CurrentComp->GetAttachParent();
		AActor* ParentActor = ParentComp->GetOwner();
		if (!ParentActor || ParentActor->IsA<APawn>() || ParentActor->IsA<AController>())
		{
			break;
		}
		CurrentActor = ParentActor;
		CurrentComp = ParentComp;
	}
	return CurrentActor;
}

AActor* FSnapPhysicsHelper::GetNonPawnAttachmentRootActor(AActor* InActor)
{
	AActor* Current = InActor;
	while (Current)
	{
		AActor* Parent = Current->GetAttachParentActor();
		if (!Parent || Parent->IsA<APawn>() || Parent->IsA<AController>())
		{
			break;
		}
		Current = Parent;
	}
	return Current;
}

bool FSnapPhysicsHelper::PromotePrimitiveToRoot(AActor* OwnerActor)
{
	if (!IsValid(OwnerActor))
	{
		return false;
	}

	USceneComponent* CurrentRoot = OwnerActor->GetRootComponent();
	if (!CurrentRoot || CurrentRoot->IsA<UPrimitiveComponent>())
	{
		return false;
	}

	UPrimitiveComponent* MainPrim = OwnerActor->FindComponentByClass<UPrimitiveComponent>();
	if (!MainPrim)
	{
		return false;
	}

	const FTransform PrimWorldTransform = MainPrim->GetComponentTransform();
	const bool bWasSimulating = MainPrim->IsSimulatingPhysics();
	if (bWasSimulating)
	{
		MainPrim->SetSimulatePhysics(false);
	}

	TArray<USceneComponent*> RootChildren = CurrentRoot->GetAttachChildren();
	MainPrim->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	OwnerActor->SetRootComponent(MainPrim);
	MainPrim->SetWorldTransform(PrimWorldTransform);

	for (USceneComponent* Child : RootChildren)
	{
		if (IsValid(Child) && Child != MainPrim && Child != CurrentRoot)
		{
			Child->AttachToComponent(MainPrim, FAttachmentTransformRules::KeepWorldTransform);
		}
	}

	if (bWasSimulating)
	{
		MainPrim->SetSimulatePhysics(true);
	}

	return true;
}

void FSnapPhysicsHelper::RestoreAssemblyCompoundPhysicsCollision(AActor* RootActor)
{
	if (!IsValid(RootActor))
	{
		return;
	}

	UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(RootActor->GetRootComponent());
	if (!RootPrim)
	{
		RootPrim = RootActor->FindComponentByClass<UPrimitiveComponent>();
	}
	if (IsValid(RootPrim))
	{
		RootPrim->ClearMoveIgnoreActors();
	}

	const bool bRootSimulating = IsValid(RootPrim) && RootPrim->IsSimulatingPhysics();

	// Also re-weld any non-root QueryAndPhysics primitives owned directly by RootActor
	if (bRootSimulating)
	{
		TArray<UPrimitiveComponent*> RootOwnPrimitives;
		RootActor->GetComponents(RootOwnPrimitives);
		for (UPrimitiveComponent* Prim : RootOwnPrimitives)
		{
			if (!IsValid(Prim) || Prim == RootPrim)
			{
				continue;
			}
			if (Prim->GetCollisionEnabled() == ECollisionEnabled::QueryOnly)
			{
				Prim->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			}
			Prim->SetSimulatePhysics(false);
			if (Prim->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics)
			{
				if (FBodyInstance* BI = Prim->GetBodyInstance(NAME_None, false))
				{
					BI->bAutoWeld = true;
				}
				UPrimitiveComponent* WeldTarget = nullptr;
				for (USceneComponent* ParentComp = Prim->GetAttachParent(); ParentComp; ParentComp = ParentComp->GetAttachParent())
				{
					if (UPrimitiveComponent* ParentPrim = Cast<UPrimitiveComponent>(ParentComp))
					{
						WeldTarget = ParentPrim;
						break;
					}
				}
				if (IsValid(WeldTarget) && !Prim->IsWelded())
				{
					Prim->WeldTo(WeldTarget);
				}
			}
		}
	}

	// Collect all attached actors in top-down BFS order so parent components are welded before their children
	TArray<AActor*> OrderedAttachedActors;
	TArray<AActor*> Queue;
	Queue.Add(RootActor);

	for (int32 QueueIdx = 0; QueueIdx < Queue.Num(); ++QueueIdx)
	{
		AActor* CurrentParent = Queue[QueueIdx];
		if (!IsValid(CurrentParent))
		{
			continue;
		}

		TArray<AActor*> DirectChildren;
		CurrentParent->GetAttachedActors(DirectChildren, true, false);
		for (AActor* Child : DirectChildren)
		{
			if (IsValid(Child) && Child != RootActor && !OrderedAttachedActors.Contains(Child))
			{
				OrderedAttachedActors.Add(Child);
				Queue.Add(Child);
			}
		}
	}

	for (AActor* ChildActor : OrderedAttachedActors)
	{
		if (!IsValid(ChildActor))
		{
			continue;
		}

		if (IsValid(RootPrim))
		{
			RootPrim->IgnoreActorWhenMoving(ChildActor, true);
		}

		TArray<UPrimitiveComponent*> Primitives;
		ChildActor->GetComponents(Primitives);
		for (UPrimitiveComponent* Prim : Primitives)
		{
			if (IsValid(Prim))
			{
				Prim->ClearMoveIgnoreActors();
				Prim->IgnoreActorWhenMoving(RootActor, true);

				for (AActor* OtherChild : OrderedAttachedActors)
				{
					if (IsValid(OtherChild) && OtherChild != ChildActor)
					{
						Prim->IgnoreActorWhenMoving(OtherChild, true);
					}
				}

				if (Prim->GetCollisionEnabled() == ECollisionEnabled::QueryOnly)
				{
					Prim->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				}

				Prim->SetSimulatePhysics(false);

				if (bRootSimulating && Prim->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics)
				{
					if (FBodyInstance* BI = Prim->GetBodyInstance(NAME_None, false))
					{
						BI->bAutoWeld = true;
					}

					UPrimitiveComponent* WeldTarget = nullptr;
					for (USceneComponent* ParentComp = Prim->GetAttachParent(); ParentComp; ParentComp = ParentComp->GetAttachParent())
					{
						if (UPrimitiveComponent* ParentPrim = Cast<UPrimitiveComponent>(ParentComp))
						{
							WeldTarget = ParentPrim;
							break;
						}
					}

					if (IsValid(WeldTarget) && !Prim->IsWelded())
					{
						Prim->WeldTo(WeldTarget);
					}
				}
				else
				{
					if (FBodyInstance* BI = Prim->GetBodyInstance(NAME_None, false))
					{
						BI->bAutoWeld = false;
					}
					if (Prim->IsWelded())
					{
						Prim->UnWeldFromParent();
					}
				}
			}
		}
	}
}

void FSnapPhysicsHelper::SetActorPhysicsCollisionState(AActor* InActor, bool bEnablePhysicsSimulationAndCollision)
{
	if (!IsValid(InActor))
	{
		return;
	}

	USnapControllerComponent::CacheActorInitialPhysicsState(InActor);

	TArray<UPrimitiveComponent*> PrimitiveComponents;
	InActor->GetComponents(PrimitiveComponents);

	if (!bEnablePhysicsSimulationAndCollision)
	{
		for (UPrimitiveComponent* Prim : PrimitiveComponents)
		{
			if (!IsValid(Prim))
			{
				continue;
			}
			if (FBodyInstance* BI = Prim->GetBodyInstance(NAME_None, false))
			{
				BI->bAutoWeld = false;
			}
			if (Prim->IsWelded())
			{
				Prim->UnWeldFromParent();
			}
			Prim->ClearMoveIgnoreActors();
			if (Prim->IsSimulatingPhysics())
			{
				Prim->SetSimulatePhysics(false);
			}
			const ECollisionEnabled::Type CurCollision = Prim->GetCollisionEnabled();
			if (CurCollision == ECollisionEnabled::QueryAndPhysics || CurCollision == ECollisionEnabled::PhysicsOnly)
			{
				Prim->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			}
		}
	}
	else
	{
		if (const USnapControllerComponent* Ctrl = InActor->FindComponentByClass<USnapControllerComponent>())
		{
			if (Ctrl->IsEffectivelyBase())
			{
				return;
			}
		}

		for (UPrimitiveComponent* Prim : PrimitiveComponents)
		{
			if (IsValid(Prim))
			{
				if (Prim->GetCollisionEnabled() == ECollisionEnabled::QueryOnly)
				{
					Prim->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				}
			}
		}

		UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(InActor->GetRootComponent());
		if (!RootPrim)
		{
			RootPrim = InActor->FindComponentByClass<UPrimitiveComponent>();
		}
		if (IsValid(RootPrim))
		{
			const bool bIsAttachedChild = (InActor->GetAttachParentActor() != nullptr);
			const bool bShouldSimulate = !bIsAttachedChild && USnapControllerComponent::GetActorInitialSimulatePhysics(InActor);
			RootPrim->SetSimulatePhysics(bShouldSimulate);
		}
	}
}

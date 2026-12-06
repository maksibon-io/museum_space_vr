// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapControllerComponent.h"
#include "PointSnapWorldSubsystem.h"
#include "SnapAssemblyGraph.h"
#include "SnapDynamicMeshComponent.h"
#include "SnapGhostPreviewManager.h"
#include "SnapGrabBridge.h"
#include "SnapPhysicsHelper.h"
#include "SnapGrabbableInterface.h"
#include "PointSnapSettings.h"
#include "SnapInteractionMatrix.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"

#if WITH_EDITOR
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#endif

USnapControllerComponent::USnapControllerComponent()
	: GrabBridge(MakePimpl<FSnapGrabBridge>())
	, GhostManager(MakePimpl<FSnapGhostPreviewManager>())
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bAutoActivate = true;

	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> GhostMatFinder(TEXT("/PointSnap/M_SnapGhost"));
	if (GhostMatFinder.Succeeded())
	{
		GhostMaterial = GhostMatFinder.Get();
		if (GhostManager)
		{
			GhostManager->SetBaseGhostMaterial(GhostMaterial);
		}
	}
}

USnapControllerComponent::~USnapControllerComponent() = default;

AStaticMeshActor* USnapControllerComponent::GetGhostActor() const
{
	return GhostManager ? GhostManager->GetPrimaryGhostActor() : nullptr;
}

bool USnapControllerComponent::IsEffectivelyBase() const
{
	if (bIsAssemblyBase)
	{
		return true;
	}

	if (const AActor* MyOwner = GetOwner())
	{
		if (const USceneComponent* RootComp = MyOwner->GetRootComponent())
		{
			return RootComp->Mobility != EComponentMobility::Movable;
		}
	}

	return false;
}

float USnapControllerComponent::GetEffectiveSnapDuration() const
{
	if (bOverride_SnapDuration)
	{
		return SnapDuration;
	}
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->DefaultSnapDuration;
	}
	return SnapDuration;
}

bool USnapControllerComponent::GetEffectiveShowGhostPreview() const
{
	if (bOverride_ShowGhostPreview)
	{
		return bShowGhostPreview;
	}
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->bDefaultShowGhostPreview;
	}
	return bShowGhostPreview;
}

bool USnapControllerComponent::GetEffectiveGrabAttachedPartPicksUpAssembly() const
{
	if (bOverride_GrabAttachedPartPicksUpAssembly)
	{
		return bGrabAttachedPartPicksUpAssembly;
	}
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->bDefaultGrabAttachedPartPicksUpAssembly;
	}
	return bGrabAttachedPartPicksUpAssembly;
}

bool USnapControllerComponent::GetEffectiveEnableTensionDisassembly() const
{
	if (bOverride_EnableTensionDisassembly)
	{
		return bEnableTensionDisassembly;
	}
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->bDefaultEnableTensionDisassembly;
	}
	return bEnableTensionDisassembly;
}

bool USnapControllerComponent::GetEffectivePreserveInitialPhysicsState() const
{
	if (bOverride_PreserveInitialPhysicsState)
	{
		return bPreserveInitialPhysicsState;
	}
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->bDefaultPreserveInitialPhysicsState;
	}
	return bPreserveInitialPhysicsState;
}

float USnapControllerComponent::GetEffectiveDetachTensionDistance() const
{
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->DefaultDetachTensionDistance;
	}
	return 18.0f;
}

bool USnapControllerComponent::GetEffectiveShowAllAvailableGhosts() const
{
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->bShowAllAvailableGhosts;
	}
	return true;
}

int32 USnapControllerComponent::GetEffectiveMaxVisibleGhosts() const
{
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->MaxVisibleGhosts;
	}
	return 8;
}

float USnapControllerComponent::GetEffectiveGhostPreviewMaxDistance() const
{
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->GhostPreviewMaxDistance;
	}
	return 250.0f;
}

void USnapControllerComponent::CacheInitialPhysicsState()
{
	if (bHasCachedInitialPhysicsState)
	{
		return;
	}

	AActor* MyOwner = GetOwner();
	if (!IsValid(MyOwner))
	{
		return;
	}

	UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(MyOwner->GetRootComponent());
	if (!RootPrim)
	{
		RootPrim = MyOwner->FindComponentByClass<UPrimitiveComponent>();
	}

	if (IsValid(RootPrim))
	{
		bInitialSimulatePhysics = RootPrim->IsSimulatingPhysics();
		bHasCachedInitialPhysicsState = true;
	}
}

void USnapControllerComponent::CacheActorInitialPhysicsState(AActor* InActor)
{
	if (!IsValid(InActor))
	{
		return;
	}

	if (USnapControllerComponent* Ctrl = InActor->FindComponentByClass<USnapControllerComponent>())
	{
		Ctrl->CacheInitialPhysicsState();
	}
}

bool USnapControllerComponent::GetActorInitialSimulatePhysics(const AActor* InActor)
{
	if (!IsValid(InActor))
	{
		return false;
	}

	if (const USnapControllerComponent* Ctrl = InActor->FindComponentByClass<USnapControllerComponent>())
	{
		if (Ctrl->IsEffectivelyBase())
		{
			return false;
		}

		if (!Ctrl->GetEffectivePreserveInitialPhysicsState())
		{
			return true;
		}

		if (Ctrl->bHasCachedInitialPhysicsState)
		{
			return Ctrl->bInitialSimulatePhysics;
		}
	}

	const UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(InActor->GetRootComponent());
	if (!RootPrim)
	{
		RootPrim = InActor->FindComponentByClass<UPrimitiveComponent>();
	}

	if (IsValid(RootPrim))
	{
		return RootPrim->IsSimulatingPhysics();
	}

	return false;
}

void USnapControllerComponent::RestoreAssemblyCompoundPhysicsCollision(AActor* RootActor)
{
	FSnapPhysicsHelper::RestoreAssemblyCompoundPhysicsCollision(RootActor);
}

void USnapControllerComponent::SetActorPhysicsCollisionState(AActor* InActor, bool bEnablePhysicsSimulationAndCollision)
{
	FSnapPhysicsHelper::SetActorPhysicsCollisionState(InActor, bEnablePhysicsSimulationAndCollision);
}

void USnapControllerComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner())
	{
		FSnapPhysicsHelper::PromotePrimitiveToRoot(GetOwner());
		PreSnapWorldScale = GetOwner()->GetActorScale3D();
		bHasPreSnapWorldScale = true;
		CacheInitialPhysicsState();
	}

	RefreshGrabComponents();
	SetupGhostPreview();

	// Smart Tick: stationary bases or actors without any grab provider do not need per-frame polling
	if (IsEffectivelyBase() || !HasGrabProvider())
	{
		SetComponentTickEnabled(false);
	}
}

void USnapControllerComponent::RefreshGrabComponents()
{
	if (GrabBridge)
	{
		GrabBridge->Refresh(GetOwner(), this);
	}
}

void USnapControllerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Ensure held assembly parts are safely released and physics restored if actor is destroyed while held
	if (bIsSnapped || HasOccupiedSockets())
	{
		DetachFromSocket(nullptr);
	}
	else if (bIsHoldingWholeAssemblyByThisPart)
	{
		ReleaseAssemblyPickedUpByThisPart();
	}

	HideAllGhosts();

	if (GhostManager)
	{
		GhostManager->Cleanup();
	}

	// Reset cached socket pointers
	CandidateHeldSocket = nullptr;
	CandidateTargetSocket = nullptr;
	LastTargetSocket.Reset();

	Super::EndPlay(EndPlayReason);
}

AStaticMeshActor* USnapControllerComponent::GetOrCreateGhostActor(int32 Index)
{
	return GhostManager ? GhostManager->GetOrCreateGhostActor(GetWorld(), GetOwner(), Index) : nullptr;
}

void USnapControllerComponent::HideAllGhosts()
{
	if (GhostManager)
	{
		GhostManager->HideAll();
	}
}

void USnapControllerComponent::SetupGhostPreview()
{
	if (!GetEffectiveShowGhostPreview() || !GhostManager)
	{
		return;
	}
	GhostManager->Prewarm(GetWorld(), GetOwner(), this);
}

void USnapControllerComponent::SetGhostActorTransform(AStaticMeshActor* InGhostActor, const FTransform& NewTransform, AActor* SourceActor)
{
	if (GhostManager)
	{
		GhostManager->SetGhostActorTransform(InGhostActor, NewTransform, SourceActor ? SourceActor : GetOwner());
	}
}

void USnapControllerComponent::UpdateGhostMeshAndMaterials(AStaticMeshActor* InGhostActor, UMaterialInterface* MaterialToUse, AActor* SourceActor)
{
	if (GhostManager)
	{
		GhostManager->UpdateGhostMeshAndMaterials(InGhostActor, MaterialToUse, SourceActor ? SourceActor : GetOwner());
	}
}

UMaterialInterface* USnapControllerComponent::GetGhostMaterialAvailable()
{
	return GhostManager ? GhostManager->GetMaterialAvailable(this) : nullptr;
}

UMaterialInterface* USnapControllerComponent::GetGhostMaterialReady()
{
	return GhostManager ? GhostManager->GetMaterialReady(this) : nullptr;
}

bool USnapControllerComponent::HasMotionPriorityOver(const USnapControllerComponent* OtherCtrl) const
{
	if (!OtherCtrl)
	{
		return true;
	}

	const bool bThisMoving = SmoothedMovementSpeed >= DefaultMotionPriorityVelocityThreshold;
	const bool bOtherMoving = OtherCtrl->SmoothedMovementSpeed >= DefaultMotionPriorityVelocityThreshold;

	if (bThisMoving && !bOtherMoving)
	{
		return true;
	}
	if (!bThisMoving && bOtherMoving)
	{
		return false;
	}
	if (bThisMoving && bOtherMoving)
	{
		const float SpeedDiff = SmoothedMovementSpeed - OtherCtrl->SmoothedMovementSpeed;
		if (FMath::Abs(SpeedDiff) > DefaultMotionPriorityHysteresis)
		{
			return SpeedDiff > 0.0f;
		}
		if (bHadMotionPriorityLastFrame != OtherCtrl->bHadMotionPriorityLastFrame)
		{
			return bHadMotionPriorityLastFrame;
		}
	}

	// Tie-break when both stationary (< threshold) or within hysteresis band:
	// Fallback to structural hierarchy: !IsBaseRelativeTo means I am the docking guest part that displays visual cues
	return !IsBaseRelativeTo(OtherCtrl->GetOwner());
}

void USnapControllerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bCurrentHeld = CheckOwnerIsHeld();
	if (bCurrentHeld != bWasHeld)
	{
		bWasHeld = bCurrentHeld;
		if (bCurrentHeld)
		{
			NotifyGrabbed();
		}
		else
		{
			NotifyDropped();
		}
	}

	if (bIsHeld)
	{
		if (GetOwner())
		{
			if (!bHasInitializedLocation)
			{
				LastActorLocation = GetOwner()->GetActorLocation();
				bHasInitializedLocation = true;
			}
			else if (DeltaTime > KINDA_SMALL_NUMBER)
			{
				const FVector CurrentLocation = GetOwner()->GetActorLocation();
				const float InstantSpeed = FVector::Dist(CurrentLocation, LastActorLocation) / DeltaTime;
				SmoothedMovementSpeed = FMath::FInterpTo(SmoothedMovementSpeed, InstantSpeed, DeltaTime, 12.0f);
				LastActorLocation = CurrentLocation;
			}
		}

		if (bIsTwoHandedTensionActive)
		{
			UpdateTwoHandedTension(DeltaTime);
		}
		else
		{
			UpdateCandidateTracking();
		}
	}
	else if (bIsInterpolating)
	{
		UpdateInterpolation(DeltaTime);
	}
	else if (IsEffectivelyBase() || !HasGrabProvider())
	{
		SetComponentTickEnabled(false);
	}
}

void USnapControllerComponent::NotifyGrabbed()
{
	bIsHeld = true;
	SetComponentTickEnabled(true);
	GrabTimestamp = FPlatformTime::Seconds();
	HoldingHandSource = DetectHoldingHand();
	LastTargetSocket = nullptr;

	if (GetOwner())
	{
		LastActorLocation = GetOwner()->GetActorLocation();
		bHasInitializedLocation = true;
		SmoothedMovementSpeed = 0.0f;
	}

	if (bIsInterpolating)
	{
		bIsInterpolating = false;
	}

	AActor* OwnerActor = GetOwner();
	SetActorPhysicsCollisionState(OwnerActor, false);

	const bool bHasConnected = HasOccupiedSockets();

	if (bIsSnapped || bHasConnected)
	{
		// Check if another part of this assembly is held in the other hand OR anchored as AlwaysBase (stationary stand/wall mount)
		if (IsAnotherAssemblyPartHeld() || HasAnchoredBasePartInAssembly())
		{
			// Enter tension mode so pulling away detaches from the held or anchored base without pulling a stationary base off the table/wall!
			if (GetEffectiveEnableTensionDisassembly())
			{
				bIsTwoHandedTensionActive = true;
				HideAllGhosts();

				// Symmetrically activate tension mode on all other held parts in the assembly
				const TArray<AActor*> ConnectedParts = GetAllConnectedAssemblyParts();
				for (AActor* Part : ConnectedParts)
				{
					if (Part && Part != OwnerActor)
					{
						if (USnapControllerComponent* OtherCtrl = Part->FindComponentByClass<USnapControllerComponent>())
						{
							if (OtherCtrl->bIsHeld)
							{
								OtherCtrl->bIsTwoHandedTensionActive = true;
								OtherCtrl->HideAllGhosts();
							}
						}
					}
				}
			}
			else
			{
				DetachFromSocket();
			}
		}
		else
		{
			// Single hand grab: pick up the ENTIRE assembly together
			bIsTwoHandedTensionActive = false;
			if (GetEffectiveGrabAttachedPartPicksUpAssembly())
			{
				PickUpAssemblyByThisPart();
			}
		}
	}
}

void USnapControllerComponent::UpdateTwoHandedTension(float DeltaTime)
{
	if (!bIsHeld || (!IsAnotherAssemblyPartHeld() && !HasAnchoredBasePartInAssembly()))
	{
		// Second hand released! Exit two-handed state.
		bIsTwoHandedTensionActive = false;
		OnSnapTensionChanged.Broadcast(0.0f);

		// If we are still held, ensure we take over and carry the assembly (seamless handoff)!
		if (bIsHeld && GetEffectiveGrabAttachedPartPicksUpAssembly() && !HasAnchoredBasePartInAssembly())
		{
			PickUpAssemblyByThisPart();
		}
		return;
	}

	// Measure maximum tension across our occupied sockets and find the specifically strained socket
	float MaxTensionDist = 0.0f;
	USnapSocketComponent* StrainedSocket = nullptr;
	TArray<USnapSocketComponent*> MySockets;

	if (AActor* OwnerActor = GetOwner())
	{
		OwnerActor->GetComponents(MySockets);
		for (USnapSocketComponent* Socket : MySockets)
		{
			if (Socket && Socket->bIsOccupied && Socket->ConnectedComponent.IsValid())
			{
				const float Dist = FVector::Dist(Socket->GetComponentLocation(), Socket->ConnectedComponent->GetComponentLocation());
				if (Dist > MaxTensionDist)
				{
					MaxTensionDist = Dist;
					StrainedSocket = Socket;
				}
			}
		}
	}

	float EffectiveTensionDistance = GetEffectiveDetachTensionDistance();
	if (StrainedSocket && StrainedSocket->ConnectedComponent.IsValid())
	{
		const USnapSocketComponent* TargetSock = StrainedSocket->ConnectedComponent.Get();
		if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
		{
			if (const FSnapPairInteractionRule* Rule = Settings->FindInteractionRule(StrainedSocket->GetEffectiveProfile(), TargetSock->GetEffectiveProfile()))
			{
				EffectiveTensionDistance = Rule->DetachTensionDistance;
			}
		}
	}

	const float TensionAlpha = FMath::Clamp(MaxTensionDist / FMath::Max(EffectiveTensionDistance, 1.0f), 0.0f, 1.0f);
	OnSnapTensionChanged.Broadcast(TensionAlpha);

	// If pulled beyond tension distance: SNAP DETACH only the specifically strained joint!
	if (MaxTensionDist >= EffectiveTensionDistance && StrainedSocket)
	{
		bIsTwoHandedTensionActive = false;
		OnSnapTensionChanged.Broadcast(0.0f);
		DetachFromSocket(StrainedSocket);
	}
}

void USnapControllerComponent::SyncConnectedSubAssemblyHierarchy()
{
	AActor* OwnerActor = GetOwner();
	if (!IsValid(OwnerActor))
	{
		return;
	}

	TSet<AActor*> Visited;
	TArray<AActor*> Queue;
	Visited.Add(OwnerActor);
	Queue.Add(OwnerActor);

	// If this actor is not held and is attached to a parent actor (e.g. BP_OilBase attached to BP_Engine),
	// do not traverse upward into the attach parent (prevents cyclic AttachTo warnings).
	if (!bIsHeld && IsValid(OwnerActor->GetAttachParentActor()))
	{
		Visited.Add(OwnerActor->GetAttachParentActor());
	}

	for (int32 QueueIdx = 0; QueueIdx < Queue.Num(); ++QueueIdx)
	{
		AActor* ParentPart = Queue[QueueIdx];
		if (!IsValid(ParentPart))
		{
			continue;
		}

		TArray<USnapSocketComponent*> ParentSockets;
		ParentPart->GetComponents(ParentSockets);

		for (USnapSocketComponent* ParentSocket : ParentSockets)
		{
			if (!IsValid(ParentSocket) || !ParentSocket->bIsOccupied || !ParentSocket->ConnectedComponent.IsValid())
			{
				continue;
			}

			USnapSocketComponent* ChildSocket = ParentSocket->ConnectedComponent.Get();
			AActor* ChildPart = ChildSocket ? ChildSocket->GetOwner() : nullptr;
			if (!IsValid(ChildPart) || Visited.Contains(ChildPart))
			{
				continue;
			}

			// Never reparent or move a stationary base (or controller-less mount / non-grabbable stand) actor as a child of another part!
			if (ParentPart != ChildPart && ShouldTreatPartAsAnchoredBase(ChildPart))
			{
				Visited.Add(ChildPart);
				continue;
			}

			Visited.Add(ChildPart);
			Queue.Add(ChildPart);

			// If ParentPart is currently attached to ChildPart (e.g. picking up whole assembly by a child part),
			// detach ParentPart from ChildPart first so attaching ChildPart to ParentPart never forms a cycle.
			if (ParentPart->GetAttachParentActor() == ChildPart)
			{
				ParentPart->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			}

			// Disable physics and switch attached child collision to QueryOnly so it never depenetrates against parent physics
			SetActorPhysicsCollisionState(ChildPart, false);

			const FTransform ExactChildTransform = ChildSocket->CalculateDockingActorTransformForActor(ParentSocket, ChildPart);
			ChildPart->SetActorTransform(ExactChildTransform, false, nullptr, ETeleportType::TeleportPhysics);
			if (ChildPart->GetAttachParentActor() != ParentPart)
			{
				ChildPart->AttachToActor(ParentPart, FAttachmentTransformRules::KeepWorldTransform);
			}
			if (USceneComponent* ChildRoot = ChildPart->GetRootComponent())
			{
				ChildRoot->SetWorldScale3D(ExactChildTransform.GetScale3D());
			}
		}
	}
}

void USnapControllerComponent::PickUpAssemblyByThisPart()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return;
	}

	bIsHoldingWholeAssemblyByThisPart = true;

	SetActorPhysicsCollisionState(OwnerActor, false);

	const TArray<AActor*> AllParts = GetAllConnectedAssemblyParts();
	for (AActor* OtherPart : AllParts)
	{
		if (OtherPart && OtherPart != OwnerActor)
		{
			SetActorPhysicsCollisionState(OtherPart, false);
		}
	}

	// Build parent-child attachment hierarchy from OwnerActor along occupied sockets and lock transforms
	SyncConnectedSubAssemblyHierarchy();
}

void USnapControllerComponent::ReleaseAssemblyPickedUpByThisPart()
{
	bIsHoldingWholeAssemblyByThisPart = false;

	// Ensure connected sub-assembly children stay non-simulating (QueryOnly) and attached to OwnerActor
	SyncConnectedSubAssemblyHierarchy();

	// Enable physics and QueryAndPhysics collision on the root part so the assembly falls onto the table normally
	SetActorPhysicsCollisionState(GetOwner(), true);

	// Restore QueryAndPhysics collision on all attached child parts so Chaos welds them into the compound rigid body
	RestoreAssemblyCompoundPhysicsCollision(GetOwner());
}

void USnapControllerComponent::NotifyDropped()
{
	bIsHeld = false;
	bIsTwoHandedTensionActive = false;
	OnSnapTensionChanged.Broadcast(0.0f);
	LastTargetSocket = nullptr;
	bHadMotionPriorityLastFrame = false;

	// Always hide ghost preview upon release
	HideAllGhosts();

	// Case 1: Releasing a hand while another assembly part is STILL held in the other hand!
	// Fix silent drop / two-handed handoff bug: Do NOT enable physics. Pass assembly ownership to remaining held part.
	if (IsAnotherAssemblyPartHeld())
	{
		if (bIsHoldingWholeAssemblyByThisPart)
		{
			bIsHoldingWholeAssemblyByThisPart = false;
		}

		// Ensure physics remains disabled on this part so it stays attached to the assembly
		SetActorPhysicsCollisionState(GetOwner(), false);

		// Notify the remaining held controller(s) to exit tension and resume holding the entire assembly
		const TArray<AActor*> ConnectedParts = GetAllConnectedAssemblyParts();
		for (AActor* Part : ConnectedParts)
		{
			if (Part && Part != GetOwner())
			{
				if (USnapControllerComponent* OtherCtrl = Part->FindComponentByClass<USnapControllerComponent>())
				{
					if (OtherCtrl->bIsHeld)
					{
						OtherCtrl->bIsTwoHandedTensionActive = false;
						OtherCtrl->OnSnapTensionChanged.Broadcast(0.0f);
						if (OtherCtrl->GetEffectiveGrabAttachedPartPicksUpAssembly())
						{
							OtherCtrl->PickUpAssemblyByThisPart();
						}
					}
				}
			}
		}

		bHasCandidate = false;
		bCanSnap = false;
		return;
	}

	// Case 1B: Releasing a part while still connected to an anchored AlwaysBase stand (pulled less than DetachTensionDistance):
	// Snap the part and its sub-assembly right back to its locked socket on the anchored base!
	if (AActor* AnchoredBase = GetAnchoredBasePartInAssembly())
	{
		SetActorPhysicsCollisionState(GetOwner(), false);
		if (USnapControllerComponent* BaseCtrl = AnchoredBase->FindComponentByClass<USnapControllerComponent>())
		{
			BaseCtrl->SyncConnectedSubAssemblyHierarchy();
		}
		else
		{
			// Fallback when the anchored base only has USnapSocketComponent without USnapControllerComponent
			TArray<USnapSocketComponent*> MySockets;
			if (GetOwner())
			{
				GetOwner()->GetComponents(MySockets);
				for (USnapSocketComponent* MySocket : MySockets)
				{
					if (MySocket && MySocket->bIsOccupied && MySocket->ConnectedComponent.IsValid())
					{
						USnapSocketComponent* TargetSocket = MySocket->ConnectedComponent.Get();
						if (TargetSocket->GetOwner() == AnchoredBase)
						{
							const FTransform LockedTransform = MySocket->CalculateDockingActorTransformForActor(TargetSocket, GetOwner());
							GetOwner()->SetActorTransform(LockedTransform, false, nullptr, ETeleportType::TeleportPhysics);
							GetOwner()->AttachToActor(AnchoredBase, FAttachmentTransformRules::KeepWorldTransform);
							if (USceneComponent* RootComp = GetOwner()->GetRootComponent())
							{
								RootComp->SetWorldScale3D(LockedTransform.GetScale3D());
							}
							break;
						}
					}
				}
			}
			SyncConnectedSubAssemblyHierarchy();
		}
		bHasCandidate = false;
		bCanSnap = false;
		return;
	}

	// Case 2: Smooth magnetic snap interpolation (priority if in snap range, docks whole assembly!)
	if (bHasCandidate && bCanSnap && IsValid(CandidateHeldSocket.Get()) && IsValid(CandidateTargetSocket.Get()))
	{
		bIsInterpolating = true;
		InterpElapsed = 0.0f;
		InterpStartTransform = IsValid(GetOwner()) ? GetOwner()->GetActorTransform() : FTransform::Identity;

		// Disable physics simulation and keep QueryOnly collision during interpolation so it never kicks TargetActor
		SetActorPhysicsCollisionState(GetOwner(), false);

		// Ensure all connected sub-assembly parts remain attached and aligned during interpolation
		SyncConnectedSubAssemblyHierarchy();

		bHasCandidate = false;
		bCanSnap = false;
		SnapProximityAlpha = 0.0f;
		OnSnapCandidateChanged.Broadcast(false, FTransform::Identity, nullptr, nullptr);
		OnSnapProximityChanged.Broadcast(0.0f, false, nullptr, nullptr);
		return;
	}

	// Case 3: Releasing an assembly that this part was holding into free world (no snap candidate)
	if (bIsHoldingWholeAssemblyByThisPart)
	{
		ReleaseAssemblyPickedUpByThisPart();
		bHasCandidate = false;
		bCanSnap = false;
		SnapProximityAlpha = 0.0f;
		OnSnapCandidateChanged.Broadcast(false, FTransform::Identity, nullptr, nullptr);
		OnSnapProximityChanged.Broadcast(0.0f, false, nullptr, nullptr);
		return;
	}

	// Case 4: Dropped freely outside snap range with no other part held
	CandidateHeldSocket = nullptr;
	CandidateTargetSocket = nullptr;
	SetActorPhysicsCollisionState(GetOwner(), true);
	RestoreAssemblyCompoundPhysicsCollision(GetOwner());
	bHasCandidate = false;
	bCanSnap = false;
}

void USnapControllerComponent::DetachFromSocket(USnapSocketComponent* SocketToDetach)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return;
	}

	AActor* OldParent = OwnerActor->GetAttachParentActor();

	// 1. Collect partner actors across the socket(s) being detached before unsnapping
	TArray<AActor*> DisconnectedPartnerActors;
	if (SocketToDetach)
	{
		if (SocketToDetach->bIsOccupied)
		{
			if (SocketToDetach->ConnectedComponent.IsValid() && SocketToDetach->ConnectedComponent->GetOwner())
			{
				DisconnectedPartnerActors.AddUnique(SocketToDetach->ConnectedComponent->GetOwner());
			}
			SocketToDetach->Unsnap();
		}
	}
	else
	{
		TArray<USnapSocketComponent*> MySockets;
		OwnerActor->GetComponents(MySockets);
		for (USnapSocketComponent* Socket : MySockets)
		{
			if (Socket && Socket->bIsOccupied)
			{
				if (Socket->ConnectedComponent.IsValid() && Socket->ConnectedComponent->GetOwner())
				{
					DisconnectedPartnerActors.AddUnique(Socket->ConnectedComponent->GetOwner());
				}
				Socket->Unsnap();
			}
		}
	}

	// 2. Determine which parts are STILL connected to OwnerActor after unsnapping
	const TArray<AActor*> RemainingConnectedParts = GetAllConnectedAssemblyParts();

	// 3. Handle parts that were separated from OwnerActor
	for (AActor* PartnerActor : DisconnectedPartnerActors)
	{
		if (!IsValid(PartnerActor) || RemainingConnectedParts.Contains(PartnerActor))
		{
			continue;
		}

		// Clear any prior MoveIgnore relationship between separated parts so they collide normally again
		TArray<UPrimitiveComponent*> PartnerPrims;
		PartnerActor->GetComponents(PartnerPrims);
		for (UPrimitiveComponent* PPrim : PartnerPrims)
		{
			if (IsValid(PPrim))
			{
				PPrim->IgnoreActorWhenMoving(OwnerActor, false);
			}
		}
		TArray<UPrimitiveComponent*> OwnerPrims;
		OwnerActor->GetComponents(OwnerPrims);
		for (UPrimitiveComponent* OPrim : OwnerPrims)
		{
			if (IsValid(OPrim))
			{
				OPrim->IgnoreActorWhenMoving(PartnerActor, false);
			}
		}

		// If PartnerActor was attached to OwnerActor (or to a part in OwnerActor's remaining assembly), detach it
		if (RemainingConnectedParts.Contains(PartnerActor->GetAttachParentActor()))
		{
			PartnerActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}

		USnapControllerComponent* PartnerCtrl = PartnerActor->FindComponentByClass<USnapControllerComponent>();
		const TArray<AActor*> PartnerSubAssembly = PartnerCtrl ? PartnerCtrl->GetAllConnectedAssemblyParts() : TArray<AActor*>{ PartnerActor };

		// Check if any part in the separated sub-assembly is currently held by the other hand
		USnapControllerComponent* HeldPartnerCtrl = nullptr;
		for (AActor* SubPart : PartnerSubAssembly)
		{
			if (IsValid(SubPart))
			{
				if (USnapControllerComponent* SubCtrl = SubPart->FindComponentByClass<USnapControllerComponent>())
				{
					if (SubCtrl->bIsHeld)
					{
						HeldPartnerCtrl = SubCtrl;
						break;
					}
				}
			}
		}

		if (HeldPartnerCtrl)
		{
			HeldPartnerCtrl->bIsTwoHandedTensionActive = false;
			if (HeldPartnerCtrl->GetEffectiveGrabAttachedPartPicksUpAssembly())
			{
				HeldPartnerCtrl->PickUpAssemblyByThisPart();
			}
		}
		else
		{
			// Separated sub-assembly is not held: resolve canonical root and rebuild its hierarchy
			AActor* CanonicalPartnerRoot = PartnerCtrl ? PartnerCtrl->ResolveLogicalAssemblyRoot() : PartnerActor;
			if (!IsValid(CanonicalPartnerRoot))
			{
				CanonicalPartnerRoot = PartnerActor;
			}
			if (USnapControllerComponent* RootCtrl = CanonicalPartnerRoot->FindComponentByClass<USnapControllerComponent>())
			{
				RootCtrl->SyncConnectedSubAssemblyHierarchy();
				const bool bIsAlwaysBase = RootCtrl->IsEffectivelyBase();
				if (!bIsAlwaysBase)
				{
					SetActorPhysicsCollisionState(CanonicalPartnerRoot, true);
				}
				RestoreAssemblyCompoundPhysicsCollision(CanonicalPartnerRoot);
			}
			else
			{
				SetActorPhysicsCollisionState(CanonicalPartnerRoot, true);
				RestoreAssemblyCompoundPhysicsCollision(CanonicalPartnerRoot);
			}
		}
	}

	// Synchronize local bIsSnapped based on remaining occupied sockets
	bIsSnapped = HasOccupiedSockets();
	bIsHoldingWholeAssemblyByThisPart = false;
	bIsTwoHandedTensionActive = false;
	CandidateHeldSocket = nullptr;
	CandidateTargetSocket = nullptr;
	LastTargetSocket = nullptr;

	// 4. Resolve OwnerActor's attachment and remaining sub-assembly
	const bool bStillConnectedToOldParent = OldParent && RemainingConnectedParts.Contains(OldParent);
	if (!bStillConnectedToOldParent)
	{
		USceneComponent* MCComponent = GrabBridge ? GrabBridge->GetGrabAttachComponent(OwnerActor) : nullptr;
		const FVector ScaleToRestore = bHasPreSnapWorldScale ? PreSnapWorldScale : OwnerActor->GetActorScale3D();

		if (MCComponent && bIsHeld)
		{
			OwnerActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			OwnerActor->GetRootComponent()->AttachToComponent(MCComponent, FAttachmentTransformRules::KeepWorldTransform);
			OwnerActor->GetRootComponent()->SetWorldScale3D(ScaleToRestore);
			SetActorPhysicsCollisionState(OwnerActor, false);
		}
		else
		{
			OwnerActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			if (OwnerActor->GetRootComponent())
			{
				OwnerActor->GetRootComponent()->SetWorldScale3D(ScaleToRestore);
			}
			if (!bIsHeld)
			{
				SetActorPhysicsCollisionState(OwnerActor, true);
			}
			else
			{
				SetActorPhysicsCollisionState(OwnerActor, false);
			}
		}
	}

	// If OwnerActor still has attached sub-assembly parts (e.g. BP_Stab on BP_OilBase), keep them attached!
	if (RemainingConnectedParts.Num() > 1)
	{
		if (bIsHeld && GetEffectiveGrabAttachedPartPicksUpAssembly())
		{
			PickUpAssemblyByThisPart();
		}
		else
		{
			SyncConnectedSubAssemblyHierarchy();
			if (!bIsHeld)
			{
				AActor* MyRoot = OwnerActor->GetRootComponent() ? OwnerActor->GetRootComponent()->GetAttachmentRootActor() : OwnerActor;
				RestoreAssemblyCompoundPhysicsCollision(MyRoot ? MyRoot : OwnerActor);
			}
		}
	}

	OnSnapDetached.Broadcast();

	// Notify BOTH sides of the split hierarchy so both controllers re-evaluate assembly state
	if (OldParent)
	{
		NotifyHierarchyAssemblyChanged(OldParent, OwnerActor, false);
	}
	for (AActor* PartnerActor : DisconnectedPartnerActors)
	{
		if (IsValid(PartnerActor))
		{
			NotifyHierarchyAssemblyChanged(PartnerActor, OwnerActor, false);
		}
	}
	NotifyHierarchyAssemblyChanged(OwnerActor, OwnerActor, false);

	if (bIsHeld && !bIsTwoHandedTensionActive)
	{
		UpdateCandidateTracking();
	}
}

bool USnapControllerComponent::HasOccupiedSockets() const
{
	if (!GetOwner())
	{
		return false;
	}

	TArray<USnapSocketComponent*> MySockets;
	GetOwner()->GetComponents(MySockets);
	for (USnapSocketComponent* Socket : MySockets)
	{
		if (Socket && Socket->bIsOccupied)
		{
			return true;
		}
	}
	return false;
}

TArray<AActor*> USnapControllerComponent::GetAllConnectedAssemblyParts() const
{
	return FSnapAssemblyGraph::CollectConnectedParts(GetOwner());
}

AActor* USnapControllerComponent::GetAssemblyRoot() const
{
	if (AActor* LogicalRoot = ResolveLogicalAssemblyRoot())
	{
		return LogicalRoot;
	}

	return FSnapPhysicsHelper::GetNonPawnAttachmentRootActor(GetOwner());
}

bool USnapControllerComponent::IsAnotherAssemblyPartHeld() const
{
	const TArray<AActor*> AllParts = GetAllConnectedAssemblyParts();
	for (AActor* Part : AllParts)
	{
		if (Part && Part != GetOwner())
		{
			if (USnapControllerComponent* Ctrl = Part->FindComponentByClass<USnapControllerComponent>())
			{
				if (Ctrl->bIsHeld)
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool USnapControllerComponent::ShouldTreatPartAsAnchoredBase(const AActor* Part) const
{
	if (!IsValid(Part))
	{
		return false;
	}

	const USnapControllerComponent* Ctrl = Part->FindComponentByClass<USnapControllerComponent>();
	if (!Ctrl || Ctrl->IsEffectivelyBase())
	{
		return true;
	}

	// In VR setups using GrabComponents or ISnapGrabbableInterface, a non-grabbable, non-simulating part
	// (e.g. a stand/table that has a SnapControllerComponent for assembly tracking but no grab provider and no physics)
	// must act as an anchored base so holding a snapped part cannot lift, reparent, or throw the stand.
	const bool bOwnerUsesGrabProviders = HasGrabProvider();
	if (bOwnerUsesGrabProviders &&
		!Ctrl->HasGrabProvider() &&
		!Ctrl->bIsHeld &&
		!GetActorInitialSimulatePhysics(Part))
	{
		return true;
	}

	return false;
}

AActor* USnapControllerComponent::GetAnchoredBasePartInAssembly() const
{
	const TArray<AActor*> AllParts = GetAllConnectedAssemblyParts();
	for (AActor* Part : AllParts)
	{
		if (IsValid(Part) && Part != GetOwner() && ShouldTreatPartAsAnchoredBase(Part))
		{
			return Part;
		}
	}
	return nullptr;
}

bool USnapControllerComponent::HasAnchoredBasePartInAssembly() const
{
	return GetAnchoredBasePartInAssembly() != nullptr;
}

FName USnapControllerComponent::DetectHoldingHand() const
{
	return GrabBridge ? GrabBridge->DetectHoldingHand(GetOwner()) : NAME_None;
}

bool USnapControllerComponent::HasAssemblyComponentInHierarchy() const
{
	const TArray<AActor*> AllParts = GetAllConnectedAssemblyParts();
	for (AActor* Part : AllParts)
	{
		if (Part)
		{
			if (USnapControllerComponent* Ctrl = Part->FindComponentByClass<USnapControllerComponent>())
			{
				if (Ctrl->bEnableAssemblyTracking)
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool USnapControllerComponent::IsBaseRelativeTo(const AActor* OtherActor) const
{
	if (!OtherActor || OtherActor == GetOwner())
	{
		return false;
	}

	const USnapControllerComponent* OtherCtrl = OtherActor->FindComponentByClass<USnapControllerComponent>();

	// 1. Explicit / static Base priority (bIsAssemblyBase or non-Movable root component)
	const bool bThisIsBase = IsEffectivelyBase();
	const bool bOtherIsBase = OtherCtrl && OtherCtrl->IsEffectivelyBase();
	if (bThisIsBase && !bOtherIsBase)
	{
		return true; // I am Base!
	}
	if (!bThisIsBase && bOtherIsBase)
	{
		return false; // Other is Base!
	}

	// 2. Held vs Stationary priority: A stationary world actor is Base relative to an actor held in hand
	if (OtherCtrl)
	{
		if (!bIsHeld && OtherCtrl->bIsHeld)
		{
			return true; // I am stationary in the world, other is held in hand -> I am Base!
		}
		if (bIsHeld && !OtherCtrl->bIsHeld)
		{
			return false; // I am held in hand, other is stationary in the world -> Other is Base!
		}
	}

	// 3. Assembly tracking presence: the object with bEnableAssemblyTracking is the Base (e.g. Rocket Body)!
	const bool bMyHasAssemblyComp = HasAssemblyComponentInHierarchy();
	const bool bOtherHasAssemblyComp = OtherCtrl && OtherCtrl->HasAssemblyComponentInHierarchy();

	if (bMyHasAssemblyComp && !bOtherHasAssemblyComp)
	{
		return true; // I am (or part of) the main Assembly! I yield as Base!
	}
	if (bOtherHasAssemblyComp && !bMyHasAssemblyComp)
	{
		return false; // Other object is the main Assembly! It is Base, I am docking part!
	}

	// 4. Compare connected assembly part count: the bigger structure is the Base!
	const int32 MyCount = GetAllConnectedAssemblyParts().Num();
	const int32 OtherCount = OtherCtrl ? OtherCtrl->GetAllConnectedAssemblyParts().Num() : 1;

	if (MyCount > OtherCount)
	{
		return true; // I have more assembled parts, I am Base!
	}
	if (OtherCount > MyCount)
	{
		return false; // Other has more assembled parts, it is Base!
	}

	// 5. Socket Role resolution: Receiver is Host/Base, Plug is Guest/Docking Part
	TArray<USnapSocketComponent*> MySockets;
	if (GetOwner())
	{
		GetOwner()->GetComponents(MySockets);
	}
	TArray<USnapSocketComponent*> OtherSockets;
	OtherActor->GetComponents(OtherSockets);

	int32 MyReceiverCount = 0;
	for (const USnapSocketComponent* S : MySockets)
	{
		if (IsValid(S) && S->GetEffectiveRole() == ESocketRole::Receiver)
		{
			++MyReceiverCount;
		}
	}
	int32 OtherReceiverCount = 0;
	for (const USnapSocketComponent* S : OtherSockets)
	{
		if (IsValid(S) && S->GetEffectiveRole() == ESocketRole::Receiver)
		{
			++OtherReceiverCount;
		}
	}
	if (MyReceiverCount > OtherReceiverCount)
	{
		return true; // More receiver sockets -> Host/Base!
	}
	if (OtherReceiverCount > MyReceiverCount)
	{
		return false; // Other has more receiver sockets -> Host/Base!
	}

	// 6. Structural Socket Count: An actor with more sockets is the Host/Base!
	// (e.g. Rocket Body has 6 sockets, Wing has 1 socket -> Rocket Body is definitively Base!)
	if (MySockets.Num() > OtherSockets.Num())
	{
		return true;
	}
	if (OtherSockets.Num() > MySockets.Num())
	{
		return false;
	}

	// 7. Two-handed VR resolution when identical parts are held in hands
	if (OtherCtrl && OtherCtrl->bIsHeld && bIsHeld)
	{
		const bool bMyLeft = HoldingHandSource.ToString().Contains(TEXT("Left"), ESearchCase::IgnoreCase);
		const bool bOtherLeft = OtherCtrl->HoldingHandSource.ToString().Contains(TEXT("Left"), ESearchCase::IgnoreCase);

		if (bMyLeft && !bOtherLeft)
		{
			return true;
		}
		if (bOtherLeft && !bMyLeft)
		{
			return false;
		}

		return GrabTimestamp < OtherCtrl->GrabTimestamp;
	}

	return false;
}

void USnapControllerComponent::GatherCandidateSlots(TArray<FSnapCandidateSlot>& OutCandidates)
{
	OutCandidates.Reset();

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !GetWorld())
	{
		return;
	}

	// Stationary / assembly-base actors never dock into other hosts and never project ghosts
	if (IsEffectivelyBase())
	{
		return;
	}

	// If I am not held, do not scan
	if (!bIsHeld)
	{
		return;
	}

	// Connected assembly parts to ignore as external targets
	const TArray<AActor*> MyAssemblyParts = GetAllConnectedAssemblyParts();

	// 1. Gather unoccupied snap sockets on this held actor (and across attached assembly parts when holding the sub-assembly).
	// Because we strictly filter MyRole != Receiver below, ONLY unoccupied Plug (or Bidirectional) sockets on our held assembly
	// will ever project ghosts onto compatible Receiver sockets, and each ghost uses HeldSocket->GetOwner()'s mesh!
	TArray<USnapSocketComponent*> MySockets;
	if (bIsHeld && GetEffectiveGrabAttachedPartPicksUpAssembly() && MyAssemblyParts.Num() > 1)
	{
		for (AActor* AssemblyPart : MyAssemblyParts)
		{
			if (IsValid(AssemblyPart))
			{
				TArray<USnapSocketComponent*> PartSockets;
				AssemblyPart->GetComponents(PartSockets);
				for (USnapSocketComponent* S : PartSockets)
				{
					if (IsValid(S) && !S->bIsOccupied)
					{
						MySockets.AddUnique(S);
					}
				}
			}
		}
	}
	else
	{
		OwnerActor->GetComponents(MySockets);
	}

	if (MySockets.Num() == 0)
	{
		return;
	}

	const float EffectiveMaxDist = GetEffectiveGhostPreviewMaxDistance();
	UWorld* CurrentWorld = GetWorld();
	UPointSnapWorldSubsystem* WorldSubsystem = CurrentWorld ? CurrentWorld->GetSubsystem<UPointSnapWorldSubsystem>() : nullptr;
	if (!WorldSubsystem)
	{
		return;
	}

	// 2. Scan active snap sockets from this world's subsystem registry
	bool bSawStaleSocket = false;
	const TArray<TWeakObjectPtr<USnapSocketComponent>>& AllSockets = WorldSubsystem->GetRegisteredSockets();
	for (const TWeakObjectPtr<USnapSocketComponent>& SocketPtr : AllSockets)
	{
		USnapSocketComponent* OtherSocket = SocketPtr.Get();
		if (!IsValid(OtherSocket))
		{
			bSawStaleSocket = true;
			continue;
		}
		if (OtherSocket->bIsOccupied)
		{
			continue;
		}

		AActor* OtherActor = OtherSocket->GetOwner();
		if (!IsValid(OtherActor) || OtherActor == OwnerActor)
		{
			continue;
		}

		// Skip actors that are already part of our connected assembly
		if (MyAssemblyParts.Contains(OtherActor))
		{
			continue;
		}

		const USnapControllerComponent* OtherCtrl = OtherActor->FindComponentByClass<USnapControllerComponent>();
		const ESocketRole OtherRole = OtherSocket->GetEffectiveRole();
		if (OtherRole == ESocketRole::Plug)
		{
			continue;
		}

		// Find the best matching MySocket for this OtherSocket (single-pass with early squared-distance reject)
		const FVector OtherLoc = OtherSocket->GetComponentLocation();
		float BestMySocketScore = MAX_flt;
		USnapSocketComponent* BestMySocket = nullptr;
		float BestMyDist = 0.0f;
		bool bBestCanSnap = false;

		for (USnapSocketComponent* MySocket : MySockets)
		{
			if (!IsValid(MySocket) || MySocket->bIsOccupied)
			{
				continue;
			}

			const ESocketRole MyRole = MySocket->GetEffectiveRole();

			// Strictly require held socket to be Plug (or Bidirectional) and target socket to be Receiver (or Bidirectional)
			if (MyRole == ESocketRole::Receiver)
			{
				continue;
			}

			const float EffectiveSearchRadius = FMath::Min(FMath::Max(MySocket->GetSearchRadius(), OtherSocket->GetSearchRadius()), EffectiveMaxDist);
			const float DistSq = FVector::DistSquared(MySocket->GetComponentLocation(), OtherLoc);
			if (DistSq > FMath::Square(EffectiveSearchRadius))
			{
				continue;
			}

			if (!MySocket->IsCompatibleWith(OtherSocket))
			{
				continue;
			}

			// Polarity resolution when both sockets are Bidirectional:
			if (MyRole == ESocketRole::Bidirectional && OtherRole == ESocketRole::Bidirectional)
			{
				// If partner actor is already interpolating into this actor, do not initiate reciprocal dock
				if (OtherCtrl && OtherCtrl->bIsInterpolating)
				{
					continue;
				}
				// When both parts are held in hands, allow symmetric candidate tracking so releasing either hand docks.
				// Only prune by IsBaseRelativeTo when one part is stationary in the world (e.g. resting on a table).
				const bool bBothHeld = bIsHeld && OtherCtrl && OtherCtrl->bIsHeld;
				if (!bBothHeld && IsBaseRelativeTo(OtherActor))
				{
					continue; // This actor is Base for this bidirectional connection; yield to OtherActor
				}
			}

			const float Dist = FMath::Sqrt(DistSq);

			// Forward Vector alignment:
			const float Dot = FVector::DotProduct(MySocket->GetForwardVector(), OtherSocket->GetForwardVector());

			// Prefer sockets on OwnerActor slightly if tied, closer sockets, and sockets facing more directly opposing (-1.0)
			const float FacingFactor = (Dot + 1.0f);
			const float OwnerBonus = (MySocket->GetOwner() == OwnerActor) ? 0.0f : 1.0f;
			float Score = Dist + FacingFactor * 12.0f + OwnerBonus;

			const float EffectiveSnapRadius = FMath::Max(MySocket->GetSnapRadius(), OtherSocket->GetSnapRadius());

			// Jitter-suppression hysteresis (only when in close range of the previous target):
			if (OtherSocket == LastTargetSocket.Get() && Dist <= (EffectiveSnapRadius * 1.5f))
			{
				Score -= 3.5f;
			}

			if (Score < BestMySocketScore)
			{
				BestMySocketScore = Score;
				BestMySocket = MySocket;
				BestMyDist = Dist;
				bBestCanSnap = (Dist <= EffectiveSnapRadius) && MySocket->IsFacing(OtherSocket);
			}
		}

		if (BestMySocket)
		{
			AActor* SocketOwnerActor = BestMySocket->GetOwner() ? BestMySocket->GetOwner() : OwnerActor;
			FSnapCandidateSlot Slot;
			Slot.HeldSocket = BestMySocket;
			Slot.TargetSocket = OtherSocket;
			Slot.TargetTransform = BestMySocket->CalculateDockingActorTransformForActor(OtherSocket, OwnerActor);
			Slot.GhostTransform = (SocketOwnerActor == OwnerActor)
				? Slot.TargetTransform
				: BestMySocket->CalculateDockingActorTransformForActor(OtherSocket, SocketOwnerActor);
			Slot.Distance = BestMyDist;
			Slot.Score = BestMySocketScore;
			Slot.bCanSnap = bBestCanSnap;
			OutCandidates.Add(Slot);
		}
	}

	if (bSawStaleSocket)
	{
		WorldSubsystem->CompactStaleSockets();
	}

	// Sort candidates: absolute priority to sockets that are ready to snap (bCanSnap == true), then tie-break by score
	OutCandidates.Sort([](const FSnapCandidateSlot& A, const FSnapCandidateSlot& B)
	{
		if (A.bCanSnap != B.bCanSnap)
		{
			return A.bCanSnap;
		}
		return A.Score < B.Score;
	});
}

void USnapControllerComponent::UpdateCandidateTracking()
{
	TArray<FSnapCandidateSlot> Candidates;
	GatherCandidateSlots(Candidates);

	if (Candidates.Num() > 0)
	{
		const FSnapCandidateSlot& Best = Candidates[0];

		CandidateHeldSocket = Best.HeldSocket;
		CandidateTargetSocket = Best.TargetSocket;
		LastTargetSocket = Best.TargetSocket;
		DesiredSnapTransform = Best.TargetTransform;
		bCanSnap = Best.bCanSnap;
		bHasCandidate = true;

		const USnapSocketComponent* BestHeldSock = Best.HeldSocket;
		const USnapSocketComponent* BestTargetSock = Best.TargetSocket;
		const float EffectiveSnapRadius = (BestHeldSock && BestTargetSock)
			? FMath::Max(BestHeldSock->GetSnapRadius(), BestTargetSock->GetSnapRadius())
			: 0.0f;
		SnapProximityAlpha = (EffectiveSnapRadius > KINDA_SMALL_NUMBER)
			? FMath::Clamp(1.0f - (Best.Distance / EffectiveSnapRadius), 0.0f, 1.0f)
			: 0.0f;
		const AActor* TargetActor = BestTargetSock ? BestTargetSock->GetOwner() : nullptr;
		const USnapControllerComponent* TargetCtrl = TargetActor ? TargetActor->FindComponentByClass<USnapControllerComponent>() : nullptr;

		const bool bBothHeldBidirectional = (bIsHeld && TargetCtrl && TargetCtrl->bIsHeld &&
			BestHeldSock && BestTargetSock &&
			BestHeldSock->GetEffectiveRole() == ESocketRole::Bidirectional &&
			BestTargetSock->GetEffectiveRole() == ESocketRole::Bidirectional);

		const bool bShowPreview = GetEffectiveShowGhostPreview();
		bool bShouldRenderGhost = bShowPreview;

		if (bBothHeldBidirectional)
		{
			const bool bHasMotionPriority = HasMotionPriorityOver(TargetCtrl);
			bHadMotionPriorityLastFrame = bHasMotionPriority;
			bShouldRenderGhost = bShowPreview && bHasMotionPriority;
		}
		else
		{
			bHadMotionPriorityLastFrame = false;
		}

		// Ghost preview handling
		if (bShouldRenderGhost && GhostManager)
		{
			GhostManager->RenderCandidates(
				GetWorld(),
				GetOwner(),
				this,
				Candidates,
				GetEffectiveShowAllAvailableGhosts(),
				GetEffectiveMaxVisibleGhosts());
		}
		else
		{
			HideAllGhosts();
		}

		OnSnapCandidateChanged.Broadcast(true, DesiredSnapTransform, CandidateHeldSocket.Get(), CandidateTargetSocket.Get());
		OnSnapProximityChanged.Broadcast(SnapProximityAlpha, bCanSnap, CandidateHeldSocket.Get(), CandidateTargetSocket.Get());
	}
	else
	{
		HideAllGhosts();
		bHadMotionPriorityLastFrame = false;

		if (bHasCandidate || SnapProximityAlpha > 0.0f)
		{
			bHasCandidate = false;
			bCanSnap = false;
			SnapProximityAlpha = 0.0f;
			CandidateHeldSocket = nullptr;
			CandidateTargetSocket = nullptr;
			LastTargetSocket = nullptr;
			OnSnapCandidateChanged.Broadcast(false, FTransform::Identity, nullptr, nullptr);
			OnSnapProximityChanged.Broadcast(0.0f, false, nullptr, nullptr);
		}
	}
}

bool USnapControllerComponent::ScanForBestCandidate(USnapSocketComponent*& OutHeldSocket, USnapSocketComponent*& OutTargetSocket, FTransform& OutTargetTransform)
{
	TArray<FSnapCandidateSlot> Candidates;
	GatherCandidateSlots(Candidates);

	if (Candidates.Num() > 0)
	{
		OutHeldSocket = Candidates[0].HeldSocket;
		OutTargetSocket = Candidates[0].TargetSocket;
		OutTargetTransform = Candidates[0].TargetTransform;
		LastTargetSocket = Candidates[0].TargetSocket;
		return true;
	}

	LastTargetSocket = nullptr;
	return false;
}

void USnapControllerComponent::UpdateInterpolation(float DeltaTime)
{
	AActor* OwnerActor = GetOwner();
	if (!IsValid(OwnerActor))
	{
		bIsInterpolating = false;
		return;
	}

	// Verify target sockets remain valid throughout interpolation
	if (!IsValid(CandidateHeldSocket.Get()) || !IsValid(CandidateTargetSocket.Get()))
	{
		bIsInterpolating = false;
		CandidateHeldSocket = nullptr;
		CandidateTargetSocket = nullptr;
		LastTargetSocket = nullptr;

		// Re-enable physics simulation if target vanished during interpolation
		if (bIsHoldingWholeAssemblyByThisPart)
		{
			ReleaseAssemblyPickedUpByThisPart();
		}
		else
		{
			SetActorPhysicsCollisionState(OwnerActor, true);
			RestoreAssemblyCompoundPhysicsCollision(OwnerActor);
		}
		return;
	}

	InterpElapsed += DeltaTime;
	const float Duration = FMath::Max(GetEffectiveSnapDuration(), 0.02f);
	const float Alpha = FMath::Clamp(InterpElapsed / Duration, 0.0f, 1.0f);

	// Dynamically update DesiredSnapTransform in case target socket is moving in player's other hand
	DesiredSnapTransform = CandidateHeldSocket->CalculateDockingActorTransformForActor(CandidateTargetSocket, OwnerActor);

	// Smooth cubic ease-out: brisk start, gentle cushion into lock
	const float SmoothAlpha = 1.0f - FMath::Pow(1.0f - Alpha, 3.0f);

	const FVector CurLoc = FMath::Lerp(InterpStartTransform.GetLocation(), DesiredSnapTransform.GetLocation(), SmoothAlpha);
	const FQuat CurRot = FQuat::Slerp(InterpStartTransform.GetRotation(), DesiredSnapTransform.GetRotation(), SmoothAlpha);
	const FVector CurScale = FMath::Lerp(InterpStartTransform.GetScale3D(), DesiredSnapTransform.GetScale3D(), SmoothAlpha);

	const FTransform CurTransform(CurRot, CurLoc, CurScale);
	SetActorPhysicsCollisionState(OwnerActor, false);
	OwnerActor->SetActorTransform(CurTransform, false, nullptr, ETeleportType::TeleportPhysics);

	// Keep any pre-attached sub-assembly child parts locked to OwnerActor's sockets throughout interpolation
	SyncConnectedSubAssemblyHierarchy();

	if (Alpha >= 1.0f)
	{
		FinishSnap();
	}
}

void USnapControllerComponent::FinishSnap()
{
	AActor* OwnerActor = GetOwner();
	if (!IsValid(OwnerActor) || !IsValid(CandidateHeldSocket.Get()) || !IsValid(CandidateTargetSocket.Get()) ||
		CandidateHeldSocket->bIsOccupied || CandidateTargetSocket->bIsOccupied)
	{
		bIsInterpolating = false;
		CandidateHeldSocket = nullptr;
		CandidateTargetSocket = nullptr;
		LastTargetSocket = nullptr;
		SetActorPhysicsCollisionState(OwnerActor, true);
		return;
	}

	// Capture live world scale right before docking so dynamic runtime scaling is preserved on detach
	PreSnapWorldScale = OwnerActor->GetActorScale3D();
	bHasPreSnapWorldScale = true;

	// Recalculate exact docking transform right at the moment of snapping to ensure perfect flush alignment
	DesiredSnapTransform = CandidateHeldSocket->CalculateDockingActorTransformForActor(CandidateTargetSocket, OwnerActor);
	OwnerActor->SetActorTransform(DesiredSnapTransform, false, nullptr, ETeleportType::TeleportPhysics);

	// Realign all pre-existing sub-assembly children on OwnerActor before attaching to TargetActor
	SyncConnectedSubAssemblyHierarchy();

	AActor* HeldSocketOwner = CandidateHeldSocket->GetOwner() ? CandidateHeldSocket->GetOwner() : OwnerActor;
	AActor* TargetActor = CandidateTargetSocket->GetOwner();

	if (IsValid(TargetActor))
	{
		// Disable physics simulation and switch docked child to QueryOnly collision so it never kicks TargetActor's physics body
		SetActorPhysicsCollisionState(OwnerActor, false);
		SetActorPhysicsCollisionState(HeldSocketOwner, false);

		AActor* TargetRoot = TargetActor->GetRootComponent() ? TargetActor->GetRootComponent()->GetAttachmentRootActor() : TargetActor;
		if (TargetRoot == OwnerActor || TargetRoot == HeldSocketOwner)
		{
			TargetActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}

		if (HeldSocketOwner != OwnerActor && HeldSocketOwner->GetAttachParentActor() == OwnerActor)
		{
			HeldSocketOwner->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}

		const FVector SavedHeldOwnerScale = HeldSocketOwner->GetActorScale3D();
		HeldSocketOwner->AttachToActor(TargetActor, FAttachmentTransformRules::KeepWorldTransform);

		// Ensure world scale is strictly preserved after attachment (SetWorldScale3D, NOT SetActorScale3D which sets relative scale!)
		if (USceneComponent* RootComp = HeldSocketOwner->GetRootComponent())
		{
			RootComp->SetWorldScale3D(SavedHeldOwnerScale);
		}

		if (USnapControllerComponent* TargetCtrl = TargetActor->FindComponentByClass<USnapControllerComponent>())
		{
			TargetCtrl->bIsSnapped = true;
		}
	}

	CandidateHeldSocket->SnapTo(CandidateTargetSocket);

	// Rebuild outward sub-assembly hierarchy from HeldSocketOwner so all connected parts (including OwnerActor if HeldSocketOwner != OwnerActor)
	// are properly parented under HeldSocketOwner -> TargetActor with exact world scales and roll angles!
	if (USnapControllerComponent* HeldSocketOwnerCtrl = HeldSocketOwner->FindComponentByClass<USnapControllerComponent>())
	{
		HeldSocketOwnerCtrl->SyncConnectedSubAssemblyHierarchy();
	}
	else
	{
		SyncConnectedSubAssemblyHierarchy();
	}

	// Restore compound physics collision on all attached descendants in the assembly per R1
	AActor* AssemblyRootActor = FSnapPhysicsHelper::GetNonPawnAttachmentRootActor(TargetActor);
	if (!AssemblyRootActor)
	{
		AssemblyRootActor = HeldSocketOwner ? HeldSocketOwner : OwnerActor;
	}
	const USnapControllerComponent* RootCtrlForPhysics = AssemblyRootActor ? AssemblyRootActor->FindComponentByClass<USnapControllerComponent>() : nullptr;
	if (!RootCtrlForPhysics || !RootCtrlForPhysics->bIsHeld)
	{
		RestoreAssemblyCompoundPhysicsCollision(AssemblyRootActor);
	}

	bIsSnapped = true;
	bIsInterpolating = false;
	LastTargetSocket = nullptr;
	bIsHoldingWholeAssemblyByThisPart = false;

	// Cache local pointers for event broadcast before zeroing candidate members
	USnapSocketComponent* SnappedHeld = CandidateHeldSocket;
	USnapSocketComponent* SnappedTarget = CandidateTargetSocket;

	// Reset candidate pointers so strong UPROPERTY references are cleared upon dock
	CandidateHeldSocket = nullptr;
	CandidateTargetSocket = nullptr;

	OnSnapCompleted.Broadcast(SnappedHeld, SnappedTarget);

	// Notify connected controllers in the assembled hierarchy
	NotifyHierarchyAssemblyChanged(OwnerActor, OwnerActor, true);
}

void USnapControllerComponent::NotifyHierarchyAssemblyChanged(AActor* InActor, AActor* ChangedPart, bool bAttached)
{
	if (!InActor) return;

	USnapControllerComponent* Ctrl = InActor->FindComponentByClass<USnapControllerComponent>();
	if (Ctrl)
	{
		AActor* LogicalRoot = Ctrl->ResolveLogicalAssemblyRoot();
		USnapControllerComponent* LogicalRootCtrl = LogicalRoot ? LogicalRoot->FindComponentByClass<USnapControllerComponent>() : nullptr;
		FSnapAssemblyTree FreshTree = LogicalRootCtrl ? LogicalRootCtrl->BuildAssemblyTree() : Ctrl->BuildAssemblyTree();

		const TArray<AActor*> ConnectedParts = Ctrl->GetAllConnectedAssemblyParts();
		for (AActor* Part : ConnectedParts)
		{
			if (Part)
			{
				if (USnapControllerComponent* PartCtrl = Part->FindComponentByClass<USnapControllerComponent>())
				{
					if (Part == LogicalRoot)
					{
						PartCtrl->AssemblyTree = FreshTree;
					}
					else
					{
						PartCtrl->AssemblyTree = FSnapAssemblyTree();
						PartCtrl->AssemblyTree.RootActor = LogicalRoot;
					}

					if (PartCtrl->bEnableAssemblyTracking)
					{
						PartCtrl->EvaluateAssemblyState(bAttached ? nullptr : ChangedPart);
					}
				}
			}
		}
	}
}

bool USnapControllerComponent::EvaluateAssemblyState(AActor* BrokenPart)
{
	if (!bEnableAssemblyTracking)
	{
		return false;
	}

	const bool bWasComplete = bIsFullyAssembled;
	const bool bNowComplete = CheckIsFullyAssembled();
	bIsFullyAssembled = bNowComplete;

	AActor* MyOwner = GetOwner();
	const TArray<AActor*> AllParts = GetAllConnectedAssemblyParts();

	if (!bWasComplete && bNowComplete)
	{
		OnSubAssemblyCompleted.Broadcast(MyOwner, AllParts);

		AActor* Root = ResolveLogicalAssemblyRoot();
		if (Root == MyOwner)
		{
			OnFullAssemblyCompleted.Broadcast(Root, AllParts);
		}
	}
	else if (bWasComplete && !bNowComplete)
	{
		OnAssemblyBroken.Broadcast(MyOwner, BrokenPart);
	}

	return bNowComplete;
}

bool USnapControllerComponent::CheckIsFullyAssembled() const
{
	TSet<const USnapControllerComponent*> Visited;
	return CheckIsFullyAssembledInternal(Visited);
}

bool USnapControllerComponent::CheckIsFullyAssembledInternal(TSet<const USnapControllerComponent*>& Visited) const
{
	if (Visited.Contains(this))
	{
		return true; // Already processed in this recursion path
	}
	Visited.Add(this);

	if (!bEnableAssemblyTracking)
	{
		return true;
	}

	AActor* MyOwner = GetOwner();
	if (!MyOwner) return false;

	TArray<USnapSocketComponent*> Sockets;
	MyOwner->GetComponents(Sockets);

	if (ValidationMode == ESnapValidationMode::AllSocketsOccupied)
	{
		if (Sockets.Num() == 0) return false;
		for (USnapSocketComponent* Sock : Sockets)
		{
			if (!Sock || !Sock->bIsOccupied) return false;

			if (Sock->ConnectedComponent.IsValid())
			{
				AActor* ConnectedActor = Sock->ConnectedComponent->GetOwner();
				if (ConnectedActor)
				{
					if (USnapControllerComponent* SubCtrl = ConnectedActor->FindComponentByClass<USnapControllerComponent>())
					{
						if (SubCtrl->bEnableAssemblyTracking && !SubCtrl->CheckIsFullyAssembledInternal(Visited))
						{
							return false;
						}
					}
				}
			}
		}
		return true;
	}
	else if (ValidationMode == ESnapValidationMode::RequiredSocketsOccupied)
	{
		if (RequiredSocketNames.Num() == 0) return false;

		for (const FName& ReqName : RequiredSocketNames)
		{
			USnapSocketComponent* FoundSock = nullptr;
			for (USnapSocketComponent* Sock : Sockets)
			{
				if (Sock && Sock->GetFName() == ReqName)
				{
					FoundSock = Sock;
					break;
				}
			}

			if (!FoundSock || !FoundSock->bIsOccupied)
			{
				return false;
			}

			if (FoundSock->ConnectedComponent.IsValid())
			{
				AActor* ConnectedActor = FoundSock->ConnectedComponent->GetOwner();
				if (ConnectedActor)
				{
					if (USnapControllerComponent* SubCtrl = ConnectedActor->FindComponentByClass<USnapControllerComponent>())
					{
						if (SubCtrl->bEnableAssemblyTracking && !SubCtrl->CheckIsFullyAssembledInternal(Visited))
						{
							return false;
						}
					}
				}
			}
		}
		return true;
	}

	return false;
}

TArray<FName> USnapControllerComponent::GetAvailableSocketNames() const
{
	TArray<FName> OutNames;

	// 1. Inspect existing instanced components on the owner actor (Runtime, PIE, or Level Actor)
	if (AActor* MyOwner = GetOwner())
	{
		TArray<USnapSocketComponent*> Sockets;
		MyOwner->GetComponents(Sockets);
		for (const USnapSocketComponent* Sock : Sockets)
		{
			if (Sock)
			{
				const FName CompName = Sock->GetFName();
				if (!CompName.IsNone())
				{
					OutNames.AddUnique(CompName);
				}
			}
		}
	}

#if WITH_EDITOR
	// 2. In Blueprint Editor / SCS context, inspect SimpleConstructionScript across the class hierarchy
	UClass* OwnerClass = nullptr;
	if (AActor* MyOwner = GetOwner())
	{
		OwnerClass = MyOwner->GetClass();
	}
	else
	{
		// Fallback when component is a template whose outer is the BPGC or an SCS node
		OwnerClass = GetTypedOuter<UBlueprintGeneratedClass>();
	}

	for (UClass* CurrentClass = OwnerClass; CurrentClass; CurrentClass = CurrentClass->GetSuperClass())
	{
		if (UBlueprintGeneratedClass* BPGC = Cast<UBlueprintGeneratedClass>(CurrentClass))
		{
			if (BPGC->SimpleConstructionScript)
			{
				for (const USCS_Node* Node : BPGC->SimpleConstructionScript->GetAllNodes())
				{
					if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf(USnapSocketComponent::StaticClass()))
					{
						const FName VarName = Node->GetVariableName();
						if (!VarName.IsNone())
						{
							OutNames.AddUnique(VarName);
						}
					}
				}
			}
		}
		else
		{
			// Native C++ class reached; native components are already covered by GetOwner()->GetComponents()
			break;
		}
	}
#endif

	return OutNames;
}

UObject* USnapControllerComponent::GetActiveGrabObject() const
{
	return GrabBridge ? GrabBridge->GetActiveGrabObject(GetOwner()) : nullptr;
}

UActorComponent* USnapControllerComponent::GetActiveGrabComponent() const
{
	return GrabBridge ? GrabBridge->GetActiveGrabComponent() : nullptr;
}

bool USnapControllerComponent::HasGrabProvider() const
{
	return GrabBridge ? GrabBridge->HasGrabProvider(GetOwner()) : false;
}

bool USnapControllerComponent::CheckOwnerIsHeld() const
{
	return GrabBridge ? GrabBridge->IsOwnerHeld(GetOwner()) : false;
}

AActor* USnapControllerComponent::ResolveLogicalAssemblyRoot() const
{
	return FSnapAssemblyGraph::ResolveLogicalRoot(GetOwner());
}

FSnapAssemblyTree USnapControllerComponent::BuildAssemblyTree() const
{
	return FSnapAssemblyGraph::BuildAssemblyTree(GetOwner());
}

bool USnapControllerComponent::GetMyAssemblyPosition(FSnapPartPositionInfo& OutPosition) const
{
	return FSnapAssemblyGraph::GetPartPosition(GetOwner(), OutPosition);
}

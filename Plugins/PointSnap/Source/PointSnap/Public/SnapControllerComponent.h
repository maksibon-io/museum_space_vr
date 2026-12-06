// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Templates/PimplPtr.h"
#include "SnapSocketComponent.h"
#include "SnapControllerComponent.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;
class AStaticMeshActor;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class FSnapGrabBridge;
class FSnapGhostPreviewManager;

struct FSnapCandidateSlot
{
	USnapSocketComponent* HeldSocket = nullptr;
	USnapSocketComponent* TargetSocket = nullptr;
	FTransform TargetTransform = FTransform::Identity;
	FTransform GhostTransform = FTransform::Identity;
	float Distance = 0.0f;
	float Score = 0.0f;
	bool bCanSnap = false;
};

UENUM(BlueprintType)
enum class ESnapValidationMode : uint8
{
	AllSocketsOccupied      UMETA(DisplayName="All Sockets Occupied"),
	RequiredSocketsOccupied UMETA(DisplayName="Required Sockets Occupied")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnSnapCandidateChangedSignature, bool, bHasCandidate, const FTransform&, CandidateTransform, USnapSocketComponent*, HeldSocket, USnapSocketComponent*, TargetSocket);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnSnapProximityChangedSignature, float, ProximityAlpha, bool, bCanSnap, USnapSocketComponent*, HeldSocket, USnapSocketComponent*, TargetSocket);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSnapCompletedSignature, USnapSocketComponent*, HeldSocket, USnapSocketComponent*, TargetSocket);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSnapDetachedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSnapTensionChangedSignature, float, TensionAlpha);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSnapSubAssemblyCompletedSignature, AActor*, SubAssemblyActor, const TArray<AActor*>&, ConnectedParts);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSnapFullAssemblyCompletedSignature, AActor*, RootAssemblyActor, const TArray<AActor*>&, AllConnectedParts);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSnapAssemblyBrokenSignature, AActor*, RootActor, AActor*, DetachedPart);

/** Directed connection between two sockets in the assembly tree */
USTRUCT(BlueprintType)
struct POINTSNAP_API FSnapTreeConnection
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TWeakObjectPtr<AActor> FromActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	FName FromSocketName = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TWeakObjectPtr<AActor> ToActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	FName ToSocketName = NAME_None;
};

/** Node representing a single actor within the assembly BFS tree */
USTRUCT(BlueprintType)
struct POINTSNAP_API FSnapTreeNode
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TWeakObjectPtr<AActor> PartActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 NodeIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 ParentNodeIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TArray<int32> ChildNodeIndices;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 Depth = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 BranchIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 StepInBranch = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	bool bIsLeaf = false;
};

/** Distinct branch originating from an occupied socket on the RootActor */
USTRUCT(BlueprintType)
struct POINTSNAP_API FSnapAssemblyBranch
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 BranchIndex = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	FName OriginSocketName = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 NodeCount = 0;

	/** Strictly ordered indices into FSnapAssemblyTree::Nodes from origin to tip */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TArray<int32> SequentialNodeIndices;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 TipNodeIndex = INDEX_NONE;
};

/** Complete canonical assembly tree */
USTRUCT(BlueprintType)
struct POINTSNAP_API FSnapAssemblyTree
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TWeakObjectPtr<AActor> RootActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 TotalNodeCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 BranchCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 MaxDepth = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	int32 TreeRevision = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TArray<FSnapAssemblyBranch> Branches;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TArray<FSnapTreeNode> Nodes;

	/** Cycle-closing back edges recorded to prevent infinite loops */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Tree")
	TArray<FSnapTreeConnection> LoopClosingConnections;
};

/** Topological position query result for an individual part */
USTRUCT(BlueprintType)
struct POINTSNAP_API FSnapPartPositionInfo
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	TWeakObjectPtr<AActor> RootActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	int32 BranchIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	int32 Depth = 0;

	/** 0-based step along the branch (0 = immediate child of root) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	int32 StepInBranch = 0;

	/** 0-based sequential index along the linear branch starting at Root (Root = 0) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	int32 SequentialIndex = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	TWeakObjectPtr<AActor> ParentPart = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	TArray<TObjectPtr<AActor>> ChildParts;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	bool bIsLeaf = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Assembly|Position")
	bool bIsRoot = false;
};

/**
 * USnapControllerComponent
 * Adds modular snapping behavior to any Actor.
 * Automatically handles immediate ghost preview positioning,
 * adaptive two-handed VR handling, grabbing assembly by attached parts,
 * smooth release interpolation, and assembly validation.
 */
UCLASS(ClassGroup=(PointSnap), meta=(BlueprintSpawnableComponent))
class POINTSNAP_API USnapControllerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USnapControllerComponent();
	virtual ~USnapControllerComponent() override;

	/** Deterministically resolves the logical Root actor for this entire connected assembly */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Assembly")
	AActor* ResolveLogicalAssemblyRoot() const;

	/** Builds a canonical assembly BFS tree rooted at the deterministic root actor */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Assembly")
	FSnapAssemblyTree BuildAssemblyTree() const;

	/** Retrieves the topological position info of this actor within the canonical assembly tree */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Assembly")
	bool GetMyAssemblyPosition(FSnapPartPositionInfo& OutPosition) const;

	/** Explicitly mark this actor as a stationary assembly base (never projects ghosts onto parts). Static/non-movable actors are also automatically treated as base. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller")
	bool bIsAssemblyBase = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(InlineEditConditionToggle))
	bool bOverride_SnapDuration = false;

	/** Time (in seconds) to smoothly glide into the docking socket upon release */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(EditCondition="bOverride_SnapDuration", ClampMin="0.01", ClampMax="3.0", UIMin="0.05", UIMax="1.0"))
	float SnapDuration = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(InlineEditConditionToggle))
	bool bOverride_ShowGhostPreview = false;

	/** Override whether snap ghost previews are shown while holding this actor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(EditCondition="bOverride_ShowGhostPreview"))
	bool bShowGhostPreview = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(InlineEditConditionToggle))
	bool bOverride_GrabAttachedPartPicksUpAssembly = false;

	/** If true, grabbing an attached part picks up the whole assembly (unless another part is held in the other hand to detach) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(EditCondition="bOverride_GrabAttachedPartPicksUpAssembly"))
	bool bGrabAttachedPartPicksUpAssembly = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(InlineEditConditionToggle))
	bool bOverride_EnableTensionDisassembly = false;

	/** If true, holding two connected parts with both hands allows two-handed hold and handoff; detaches only when pulled apart beyond DetachTensionDistance (HL: Alyx style) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(EditCondition="bOverride_EnableTensionDisassembly"))
	bool bEnableTensionDisassembly = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(InlineEditConditionToggle))
	bool bOverride_PreserveInitialPhysicsState = false;

	/** Whether this actor should preserve and restore its initial physics simulation state */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controller|Overrides", meta=(EditCondition="bOverride_PreserveInitialPhysicsState"))
	bool bPreserveInitialPhysicsState = true;

	/** Default movement speed threshold (cm/s) for two-handed motion priority */
	static constexpr float DefaultMotionPriorityVelocityThreshold = 5.0f;

	/** Default hysteresis band (cm/s) for two-handed motion priority */
	static constexpr float DefaultMotionPriorityHysteresis = 4.0f;

	/** Current held state of this actor (VR Grab) */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	bool bIsHeld = false;

	// ===================================================================
	// Assembly & Tree (Enable tracking ONLY on Root / Chassis!)
	// ===================================================================

	/** Canonical assembly tree kept up-to-date automatically on the logical root */
	UPROPERTY(BlueprintReadOnly, Category="Assembly|Tree")
	FSnapAssemblyTree AssemblyTree;

	/** Master switch for assembly completion tracking (Default: false) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Assembly")
	bool bEnableAssemblyTracking = false;

	/** Validation mode: All sockets on this actor, or specific required sockets */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Assembly", meta=(EditCondition="bEnableAssemblyTracking", EditConditionHides))
	ESnapValidationMode ValidationMode = ESnapValidationMode::AllSocketsOccupied;

	/** List of required socket names that must be occupied */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Assembly", meta=(EditCondition="bEnableAssemblyTracking && ValidationMode == ESnapValidationMode::RequiredSocketsOccupied", EditConditionHides, GetOptions="GetAvailableSocketNames"))
	TArray<FName> RequiredSocketNames;

	/** Whether this individual actor / sub-assembly is fully assembled */
	UPROPERTY(BlueprintReadOnly, Category="Assembly")
	bool bIsFullyAssembled = false;

	/** Event triggered when this local sub-assembly is complete */
	UPROPERTY(BlueprintAssignable, Category="Assembly|Events")
	FOnSnapSubAssemblyCompletedSignature OnSubAssemblyCompleted;

	/** Event triggered on the Root actor when ALL parts and sub-assemblies are 100% complete */
	UPROPERTY(BlueprintAssignable, Category="Assembly|Events")
	FOnSnapFullAssemblyCompletedSignature OnFullAssemblyCompleted;

	/** Event triggered when an assembled structure loses a required piece */
	UPROPERTY(BlueprintAssignable, Category="Assembly|Events")
	FOnSnapAssemblyBrokenSignature OnAssemblyBroken;

	/** Name of the VR hand / motion source currently holding this actor (if any) */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	FName HoldingHandSource = NAME_None;

	/** Whether two-handed (or base-anchored) tension disassembly is currently active */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	bool bIsTwoHandedTensionActive = false;

	/** Active socket on the held actor (or held sub-assembly) for the current snap candidate */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Controller|State")
	TObjectPtr<USnapSocketComponent> CandidateHeldSocket = nullptr;

	/** Active target socket on the other actor for the current snap candidate */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Controller|State")
	TObjectPtr<USnapSocketComponent> CandidateTargetSocket = nullptr;

	/** World transform where the held actor would dock for the current candidate */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	FTransform DesiredSnapTransform;

	/** Normalized proximity to the candidate socket center within SnapDistance (0.0 = at SnapDistance edge or outside, 1.0 = centered) */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	float SnapProximityAlpha = 0.0f;

	/** Whether a valid docking candidate socket is currently in range */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	bool bHasCandidate = false;

	/** Whether the candidate socket is close enough to dock upon release */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	bool bCanSnap = false;

	/** Whether the actor is currently smoothly interpolating towards the docking target */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	bool bIsInterpolating = false;

	/** Whether the actor is currently docked and attached to another actor */
	UPROPERTY(BlueprintReadOnly, Category="Controller|State")
	bool bIsSnapped = false;

	/** Event triggered when a valid snap target enters or leaves range */
	UPROPERTY(BlueprintAssignable, Category="Controller|Events")
	FOnSnapCandidateChangedSignature OnSnapCandidateChanged;

	/** Event triggered while a candidate is tracked, reporting normalized proximity within SnapDistance (0.0 -> 1.0) */
	UPROPERTY(BlueprintAssignable, Category="Controller|Events")
	FOnSnapProximityChangedSignature OnSnapProximityChanged;

	/** Event triggered when smooth snap finishes and actor is locked (HeldSocket = socket on held part/assembly, TargetSocket = socket on receiving actor) */
	UPROPERTY(BlueprintAssignable, Category="Controller|Events")
	FOnSnapCompletedSignature OnSnapCompleted;

	/** Event triggered when an attached actor is grabbed and detached */
	UPROPERTY(BlueprintAssignable, Category="Controller|Events")
	FOnSnapDetachedSignature OnSnapDetached;

	/** Event triggered each frame during two-handed tension pull (0.0 = relaxed, 1.0 = connection snaps open) */
	UPROPERTY(BlueprintAssignable, Category="Controller|Events")
	FOnSnapTensionChangedSignature OnSnapTensionChanged;

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Call when the actor is grabbed by VR controller or player */
	UFUNCTION(BlueprintCallable, Category="Controller|Handling")
	void NotifyGrabbed();

	/** Call when the actor is released / dropped */
	UFUNCTION(BlueprintCallable, Category="Controller|Handling")
	void NotifyDropped();

	/** Scans the world for the best compatible docking socket */
	UFUNCTION(BlueprintCallable, Category="Controller|Handling")
	bool ScanForBestCandidate(USnapSocketComponent*& OutHeldSocket, USnapSocketComponent*& OutTargetSocket, FTransform& OutTargetTransform);

	/** Manually triggers detachment from current docking socket (or a specific socket if specified) */
	UFUNCTION(BlueprintCallable, Category="Controller|Handling")
	void DetachFromSocket(USnapSocketComponent* SocketToDetach = nullptr);

	/** Returns whether this actor is currently held in hand */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool IsHeld() const { return bIsHeld; }

	/** Returns true if this actor acts as a stationary assembly base (explicit bIsAssemblyBase or non-Movable root component) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool IsEffectivelyBase() const;

	/** Effective snap interpolation duration (controller override or PointSnapSettings default) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	float GetEffectiveSnapDuration() const;

	/** Effective ghost preview visibility (controller override or PointSnapSettings default) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool GetEffectiveShowGhostPreview() const;

	/** Effective whole-assembly pickup behavior (controller override or PointSnapSettings default) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool GetEffectiveGrabAttachedPartPicksUpAssembly() const;

	/** Effective two-handed tension disassembly behavior (controller override or PointSnapSettings default) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool GetEffectiveEnableTensionDisassembly() const;

	/** Effective initial physics preservation behavior (controller override or PointSnapSettings default) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool GetEffectivePreserveInitialPhysicsState() const;

	/** Effective fallback tension detach distance (from PointSnapSettings) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	float GetEffectiveDetachTensionDistance() const;

	/** Effective setting for showing all available ghosts simultaneously (from PointSnapSettings) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool GetEffectiveShowAllAvailableGhosts() const;

	/** Effective maximum visible ghosts per controller (from PointSnapSettings) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	int32 GetEffectiveMaxVisibleGhosts() const;

	/** Effective ghost preview search distance (from PointSnapSettings) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	float GetEffectiveGhostPreviewMaxDistance() const;

	/** Broadcasts assembly modified notification through the hierarchy */
	static void NotifyHierarchyAssemblyChanged(AActor* InActor, AActor* ChangedPart, bool bAttached);

	/** Returns true if this actor acts as the stationary Base relative to OtherActor (Base never projects ghost onto guest) */
	UFUNCTION(BlueprintPure, Category="Assembly")
	bool IsBaseRelativeTo(const AActor* OtherActor) const;

	/** Detects which hand controller holds this actor */
	FName DetectHoldingHand() const;

	/** Returns all actors connected in this snap assembly graph */
	UFUNCTION(BlueprintPure, Category="Assembly")
	TArray<AActor*> GetAllConnectedAssemblyParts() const;

	/** Evaluates assembly state and triggers completion/broken events */
	UFUNCTION(BlueprintCallable, Category="Assembly")
	bool EvaluateAssemblyState(AActor* BrokenPart = nullptr);

	/** Checks if this actor and all required child sub-assemblies are fully assembled */
	UFUNCTION(BlueprintPure, Category="Assembly")
	bool CheckIsFullyAssembled() const;

	/** Checks if this actor or any connected part has an assembly tracking controller */
	UFUNCTION(BlueprintPure, Category="Assembly")
	bool HasAssemblyComponentInHierarchy() const;

	/** Gets available socket names for drop-down */
	UFUNCTION(BlueprintPure, Category="Assembly")
	TArray<FName> GetAvailableSocketNames() const;

	/** Checks if this actor currently has any occupied snap sockets */
	UFUNCTION(BlueprintPure, Category="Assembly")
	bool HasOccupiedSockets() const;

	/** Returns the root actor of the connected snap assembly */
	UFUNCTION(BlueprintPure, Category="Assembly")
	AActor* GetAssemblyRoot() const;

	/** Checks whether another part in this assembly is currently being held */
	UFUNCTION(BlueprintPure, Category="Assembly")
	bool IsAnotherAssemblyPartHeld() const;

	/** Returns the first stationary AlwaysBase (or controller-less) actor in this connected assembly, if any */
	UFUNCTION(BlueprintPure, Category="Assembly")
	AActor* GetAnchoredBasePartInAssembly() const;

	/** Checks whether another part in this assembly is anchored as AlwaysBase (stationary mount/workbench) */
	UFUNCTION(BlueprintPure, Category="Assembly")
	bool HasAnchoredBasePartInAssembly() const;

	/** Caches the initial physics simulation state from the owner's root primitive component */
	UFUNCTION(BlueprintCallable, Category="Controller|Physics")
	void CacheInitialPhysicsState();

	/** Caches the initial physics simulation state on InActor's controller and socket components */
	UFUNCTION(BlueprintCallable, Category="Controller|Physics")
	static void CacheActorInitialPhysicsState(AActor* InActor);

	/** Returns whether InActor should simulate physics based on its cached initial state and snap role */
	UFUNCTION(BlueprintPure, Category="Controller|Physics")
	static bool GetActorInitialSimulatePhysics(const AActor* InActor);

	/** Restores QueryAndPhysics collision on all attached descendant actors for Chaos compound rigid body */
	UFUNCTION(BlueprintCallable, Category="Controller|Physics")
	static void RestoreAssemblyCompoundPhysicsCollision(AActor* RootActor);

	/** Enables or disables physics simulation and collision on InActor */
	UFUNCTION(BlueprintCallable, Category="Controller|Physics")
	static void SetActorPhysicsCollisionState(AActor* InActor, bool bEnablePhysicsSimulationAndCollision);

	/** Returns true if this controller has hand motion priority over OtherCtrl */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	bool HasMotionPriorityOver(const USnapControllerComponent* OtherCtrl) const;

	/** Refreshes cached grab components (ISnapGrabbableInterface implementors and VR Template grab components) on the owner actor */
	UFUNCTION(BlueprintCallable, Category="Controller|Handling")
	void RefreshGrabComponents();

	/** Accessor for the active ghost actor preview */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	AStaticMeshActor* GetGhostActor() const;

	/** Returns the smoothed movement speed (in cm/s) */
	UFUNCTION(BlueprintPure, Category="Controller|Handling")
	float GetSmoothedMovementSpeed() const { return SmoothedMovementSpeed; }

	/** Sets the smoothed movement speed (used for testing or explicit VR velocity overrides) */
	UFUNCTION(BlueprintCallable, Category="Controller|Handling")
	void SetSmoothedMovementSpeed(float InSpeed) { SmoothedMovementSpeed = InSpeed; }

protected:
	void UpdateCandidateTracking();
	void UpdateInterpolation(float DeltaTime);
	void UpdateTwoHandedTension(float DeltaTime);
	void FinishSnap();

	void GatherCandidateSlots(TArray<FSnapCandidateSlot>& OutCandidates);
	void SetupGhostPreview();
	void SetGhostActorTransform(AStaticMeshActor* InGhostActor, const FTransform& NewTransform, AActor* SourceActor = nullptr);
	UMaterialInterface* GetGhostMaterialAvailable();
	UMaterialInterface* GetGhostMaterialReady();

	UObject* GetActiveGrabObject() const;
	UActorComponent* GetActiveGrabComponent() const;
	bool HasGrabProvider() const;
	bool CheckOwnerIsHeld() const;
	bool CheckIsFullyAssembledInternal(TSet<const USnapControllerComponent*>& Visited) const;

	void PickUpAssemblyByThisPart();
	void ReleaseAssemblyPickedUpByThisPart();
	void SyncConnectedSubAssemblyHierarchy();
	bool ShouldTreatPartAsAnchoredBase(const AActor* Part) const;

private:
	double GrabTimestamp = 0.0;
	bool bInitialSimulatePhysics = false;
	bool bHasCachedInitialPhysicsState = false;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GhostMaterial = nullptr;

	bool bWasHeld = false;
	bool bIsHoldingWholeAssemblyByThisPart = false;

	float InterpElapsed = 0.0f;
	FTransform InterpStartTransform;
	FVector PreSnapWorldScale = FVector::OneVector;
	bool bHasPreSnapWorldScale = false;

	TPimplPtr<FSnapGrabBridge> GrabBridge;
	TPimplPtr<FSnapGhostPreviewManager> GhostManager;

	// Sticky target socket to prevent jitter/flickering between multiple sockets
	TWeakObjectPtr<USnapSocketComponent> LastTargetSocket;

	FVector LastActorLocation = FVector::ZeroVector;
	float SmoothedMovementSpeed = 0.0f;
	bool bHadMotionPriorityLastFrame = false;
	bool bHasInitializedLocation = false;

	AStaticMeshActor* GetOrCreateGhostActor(int32 Index);
	void HideAllGhosts();
	void UpdateGhostMeshAndMaterials(AStaticMeshActor* InGhostActor, UMaterialInterface* MaterialToUse, AActor* SourceActor = nullptr);
};

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "SnapSocketProfile.h"
#include "SnapSocketComponent.generated.h"

class UHapticFeedbackEffect_Base;
class UMaterialInterface;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSnapSocketConnectedSignature, USnapSocketComponent*, ConnectedSocket);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSnapSocketDisconnectedSignature);

/**
 * USnapSocketComponent
 * A modular docking socket / connection port component.
 * Geometry, magnetics, ghost settings, and type identity live in the assigned USnapSocketProfile DataAsset.
 */
UCLASS(ClassGroup=(PointSnap), meta=(BlueprintSpawnableComponent))
class POINTSNAP_API USnapSocketComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	USnapSocketComponent();

	// ===================================================================
	// Identification
	// ===================================================================

	/** Reusable socket profile asset (Single Source of Truth for type, directionality, geometry, ghost, and default feedback) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identification")
	TObjectPtr<USnapSocketProfile> SocketProfile = nullptr;

	/** Synchronized from SocketProfile->bIsDirectional so EditCondition="bIsDirectional" hides SocketRole when non-directional */
	UPROPERTY()
	bool bIsDirectional = true;

	/** Socket role: Receiver (Female / slot) or Plug (Male / pin). Hidden when profile bIsDirectional is false (Bidirectional). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identification", meta=(EditCondition="bIsDirectional", EditConditionHides, HideEditConditionToggle))
	ESocketRole SocketRole = ESocketRole::Receiver;

	// ===================================================================
	// Debug (Per-socket editor / preview toggles only)
	// ===================================================================

	/** Synchronized from SocketProfile->GhostMode so bShowGhost is enabled only when GhostMode == Cylinder */
	UPROPERTY()
	bool bCanPreviewCylinderGhost = true;

	/** Enable or disable editor cylinder ghost preview (active only when profile GhostMode is Cylinder) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(EditCondition="bCanPreviewCylinderGhost", HideEditConditionToggle, ToolTip="Editor cylinder preview toggle. Active only when the assigned SocketProfile has GhostMode = Cylinder."))
	bool bShowGhost = true;

	/** Draw forward normal arrow in editor viewport */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bDrawArrow = true;

	/** Size of the permanent editor normal arrow */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(EditCondition="bDrawArrow", EditConditionHides, ClampMin="0.1", ClampMax="10.0", UIMin="0.2", UIMax="5.0"))
	float ArrowSize = 1.0f;

	/** Color of the permanent editor normal arrow */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(EditCondition="bDrawArrow", EditConditionHides))
	FColor ArrowColor = FColor(0, 220, 255);

	/** Draw debug search radius sphere in editor viewport */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bDrawSearchRadius = false;

	/** Draw debug snap radius sphere in editor viewport */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bDrawSnapRadius = false;

	/** Draw debug angle tolerance cone in editor viewport */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bDrawAngleToleranceCone = false;

	// ===================================================================
	// State (Blueprint/C++ only, hidden from Details) & Events
	// ===================================================================

	/** Whether this socket currently has a piece connected to it */
	UPROPERTY(BlueprintReadOnly, Category="Socket|State")
	bool bIsOccupied = false;

	/** The snap socket currently connected to this socket, if any */
	UPROPERTY(BlueprintReadOnly, Category="Socket|State")
	TWeakObjectPtr<USnapSocketComponent> ConnectedComponent;

	/** Event triggered when a snap connection is locked */
	UPROPERTY(BlueprintAssignable, Category="Socket|Events")
	FOnSnapSocketConnectedSignature OnSnapSocketConnected;

	/** Event triggered when the snap connection is broken / detached */
	UPROPERTY(BlueprintAssignable, Category="Socket|Events")
	FOnSnapSocketDisconnectedSignature OnSnapSocketDisconnected;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	void UpdateEditorVisualizer();
	void DrawEditorGizmos();
	void CleanUpStaleVisualizerComponents();
#endif

#if WITH_EDITORONLY_DATA
	/** Single reusable procedural 3D arrow mesh for editor viewport (no duplication on property edits) */
	UPROPERTY(Transient)
	TObjectPtr<class USnapDynamicMeshComponent> EditorArrowMesh = nullptr;

	/** Single reusable procedural 3D cylinder ghost preview mesh for editor viewport */
	UPROPERTY(Transient)
	TObjectPtr<class USnapDynamicMeshComponent> EditorCylinderMesh = nullptr;

	bool bLastDrawArrow = false;
	float LastArrowSize = -1.0f;
	FColor LastArrowColor = FColor(0, 0, 0, 0);

	bool bLastShowGhost = false;
	ESnapGhostMode LastGhostMode = ESnapGhostMode::None;
	float LastCylRadius = -1.0f;
	float LastCylLength = -1.0f;
	float LastGhostScale = 1.0f;
	TWeakObjectPtr<UMaterialInterface> LastGhostMaterial = nullptr;
#endif

public:
	void PlaySnapCompletedFeedback(const USnapSocketComponent* PartnerSocket = nullptr);
	void PlaySnapDetachedFeedback(const USnapSocketComponent* PartnerSocket = nullptr);
	void PlayHapticFeedback(UHapticFeedbackEffect_Base* HapticEffect);

public:
	/** Global registry of all active snap sockets in the world (for high-speed candidate search without world iteration) */
	static TArray<TWeakObjectPtr<USnapSocketComponent>> GlobalSnapSockets;
	static const TArray<TWeakObjectPtr<USnapSocketComponent>>& GetAllSnapSockets() { return GlobalSnapSockets; }

	virtual void OnComponentCreated() override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Returns the assigned SocketProfile or falls back to UPointSnapSettings::DefaultSocketProfile */
	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	const USnapSocketProfile* GetEffectiveProfile() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	float GetSnapRadius() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	float GetSearchRadius() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	float GetAngleToleranceDegrees() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	ESocketRollMode GetRollMode() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	int32 GetRollSnapSteps() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	ESnapGhostMode GetGhostMode() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	float GetConnectorCylinderRadius() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	float GetConnectorCylinderLength() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	UMaterialInterface* GetGhostMaterial() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	UMaterialInterface* GetReadyToSnapMaterial() const;

	UFUNCTION(BlueprintPure, Category="Socket|Profile")
	float GetGhostScale() const;

	/** Returns the effective ESocketRole (Receiver, Plug, or Bidirectional) */
	UFUNCTION(BlueprintPure, Category="Socket|Identification")
	ESocketRole GetEffectiveRole() const;

	/** Checks if this snap socket can dock with OtherSocket based on occupancy, ownership, role, and 2D Interaction Matrix */
	UFUNCTION(BlueprintPure, Category="Socket|Identification")
	bool IsCompatibleWith(const USnapSocketComponent* OtherSocket) const;

	/** Checks if the forward vectors of this socket and OtherSocket are facing each other within AngleToleranceDegrees */
	UFUNCTION(BlueprintPure, Category="Socket|Physics & Magnetics")
	bool IsFacing(const USnapSocketComponent* OtherSocket) const;

	/** Calculates the World Transform that the owning Actor must have so this socket connects flush to TargetSocket */
	UFUNCTION(BlueprintPure, Category="Socket|Physics & Magnetics")
	FTransform CalculateDockingActorTransform(const USnapSocketComponent* TargetSocket) const;

	/** Calculates the World Transform that a specific MovingActor (e.g. assembly root) must have so this socket connects flush to TargetSocket */
	FTransform CalculateDockingActorTransformForActor(const USnapSocketComponent* TargetSocket, const AActor* MovingActor) const;

	/** Copies socket settings (Profile, Role, Debug toggles) from OtherSocket */
	UFUNCTION(BlueprintCallable, Category="Socket|Operations")
	void CopySettingsFrom(const USnapSocketComponent* OtherSocket);

	/** Synchronizes directional/role state from assigned SocketProfile */
	UFUNCTION(BlueprintCallable, Category="Socket|Profile")
	void SyncWithProfile();

	/** Connects to TargetSocket, marking both as occupied */
	UFUNCTION(BlueprintCallable, Category="Socket|State")
	void SnapTo(USnapSocketComponent* TargetSocket);

	/** Disconnects from the current connected socket, freeing both */
	UFUNCTION(BlueprintCallable, Category="Socket|State")
	void Unsnap();
};

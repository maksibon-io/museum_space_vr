// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SnapSocketProfile.generated.h"

class UMaterialInterface;
class USoundBase;
class UHapticFeedbackEffect_Base;

UENUM(BlueprintType)
enum class ESocketRole : uint8
{
	Bidirectional UMETA(Hidden),
	Receiver      UMETA(DisplayName="Receiver / Slot (Female - Receives parts, never projects ghost)"),
	Plug          UMETA(DisplayName="Plug / Pin (Male - Plugs into receiver, projects ghost)")
};

UENUM(BlueprintType)
enum class ESnapGhostMode : uint8
{
	None      UMETA(DisplayName="None / Custom (Use Events)"),
	Cylinder  UMETA(DisplayName="Connector Cylinder"),
	MeshGhost UMETA(DisplayName="Mesh Ghost")
};

UENUM(BlueprintType)
enum class ESocketRollMode : uint8
{
	Fixed   UMETA(DisplayName="Fixed (1 Position - Asymmetric parts like wings or sights)"),
	Stepped UMETA(DisplayName="Stepped (N Positions - e.g. 4 steps = 90 deg for square blocks)"),
	Free360 UMETA(DisplayName="Free 360 (Any Roll Angle - Cylindrical parts like cones or tubes)")
};

/**
 * USnapSocketProfile
 * Reusable data asset defining socket identity, geometry, magnetics, visualizer, and fallback audio/haptics.
 */
UCLASS(BlueprintType, meta=(DisplayName="PointSnap Socket Profile"))
class POINTSNAP_API USnapSocketProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	USnapSocketProfile();

	// --- Identification ---
	/** If true, socket is directional (requires SocketRole: Plug or Receiver). If false, symmetric (Bidirectional). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identification")
	bool bIsDirectional = true;

	// --- Geometry & Magnetics ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Geometry & Magnetics", meta=(ClampMin="0.5", UIMin="1.0", UIMax="100.0"))
	float SnapRadius = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Geometry & Magnetics", meta=(ClampMin="1.0", UIMin="2.0", UIMax="200.0"))
	float SearchRadius = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Geometry & Magnetics", meta=(ClampMin="1.0", ClampMax="90.0"))
	float AngleToleranceDegrees = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Geometry & Magnetics")
	ESocketRollMode RollMode = ESocketRollMode::Fixed;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Geometry & Magnetics", meta=(EditCondition="RollMode == ESocketRollMode::Stepped", EditConditionHides, ClampMin="2", ClampMax="360", UIMin="2", UIMax="36"))
	int32 RollSnapSteps = 4;

	// --- Ghost ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost")
	ESnapGhostMode GhostMode = ESnapGhostMode::Cylinder;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder", EditConditionHides, ClampMin="0.1", ClampMax="100.0", UIMin="0.5", UIMax="20.0"))
	float ConnectorCylinderRadius = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder", EditConditionHides, ClampMin="0.1", ClampMax="200.0", UIMin="0.5", UIMax="50.0"))
	float ConnectorCylinderLength = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder || GhostMode == ESnapGhostMode::MeshGhost", EditConditionHides))
	TObjectPtr<UMaterialInterface> GhostMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder || GhostMode == ESnapGhostMode::MeshGhost", EditConditionHides))
	TObjectPtr<UMaterialInterface> ReadyToSnapMaterial = nullptr;

	/** Uniform scale multiplier for ghost preview (e.g. 1.01 or 0.99 to avoid Z-fighting in MeshGhost mode) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder || GhostMode == ESnapGhostMode::MeshGhost", EditConditionHides, ClampMin="0.1", ClampMax="5.0", UIMin="0.5", UIMax="2.0"))
	float GhostScale = 1.0f;

	/** If true, ghost preview smoothly scales from GhostScale to GhostProximityMinScale as the part approaches within SnapRadius */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder || GhostMode == ESnapGhostMode::MeshGhost", EditConditionHides))
	bool bScaleGhostByProximity = false;

	/** Relative scale multiplier / target scale when the held socket reaches the center of the target socket (ProximityAlpha = 1.0) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="(GhostMode == ESnapGhostMode::Cylinder || GhostMode == ESnapGhostMode::MeshGhost) && bScaleGhostByProximity", EditConditionHides, ClampMin="0.05", ClampMax="2.0", UIMin="0.1", UIMax="1.0"))
	float GhostProximityMinScale = 0.5f;

	/** If true (in Cylinder mode), shows cylinder ghost previews on BOTH the target socket and the held socket */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ghost", meta=(EditCondition="GhostMode == ESnapGhostMode::Cylinder", EditConditionHides))
	bool bShowCylinderGhostOnBothSockets = false;

	// --- Default Audio & Haptics ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Default Feedback")
	TObjectPtr<USoundBase> DefaultSnapSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Default Feedback")
	TObjectPtr<USoundBase> DefaultDetachSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Default Feedback")
	TObjectPtr<UHapticFeedbackEffect_Base> DefaultSnapHaptic = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Default Feedback")
	TObjectPtr<UHapticFeedbackEffect_Base> DefaultDetachHaptic = nullptr;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};

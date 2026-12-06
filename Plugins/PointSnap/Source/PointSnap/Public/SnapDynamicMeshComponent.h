// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/MeshComponent.h"
#include "SnapDynamicMeshComponent.generated.h"

UENUM()
enum class ESnapDynamicMeshShape : uint8
{
	Arrow,
	Cylinder
};

/**
 * Lightweight procedural 3D mesh component (FPrimitiveSceneProxy + FDynamicMeshBuilder)
 * used for PointSnap's editor 3D arrow and Cylinder ghost preview without external plugin dependencies.
 */
UCLASS(Transient)
class POINTSNAP_API USnapDynamicMeshComponent : public UMeshComponent
{
	GENERATED_BODY()

public:
	USnapDynamicMeshComponent();

	/** Configures this dynamic mesh to render a 3D arrow along +X */
	void SetArrowParams(float InArrowSize, FColor InArrowColor);

	/** Configures this dynamic mesh to render a 3D cylinder along +X from 0 to InLength */
	void SetCylinderParams(float InRadius, float InLength);

	// UPrimitiveComponent interface
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

	// UMeshComponent interface
	virtual int32 GetNumMaterials() const override { return 1; }

private:
	ESnapDynamicMeshShape Shape = ESnapDynamicMeshShape::Arrow;
	float ArrowSize = 1.0f;
	FColor ArrowColor = FColor(0, 220, 255);
	float CylinderRadius = 2.0f;
	float CylinderLength = 4.0f;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> ArrowColorMaterial = nullptr;
};

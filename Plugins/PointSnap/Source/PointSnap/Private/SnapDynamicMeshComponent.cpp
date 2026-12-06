// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapDynamicMeshComponent.h"
#include "DynamicMeshBuilder.h"
#include "MaterialDomain.h"
#include "SceneView.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"

namespace
{
	void BuildCylinderGeometry(
		FDynamicMeshBuilder& MeshBuilder,
		float XStart,
		float XEnd,
		float RadiusStart,
		float RadiusEnd,
		int32 Segments,
		const FColor& Color,
		bool bCapStart,
		bool bCapEnd)
	{
		if (Segments < 3 || XEnd <= XStart)
		{
			return;
		}

		const float Length = XEnd - XStart;
		const float Slope = (RadiusStart - RadiusEnd) / FMath::Max(Length, KINDA_SMALL_NUMBER);

		TArray<int32> RingStartIdx;
		TArray<int32> RingEndIdx;
		RingStartIdx.Reserve(Segments + 1);
		RingEndIdx.Reserve(Segments + 1);

		for (int32 i = 0; i <= Segments; ++i)
		{
			const float Angle = (static_cast<float>(i) / static_cast<float>(Segments)) * 2.0f * PI;
			const float CosA = FMath::Cos(Angle);
			const float SinA = FMath::Sin(Angle);
			const FVector3f Radial(0.f, CosA, SinA);
			const FVector3f TangentY(0.f, -SinA, CosA);
			const FVector3f Normal = FVector3f(Slope, CosA, SinA).GetSafeNormal();
			const float U = static_cast<float>(i) / static_cast<float>(Segments);

			const FVector3f P0(XStart, CosA * RadiusStart, SinA * RadiusStart);
			const FVector3f P1(XEnd, CosA * RadiusEnd, SinA * RadiusEnd);

			RingStartIdx.Add(MeshBuilder.AddVertex(FDynamicMeshVertex(P0, TangentY, Normal, FVector2f(U, 0.f), Color)));
			RingEndIdx.Add(MeshBuilder.AddVertex(FDynamicMeshVertex(P1, TangentY, Normal, FVector2f(U, 1.f), Color)));
		}

		for (int32 i = 0; i < Segments; ++i)
		{
			const int32 S0 = RingStartIdx[i];
			const int32 S1 = RingStartIdx[i + 1];
			const int32 E0 = RingEndIdx[i];
			const int32 E1 = RingEndIdx[i + 1];

			if (RadiusStart > KINDA_SMALL_NUMBER)
			{
				MeshBuilder.AddTriangle(S0, S1, E1);
			}
			if (RadiusEnd > KINDA_SMALL_NUMBER)
			{
				MeshBuilder.AddTriangle(S0, E1, E0);
			}
		}

		if (bCapStart && RadiusStart > KINDA_SMALL_NUMBER)
		{
			const FVector3f CapNormal(-1.f, 0.f, 0.f);
			const int32 CenterIdx = MeshBuilder.AddVertex(FDynamicMeshVertex(FVector3f(XStart, 0.f, 0.f), FVector3f(0.f, 1.f, 0.f), CapNormal, FVector2f(0.5f, 0.5f), Color));
			TArray<int32> CapRing;
			CapRing.Reserve(Segments + 1);
			for (int32 i = 0; i <= Segments; ++i)
			{
				const float Angle = (static_cast<float>(i) / static_cast<float>(Segments)) * 2.0f * PI;
				const float CosA = FMath::Cos(Angle);
				const float SinA = FMath::Sin(Angle);
				CapRing.Add(MeshBuilder.AddVertex(FDynamicMeshVertex(
					FVector3f(XStart, CosA * RadiusStart, SinA * RadiusStart),
					FVector3f(0.f, 1.f, 0.f),
					CapNormal,
					FVector2f(0.5f + 0.5f * CosA, 0.5f + 0.5f * SinA),
					Color)));
			}
			for (int32 i = 0; i < Segments; ++i)
			{
				MeshBuilder.AddTriangle(CenterIdx, CapRing[i + 1], CapRing[i]);
			}
		}

		if (bCapEnd && RadiusEnd > KINDA_SMALL_NUMBER)
		{
			const FVector3f CapNormal(1.f, 0.f, 0.f);
			const int32 CenterIdx = MeshBuilder.AddVertex(FDynamicMeshVertex(FVector3f(XEnd, 0.f, 0.f), FVector3f(0.f, 1.f, 0.f), CapNormal, FVector2f(0.5f, 0.5f), Color));
			TArray<int32> CapRing;
			CapRing.Reserve(Segments + 1);
			for (int32 i = 0; i <= Segments; ++i)
			{
				const float Angle = (static_cast<float>(i) / static_cast<float>(Segments)) * 2.0f * PI;
				const float CosA = FMath::Cos(Angle);
				const float SinA = FMath::Sin(Angle);
				CapRing.Add(MeshBuilder.AddVertex(FDynamicMeshVertex(
					FVector3f(XEnd, CosA * RadiusEnd, SinA * RadiusEnd),
					FVector3f(0.f, 1.f, 0.f),
					CapNormal,
					FVector2f(0.5f + 0.5f * CosA, 0.5f + 0.5f * SinA),
					Color)));
			}
			for (int32 i = 0; i < Segments; ++i)
			{
				MeshBuilder.AddTriangle(CenterIdx, CapRing[i], CapRing[i + 1]);
			}
		}
	}

	class FSnapDynamicMeshSceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		FSnapDynamicMeshSceneProxy(
			const USnapDynamicMeshComponent* Component,
			ESnapDynamicMeshShape InShape,
			float InArrowSize,
			FColor InArrowColor,
			float InCylinderRadius,
			float InCylinderLength,
			UMaterialInterface* InMaterial)
			: FPrimitiveSceneProxy(Component)
			, Shape(InShape)
			, ArrowSize(InArrowSize)
			, ArrowColor(InArrowColor)
			, CylinderRadius(InCylinderRadius)
			, CylinderLength(InCylinderLength)
			, Material(InMaterial ? InMaterial : UMaterial::GetDefaultMaterial(MD_Surface))
		{
			bWillEverBeLit = true;
		}

		virtual void GetDynamicMeshElements(
			const TArray<const FSceneView*>& Views,
			const FSceneViewFamily& ViewFamily,
			uint32 VisibilityMap,
			FMeshElementCollector& Collector) const override
		{
			UMaterialInterface* EffectiveMaterial = Material ? Material : UMaterial::GetDefaultMaterial(MD_Surface);
			FMaterialRenderProxy* MaterialProxy = EffectiveMaterial->GetRenderProxy();

			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if ((VisibilityMap & (1 << ViewIndex)) == 0)
				{
					continue;
				}

				FDynamicMeshBuilder MeshBuilder(Views[ViewIndex]->GetFeatureLevel());

				if (Shape == ESnapDynamicMeshShape::Arrow)
				{
					const float Scale = FMath::Max(ArrowSize, 0.1f);
					const float ShaftLength = 18.0f * Scale;
					const float ShaftRadius = 1.0f * Scale;
					const float HeadLength = 7.0f * Scale;
					const float HeadRadius = 2.6f * Scale;

					BuildCylinderGeometry(MeshBuilder, 0.0f, ShaftLength, ShaftRadius, ShaftRadius, 16, ArrowColor, true, false);
					BuildCylinderGeometry(MeshBuilder, ShaftLength, ShaftLength + HeadLength, HeadRadius, 0.0f, 16, ArrowColor, true, false);
				}
				else
				{
					const float SafeRadius = FMath::Max(CylinderRadius, 0.25f);
					const float SafeLength = FMath::Max(CylinderLength, 0.25f);
					BuildCylinderGeometry(MeshBuilder, 0.0f, SafeLength, SafeRadius, SafeRadius, 24, FColor::White, true, true);
				}

				MeshBuilder.GetMesh(
					GetLocalToWorld(),
					MaterialProxy,
					SDPG_World,
					false,
					false,
					ViewIndex,
					Collector);
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View);
			Result.bShadowRelevance = IsShadowCast(View);
			Result.bDynamicRelevance = true;
			Result.bRenderInMainPass = ShouldRenderInMainPass();
			Result.bUsesLightingChannels = GetLightingChannelMask() != GetDefaultLightingChannelMask();
			Result.bRenderCustomDepth = ShouldRenderCustomDepth();
			if (Material)
			{
				Material->GetRelevance_Concurrent(View->GetShaderPlatform()).SetPrimitiveViewRelevance(Result);
			}
			return Result;
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize();
		}

	private:
		ESnapDynamicMeshShape Shape;
		float ArrowSize;
		FColor ArrowColor;
		float CylinderRadius;
		float CylinderLength;
		UMaterialInterface* Material;
	};
}

USnapDynamicMeshComponent::USnapDynamicMeshComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCastShadow(false);
	bSelectable = false;
}

void USnapDynamicMeshComponent::SetArrowParams(float InArrowSize, FColor InArrowColor)
{
	Shape = ESnapDynamicMeshShape::Arrow;
	ArrowSize = FMath::Max(InArrowSize, 0.1f);
	ArrowColor = InArrowColor;

	if (!ArrowColorMaterial)
	{
		if (UMaterialInterface* BaseShapeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			ArrowColorMaterial = UMaterialInstanceDynamic::Create(BaseShapeMat, this);
		}
	}
	if (ArrowColorMaterial)
	{
		ArrowColorMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(ArrowColor));
		if (GetMaterial(0) != ArrowColorMaterial)
		{
			SetMaterial(0, ArrowColorMaterial);
		}
	}

	UpdateBounds();
	MarkRenderStateDirty();
}

void USnapDynamicMeshComponent::SetCylinderParams(float InRadius, float InLength)
{
	Shape = ESnapDynamicMeshShape::Cylinder;
	CylinderRadius = FMath::Max(InRadius, 0.25f);
	CylinderLength = FMath::Max(InLength, 0.25f);
	UpdateBounds();
	MarkRenderStateDirty();
}

FPrimitiveSceneProxy* USnapDynamicMeshComponent::CreateSceneProxy()
{
	UMaterialInterface* Mat = GetMaterial(0);
	if (!Mat)
	{
		Mat = UMaterial::GetDefaultMaterial(MD_Surface);
	}

	return new FSnapDynamicMeshSceneProxy(
		this,
		Shape,
		ArrowSize,
		ArrowColor,
		CylinderRadius,
		CylinderLength,
		Mat);
}

FBoxSphereBounds USnapDynamicMeshComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox LocalBox;
	if (Shape == ESnapDynamicMeshShape::Arrow)
	{
		const float Scale = FMath::Max(ArrowSize, 0.1f);
		const float TotalLen = 25.0f * Scale;
		const float MaxR = 2.6f * Scale;
		LocalBox = FBox(FVector(0.0, -MaxR, -MaxR), FVector(TotalLen, MaxR, MaxR));
	}
	else
	{
		const float SafeRadius = FMath::Max(CylinderRadius, 0.25f);
		const float SafeLength = FMath::Max(CylinderLength, 0.25f);
		LocalBox = FBox(FVector(0.0, -SafeRadius, -SafeRadius), FVector(SafeLength, SafeRadius, SafeRadius));
	}

	return FBoxSphereBounds(LocalBox).TransformBy(LocalToWorld);
}

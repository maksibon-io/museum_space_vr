// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapSocketComponent.h"
#include "PointSnap.h"
#include "PointSnapWorldSubsystem.h"
#include "SnapControllerComponent.h"
#include "SnapDynamicMeshComponent.h"
#include "SnapPhysicsHelper.h"
#include "PointSnapSettings.h"
#include "SnapInteractionMatrix.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Haptics/HapticFeedbackEffect_Base.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

USnapSocketComponent::USnapSocketComponent()
{
#if WITH_EDITOR
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = true;
#else
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
#endif
	bAutoActivate = true;
}

const USnapSocketProfile* USnapSocketComponent::GetEffectiveProfile() const
{
	if (SocketProfile)
	{
		return SocketProfile.Get();
	}
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->ResolveEffectiveProfile(nullptr);
	}
	return nullptr;
}

float USnapSocketComponent::GetSnapRadius() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->SnapRadius : 10.0f;
}

float USnapSocketComponent::GetSearchRadius() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->SearchRadius : 20.0f;
}

float USnapSocketComponent::GetAngleToleranceDegrees() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->AngleToleranceDegrees : 45.0f;
}

ESocketRollMode USnapSocketComponent::GetRollMode() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->RollMode : ESocketRollMode::Fixed;
}

int32 USnapSocketComponent::GetRollSnapSteps() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->RollSnapSteps : 4;
}

ESnapGhostMode USnapSocketComponent::GetGhostMode() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->GhostMode : ESnapGhostMode::Cylinder;
}

float USnapSocketComponent::GetConnectorCylinderRadius() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->ConnectorCylinderRadius : 2.0f;
}

float USnapSocketComponent::GetConnectorCylinderLength() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->ConnectorCylinderLength : 4.0f;
}

UMaterialInterface* USnapSocketComponent::GetGhostMaterial() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->GhostMaterial.Get() : nullptr;
}

UMaterialInterface* USnapSocketComponent::GetReadyToSnapMaterial() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->ReadyToSnapMaterial.Get() : nullptr;
}

float USnapSocketComponent::GetGhostScale() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	return Profile ? Profile->GhostScale : 1.0f;
}

ESocketRole USnapSocketComponent::GetEffectiveRole() const
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	const bool bDirectional = Profile ? Profile->bIsDirectional : bIsDirectional;
	if (!bDirectional)
	{
		return ESocketRole::Bidirectional;
	}
	return (SocketRole == ESocketRole::Bidirectional) ? ESocketRole::Receiver : SocketRole;
}

void USnapSocketComponent::SyncWithProfile()
{
	const USnapSocketProfile* Profile = GetEffectiveProfile();
	if (!Profile)
	{
		return;
	}

	bIsDirectional = Profile->bIsDirectional;
	bCanPreviewCylinderGhost = (Profile->GhostMode == ESnapGhostMode::Cylinder);
	if (!bIsDirectional)
	{
		SocketRole = ESocketRole::Bidirectional;
	}
	else if (SocketRole == ESocketRole::Bidirectional)
	{
		SocketRole = ESocketRole::Receiver;
	}
}

void USnapSocketComponent::OnComponentCreated()
{
	Super::OnComponentCreated();

	if (!SocketProfile)
	{
		if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
		{
			SocketProfile = const_cast<USnapSocketProfile*>(Settings->ResolveEffectiveProfile(nullptr));
			SyncWithProfile();
		}
	}
}

void USnapSocketComponent::OnRegister()
{
	Super::OnRegister();

	SyncWithProfile();

	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		if (UPointSnapWorldSubsystem* Subsystem = GetWorld()->GetSubsystem<UPointSnapWorldSubsystem>())
		{
			Subsystem->RegisterSocket(this);
		}
		SetComponentTickEnabled(false);
	}
#if WITH_EDITOR
	else if (GetWorld() && !GetWorld()->IsGameWorld() && (!IsRunningCommandlet() || GIsAutomationTesting))
	{
		SetComponentTickEnabled(true);
		UpdateEditorVisualizer();
	}
#endif
}

void USnapSocketComponent::OnUnregister()
{
	if (bIsOccupied)
	{
		Unsnap();
	}

	if (UWorld* World = GetWorld())
	{
		if (UPointSnapWorldSubsystem* Subsystem = World->GetSubsystem<UPointSnapWorldSubsystem>())
		{
			Subsystem->UnregisterSocket(this);
		}
	}

#if WITH_EDITOR
	if (EditorArrowMesh)
	{
		EditorArrowMesh->DestroyComponent();
		EditorArrowMesh = nullptr;
	}
	if (EditorCylinderMesh)
	{
		EditorCylinderMesh->DestroyComponent();
		EditorCylinderMesh = nullptr;
	}
	CleanUpStaleVisualizerComponents();
#endif

	Super::OnUnregister();
}

void USnapSocketComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		DrawEditorGizmos();
	}
#endif
}

#if WITH_EDITOR
void USnapSocketComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	if (EditorArrowMesh)
	{
		EditorArrowMesh->DestroyComponent();
		EditorArrowMesh = nullptr;
	}
	if (EditorCylinderMesh)
	{
		EditorCylinderMesh->DestroyComponent();
		EditorCylinderMesh = nullptr;
	}
	CleanUpStaleVisualizerComponents();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void USnapSocketComponent::CleanUpStaleVisualizerComponents()
{
	if (AActor* MyOwner = GetOwner())
	{
		TArray<UActorComponent*> Comps = MyOwner->GetComponents().Array();
		for (UActorComponent* Comp : Comps)
		{
			if (!Comp || Comp == EditorArrowMesh || Comp == EditorCylinderMesh)
			{
				continue;
			}

			if (USnapDynamicMeshComponent* DynMesh = Cast<USnapDynamicMeshComponent>(Comp))
			{
				USceneComponent* Parent = DynMesh->GetAttachParent();
				const bool bIsOrphanOrSameSocket =
					!Parent ||
					!Parent->IsRegistered() ||
					Parent == this ||
					Parent->GetFName() == GetFName();

				if (bIsOrphanOrSameSocket)
				{
					DynMesh->DestroyComponent();
				}
				continue;
			}

			if (Comp->ComponentTags.Contains(FName("PointSnap_EditorCylinder")) ||
			    Comp->ComponentTags.Contains(FName("PointSnap_EditorArrow")) ||
			    Comp->GetName().Contains(TEXT("PointSnap_EditorCylinder")) ||
			    Comp->GetName().Contains(TEXT("PointSnap_EditorArrow")))
			{
				Comp->DestroyComponent();
			}
		}
	}
}

void USnapSocketComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropName = PropertyChangedEvent.GetPropertyName();

	if (PropName == GET_MEMBER_NAME_CHECKED(USnapSocketComponent, SocketProfile))
	{
		SyncWithProfile();
	}
	else if (PropName == GET_MEMBER_NAME_CHECKED(USnapSocketComponent, SocketRole))
	{
		if (bIsDirectional && SocketRole == ESocketRole::Bidirectional)
		{
			SocketRole = ESocketRole::Receiver;
		}
	}

	UpdateEditorVisualizer();
}

void USnapSocketComponent::DrawEditorGizmos()
{
	if (!GetWorld() || (IsRunningCommandlet() && !GIsAutomationTesting))
	{
		return;
	}

	const FVector Location = GetComponentLocation();
	const FVector Forward = GetForwardVector();
	const FVector Right = GetRightVector();
	const FVector Up = GetUpVector();

	const float SearchRad = GetSearchRadius();
	const float SnapRad = GetSnapRadius();
	const float AngleTol = GetAngleToleranceDegrees();
	const ESnapGhostMode EffGhostMode = GetGhostMode();
	const float CylRad = GetConnectorCylinderRadius();
	const float CylLen = GetConnectorCylinderLength();
	const float EffGhostScale = GetGhostScale();
	UMaterialInterface* GhostMat = GetGhostMaterial();
	const ESocketRollMode EffRollMode = GetRollMode();
	const int32 EffRollSteps = GetRollSnapSteps();

	const bool bShouldDrawArrow = bDrawArrow && ArrowSize > 0.0f;
	const bool bShouldDrawCyl = bShowGhost && EffGhostMode == ESnapGhostMode::Cylinder && CylRad > 0.0f && CylLen > 0.0f;

	if ((!EditorArrowMesh && bShouldDrawArrow) ||
	    (!EditorCylinderMesh && bShouldDrawCyl) ||
	    bLastDrawArrow != bDrawArrow ||
	    !FMath::IsNearlyEqual(LastArrowSize, ArrowSize) ||
	    LastArrowColor != ArrowColor ||
	    bLastShowGhost != bShowGhost ||
	    LastGhostMode != EffGhostMode ||
	    !FMath::IsNearlyEqual(LastCylRadius, CylRad) ||
	    !FMath::IsNearlyEqual(LastCylLength, CylLen) ||
	    !FMath::IsNearlyEqual(LastGhostScale, EffGhostScale) ||
	    LastGhostMaterial.Get() != GhostMat)
	{
		UpdateEditorVisualizer();
	}

	// 3. Search Radius Sphere (Cyan)
	if (bDrawSearchRadius && SearchRad > 0.0f)
	{
		DrawDebugSphere(GetWorld(), Location, SearchRad, 24, FColor(0, 180, 255, 200), false, -1.0f, 0, 1.2f);
	}

	// 4. Snap Radius Sphere (Golden Yellow)
	if (bDrawSnapRadius && SnapRad > 0.0f)
	{
		DrawDebugSphere(GetWorld(), Location, SnapRad, 20, FColor(255, 190, 0, 220), false, -1.0f, 0, 1.5f);
	}

	// 5. Angle Tolerance Cone (Emerald Green)
	if (bDrawAngleToleranceCone && AngleTol > 0.0f)
	{
		const float ConeLength = FMath::Max(SearchRad, 25.0f);
		const FColor Color = FColor(0, 230, 120, 200);
		const float Thickness = 1.2f;

		const float HalfAngleDeg = FMath::Clamp(AngleTol, 1.0f, 90.0f);
		const float HalfAngleRad = FMath::DegreesToRadians(HalfAngleDeg);
		const float CosTheta = FMath::Cos(HalfAngleRad);
		const float SinTheta = FMath::Sin(HalfAngleRad);

		const int32 NumSides = 24;
		const int32 NumRays = 8;
		FVector PrevPoint = FVector::ZeroVector;
		FVector FirstPoint = FVector::ZeroVector;

		for (int32 i = 0; i < NumSides; ++i)
		{
			const float Phi = (2.0f * UE_PI * static_cast<float>(i)) / static_cast<float>(NumSides);
			const FVector RadialDir = (Right * FMath::Cos(Phi)) + (Up * FMath::Sin(Phi));
			const FVector PointOnCone = Location + ConeLength * ((Forward * CosTheta) + (RadialDir * SinTheta));

			if (i == 0)
			{
				FirstPoint = PointOnCone;
			}
			else
			{
				DrawDebugLine(GetWorld(), PrevPoint, PointOnCone, Color, false, -1.0f, 0, Thickness);
			}
			PrevPoint = PointOnCone;

			if (i % (NumSides / NumRays) == 0)
			{
				DrawDebugLine(GetWorld(), Location, PointOnCone, Color, false, -1.0f, 0, Thickness);
			}
		}
		DrawDebugLine(GetWorld(), PrevPoint, FirstPoint, Color, false, -1.0f, 0, Thickness);
		DrawDebugLine(GetWorld(), Location, Location + (Forward * ConeLength), Color, false, -1.0f, 0, Thickness * 1.5f);
	}

	// 6. Stepped Roll Angle Marks
	if (bDrawAngleToleranceCone && EffRollMode == ESocketRollMode::Stepped && EffRollSteps >= 2)
	{
		const float RingRadius = CylRad > 0.0f ? (CylRad * 1.5f) : 6.0f;
		const float StepAngleRad = (2.0f * UE_PI) / static_cast<float>(EffRollSteps);
		const FColor StepColor = FColor(255, 100, 200, 220);

		for (int32 Step = 0; Step < EffRollSteps; ++Step)
		{
			const float Angle = Step * StepAngleRad;
			const FVector RadialDir = (Right * FMath::Cos(Angle)) + (Up * FMath::Sin(Angle));
			DrawDebugLine(GetWorld(), Location, Location + (RadialDir * RingRadius), StepColor, false, -1.0f, 0, 1.2f);
		}
	}
}

void USnapSocketComponent::UpdateEditorVisualizer()
{
	CleanUpStaleVisualizerComponents();

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || World->IsGameWorld() || (IsRunningCommandlet() && !GIsAutomationTesting))
	{
		if (EditorArrowMesh)
		{
			EditorArrowMesh->SetVisibility(false);
		}
		if (EditorCylinderMesh)
		{
			EditorCylinderMesh->SetVisibility(false);
		}
		return;
	}

	// Reuse existing attached USnapDynamicMeshComponents by tag so Blueprint reconstruction never duplicates meshes
	TArray<USnapDynamicMeshComponent*> ExistingMeshes;
	Owner->GetComponents<USnapDynamicMeshComponent>(ExistingMeshes);
	for (USnapDynamicMeshComponent* Existing : ExistingMeshes)
	{
		if (Existing && Existing->GetAttachParent() == this)
		{
			if (Existing->ComponentTags.Contains(FName(TEXT("PointSnap_EditorCylinder"))))
			{
				if (!EditorCylinderMesh)
				{
					EditorCylinderMesh = Existing;
				}
				else if (Existing != EditorCylinderMesh)
				{
					Existing->DestroyComponent();
				}
			}
			else
			{
				if (!EditorArrowMesh)
				{
					EditorArrowMesh = Existing;
				}
				else if (Existing != EditorArrowMesh)
				{
					Existing->DestroyComponent();
				}
			}
		}
	}

	const bool bShouldShowArrow = bDrawArrow && ArrowSize > 0.0f;
	if (bShouldShowArrow)
	{
		if (!EditorArrowMesh)
		{
			EditorArrowMesh = NewObject<USnapDynamicMeshComponent>(Owner, NAME_None, RF_Transient);
			if (EditorArrowMesh)
			{
				EditorArrowMesh->bIsEditorOnly = true;
				EditorArrowMesh->ComponentTags.AddUnique(FName(TEXT("PointSnap_EditorArrow")));
				EditorArrowMesh->SetupAttachment(this);
				EditorArrowMesh->RegisterComponent();
			}
		}

		if (EditorArrowMesh)
		{
			EditorArrowMesh->SetUsingAbsoluteScale(true);
			EditorArrowMesh->SetWorldScale3D(FVector::OneVector);
			EditorArrowMesh->SetArrowParams(ArrowSize, ArrowColor);
			EditorArrowMesh->SetVisibility(true);
		}
	}
	else if (EditorArrowMesh)
	{
		EditorArrowMesh->SetVisibility(false);
	}

	const ESnapGhostMode EffGhostMode = GetGhostMode();
	const float CylRad = GetConnectorCylinderRadius();
	const float CylLen = GetConnectorCylinderLength();
	const float EffGhostScale = GetGhostScale();
	UMaterialInterface* GhostMat = GetGhostMaterial();
	const bool bShouldShowCyl = bShowGhost && EffGhostMode == ESnapGhostMode::Cylinder && CylRad > 0.0f && CylLen > 0.0f;

	if (bShouldShowCyl)
	{
		if (!EditorCylinderMesh)
		{
			EditorCylinderMesh = NewObject<USnapDynamicMeshComponent>(Owner, NAME_None, RF_Transient);
			if (EditorCylinderMesh)
			{
				EditorCylinderMesh->bIsEditorOnly = true;
				EditorCylinderMesh->ComponentTags.AddUnique(FName(TEXT("PointSnap_EditorCylinder")));
				EditorCylinderMesh->SetupAttachment(this);
				EditorCylinderMesh->RegisterComponent();
			}
		}

		if (EditorCylinderMesh)
		{
			EditorCylinderMesh->SetCylinderParams(CylRad, CylLen);
			EditorCylinderMesh->SetUsingAbsoluteScale(true);
			EditorCylinderMesh->SetWorldScale3D(FVector(EffGhostScale));
			UMaterialInterface* EffectiveMat = GhostMat;
			if (!EffectiveMat)
			{
				EffectiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/PointSnap/M_SnapGhost.M_SnapGhost"));
			}
			if (EffectiveMat && EditorCylinderMesh->GetMaterial(0) != EffectiveMat)
			{
				EditorCylinderMesh->SetMaterial(0, EffectiveMat);
			}
			EditorCylinderMesh->SetVisibility(true);
		}
	}
	else if (EditorCylinderMesh)
	{
		EditorCylinderMesh->SetVisibility(false);
	}

	bLastDrawArrow = bDrawArrow;
	LastArrowSize = ArrowSize;
	LastArrowColor = ArrowColor;
	bLastShowGhost = bShowGhost;
	LastGhostMode = EffGhostMode;
	LastCylRadius = CylRad;
	LastCylLength = CylLen;
	LastGhostScale = EffGhostScale;
	LastGhostMaterial = GhostMat;
}
#endif

void USnapSocketComponent::PlaySnapCompletedFeedback(const USnapSocketComponent* PartnerSocket)
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}

	USoundBase* SoundToPlay = nullptr;
	UHapticFeedbackEffect_Base* HapticToPlay = nullptr;

	const USnapSocketProfile* MyProfile = GetEffectiveProfile();
	const USnapSocketProfile* PartnerProfile = PartnerSocket ? PartnerSocket->GetEffectiveProfile() : MyProfile;

	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		if (const FSnapPairInteractionRule* Rule = Settings->FindInteractionRule(MyProfile, PartnerProfile))
		{
			SoundToPlay = Rule->SnapSound;
			HapticToPlay = Rule->SnapHaptic;
		}
	}

	if (!SoundToPlay && MyProfile)
	{
		SoundToPlay = MyProfile->DefaultSnapSound;
	}
	if (!HapticToPlay && MyProfile)
	{
		HapticToPlay = MyProfile->DefaultSnapHaptic;
	}

	if (SoundToPlay)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SoundToPlay, GetComponentLocation());
	}
	if (HapticToPlay)
	{
		PlayHapticFeedback(HapticToPlay);
	}
}

void USnapSocketComponent::PlaySnapDetachedFeedback(const USnapSocketComponent* PartnerSocket)
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}

	USoundBase* SoundToPlay = nullptr;
	UHapticFeedbackEffect_Base* HapticToPlay = nullptr;

	const USnapSocketProfile* MyProfile = GetEffectiveProfile();
	const USnapSocketProfile* PartnerProfile = PartnerSocket ? PartnerSocket->GetEffectiveProfile() : MyProfile;

	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		if (const FSnapPairInteractionRule* Rule = Settings->FindInteractionRule(MyProfile, PartnerProfile))
		{
			SoundToPlay = Rule->DetachSound;
			HapticToPlay = Rule->DetachHaptic;
		}
	}

	if (!SoundToPlay && MyProfile)
	{
		SoundToPlay = MyProfile->DefaultDetachSound;
	}
	if (!HapticToPlay && MyProfile)
	{
		HapticToPlay = MyProfile->DefaultDetachHaptic;
	}

	if (SoundToPlay)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SoundToPlay, GetComponentLocation());
	}
	if (HapticToPlay)
	{
		PlayHapticFeedback(HapticToPlay);
	}
}

void USnapSocketComponent::PlayHapticFeedback(UHapticFeedbackEffect_Base* HapticEffect)
{
	if (!HapticEffect || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}

	EControllerHand HandToVibrate = EControllerHand::AnyHand;
	if (AActor* MyOwner = GetOwner())
	{
		if (USnapControllerComponent* Ctrl = MyOwner->FindComponentByClass<USnapControllerComponent>())
		{
			if (Ctrl->bIsHeld)
			{
				const FString HandStr = Ctrl->HoldingHandSource.ToString();
				if (HandStr.Contains(TEXT("Left"), ESearchCase::IgnoreCase))
				{
					HandToVibrate = EControllerHand::Left;
				}
				else if (HandStr.Contains(TEXT("Right"), ESearchCase::IgnoreCase))
				{
					HandToVibrate = EControllerHand::Right;
				}
			}
		}
	}

	if (HandToVibrate == EControllerHand::AnyHand)
	{
		PC->PlayHapticEffect(HapticEffect, EControllerHand::Left, 1.0f, false);
		PC->PlayHapticEffect(HapticEffect, EControllerHand::Right, 1.0f, false);
	}
	else
	{
		PC->PlayHapticEffect(HapticEffect, HandToVibrate, 1.0f, false);
	}
}

bool USnapSocketComponent::IsCompatibleWith(const USnapSocketComponent* OtherSocket) const
{
	if (!OtherSocket || OtherSocket == this || bIsOccupied || OtherSocket->bIsOccupied)
	{
		return false;
	}

	AActor* MyRoot = FSnapPhysicsHelper::GetNonPawnAttachmentRootActor(this);
	AActor* OtherRoot = FSnapPhysicsHelper::GetNonPawnAttachmentRootActor(OtherSocket);
	if (MyRoot && MyRoot == OtherRoot)
	{
		return false;
	}

	const ESocketRole MyEffectiveRole = GetEffectiveRole();
	const ESocketRole OtherEffectiveRole = OtherSocket->GetEffectiveRole();

	if (MyEffectiveRole == ESocketRole::Receiver && OtherEffectiveRole == ESocketRole::Receiver)
	{
		return false;
	}
	if (MyEffectiveRole == ESocketRole::Plug && OtherEffectiveRole == ESocketRole::Plug)
	{
		return false;
	}

	const USnapSocketProfile* MyProfile = GetEffectiveProfile();
	const USnapSocketProfile* OtherProfile = OtherSocket->GetEffectiveProfile();

	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		return Settings->AreProfilesCompatible(MyProfile, OtherProfile);
	}

	return MyProfile && MyProfile == OtherProfile;
}

bool USnapSocketComponent::IsFacing(const USnapSocketComponent* OtherSocket) const
{
	if (!OtherSocket)
	{
		return false;
	}

	const float EffectiveTolerance = FMath::Max(GetAngleToleranceDegrees(), OtherSocket->GetAngleToleranceDegrees());
	const float Dot = FVector::DotProduct(GetForwardVector(), OtherSocket->GetForwardVector());
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(180.0f - EffectiveTolerance));

	return Dot <= MinDot;
}

FTransform USnapSocketComponent::CalculateDockingActorTransform(const USnapSocketComponent* TargetSocket) const
{
	return CalculateDockingActorTransformForActor(TargetSocket, GetOwner());
}

FTransform USnapSocketComponent::CalculateDockingActorTransformForActor(const USnapSocketComponent* TargetSocket, const AActor* MovingActor) const
{
	const AActor* EffectiveActor = MovingActor ? MovingActor : GetOwner();
	if (!TargetSocket || !EffectiveActor)
	{
		return FTransform::Identity;
	}

	FQuat TargetDockSocketQuat = (TargetSocket->GetComponentQuat() * FQuat(FVector::UpVector, UE_PI)).GetNormalized();
	const FVector TargetDockSocketLoc = TargetSocket->GetComponentLocation();

	ESocketRollMode EffectiveRollMode = ESocketRollMode::Fixed;
	int32 EffectiveSteps = 4;

	const ESocketRollMode MyRoll = GetRollMode();
	const ESocketRollMode TargetRoll = TargetSocket->GetRollMode();

	if (MyRoll == ESocketRollMode::Free360 || TargetRoll == ESocketRollMode::Free360)
	{
		EffectiveRollMode = ESocketRollMode::Free360;
	}
	else if (MyRoll == ESocketRollMode::Stepped)
	{
		EffectiveRollMode = ESocketRollMode::Stepped;
		EffectiveSteps = FMath::Max(GetRollSnapSteps(), 2);
	}
	else if (TargetRoll == ESocketRollMode::Stepped)
	{
		EffectiveRollMode = ESocketRollMode::Stepped;
		EffectiveSteps = FMath::Max(TargetSocket->GetRollSnapSteps(), 2);
	}

	if (EffectiveRollMode != ESocketRollMode::Fixed)
	{
		const FVector BaseUp = TargetDockSocketQuat.GetAxisZ();
		const FVector RollOrthoUp = (TargetDockSocketQuat * FQuat(FVector::ForwardVector, UE_HALF_PI)).GetAxisZ();
		const FVector CurrentUp = GetComponentQuat().GetAxisZ();

		const float SinRoll = FVector::DotProduct(CurrentUp, RollOrthoUp);
		const float CosRoll = FVector::DotProduct(CurrentUp, BaseUp);

		if ((SinRoll * SinRoll + CosRoll * CosRoll) > 1e-4f)
		{
			float RollAngleRad = FMath::Atan2(SinRoll, CosRoll);
			if (EffectiveRollMode == ESocketRollMode::Stepped)
			{
				const float StepRad = (2.0f * UE_PI) / static_cast<float>(EffectiveSteps);
				RollAngleRad = FMath::RoundToFloat(RollAngleRad / StepRad) * StepRad;
			}
			TargetDockSocketQuat = (TargetDockSocketQuat * FQuat(FVector::ForwardVector, RollAngleRad)).GetNormalized();
		}
	}

	const FQuat ActorQuat = EffectiveActor->GetActorQuat();
	const FVector ActorLoc = EffectiveActor->GetActorLocation();
	const FVector ActorScale = EffectiveActor->GetActorScale3D();

	const FQuat SocketRelQuat = (ActorQuat.Inverse() * GetComponentQuat()).GetNormalized();
	const FVector SocketLocalScaledOffset = ActorQuat.UnrotateVector(GetComponentLocation() - ActorLoc);

	const FQuat NewActorQuat = (TargetDockSocketQuat * SocketRelQuat.Inverse()).GetNormalized();
	const FVector NewActorLoc = TargetDockSocketLoc - NewActorQuat.RotateVector(SocketLocalScaledOffset);

	return FTransform(NewActorQuat, NewActorLoc, ActorScale);
}

void USnapSocketComponent::SnapTo(USnapSocketComponent* TargetSocket)
{
	if (!TargetSocket)
	{
		return;
	}

	bIsOccupied = true;
	ConnectedComponent = TargetSocket;

	TargetSocket->bIsOccupied = true;
	TargetSocket->ConnectedComponent = this;

	if (AActor* MyOwner = GetOwner())
	{
		if (USnapControllerComponent* MyCtrl = MyOwner->FindComponentByClass<USnapControllerComponent>())
		{
			MyCtrl->bIsSnapped = true;
		}
	}
	if (AActor* OtherOwner = TargetSocket->GetOwner())
	{
		if (USnapControllerComponent* OtherCtrl = OtherOwner->FindComponentByClass<USnapControllerComponent>())
		{
			OtherCtrl->bIsSnapped = true;
		}
	}

	USnapSocketComponent* SoundHost = (TargetSocket->GetEffectiveRole() == ESocketRole::Receiver) ? TargetSocket : this;
	SoundHost->PlaySnapCompletedFeedback(SoundHost == this ? TargetSocket : this);

	USnapSocketComponent* OtherHapticHost = (SoundHost == this) ? TargetSocket : this;
	if (const UPointSnapSettings* Settings = UPointSnapSettings::Get())
	{
		UHapticFeedbackEffect_Base* Haptic = nullptr;
		if (const FSnapPairInteractionRule* Rule = Settings->FindInteractionRule(GetEffectiveProfile(), TargetSocket->GetEffectiveProfile()))
		{
			Haptic = Rule->SnapHaptic;
		}
		if (!Haptic)
		{
			if (const USnapSocketProfile* OtherProfile = OtherHapticHost->GetEffectiveProfile())
			{
				Haptic = OtherProfile->DefaultSnapHaptic;
			}
		}
		if (Haptic)
		{
			OtherHapticHost->PlayHapticFeedback(Haptic);
		}
	}

	OnSnapSocketConnected.Broadcast(TargetSocket);
	TargetSocket->OnSnapSocketConnected.Broadcast(this);
}

void USnapSocketComponent::Unsnap()
{
	USnapSocketComponent* Other = ConnectedComponent.Get();

	bIsOccupied = false;
	ConnectedComponent = nullptr;

	PlaySnapDetachedFeedback(Other);

	OnSnapSocketDisconnected.Broadcast();

	if (AActor* MyOwner = GetOwner())
	{
		if (USnapControllerComponent* MyCtrl = MyOwner->FindComponentByClass<USnapControllerComponent>())
		{
			MyCtrl->bIsSnapped = MyCtrl->HasOccupiedSockets();
		}
	}

	if (IsValid(Other))
	{
		Other->bIsOccupied = false;
		Other->ConnectedComponent = nullptr;
		Other->OnSnapSocketDisconnected.Broadcast();

		if (AActor* OtherOwner = Other->GetOwner())
		{
			if (USnapControllerComponent* OtherCtrl = OtherOwner->FindComponentByClass<USnapControllerComponent>())
			{
				OtherCtrl->bIsSnapped = OtherCtrl->HasOccupiedSockets();
			}
		}
	}
}

void USnapSocketComponent::CopySettingsFrom(const USnapSocketComponent* OtherSocket)
{
	if (!OtherSocket || OtherSocket == this)
	{
		return;
	}

#if WITH_EDITOR
	Modify();
#endif

	SocketProfile = OtherSocket->SocketProfile;
	bIsDirectional = OtherSocket->bIsDirectional;
	SocketRole = OtherSocket->SocketRole;

	bShowGhost = OtherSocket->bShowGhost;
	bDrawArrow = OtherSocket->bDrawArrow;
	ArrowSize = OtherSocket->ArrowSize;
	ArrowColor = OtherSocket->ArrowColor;
	bDrawSearchRadius = OtherSocket->bDrawSearchRadius;
	bDrawSnapRadius = OtherSocket->bDrawSnapRadius;
	bDrawAngleToleranceCone = OtherSocket->bDrawAngleToleranceCone;

	SyncWithProfile();

#if WITH_EDITOR
	CleanUpStaleVisualizerComponents();
	UpdateEditorVisualizer();
#endif

	UE_LOG(LogPointSnap, Log, TEXT("USnapSocketComponent: Successfully copied settings from '%s' to '%s'"),
		*OtherSocket->GetName(), *GetName());
}

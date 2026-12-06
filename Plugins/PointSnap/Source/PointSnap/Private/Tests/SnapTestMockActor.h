// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "SnapAssemblyPartInterface.h"
#include "SnapGrabbableInterface.h"
#include "SnapTestMockActor.generated.h"

/** Internal test mock grab component mimicking VRTemplate BP_GrabComponent's bIsHeld property */
UCLASS(NotBlueprintable, Hidden)
class USnapTestMockGrabComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab")
	bool bIsHeld = false;
};

/** Internal test mock grab component implementing formal ISnapGrabbableInterface */
UCLASS(NotBlueprintable, Hidden)
class USnapTestInterfaceGrabComponent : public UActorComponent, public ISnapGrabbableInterface
{
	GENERATED_BODY()

public:
	bool bGrabbed = false;
	FName GrabbingHand = NAME_None;
	TWeakObjectPtr<USceneComponent> AttachTarget = nullptr;

	virtual bool IsSnapGrabbed_Implementation() const override { return bGrabbed; }
	virtual FName GetSnapGrabbingHand_Implementation() const override { return GrabbingHand; }
	virtual USceneComponent* GetSnapGrabAttachComponent_Implementation() const override { return AttachTarget.Get(); }
};

/** Internal test mock actor implementing ISnapGrabbableInterface directly */
UCLASS(NotBlueprintable, NotPlaceable, Hidden)
class ASnapTestGrabbableActor : public AActor, public ISnapGrabbableInterface
{
	GENERATED_BODY()

public:
	ASnapTestGrabbableActor()
	{
		PrimaryActorTick.bCanEverTick = false;
		USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
		SetRootComponent(Root);
	}

	bool bGrabbed = false;
	FName GrabbingHand = NAME_None;
	TWeakObjectPtr<USceneComponent> AttachTarget = nullptr;

	virtual bool IsSnapGrabbed_Implementation() const override { return bGrabbed; }
	virtual FName GetSnapGrabbingHand_Implementation() const override { return GrabbingHand; }
	virtual USceneComponent* GetSnapGrabAttachComponent_Implementation() const override { return AttachTarget.Get(); }
};

/** Internal test mock actor implementing ISnapAssemblyPartInterface (kept out of Public/ Content Browser) */
UCLASS(NotBlueprintable, NotPlaceable, Hidden)
class ASnapTestMockActor : public AActor, public ISnapAssemblyPartInterface
{
	GENERATED_BODY()

public:
	ASnapTestMockActor()
	{
		PrimaryActorTick.bCanEverTick = false;
	}

	virtual bool OnReceiveAssemblySignal_Implementation(FName SignalName, float SignalStrength, UObject* Payload) override
	{
		ReceivedSignalCount++;
		LastSignalName = SignalName;
		LastSignalStrength = SignalStrength;
		LastPayload = Payload;

		if (CustomSignalHandler)
		{
			CustomSignalHandler(this, SignalName, SignalStrength, Payload);
		}

		return bAcceptSignalReturn;
	}

	UFUNCTION()
	void HandleSubAssemblyCompleted(AActor* SubAssemblyActor, const TArray<AActor*>& ConnectedParts)
	{
		++SubAssemblyCompletedCount;
		LastCompletedSubAssemblyActor = SubAssemblyActor;
	}

	UFUNCTION()
	void HandleFullAssemblyCompleted(AActor* RootAssemblyActor, const TArray<AActor*>& AllConnectedParts)
	{
		++FullAssemblyCompletedCount;
		LastCompletedRootActor = RootAssemblyActor;
	}

	UFUNCTION()
	void HandleAssemblyBroken(AActor* RootActor, AActor* DetachedPart)
	{
		++AssemblyBrokenCount;
		LastBrokenRootActor = RootActor;
		LastBrokenDetachedPart = DetachedPart;
	}

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Signal")
	int32 ReceivedSignalCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Signal")
	FName LastSignalName = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Signal")
	float LastSignalStrength = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Signal")
	TWeakObjectPtr<UObject> LastPayload = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Signal")
	bool bAcceptSignalReturn = true;

	int32 SubAssemblyCompletedCount = 0;
	int32 FullAssemblyCompletedCount = 0;
	int32 AssemblyBrokenCount = 0;
	TWeakObjectPtr<AActor> LastCompletedSubAssemblyActor = nullptr;
	TWeakObjectPtr<AActor> LastCompletedRootActor = nullptr;
	TWeakObjectPtr<AActor> LastBrokenRootActor = nullptr;
	TWeakObjectPtr<AActor> LastBrokenDetachedPart = nullptr;

	TFunction<void(ASnapTestMockActor*, FName, float, UObject*)> CustomSignalHandler;
};

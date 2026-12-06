// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapGrabBridge.h"
#include "SnapControllerComponent.h"
#include "SnapGrabbableInterface.h"
#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "UObject/UnrealType.h"

void FSnapGrabBridge::Refresh(AActor* OwnerActor, const UActorComponent* IgnoreComponent)
{
	CachedEntries.Reset();
	if (!IsValid(OwnerActor))
	{
		return;
	}

	TArray<UActorComponent*> Components;
	OwnerActor->GetComponents(Components);
	for (UActorComponent* Comp : Components)
	{
		if (!IsValid(Comp) || Comp == IgnoreComponent || Comp->IsA<USnapControllerComponent>())
		{
			continue;
		}

		UClass* CompClass = Comp->GetClass();
		const bool bImplementsInterface = CompClass->ImplementsInterface(USnapGrabbableInterface::StaticClass());
		const FBoolProperty* IsHeldProp = bImplementsInterface
			? nullptr
			: CastField<FBoolProperty>(CompClass->FindPropertyByName(TEXT("bIsHeld")));

		if (bImplementsInterface || IsHeldProp != nullptr || Comp->GetName().Contains(TEXT("Grab")))
		{
			FCachedGrabEntry Entry;
			Entry.Component = Comp;
			Entry.bImplementsInterface = bImplementsInterface;
			Entry.IsHeldProp = IsHeldProp;
			if (!bImplementsInterface)
			{
				Entry.GetHeldByHandFunc = Comp->FindFunction(TEXT("GetHeldByHand"));
				Entry.MotionControllerProp = CastField<FObjectProperty>(CompClass->FindPropertyByName(TEXT("motionControllerRef")));
			}
			CachedEntries.Add(Entry);
		}
	}
}

const FSnapGrabBridge::FCachedGrabEntry* FSnapGrabBridge::FindActiveEntry() const
{
	for (const FCachedGrabEntry& Entry : CachedEntries)
	{
		UActorComponent* Comp = Entry.Component.Get();
		if (!IsValid(Comp))
		{
			continue;
		}

		if (Entry.bImplementsInterface)
		{
			if (ISnapGrabbableInterface::Execute_IsSnapGrabbed(Comp))
			{
				return &Entry;
			}
			continue;
		}

		if (Entry.IsHeldProp && Entry.IsHeldProp->GetPropertyValue_InContainer(Comp))
		{
			return &Entry;
		}
	}

	return nullptr;
}

UActorComponent* FSnapGrabBridge::GetActiveGrabComponent() const
{
	const FCachedGrabEntry* Entry = FindActiveEntry();
	return Entry ? Entry->Component.Get() : nullptr;
}

UObject* FSnapGrabBridge::GetActiveGrabObject(AActor* OwnerActor) const
{
	if (IsValid(OwnerActor) && OwnerActor->GetClass()->ImplementsInterface(USnapGrabbableInterface::StaticClass()))
	{
		if (ISnapGrabbableInterface::Execute_IsSnapGrabbed(OwnerActor))
		{
			return OwnerActor;
		}
	}

	return GetActiveGrabComponent();
}

bool FSnapGrabBridge::HasGrabProvider(const AActor* OwnerActor) const
{
	if (IsValid(OwnerActor) && OwnerActor->GetClass()->ImplementsInterface(USnapGrabbableInterface::StaticClass()))
	{
		return true;
	}

	for (const FCachedGrabEntry& Entry : CachedEntries)
	{
		if (Entry.Component.IsValid())
		{
			return true;
		}
	}

	return false;
}

bool FSnapGrabBridge::IsOwnerHeld(AActor* OwnerActor) const
{
	return GetActiveGrabObject(OwnerActor) != nullptr;
}

FName FSnapGrabBridge::DetectHoldingHand(AActor* OwnerActor) const
{
	// 1. Formal ISnapGrabbableInterface on Actor (active first, or fallback if no active component)
	if (IsValid(OwnerActor) && OwnerActor->GetClass()->ImplementsInterface(USnapGrabbableInterface::StaticClass()))
	{
		if (ISnapGrabbableInterface::Execute_IsSnapGrabbed(OwnerActor))
		{
			return ISnapGrabbableInterface::Execute_GetSnapGrabbingHand(OwnerActor);
		}
	}

	const FCachedGrabEntry* Entry = FindActiveEntry();
	if (!Entry)
	{
		if (IsValid(OwnerActor) && OwnerActor->GetClass()->ImplementsInterface(USnapGrabbableInterface::StaticClass()))
		{
			return ISnapGrabbableInterface::Execute_GetSnapGrabbingHand(OwnerActor);
		}
		for (const FCachedGrabEntry& Candidate : CachedEntries)
		{
			if (Candidate.Component.IsValid())
			{
				Entry = &Candidate;
				break;
			}
		}
	}

	if (!Entry)
	{
		return NAME_None;
	}

	UActorComponent* ActiveGrabber = Entry->Component.Get();
	if (!IsValid(ActiveGrabber))
	{
		return NAME_None;
	}

	// 2. Formal ISnapGrabbableInterface on Component
	if (Entry->bImplementsInterface)
	{
		return ISnapGrabbableInterface::Execute_GetSnapGrabbingHand(ActiveGrabber);
	}

	// 3. Cached VR Template BP_GrabComponent::GetHeldByHand()
	if (Entry->GetHeldByHandFunc)
	{
		struct FGetHeldByHandParams
		{
			uint8 ReturnValue;
		};
		FGetHeldByHandParams Params{255};
		ActiveGrabber->ProcessEvent(Entry->GetHeldByHandFunc, &Params);

		if (Params.ReturnValue == 0)
		{
			return FName(TEXT("Left"));
		}
		if (Params.ReturnValue == 1)
		{
			return FName(TEXT("Right"));
		}
	}

	// 4. Cached VR Template motionControllerRef property
	if (Entry->MotionControllerProp)
	{
		if (UObject* MCObj = Entry->MotionControllerProp->GetObjectPropertyValue_InContainer(ActiveGrabber))
		{
			if (const FNameProperty* SourceProp = CastField<FNameProperty>(MCObj->GetClass()->FindPropertyByName(TEXT("MotionSource"))))
			{
				const FName SourceVal = SourceProp->GetPropertyValue_InContainer(MCObj);
				if (!SourceVal.IsNone())
				{
					return SourceVal;
				}
			}

			const FString ObjName = MCObj->GetName();
			if (ObjName.Contains(TEXT("Left"), ESearchCase::IgnoreCase))
			{
				return FName(TEXT("Left"));
			}
			if (ObjName.Contains(TEXT("Right"), ESearchCase::IgnoreCase))
			{
				return FName(TEXT("Right"));
			}
		}
	}

	return NAME_None;
}

USceneComponent* FSnapGrabBridge::GetGrabAttachComponent(AActor* OwnerActor) const
{
	if (IsValid(OwnerActor) && OwnerActor->GetClass()->ImplementsInterface(USnapGrabbableInterface::StaticClass()))
	{
		if (ISnapGrabbableInterface::Execute_IsSnapGrabbed(OwnerActor))
		{
			return ISnapGrabbableInterface::Execute_GetSnapGrabAttachComponent(OwnerActor);
		}
	}

	const FCachedGrabEntry* Entry = FindActiveEntry();
	if (!Entry)
	{
		return nullptr;
	}

	UActorComponent* ActiveGrabber = Entry->Component.Get();
	if (!IsValid(ActiveGrabber))
	{
		return nullptr;
	}

	if (Entry->bImplementsInterface)
	{
		return ISnapGrabbableInterface::Execute_GetSnapGrabAttachComponent(ActiveGrabber);
	}

	if (Entry->MotionControllerProp)
	{
		return Cast<USceneComponent>(Entry->MotionControllerProp->GetObjectPropertyValue_InContainer(ActiveGrabber));
	}

	return nullptr;
}

// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "SnapAssemblyPartInterface.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class USnapAssemblyPartInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * ISnapAssemblyPartInterface
 * Universal signal bus interface for assembly parts.
 */
class POINTSNAP_API ISnapAssemblyPartInterface
{
	GENERATED_BODY()

public:
	/** Called when a signal or impulse is sent through the assembly graph */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="PointSnap|Signal")
	bool OnReceiveAssemblySignal(FName SignalName, float SignalStrength, UObject* Payload);
};

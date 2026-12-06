// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "PointSnapWorldSubsystem.h"
#include "SnapSocketComponent.h"
#include "Engine/World.h"

bool UPointSnapWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld();
}

void UPointSnapWorldSubsystem::Deinitialize()
{
	RegisteredSockets.Reset();
	Super::Deinitialize();
}

void UPointSnapWorldSubsystem::RegisterSocket(USnapSocketComponent* Socket)
{
	if (!IsValid(Socket))
	{
		return;
	}

	const TWeakObjectPtr<USnapSocketComponent> WeakSocket(Socket);
	RegisteredSockets.AddUnique(WeakSocket);
}

void UPointSnapWorldSubsystem::UnregisterSocket(USnapSocketComponent* Socket)
{
	if (!Socket)
	{
		return;
	}

	RegisteredSockets.RemoveAllSwap([Socket](const TWeakObjectPtr<USnapSocketComponent>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Socket;
	});
}

int32 UPointSnapWorldSubsystem::CompactStaleSockets()
{
	return RegisteredSockets.RemoveAllSwap([](const TWeakObjectPtr<USnapSocketComponent>& Entry)
	{
		return !Entry.IsValid();
	});
}

int32 UPointSnapWorldSubsystem::GetRegisteredSocketCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<USnapSocketComponent>& Entry : RegisteredSockets)
	{
		if (Entry.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

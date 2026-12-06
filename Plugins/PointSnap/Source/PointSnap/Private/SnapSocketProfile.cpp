// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapSocketProfile.h"
#include "SnapSocketComponent.h"

#if WITH_EDITOR
#include "UObject/UObjectIterator.h"
#endif

USnapSocketProfile::USnapSocketProfile()
{
}

#if WITH_EDITOR
void USnapSocketProfile::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	SnapRadius = FMath::Max(0.5f, SnapRadius);
	SearchRadius = FMath::Max(SearchRadius, SnapRadius);
	AngleToleranceDegrees = FMath::Clamp(AngleToleranceDegrees, 1.0f, 90.0f);
	RollSnapSteps = FMath::Max(RollSnapSteps, 2);

	for (TObjectIterator<USnapSocketComponent> It; It; ++It)
	{
		USnapSocketComponent* Socket = *It;
		if (Socket && Socket->GetEffectiveProfile() == this)
		{
			Socket->SyncWithProfile();
			Socket->UpdateEditorVisualizer();
			Socket->MarkRenderStateDirty();
		}
	}
}
#endif

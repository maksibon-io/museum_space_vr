#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SnapInteractionMatrix.h"
#include "PointSnapSettings.generated.h"

class USnapSocketProfile;

/**
 * UPointSnapSettings
 * Project-wide settings for PointSnap, including default socket profile, interaction matrix, and inline 2D matrix rules.
 */
UCLASS(Config=Engine, DefaultConfig, meta=(DisplayName="PointSnap"))
class POINTSNAP_API UPointSnapSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPointSnapSettings();

	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }
	virtual FName GetSectionName() const override { return FName(TEXT("PointSnap")); }

	/** Default socket profile assigned/used when a socket component has no explicit SocketProfile */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Defaults")
	TSoftObjectPtr<USnapSocketProfile> DefaultSocketProfile;

	/** Default interpolation duration (seconds) when snapping to a socket unless overridden on controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Defaults", meta=(ClampMin="0.01", ClampMax="3.0", UIMin="0.05", UIMax="1.0"))
	float DefaultSnapDuration = 0.22f;

	/** Default distance (cm) a grabbed part must be pulled from its socket before tension-disassembly triggers. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Defaults", meta=(ClampMin="1.0", ClampMax="200.0", UIMin="5.0", UIMax="60.0"))
	float DefaultDetachTensionDistance = 18.0f;

	/** Default behavior for whether grabbing an attached part picks up the whole assembly unless overridden on controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Defaults")
	bool bDefaultGrabAttachedPartPicksUpAssembly = true;

	/** Default behavior for whether pulling an attached part detaches it unless overridden on controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Defaults")
	bool bDefaultEnableTensionDisassembly = true;

	/** Default behavior for restoring each part's initial physics/collision state on detach unless overridden on controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Defaults")
	bool bDefaultPreserveInitialPhysicsState = true;

	/** Default visibility of snap ghost previews unless overridden on controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Ghost Preview")
	bool bDefaultShowGhostPreview = true;

	/** Whether to display ghost previews for all valid sockets simultaneously rather than only the best candidate. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Ghost Preview")
	bool bShowAllAvailableGhosts = true;

	/** Maximum number of simultaneously visible ghost previews per controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Ghost Preview", meta=(ClampMin="1", ClampMax="32", UIMin="1", UIMax="16"))
	int32 MaxVisibleGhosts = 8;

	/** Maximum search distance (cm) for displaying ghost previews around a held controller. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Ghost Preview", meta=(ClampMin="10.0", ClampMax="2000.0", UIMin="50.0", UIMax="500.0"))
	float GhostPreviewMaxDistance = 250.0f;

	/** Optional external DataAsset interaction matrix. If set, rules from it take precedence. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Interaction Matrix")
	TSoftObjectPtr<USnapInteractionMatrix> DefaultInteractionMatrix;

	/** Registered socket profiles forming the rows and columns of the 2D Interaction Matrix */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Interaction Matrix")
	TArray<TSoftObjectPtr<USnapSocketProfile>> RegisteredProfiles;

	/** Pairwise interaction rules configured in the 2D Matrix */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Interaction Matrix")
	TArray<FSnapPairInteractionRule> InlineRules;

	/** Resolves InProfile or falls back to DefaultSocketProfile if InProfile is null */
	UFUNCTION(BlueprintPure, Category="PointSnap|Profile")
	const USnapSocketProfile* ResolveEffectiveProfile(const USnapSocketProfile* InProfile) const;

	/** Finds an interaction rule between ProfileA and ProfileB (checks DefaultInteractionMatrix first, then InlineRules) */
	const FSnapPairInteractionRule* FindInteractionRule(const USnapSocketProfile* ProfileA, const USnapSocketProfile* ProfileB) const;

	/** Returns true if ProfileA and ProfileB are compatible: identical profiles connect by default unless disabled; different profiles require an enabled rule */
	UFUNCTION(BlueprintPure, Category="PointSnap|Matrix")
	bool AreProfilesCompatible(const USnapSocketProfile* ProfileA, const USnapSocketProfile* ProfileB) const;

	/** Registers a socket profile into RegisteredProfiles if not already present */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Matrix")
	void RegisterProfile(const TSoftObjectPtr<USnapSocketProfile>& Profile);

	/** Finds or creates a mutable rule entry in InlineRules */
	FSnapPairInteractionRule& GetOrCreateRuleMutable(const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB);

	/** Synchronizes RegisteredProfiles from existing rules and USnapSocketProfile assets */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Matrix")
	void SyncProfilesFromRulesAndAssets();

	static const UPointSnapSettings* Get()
	{
		return GetDefault<UPointSnapSettings>();
	}
};

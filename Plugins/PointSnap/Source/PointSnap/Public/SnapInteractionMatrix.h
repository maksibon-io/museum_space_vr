// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SnapInteractionMatrix.generated.h"

class USoundBase;
class UHapticFeedbackEffect_Base;
class USnapSocketProfile;

USTRUCT(BlueprintType)
struct POINTSNAP_API FSnapPairInteractionRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rule")
	TSoftObjectPtr<USnapSocketProfile> ProfileA;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rule")
	TSoftObjectPtr<USnapSocketProfile> ProfileB;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rule")
	bool bCanConnect = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rule", meta=(ClampMin="1.0", UIMin="5.0", UIMax="50.0"))
	float DetachTensionDistance = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Feedback")
	TObjectPtr<USoundBase> SnapSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Feedback")
	TObjectPtr<USoundBase> DetachSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Feedback")
	TObjectPtr<UHapticFeedbackEffect_Base> SnapHaptic = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Feedback")
	TObjectPtr<UHapticFeedbackEffect_Base> DetachHaptic = nullptr;

	bool MatchesPair(const FSoftObjectPath& PathA, const FSoftObjectPath& PathB) const
	{
		const FSoftObjectPath RulePathA = ProfileA.ToSoftObjectPath();
		const FSoftObjectPath RulePathB = ProfileB.ToSoftObjectPath();
		return (RulePathA == PathA && RulePathB == PathB) ||
		       (RulePathA == PathB && RulePathB == PathA);
	}
};

/**
 * USnapInteractionMatrix
 * Centralized 2D compatibility matrix defining interaction rules between different USnapSocketProfile assets.
 */
UCLASS(BlueprintType, meta=(DisplayName="PointSnap Interaction Matrix"))
class POINTSNAP_API USnapInteractionMatrix : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Registered socket profiles forming rows and columns of the 2D matrix */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction Matrix")
	TArray<TSoftObjectPtr<USnapSocketProfile>> RegisteredProfiles;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction Matrix")
	TArray<FSnapPairInteractionRule> Rules;

	/** Registers a socket profile into RegisteredProfiles if not already present */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Matrix")
	void RegisterProfile(const TSoftObjectPtr<USnapSocketProfile>& Profile);

	/** Finds or creates a mutable rule entry for the specified pair of profiles */
	FSnapPairInteractionRule& GetOrCreateRuleMutable(const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB);

	/** Synchronizes RegisteredProfiles from existing rules and USnapSocketProfile assets */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Matrix")
	void SyncProfilesFromRulesAndAssets();

	/** Shared helpers for profile/rule array management (used by both USnapInteractionMatrix and UPointSnapSettings) */
	static void RegisterProfileInArray(TArray<TSoftObjectPtr<USnapSocketProfile>>& Profiles, const TSoftObjectPtr<USnapSocketProfile>& Profile);
	static FSnapPairInteractionRule& GetOrCreateRuleInArray(TArray<TSoftObjectPtr<USnapSocketProfile>>& Profiles, TArray<FSnapPairInteractionRule>& InRules, const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB);
	static void SyncProfilesInArrays(TArray<TSoftObjectPtr<USnapSocketProfile>>& Profiles, TArray<FSnapPairInteractionRule>& InRules);

	/** Checks whether two socket profiles are allowed to dock/interact with each other */
	UFUNCTION(BlueprintPure, Category="PointSnap|Matrix")
	bool CanInteract(const USnapSocketProfile* ProfileA, const USnapSocketProfile* ProfileB) const;

	/** Finds the interaction rule for the specified pair of profiles (order invariant) */
	const FSnapPairInteractionRule* FindRule(const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB) const;

	/** Adds or replaces an interaction rule in the matrix */
	UFUNCTION(BlueprintCallable, Category="PointSnap|Matrix")
	void AddRule(const FSnapPairInteractionRule& Rule);
};

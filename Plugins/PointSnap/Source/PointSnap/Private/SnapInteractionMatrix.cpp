// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapInteractionMatrix.h"
#include "SnapSocketProfile.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#endif

void USnapInteractionMatrix::RegisterProfileInArray(TArray<TSoftObjectPtr<USnapSocketProfile>>& Profiles, const TSoftObjectPtr<USnapSocketProfile>& Profile)
{
	const FSoftObjectPath Path = Profile.ToSoftObjectPath();
	if (!Path.IsNull())
	{
		const bool bAlreadyExists = Profiles.ContainsByPredicate([&Path](const TSoftObjectPtr<USnapSocketProfile>& Existing)
		{
			return Existing.ToSoftObjectPath() == Path;
		});
		if (!bAlreadyExists)
		{
			Profiles.Add(Profile);
		}
	}
}

FSnapPairInteractionRule& USnapInteractionMatrix::GetOrCreateRuleInArray(
	TArray<TSoftObjectPtr<USnapSocketProfile>>& Profiles,
	TArray<FSnapPairInteractionRule>& InRules,
	const TSoftObjectPtr<USnapSocketProfile>& ProfileA,
	const TSoftObjectPtr<USnapSocketProfile>& ProfileB)
{
	RegisterProfileInArray(Profiles, ProfileA);
	RegisterProfileInArray(Profiles, ProfileB);

	const FSoftObjectPath PathA = ProfileA.ToSoftObjectPath();
	const FSoftObjectPath PathB = ProfileB.ToSoftObjectPath();

	for (FSnapPairInteractionRule& Rule : InRules)
	{
		if (Rule.MatchesPair(PathA, PathB))
		{
			return Rule;
		}
	}

	FSnapPairInteractionRule NewRule;
	NewRule.ProfileA = ProfileA;
	NewRule.ProfileB = ProfileB;
	NewRule.bCanConnect = (PathA == PathB);
	const int32 NewIdx = InRules.Add(NewRule);
	return InRules[NewIdx];
}

void USnapInteractionMatrix::SyncProfilesInArrays(
	TArray<TSoftObjectPtr<USnapSocketProfile>>& Profiles,
	TArray<FSnapPairInteractionRule>& InRules)
{
#if WITH_EDITOR
	if (FAssetRegistryModule* AssetRegistryModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
	{
		IAssetRegistry& AssetRegistry = AssetRegistryModule->Get();
		if (!AssetRegistry.IsLoadingAssets())
		{
			auto IsProfileAlive = [&AssetRegistry](const TSoftObjectPtr<USnapSocketProfile>& Ptr) -> bool
			{
				const FSoftObjectPath Path = Ptr.ToSoftObjectPath();
				if (Path.IsNull())
				{
					return false;
				}
				if (Path.GetLongPackageName().StartsWith(TEXT("/Engine/Transient")))
				{
					return IsValid(Ptr.Get());
				}
				return AssetRegistry.GetAssetByObjectPath(Path).IsValid();
			};

			Profiles.RemoveAll([&IsProfileAlive](const TSoftObjectPtr<USnapSocketProfile>& Ptr)
			{
				return !IsProfileAlive(Ptr);
			});

			InRules.RemoveAll([&IsProfileAlive](const FSnapPairInteractionRule& Rule)
			{
				return !IsProfileAlive(Rule.ProfileA) || !IsProfileAlive(Rule.ProfileB);
			});
		}

		TArray<FAssetData> ProfileAssets;
		AssetRegistry.GetAssetsByClass(USnapSocketProfile::StaticClass()->GetClassPathName(), ProfileAssets, true);
		for (const FAssetData& AssetData : ProfileAssets)
		{
			RegisterProfileInArray(Profiles, TSoftObjectPtr<USnapSocketProfile>(AssetData.GetSoftObjectPath()));
		}
	}
#endif

	for (const FSnapPairInteractionRule& Rule : InRules)
	{
		RegisterProfileInArray(Profiles, Rule.ProfileA);
		RegisterProfileInArray(Profiles, Rule.ProfileB);
	}
}

void USnapInteractionMatrix::RegisterProfile(const TSoftObjectPtr<USnapSocketProfile>& Profile)
{
	RegisterProfileInArray(RegisteredProfiles, Profile);
}

FSnapPairInteractionRule& USnapInteractionMatrix::GetOrCreateRuleMutable(const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB)
{
	return GetOrCreateRuleInArray(RegisteredProfiles, Rules, ProfileA, ProfileB);
}

void USnapInteractionMatrix::SyncProfilesFromRulesAndAssets()
{
	SyncProfilesInArrays(RegisteredProfiles, Rules);
}

const FSnapPairInteractionRule* USnapInteractionMatrix::FindRule(const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB) const
{
	const FSoftObjectPath PathA = ProfileA.ToSoftObjectPath();
	const FSoftObjectPath PathB = ProfileB.ToSoftObjectPath();
	if (PathA.IsNull() || PathB.IsNull())
	{
		return nullptr;
	}

	for (const FSnapPairInteractionRule& Rule : Rules)
	{
		if (Rule.MatchesPair(PathA, PathB))
		{
			return &Rule;
		}
	}
	return nullptr;
}

bool USnapInteractionMatrix::CanInteract(const USnapSocketProfile* ProfileA, const USnapSocketProfile* ProfileB) const
{
	if (!ProfileA || !ProfileB)
	{
		return false;
	}

	if (const FSnapPairInteractionRule* Rule = FindRule(TSoftObjectPtr<USnapSocketProfile>(const_cast<USnapSocketProfile*>(ProfileA)), TSoftObjectPtr<USnapSocketProfile>(const_cast<USnapSocketProfile*>(ProfileB))))
	{
		return Rule->bCanConnect;
	}

	return ProfileA == ProfileB;
}

void USnapInteractionMatrix::AddRule(const FSnapPairInteractionRule& Rule)
{
	RegisterProfile(Rule.ProfileA);
	RegisterProfile(Rule.ProfileB);

	const FSoftObjectPath PathA = Rule.ProfileA.ToSoftObjectPath();
	const FSoftObjectPath PathB = Rule.ProfileB.ToSoftObjectPath();

	for (int32 i = 0; i < Rules.Num(); ++i)
	{
		if (Rules[i].MatchesPair(PathA, PathB))
		{
			Rules[i] = Rule;
			return;
		}
	}
	Rules.Add(Rule);
}

// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "PointSnapSettings.h"
#include "SnapSocketProfile.h"

UPointSnapSettings::UPointSnapSettings()
{
	CategoryName = TEXT("Plugins");
	SectionName = TEXT("PointSnap");
	DefaultSocketProfile = TSoftObjectPtr<USnapSocketProfile>(FSoftObjectPath(TEXT("/PointSnap/DA_DefaultSocketProfile.DA_DefaultSocketProfile")));
}

const USnapSocketProfile* UPointSnapSettings::ResolveEffectiveProfile(const USnapSocketProfile* InProfile) const
{
	if (InProfile)
	{
		return InProfile;
	}
	if (!DefaultSocketProfile.IsNull())
	{
		return DefaultSocketProfile.LoadSynchronous();
	}
	return nullptr;
}

const FSnapPairInteractionRule* UPointSnapSettings::FindInteractionRule(const USnapSocketProfile* ProfileA, const USnapSocketProfile* ProfileB) const
{
	const USnapSocketProfile* EffectiveA = ResolveEffectiveProfile(ProfileA);
	const USnapSocketProfile* EffectiveB = ResolveEffectiveProfile(ProfileB);
	if (!EffectiveA || !EffectiveB)
	{
		return nullptr;
	}

	const TSoftObjectPtr<USnapSocketProfile> SoftA(const_cast<USnapSocketProfile*>(EffectiveA));
	const TSoftObjectPtr<USnapSocketProfile> SoftB(const_cast<USnapSocketProfile*>(EffectiveB));
	const FSoftObjectPath PathA = SoftA.ToSoftObjectPath();
	const FSoftObjectPath PathB = SoftB.ToSoftObjectPath();

	if (!DefaultInteractionMatrix.IsNull())
	{
		if (const USnapInteractionMatrix* Matrix = DefaultInteractionMatrix.LoadSynchronous())
		{
			if (const FSnapPairInteractionRule* MatrixRule = Matrix->FindRule(SoftA, SoftB))
			{
				return MatrixRule;
			}
		}
	}

	for (const FSnapPairInteractionRule& Rule : InlineRules)
	{
		if (Rule.MatchesPair(PathA, PathB))
		{
			return &Rule;
		}
	}

	return nullptr;
}

bool UPointSnapSettings::AreProfilesCompatible(const USnapSocketProfile* ProfileA, const USnapSocketProfile* ProfileB) const
{
	const USnapSocketProfile* EffectiveA = ResolveEffectiveProfile(ProfileA);
	const USnapSocketProfile* EffectiveB = ResolveEffectiveProfile(ProfileB);
	if (!EffectiveA || !EffectiveB)
	{
		return false;
	}

	if (const FSnapPairInteractionRule* Rule = FindInteractionRule(EffectiveA, EffectiveB))
	{
		return Rule->bCanConnect;
	}

	// Same profile works out of the box unless explicitly disabled in the matrix
	return EffectiveA == EffectiveB;
}

void UPointSnapSettings::RegisterProfile(const TSoftObjectPtr<USnapSocketProfile>& Profile)
{
	USnapInteractionMatrix::RegisterProfileInArray(RegisteredProfiles, Profile);
}

FSnapPairInteractionRule& UPointSnapSettings::GetOrCreateRuleMutable(const TSoftObjectPtr<USnapSocketProfile>& ProfileA, const TSoftObjectPtr<USnapSocketProfile>& ProfileB)
{
	return USnapInteractionMatrix::GetOrCreateRuleInArray(RegisteredProfiles, InlineRules, ProfileA, ProfileB);
}

void UPointSnapSettings::SyncProfilesFromRulesAndAssets()
{
	USnapInteractionMatrix::SyncProfilesInArrays(RegisteredProfiles, InlineRules);

	if (!DefaultSocketProfile.IsNull())
	{
		RegisterProfile(DefaultSocketProfile);
	}

	if (!DefaultInteractionMatrix.IsNull())
	{
		if (USnapInteractionMatrix* Matrix = DefaultInteractionMatrix.LoadSynchronous())
		{
			Matrix->SyncProfilesFromRulesAndAssets();
			for (const TSoftObjectPtr<USnapSocketProfile>& ProfilePtr : Matrix->RegisteredProfiles)
			{
				RegisterProfile(ProfilePtr);
			}
		}
	}
}

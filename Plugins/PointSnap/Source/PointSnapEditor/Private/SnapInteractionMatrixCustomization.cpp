// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "SnapInteractionMatrixCustomization.h"
#include "SnapInteractionMatrix.h"
#include "SnapSocketProfile.h"
#include "PointSnapSettings.h"

#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "PropertyCustomizationHelpers.h"
#include "Styling/AppStyle.h"
#include "Sound/SoundBase.h"
#include "Haptics/HapticFeedbackEffect_Base.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SNumericEntryBox.h"

#define LOCTEXT_NAMESPACE "SnapInteractionMatrixCustomization"

FSoftObjectPath FSnapInteractionMatrixCustomization::SelectedProfileA;
FSoftObjectPath FSnapInteractionMatrixCustomization::SelectedProfileB;

TSharedRef<IDetailCustomization> FSnapInteractionMatrixCustomization::MakeInstance()
{
	return MakeShareable(new FSnapInteractionMatrixCustomization());
}

USnapInteractionMatrix* FSnapInteractionMatrixCustomization::GetTargetMatrix() const
{
	if (EditedMatrix.IsValid())
	{
		return EditedMatrix.Get();
	}
	if (EditedSettings.IsValid() && !EditedSettings->DefaultInteractionMatrix.IsNull())
	{
		return EditedSettings->DefaultInteractionMatrix.LoadSynchronous();
	}
	return nullptr;
}

TArray<TSoftObjectPtr<USnapSocketProfile>>* FSnapInteractionMatrixCustomization::GetMutableProfilesArray() const
{
	if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
	{
		return &Matrix->RegisteredProfiles;
	}
	if (EditedSettings.IsValid())
	{
		return &EditedSettings->RegisteredProfiles;
	}
	return nullptr;
}

TArray<FSnapPairInteractionRule>* FSnapInteractionMatrixCustomization::GetMutableRulesArray() const
{
	if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
	{
		return &Matrix->Rules;
	}
	if (EditedSettings.IsValid())
	{
		return &EditedSettings->InlineRules;
	}
	return nullptr;
}

UObject* FSnapInteractionMatrixCustomization::GetTargetObjectForModify() const
{
	if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
	{
		return Matrix;
	}
	return EditedSettings.Get();
}

void FSnapInteractionMatrixCustomization::SaveTargetChanges() const
{
	if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
	{
		Matrix->MarkPackageDirty();
	}
	else if (EditedSettings.IsValid())
	{
		EditedSettings->SaveConfig();
		EditedSettings->TryUpdateDefaultConfigFile();
	}
}

FText FSnapInteractionMatrixCustomization::GetProfileDisplayText(const FSoftObjectPath& ProfilePath)
{
	if (ProfilePath.IsNull())
	{
		return LOCTEXT("NoneProfile", "None");
	}
	return FText::FromString(ProfilePath.GetAssetName());
}

bool FSnapInteractionMatrixCustomization::IsPairAllowed(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB) const
{
	if (ProfileA.IsNull() || ProfileB.IsNull())
	{
		return false;
	}

	if (const FSnapPairInteractionRule* Rule = FindRule(ProfileA, ProfileB))
	{
		return Rule->bCanConnect;
	}

	// Diagonal (same profile) is enabled out of the box unless explicitly disabled
	return (ProfileA == ProfileB);
}

const FSnapPairInteractionRule* FSnapInteractionMatrixCustomization::FindRule(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB) const
{
	if (const TArray<FSnapPairInteractionRule>* Rules = GetMutableRulesArray())
	{
		for (const FSnapPairInteractionRule& Rule : *Rules)
		{
			if (Rule.MatchesPair(ProfileA, ProfileB))
			{
				return &Rule;
			}
		}
	}
	return nullptr;
}

FSnapPairInteractionRule& FSnapInteractionMatrixCustomization::GetOrCreateRule(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB) const
{
	const TSoftObjectPtr<USnapSocketProfile> SoftA(ProfileA);
	const TSoftObjectPtr<USnapSocketProfile> SoftB(ProfileB);

	if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
	{
		return Matrix->GetOrCreateRuleMutable(SoftA, SoftB);
	}
	return EditedSettings->GetOrCreateRuleMutable(SoftA, SoftB);
}

void FSnapInteractionMatrixCustomization::SetPairAllowed(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB, bool bAllowed)
{
	if (UObject* Obj = GetTargetObjectForModify())
	{
		Obj->Modify();
	}

	FSnapPairInteractionRule& Rule = GetOrCreateRule(ProfileA, ProfileB);
	Rule.bCanConnect = bAllowed;
	SelectedProfileA = ProfileA;
	SelectedProfileB = ProfileB;

	SaveTargetChanges();
	RequestRefresh();
}

FReply FSnapInteractionMatrixCustomization::OnSyncProfilesClicked()
{
	if (UObject* Obj = GetTargetObjectForModify())
	{
		Obj->Modify();
	}

	if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
	{
		Matrix->SyncProfilesFromRulesAndAssets();
	}
	else if (EditedSettings.IsValid())
	{
		EditedSettings->SyncProfilesFromRulesAndAssets();
	}

	SaveTargetChanges();
	RequestRefresh();
	return FReply::Handled();
}

FReply FSnapInteractionMatrixCustomization::OnAddProfileClicked()
{
	if (!PendingProfileToAdd.IsNull())
	{
		if (UObject* Obj = GetTargetObjectForModify())
		{
			Obj->Modify();
		}

		const TSoftObjectPtr<USnapSocketProfile> SoftProfile(PendingProfileToAdd);
		if (USnapInteractionMatrix* Matrix = GetTargetMatrix())
		{
			Matrix->RegisterProfile(SoftProfile);
		}
		else if (EditedSettings.IsValid())
		{
			EditedSettings->RegisterProfile(SoftProfile);
		}

		PendingProfileToAdd.Reset();
		SaveTargetChanges();
		RequestRefresh();
	}
	return FReply::Handled();
}

FReply FSnapInteractionMatrixCustomization::OnRemoveProfileClicked(FSoftObjectPath ProfileToRemove)
{
	if (UObject* Obj = GetTargetObjectForModify())
	{
		Obj->Modify();
	}

	if (TArray<TSoftObjectPtr<USnapSocketProfile>>* Profiles = GetMutableProfilesArray())
	{
		Profiles->RemoveAll([&ProfileToRemove](const TSoftObjectPtr<USnapSocketProfile>& Existing)
		{
			return Existing.ToSoftObjectPath() == ProfileToRemove;
		});
	}
	if (TArray<FSnapPairInteractionRule>* Rules = GetMutableRulesArray())
	{
		Rules->RemoveAll([&ProfileToRemove](const FSnapPairInteractionRule& Rule)
		{
			return Rule.ProfileA.ToSoftObjectPath() == ProfileToRemove ||
			       Rule.ProfileB.ToSoftObjectPath() == ProfileToRemove;
		});
	}

	if (SelectedProfileA == ProfileToRemove || SelectedProfileB == ProfileToRemove)
	{
		SelectedProfileA.Reset();
		SelectedProfileB.Reset();
	}

	SaveTargetChanges();
	RequestRefresh();
	return FReply::Handled();
}

FReply FSnapInteractionMatrixCustomization::OnSelectPairClicked(FSoftObjectPath ProfileA, FSoftObjectPath ProfileB)
{
	SelectedProfileA = ProfileA;
	SelectedProfileB = ProfileB;
	RequestRefresh();
	return FReply::Handled();
}

void FSnapInteractionMatrixCustomization::RequestRefresh()
{
	if (CachedDetailBuilder)
	{
		CachedDetailBuilder->ForceRefreshDetails();
	}
}

FLinearColor FSnapInteractionMatrixCustomization::GetStripeColor(int32 Row, int32 Col, bool bSelected, bool bHighlightRow, bool bHighlightCol)
{
	if (bSelected)
	{
		return FLinearColor(0.045f, 0.22f, 0.58f, 0.95f);
	}

	// Neutral dark-theme grayscale zebra across rows and columns (in linear color space)
	const float RowBoost = (Row >= 0 && (Row % 2) == 1) ? 0.012f : 0.0f;
	const float ColBoost = (Col >= 0 && (Col % 2) == 1) ? 0.009f : 0.0f;
	const float BaseGray = 0.018f + RowBoost + ColBoost;

	if (bHighlightRow || bHighlightCol)
	{
		return FLinearColor(BaseGray, BaseGray + 0.014f, BaseGray + 0.052f, 0.92f);
	}

	return FLinearColor(BaseGray, BaseGray, BaseGray, 0.90f);
}

void FSnapInteractionMatrixCustomization::BuildToolbar(IDetailCategoryBuilder& MatrixCategory)
{
	MatrixCategory.AddCustomRow(LOCTEXT("MatrixToolbarFilter", "2D Matrix Toolbar"))
	.WholeRowContent()
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("SyncFromProfiles", "Sync Profiles from Project"))
				.ToolTipText(LOCTEXT("SyncFromProfilesTooltip", "Scan all USnapSocketProfile assets in Content and existing rules to populate rows and columns."))
				.OnClicked(this, &FSnapInteractionMatrixCustomization::OnSyncProfilesClicked)
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.MaxWidth(260.f)
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SObjectPropertyEntryBox)
				.AllowedClass(USnapSocketProfile::StaticClass())
				.ObjectPath_Lambda([this]() -> FString
				{
					return PendingProfileToAdd.IsNull() ? FString() : PendingProfileToAdd.ToString();
				})
				.OnObjectChanged_Lambda([this](const FAssetData& AssetData)
				{
					PendingProfileToAdd = AssetData.GetSoftObjectPath();
				})
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.Text(LOCTEXT("AddProfileBtn", "+ Add Profile"))
				.OnClicked(this, &FSnapInteractionMatrixCustomization::OnAddProfileClicked)
			]
		]
	];
}

TSharedRef<SWidget> FSnapInteractionMatrixCustomization::BuildMatrixCell(
	int32 Row,
	int32 Col,
	const FSoftObjectPath& RowPath,
	const FSoftObjectPath& ColPath,
	int32 ActiveRowIdx,
	int32 ActiveColIdx,
	const FSlateBrush* CellBgBrush)
{
	const bool bIsUpperTriangle = (Col >= Row);
	const bool bHighlightRow = (Row == ActiveRowIdx);
	const bool bHighlightCol = (Col == ActiveColIdx);

	if (!bIsUpperTriangle)
	{
		return SNew(SBorder)
			.BorderImage(CellBgBrush)
			.BorderBackgroundColor(GetStripeColor(Row, Col, false, bHighlightRow, bHighlightCol))
			.Padding(FMargin(4.f, 3.f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("SymmetricDash", "-"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			];
	}

	const bool bIsSelected =
		(SelectedProfileA == RowPath && SelectedProfileB == ColPath) ||
		(SelectedProfileA == ColPath && SelectedProfileB == RowPath);
	const bool bAllowed = IsPairAllowed(RowPath, ColPath);

	return SNew(SBorder)
		.BorderImage(CellBgBrush)
		.BorderBackgroundColor(GetStripeColor(Row, Col, bIsSelected, bHighlightRow, bHighlightCol))
		.Padding(FMargin(5.f, 3.f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SCheckBox)
				.IsChecked(bAllowed ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
				.ToolTipText(FText::Format(
					LOCTEXT("CellTooltip", "Toggle connection permission between '{0}' and '{1}'"),
					GetProfileDisplayText(RowPath),
					GetProfileDisplayText(ColPath)))
				.OnCheckStateChanged_Lambda([this, RowPath, ColPath](ECheckBoxState NewState)
				{
					SetPairAllowed(RowPath, ColPath, NewState == ECheckBoxState::Checked);
				})
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("InspectPairBtn", "..."))
				.ToolTipText(LOCTEXT("InspectPairTooltip", "Edit Detach Tension, Sounds & Haptics for this pair"))
				.OnClicked(this, &FSnapInteractionMatrixCustomization::OnSelectPairClicked, RowPath, ColPath)
			]
		];
}

TSharedRef<SWidget> FSnapInteractionMatrixCustomization::BuildMatrixGrid(const TArray<FSoftObjectPath>& ProfilePaths)
{
	TSharedRef<SGridPanel> GridPanel = SNew(SGridPanel);

	if (ProfilePaths.Num() == 0)
	{
		GridPanel->AddSlot(0, 0)
		.Padding(6.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("EmptyMatrixHint", "No USnapSocketProfile assets registered yet. Identical profiles (e.g. DA_Pipe <-> DA_Pipe) connect automatically by default. Pick a profile above or click 'Sync Profiles from Project' to configure cross-profile connections or custom audio/tension."))
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];
		return GridPanel;
	}

	const FSlateBrush* CellBgBrush = FAppStyle::GetBrush("WhiteBrush");
	const int32 SelectedRowIdx = ProfilePaths.IndexOfByKey(SelectedProfileA);
	const int32 SelectedColIdx = ProfilePaths.IndexOfByKey(SelectedProfileB);
	const bool bHasValidSelection = (SelectedRowIdx != INDEX_NONE && SelectedColIdx != INDEX_NONE);
	const int32 ActiveRowIdx = bHasValidSelection ? FMath::Min(SelectedRowIdx, SelectedColIdx) : INDEX_NONE;
	const int32 ActiveColIdx = bHasValidSelection ? FMath::Max(SelectedRowIdx, SelectedColIdx) : INDEX_NONE;

	// Top-left corner label
	GridPanel->AddSlot(0, 0)
	.Padding(1.f)
	[
		SNew(SBorder)
		.BorderImage(CellBgBrush)
		.BorderBackgroundColor(FLinearColor(0.014f, 0.014f, 0.016f, 0.95f))
		.Padding(FMargin(6.f, 4.f))
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("GridCorner", "Profile A \\ Profile B"))
			.Font(FAppStyle::GetFontStyle("BoldFont"))
		]
	];

	// Column headers
	for (int32 Col = 0; Col < ProfilePaths.Num(); ++Col)
	{
		const bool bHighlightCol = (Col == ActiveColIdx);
		GridPanel->AddSlot(Col + 1, 0)
		.Padding(1.f)
		[
			SNew(SBorder)
			.BorderImage(CellBgBrush)
			.BorderBackgroundColor(GetStripeColor(-1, Col, false, false, bHighlightCol))
			.Padding(FMargin(6.f, 4.f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(GetProfileDisplayText(ProfilePaths[Col]))
				.ToolTipText(FText::FromString(ProfilePaths[Col].ToString()))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]
		];
	}

	// Matrix rows
	for (int32 Row = 0; Row < ProfilePaths.Num(); ++Row)
	{
		const FSoftObjectPath RowPath = ProfilePaths[Row];
		const bool bHighlightRow = (Row == ActiveRowIdx);

		// Row header + delete button
		GridPanel->AddSlot(0, Row + 1)
		.Padding(1.f)
		[
			SNew(SBorder)
			.BorderImage(CellBgBrush)
			.BorderBackgroundColor(GetStripeColor(Row, -1, false, bHighlightRow, false))
			.Padding(FMargin(6.f, 3.f))
			.VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock)
					.Text(GetProfileDisplayText(RowPath))
					.ToolTipText(FText::FromString(RowPath.ToString()))
					.Font(FAppStyle::GetFontStyle("BoldFont"))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
					.Text(LOCTEXT("RemoveProfileBtn", "x"))
					.ToolTipText(LOCTEXT("RemoveProfileTooltip", "Remove this socket profile from the matrix"))
					.OnClicked(this, &FSnapInteractionMatrixCustomization::OnRemoveProfileClicked, RowPath)
				]
			]
		];

		for (int32 Col = 0; Col < ProfilePaths.Num(); ++Col)
		{
			GridPanel->AddSlot(Col + 1, Row + 1)
			.Padding(1.f)
			[
				BuildMatrixCell(Row, Col, RowPath, ProfilePaths[Col], ActiveRowIdx, ActiveColIdx, CellBgBrush)
			];
		}
	}

	return GridPanel;
}

TSharedRef<SWidget> FSnapInteractionMatrixCustomization::BuildAssetPickerRow(
	const FText& Label,
	UClass* AllowedClass,
	TFunction<FString()> GetPathFunc,
	TFunction<void(const FAssetData&)> OnChangedFunc)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(0.4f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Label)
		]
		+ SHorizontalBox::Slot()
		.FillWidth(0.6f)
		[
			SNew(SObjectPropertyEntryBox)
			.AllowedClass(AllowedClass)
			.ObjectPath_Lambda(MoveTemp(GetPathFunc))
			.OnObjectChanged_Lambda(MoveTemp(OnChangedFunc))
		];
}

void FSnapInteractionMatrixCustomization::BuildSelectedPairInspector(
	IDetailCategoryBuilder& MatrixCategory,
	const TArray<FSoftObjectPath>& ProfilePaths)
{
	if (SelectedProfileA.IsNull() || SelectedProfileB.IsNull() ||
	    !ProfilePaths.Contains(SelectedProfileA) || !ProfilePaths.Contains(SelectedProfileB))
	{
		return;
	}

	MatrixCategory.AddCustomRow(LOCTEXT("SelectedPairFilter", "Selected Pair Settings"))
	.WholeRowContent()
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(STextBlock)
				.Text(FText::Format(
					LOCTEXT("SelectedPairHeader", "Pair Settings: [ {0} ]  <--->  [ {1} ]"),
					GetProfileDisplayText(SelectedProfileA),
					GetProfileDisplayText(SelectedProfileB)))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]
			// Detach Tension Distance
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(0.4f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("TensionDistLabel", "Detach Tension Distance (cm)"))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(0.6f)
				[
					SNew(SNumericEntryBox<float>)
					.MinValue(1.0f)
					.MaxValue(100.0f)
					.AllowSpin(true)
					.MinSliderValue(5.0f)
					.MaxSliderValue(50.0f)
					.Value_Lambda([this]() -> TOptional<float>
					{
						if (const FSnapPairInteractionRule* Rule = FindRule(SelectedProfileA, SelectedProfileB))
						{
							return Rule->DetachTensionDistance;
						}
						return 18.0f;
					})
					.OnValueCommitted_Lambda([this](float NewVal, ETextCommit::Type)
					{
						if (UObject* Obj = GetTargetObjectForModify())
						{
							Obj->Modify();
						}
						FSnapPairInteractionRule& Rule = GetOrCreateRule(SelectedProfileA, SelectedProfileB);
						Rule.DetachTensionDistance = FMath::Max(1.0f, NewVal);
						SaveTargetChanges();
					})
				]
			]
			// Snap Sound
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 2.f)
			[
				BuildAssetPickerRow(
					LOCTEXT("SnapSoundLabel", "Snap Sound"),
					USoundBase::StaticClass(),
					[this]() -> FString
					{
						const FSnapPairInteractionRule* Rule = FindRule(SelectedProfileA, SelectedProfileB);
						return (Rule && Rule->SnapSound) ? Rule->SnapSound->GetPathName() : FString();
					},
					[this](const FAssetData& AssetData)
					{
						if (UObject* Obj = GetTargetObjectForModify())
						{
							Obj->Modify();
						}
						GetOrCreateRule(SelectedProfileA, SelectedProfileB).SnapSound = Cast<USoundBase>(AssetData.GetAsset());
						SaveTargetChanges();
					})
			]
			// Detach Sound
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 2.f)
			[
				BuildAssetPickerRow(
					LOCTEXT("DetachSoundLabel", "Detach Sound"),
					USoundBase::StaticClass(),
					[this]() -> FString
					{
						const FSnapPairInteractionRule* Rule = FindRule(SelectedProfileA, SelectedProfileB);
						return (Rule && Rule->DetachSound) ? Rule->DetachSound->GetPathName() : FString();
					},
					[this](const FAssetData& AssetData)
					{
						if (UObject* Obj = GetTargetObjectForModify())
						{
							Obj->Modify();
						}
						GetOrCreateRule(SelectedProfileA, SelectedProfileB).DetachSound = Cast<USoundBase>(AssetData.GetAsset());
						SaveTargetChanges();
					})
			]
			// Snap Haptic
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 2.f)
			[
				BuildAssetPickerRow(
					LOCTEXT("SnapHapticLabel", "Snap Haptic"),
					UHapticFeedbackEffect_Base::StaticClass(),
					[this]() -> FString
					{
						const FSnapPairInteractionRule* Rule = FindRule(SelectedProfileA, SelectedProfileB);
						return (Rule && Rule->SnapHaptic) ? Rule->SnapHaptic->GetPathName() : FString();
					},
					[this](const FAssetData& AssetData)
					{
						if (UObject* Obj = GetTargetObjectForModify())
						{
							Obj->Modify();
						}
						GetOrCreateRule(SelectedProfileA, SelectedProfileB).SnapHaptic = Cast<UHapticFeedbackEffect_Base>(AssetData.GetAsset());
						SaveTargetChanges();
					})
			]
			// Detach Haptic
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f)
			[
				BuildAssetPickerRow(
					LOCTEXT("DetachHapticLabel", "Detach Haptic"),
					UHapticFeedbackEffect_Base::StaticClass(),
					[this]() -> FString
					{
						const FSnapPairInteractionRule* Rule = FindRule(SelectedProfileA, SelectedProfileB);
						return (Rule && Rule->DetachHaptic) ? Rule->DetachHaptic->GetPathName() : FString();
					},
					[this](const FAssetData& AssetData)
					{
						if (UObject* Obj = GetTargetObjectForModify())
						{
							Obj->Modify();
						}
						GetOrCreateRule(SelectedProfileA, SelectedProfileB).DetachHaptic = Cast<UHapticFeedbackEffect_Base>(AssetData.GetAsset());
						SaveTargetChanges();
					})
			]
		]
	];
}

void FSnapInteractionMatrixCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	CachedDetailBuilder = &DetailBuilder;
	EditedMatrix.Reset();
	EditedSettings.Reset();

	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	for (const TWeakObjectPtr<UObject>& Obj : Objects)
	{
		if (USnapInteractionMatrix* Matrix = Cast<USnapInteractionMatrix>(Obj.Get()))
		{
			EditedMatrix = Matrix;
			Matrix->SyncProfilesFromRulesAndAssets();
			break;
		}
		if (UPointSnapSettings* Settings = Cast<UPointSnapSettings>(Obj.Get()))
		{
			EditedSettings = Settings;
			Settings->SyncProfilesFromRulesAndAssets();
			break;
		}
	}

	if (!EditedMatrix.IsValid() && !EditedSettings.IsValid())
	{
		return;
	}

	// Hide raw rule/profile arrays so the clean 2D grid owns the UI
	if (EditedMatrix.IsValid())
	{
		DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(USnapInteractionMatrix, RegisteredProfiles));
		DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(USnapInteractionMatrix, Rules));
	}
	if (EditedSettings.IsValid())
	{
		DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(UPointSnapSettings, RegisteredProfiles));
		DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(UPointSnapSettings, InlineRules));
	}

	IDetailCategoryBuilder& MatrixCategory = DetailBuilder.EditCategory(
		TEXT("Interaction Matrix"),
		LOCTEXT("InteractionMatrixCategory", "Interaction Matrix"),
		ECategoryPriority::Important);

	// 1. Toolbar row: Sync from Project Assets + Add Socket Profile Picker
	BuildToolbar(MatrixCategory);

	// Collect profile paths to render
	TArray<FSoftObjectPath> ProfilePaths;
	if (const TArray<TSoftObjectPtr<USnapSocketProfile>>* SourceProfiles = GetMutableProfilesArray())
	{
		for (const TSoftObjectPtr<USnapSocketProfile>& SoftProfile : *SourceProfiles)
		{
			const FSoftObjectPath Path = SoftProfile.ToSoftObjectPath();
			if (!Path.IsNull())
			{
				ProfilePaths.AddUnique(Path);
			}
		}
	}

	// 2. 2D Matrix Grid Row
	MatrixCategory.AddCustomRow(LOCTEXT("MatrixGridFilter", "2D Compatibility Grid"))
	.WholeRowContent()
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(6.f)
		[
			SNew(SBox)
			.MaxDesiredHeight(420.f)
			[
				SNew(SScrollBox)
				.Orientation(Orient_Vertical)
				+ SScrollBox::Slot()
				[
					SNew(SScrollBox)
					.Orientation(Orient_Horizontal)
					+ SScrollBox::Slot()
					[
						BuildMatrixGrid(ProfilePaths)
					]
				]
			]
		]
	];

	// 3. Selected Pair Inspector directly beneath the 2D table
	BuildSelectedPairInspector(MatrixCategory, ProfilePaths);
}

#undef LOCTEXT_NAMESPACE

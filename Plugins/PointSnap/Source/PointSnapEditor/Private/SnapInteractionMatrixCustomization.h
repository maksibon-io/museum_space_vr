// Copyright 2026 NekrasovLE. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"
#include "Input/Reply.h"

class IDetailCategoryBuilder;
class IDetailLayoutBuilder;
class SWidget;
class USnapInteractionMatrix;
class USnapSocketProfile;
class UPointSnapSettings;
struct FAssetData;
struct FSlateBrush;
struct FSnapPairInteractionRule;

/**
 * Customizes the Details panel for USnapInteractionMatrix and UPointSnapSettings
 * to render an interactive 2D Compatibility Matrix grid [ProfileA x ProfileB] + selected pair inspector.
 */
class FSnapInteractionMatrixCustomization : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

private:
	/** Returns the active rule array & profile array being edited (either Matrix asset or Settings inline/asset) */
	USnapInteractionMatrix* GetTargetMatrix() const;
	TArray<TSoftObjectPtr<USnapSocketProfile>>* GetMutableProfilesArray() const;
	TArray<FSnapPairInteractionRule>* GetMutableRulesArray() const;
	UObject* GetTargetObjectForModify() const;
	void SaveTargetChanges() const;

	bool IsPairAllowed(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB) const;
	const FSnapPairInteractionRule* FindRule(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB) const;
	FSnapPairInteractionRule& GetOrCreateRule(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB) const;
	void SetPairAllowed(const FSoftObjectPath& ProfileA, const FSoftObjectPath& ProfileB, bool bAllowed);

	FReply OnSyncProfilesClicked();
	FReply OnAddProfileClicked();
	FReply OnRemoveProfileClicked(FSoftObjectPath ProfileToRemove);
	FReply OnSelectPairClicked(FSoftObjectPath ProfileA, FSoftObjectPath ProfileB);

	static FText GetProfileDisplayText(const FSoftObjectPath& ProfilePath);
	static FLinearColor GetStripeColor(int32 Row, int32 Col, bool bSelected, bool bHighlightRow, bool bHighlightCol);
	void RequestRefresh();

	void BuildToolbar(IDetailCategoryBuilder& MatrixCategory);
	TSharedRef<SWidget> BuildMatrixGrid(const TArray<FSoftObjectPath>& ProfilePaths);
	TSharedRef<SWidget> BuildMatrixCell(
		int32 Row,
		int32 Col,
		const FSoftObjectPath& RowPath,
		const FSoftObjectPath& ColPath,
		int32 ActiveRowIdx,
		int32 ActiveColIdx,
		const FSlateBrush* CellBgBrush);
	void BuildSelectedPairInspector(IDetailCategoryBuilder& MatrixCategory, const TArray<FSoftObjectPath>& ProfilePaths);
	TSharedRef<SWidget> BuildAssetPickerRow(
		const FText& Label,
		UClass* AllowedClass,
		TFunction<FString()> GetPathFunc,
		TFunction<void(const FAssetData&)> OnChangedFunc);

private:
	TWeakObjectPtr<USnapInteractionMatrix> EditedMatrix;
	TWeakObjectPtr<UPointSnapSettings> EditedSettings;
	IDetailLayoutBuilder* CachedDetailBuilder = nullptr;

	static FSoftObjectPath SelectedProfileA;
	static FSoftObjectPath SelectedProfileB;
	FSoftObjectPath PendingProfileToAdd;
};

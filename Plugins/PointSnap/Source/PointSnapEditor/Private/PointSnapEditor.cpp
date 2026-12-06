// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "PointSnapEditor.h"
#include "PropertyEditorModule.h"
#include "SnapInteractionMatrix.h"
#include "PointSnapSettings.h"
#include "SnapInteractionMatrixCustomization.h"

void FPointSnapEditorModule::StartupModule()
{
	FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	PropertyModule.RegisterCustomClassLayout(
		USnapInteractionMatrix::StaticClass()->GetFName(),
		FOnGetDetailCustomizationInstance::CreateStatic(&FSnapInteractionMatrixCustomization::MakeInstance));
	PropertyModule.RegisterCustomClassLayout(
		UPointSnapSettings::StaticClass()->GetFName(),
		FOnGetDetailCustomizationInstance::CreateStatic(&FSnapInteractionMatrixCustomization::MakeInstance));
	PropertyModule.NotifyCustomizationModuleChanged();
}

void FPointSnapEditorModule::ShutdownModule()
{
	if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
	{
		FPropertyEditorModule& PropertyModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyModule.UnregisterCustomClassLayout(USnapInteractionMatrix::StaticClass()->GetFName());
		PropertyModule.UnregisterCustomClassLayout(UPointSnapSettings::StaticClass()->GetFName());
		PropertyModule.NotifyCustomizationModuleChanged();
	}
}

IMPLEMENT_MODULE(FPointSnapEditorModule, PointSnapEditor)

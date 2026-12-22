#include "BuilderCommon.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintOperationUtils.h"
#include "Components/CanvasPanel.h"
#include "Blueprint/UserWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvBuilderCommon, Log, All);

namespace InvBuilder
{
	FString AssetPath(const FString& PackagePath, const FString& AssetName)
	{
		return PackagePath / AssetName;
	}

	UBlueprint* CreateBlueprintAsset(const FString& PackagePath, const FString& AssetName, UClass* ParentClass)
	{
		const FString FullPath = AssetPath(PackagePath, AssetName);
		UPackage* Package = CreatePackage(*FullPath);
		check(Package);
		Package->FullyLoad();

		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			ParentClass,
			Package,
			FName(*AssetName),
			BPTYPE_Normal,
			UBlueprint::StaticClass(),
			UBlueprintGeneratedClass::StaticClass(),
			FName(TEXT("CustomizationBuilder")));
		check(BP);
		FAssetRegistryModule::AssetCreated(BP);
		Package->MarkPackageDirty();
		UE_LOG(LogInvBuilderCommon, Display, TEXT("Created blueprint %s"), *FullPath);
		return BP;
	}

	UWidgetBlueprint* CreateWidgetBlueprintAsset(const FString& PackagePath, const FString& AssetName)
	{
		const FString FullPath = AssetPath(PackagePath, AssetName);
		UPackage* Package = CreatePackage(*FullPath);
		check(Package);
		Package->FullyLoad();

		UWidgetBlueprint* WBP = FWidgetBlueprintOperationUtils::CreateWidgetBlueprint(
			Package, FName(*AssetName), BPTYPE_Normal, UUserWidget::StaticClass(), UCanvasPanel::StaticClass(), NAME_None, false);
		check(WBP);
		FAssetRegistryModule::AssetCreated(WBP);
		Package->MarkPackageDirty();
		UE_LOG(LogInvBuilderCommon, Display, TEXT("Created widget blueprint %s"), *FullPath);
		return WBP;
	}

	bool CompileBP(UBlueprint* BP, bool bSkeletonOnly)
	{
		if (!BP) return false;
		if (bSkeletonOnly)
		{
			FKismetEditorUtilities::GenerateBlueprintSkeleton(BP, true);
			const bool bOk = BP->SkeletonGeneratedClass != nullptr;
			UE_LOG(LogInvBuilderCommon, Display, TEXT("Skeleton %s: %s"), *BP->GetName(), bOk ? TEXT("OK") : TEXT("FAILED"));
			return bOk;
		}
		FCompilerResultsLog Log;
		Log.bSilentMode = false;
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::None, &Log);
		UE_LOG(LogInvBuilderCommon, Display, TEXT("Compile %s: errors=%d warnings=%d status=%d"), *BP->GetName(), Log.NumErrors, Log.NumWarnings, (int32)BP->Status);
		if (Log.NumErrors > 0)
		{
			for (const TSharedRef<FTokenizedMessage>& Msg : Log.Messages)
			{
				if (Msg->GetSeverity() == EMessageSeverity::Error)
				{
					UE_LOG(LogInvBuilderCommon, Error, TEXT("  %s"), *Msg->ToText().ToString());
				}
			}
		}
		return Log.NumErrors == 0;
	}

	bool SaveAsset(UObject* Asset)
	{
		if (!Asset) return false;
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString FileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bOk = UPackage::SavePackage(Package, Asset, *FileName, Args);
		UE_LOG(LogInvBuilderCommon, Display, TEXT("Save %s: %s"), *Package->GetName(), bOk ? TEXT("OK") : TEXT("FAILED"));
		return bOk;
	}
}

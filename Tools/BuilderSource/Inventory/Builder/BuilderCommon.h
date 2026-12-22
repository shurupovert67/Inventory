#pragma once

#include "CoreMinimal.h"

class UBlueprint;
class UWidgetBlueprint;
class UObject;

namespace InvBuilder
{
	UBlueprint* CreateBlueprintAsset(const FString& PackagePath, const FString& AssetName, UClass* ParentClass);
	UWidgetBlueprint* CreateWidgetBlueprintAsset(const FString& PackagePath, const FString& AssetName);
	bool CompileBP(UBlueprint* BP, bool bSkeletonOnly = false);
	bool SaveAsset(UObject* Asset);
	FString AssetPath(const FString& PackagePath, const FString& AssetName);
}

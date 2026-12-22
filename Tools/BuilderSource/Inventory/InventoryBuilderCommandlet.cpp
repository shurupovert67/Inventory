#include "InventoryBuilderCommandlet.h"
#include "Builder/BuilderCommon.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Engine/Blueprint.h"

extern UBlueprint* BuildCustomizationComponent();
extern UBlueprint* BuildCustomizationUI(UBlueprint* ComponentBP);
extern bool BuildCharacterIntegration(UBlueprint* ComponentBP, UBlueprint* HudBP);
extern void LogRigInfoForBuilder();

UInventoryBuilderCommandlet::UInventoryBuilderCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UInventoryBuilderCommandlet::Main(const FString& Params)
{
	UE_LOG(LogTemp, Display, TEXT("INVENTORY_BUILDER_START Params=%s"), *Params);

	UBlueprint* Comp = BuildCustomizationComponent();
	if (Comp)
	{
		InvBuilder::SaveAsset(Comp);
		UBlueprint* Hud = BuildCustomizationUI(Comp);
		if (Hud)
		{
			BuildCharacterIntegration(Comp, Hud);
		}
	}

	UE_LOG(LogTemp, Display, TEXT("INVENTORY_BUILDER_DONE"));
	return 0;
}

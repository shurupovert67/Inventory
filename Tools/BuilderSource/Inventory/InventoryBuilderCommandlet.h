#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "InventoryBuilderCommandlet.generated.h"

UCLASS()
class UInventoryBuilderCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UInventoryBuilderCommandlet();
	virtual int32 Main(const FString& Params) override;
};

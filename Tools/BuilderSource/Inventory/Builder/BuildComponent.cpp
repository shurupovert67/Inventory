#include "BuilderCommon.h"
#include "GraphDSL.h"

#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "ReferenceSkeleton.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallDelegate.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetDataTableRow.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_LoadAsset.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/DataTableFunctionLibrary.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvComp, Log, All);

namespace
{
	const TCHAR* GPackage = TEXT("/Game/Customization/Blueprints");

	UEdGraphPin* SelfVar(FBPGraphBuilder& B, UEdGraph* G, FName Var)
	{
		return FBPGraphBuilder::Output(B.GetSelfVar(G, Var), Var);
	}

	UEdGraphPin* StartBody(FBPFunctionContext& F)
	{
		UEdGraphPin* In = F.ExecIn();
		UEdGraphPin* Out = F.ExecOut();
		if (In && Out) In->BreakLinkTo(Out);
		return In;
	}

	void FinishAt(FBPGraphBuilder& B, FBPFunctionContext& F, UEdGraphPin* Cur, const TCHAR* Ctx)
	{
		FBPGraphBuilder::LinkChecked(Cur, F.ExecOut(), Ctx);
	}

	UK2Node_FunctionResult* AddExtraResult(FBPGraphBuilder& B, FBPFunctionContext& F)
	{
		UK2Node_FunctionResult* R = NewObject<UK2Node_FunctionResult>(F.Graph);
		R->FunctionReference = F.Entry->FunctionReference;
		R->CreateNewGuid();
		R->AllocateDefaultPins();
		B.Place(R, F.Graph);
		for (UEdGraphPin* P : F.Result->Pins)
		{
			if (P->Direction == EGPD_Input && P->PinName != UEdGraphSchema_K2::PN_Execute)
			{
				UEdGraphPin* NP = R->CreateUserDefinedPin(P->PinName, P->PinType, EGPD_Input, false);
				if (NP)
				{
					NP->DefaultValue = P->DefaultValue;
					NP->DefaultObject = P->DefaultObject;
					NP->DefaultTextValue = P->DefaultTextValue;
				}
			}
		}
		return R;
	}

	UK2Node_CallFunction* MapFind(FBPGraphBuilder& B, UEdGraph* G, FName MapVar, UEdGraphPin* Key)
	{
		auto* N = B.CallNative(G, UBlueprintMapLibrary::StaticClass(), FName("Map_Find"));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, MapVar), FBPGraphBuilder::Input(N, "TargetMap"), TEXT("MapFind target"));
		FBPGraphBuilder::LinkChecked(Key, FBPGraphBuilder::Input(N, "Key"), TEXT("MapFind key"));
		return N;
	}

	UK2Node_CallFunction* MapLength(FBPGraphBuilder& B, UEdGraph* G, FName MapVar)
	{
		auto* N = B.CallNative(G, UBlueprintMapLibrary::StaticClass(), FName("Map_Length"));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, MapVar), FBPGraphBuilder::Input(N, "TargetMap"), TEXT("MapLength target"));
		return N;
	}

	UK2Node_CallFunction* MapAdd(FBPGraphBuilder& B, UEdGraph* G, FName MapVar, UEdGraphPin* Key, UEdGraphPin* Value, UEdGraphPin* ExecIn)
	{
		auto* N = B.CallNative(G, UBlueprintMapLibrary::StaticClass(), FName("Map_Add"));
		FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), TEXT("MapAdd exec"));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, MapVar), FBPGraphBuilder::Input(N, "TargetMap"), TEXT("MapAdd target"));
		FBPGraphBuilder::LinkChecked(Key, FBPGraphBuilder::Input(N, "Key"), TEXT("MapAdd key"));
		FBPGraphBuilder::LinkChecked(Value, FBPGraphBuilder::Input(N, "Value"), TEXT("MapAdd value"));
		return N;
	}

	UK2Node_CallFunction* MapRemove(FBPGraphBuilder& B, UEdGraph* G, FName MapVar, UEdGraphPin* Key, UEdGraphPin* ExecIn)
	{
		auto* N = B.CallNative(G, UBlueprintMapLibrary::StaticClass(), FName("Map_Remove"));
		if (ExecIn) FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), TEXT("MapRemove exec"));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, MapVar), FBPGraphBuilder::Input(N, "TargetMap"), TEXT("MapRemove target"));
		FBPGraphBuilder::LinkChecked(Key, FBPGraphBuilder::Input(N, "Key"), TEXT("MapRemove key"));
		return N;
	}

	UK2Node_CallFunction* MakeArrayCall(FBPGraphBuilder& B, UEdGraph* G, FName FuncName, FName ArrVar)
	{
		UFunction* Fn = UKismetArrayLibrary::StaticClass()->FindFunctionByName(FuncName);
		UK2Node_CallArrayFunction* N = NewObject<UK2Node_CallArrayFunction>(G);
		N->SetFromFunction(Fn);
		N->AllocateDefaultPins();
		B.Place(N, G);
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, ArrVar), FBPGraphBuilder::Input(N, "TargetArray"), TEXT("ArrayCall target"));
		return N;
	}

	UK2Node_CallFunction* ArrayGet(FBPGraphBuilder& B, UEdGraph* G, FName ArrVar, UEdGraphPin* Index)
	{
		UK2Node_CallFunction* N = MakeArrayCall(B, G, FName("Array_Get"), ArrVar);
		FBPGraphBuilder::LinkChecked(Index, FBPGraphBuilder::Input(N, "Index"), TEXT("ArrayGet index"));
		return N;
	}

	UK2Node_CallFunction* ArrayLength(FBPGraphBuilder& B, UEdGraph* G, FName ArrVar)
	{
		return MakeArrayCall(B, G, FName("Array_Length"), ArrVar);
	}

	UK2Node_CallFunction* NameNotEqualLit(FBPGraphBuilder& B, UEdGraph* G, UEdGraphPin* A, const FString& LiteralB)
	{
		auto* N = B.CallNative(G, UKismetMathLibrary::StaticClass(), FName("NotEqual_NameName"));
		FBPGraphBuilder::LinkChecked(A, FBPGraphBuilder::Input(N, "A"), TEXT("NameNELit A"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "B"), LiteralB);
		return N;
	}

	UK2Node_CallFunction* NameNotEqual(FBPGraphBuilder& B, UEdGraph* G, UEdGraphPin* A, UEdGraphPin* Bpin)
	{
		auto* N = B.CallNative(G, UKismetMathLibrary::StaticClass(), FName("NotEqual_NameName"));
		FBPGraphBuilder::LinkChecked(A, FBPGraphBuilder::Input(N, "A"), TEXT("NameNE A"));
		FBPGraphBuilder::LinkChecked(Bpin, FBPGraphBuilder::Input(N, "B"), TEXT("NameNE B"));
		return N;
	}

	UEdGraphPin* StructOut(UK2Node_BreakStruct* Node, FName LogicalName)
	{
		if (!Node) return nullptr;
		const FString Prefix = LogicalName.ToString() + TEXT("_");
		for (UEdGraphPin* P : Node->Pins)
		{
			if (P && P->Direction == EGPD_Output && (P->PinName == LogicalName || P->PinName.ToString().StartsWith(Prefix))) return P;
		}
		return nullptr;
	}

	void WriteEnumValue(FProperty* Prop, void* Addr, int64 Value)
	{
		if (FEnumProperty* EP = CastField<FEnumProperty>(Prop))
		{
			EP->GetUnderlyingProperty()->SetIntPropertyValue(Addr, Value);
		}
		else if (FByteProperty* BP = CastField<FByteProperty>(Prop))
		{
			*static_cast<uint8*>(Addr) = static_cast<uint8>(Value);
		}
		else if (FIntProperty* IP = CastField<FIntProperty>(Prop))
		{
			*static_cast<int32*>(Addr) = static_cast<int32>(Value);
		}
	}

	void ConfigureComponentCDO(UBlueprint* BP, UDataTable* ItemTable, USkeletalMesh* Skel)
	{
		UClass* Cls = BP->GeneratedClass;
		check(Cls);
		UObject* CDO = Cls->GetDefaultObject();
		check(CDO);

		if (FObjectProperty* TableProp = FindFProperty<FObjectProperty>(Cls, TEXT("ItemTable")))
		{
			TableProp->SetObjectPropertyValue_InContainer(CDO, ItemTable);
		}

		const int32 NumSlots = 5;
		if (FArrayProperty* Arr = FindFProperty<FArrayProperty>(Cls, TEXT("SlotOrder")))
		{
			FScriptArrayHelper H(Arr, Arr->ContainerPtrToValuePtr<void>(CDO));
			H.Resize(NumSlots);
			for (int32 i = 0; i < NumSlots; ++i) WriteEnumValue(Arr->Inner, H.GetRawPtr(i), i);
		}
		if (FMapProperty* MapProp = FindFProperty<FMapProperty>(Cls, TEXT("SlotIndexByType")))
		{
			FScriptMapHelper H(MapProp, MapProp->ContainerPtrToValuePtr<void>(CDO));
			H.EmptyValues(NumSlots);
			for (int32 i = 0; i < NumSlots; ++i)
			{
				uint8 KeyBuf[16] = { 0 };
				WriteEnumValue(MapProp->KeyProp, KeyBuf, i);
				int32 Val = i;
				H.AddPair(KeyBuf, &Val);
			}
		}

		auto SetTextArray = [&](const TCHAR* PropName, const TArray<FString>& Values)
		{
			if (FArrayProperty* Arr = FindFProperty<FArrayProperty>(Cls, PropName))
			{
				FScriptArrayHelper H(Arr, Arr->ContainerPtrToValuePtr<void>(CDO));
				H.Resize(Values.Num());
				for (int32 i = 0; i < Values.Num(); ++i)
				{
					FText* T = reinterpret_cast<FText*>(H.GetRawPtr(i));
					*T = FText::FromString(Values[i]);
				}
			}
		};
		SetTextArray(TEXT("SlotLabels"), { TEXT("Головной убор"), TEXT("Верхняя часть"), TEXT("Нижняя часть"), TEXT("Обувь"), TEXT("Аксессуар") });
		SetTextArray(TEXT("SlotHints"), { TEXT("Head"), TEXT("Body"), TEXT("Legs"), TEXT("Shoes"), TEXT("Accessory") });

		const TArray<FName> Sockets = { FName("head"), FName("spine_03"), FName("pelvis"), FName("root"), FName("spine_05") };
		if (FArrayProperty* Arr = FindFProperty<FArrayProperty>(Cls, TEXT("SlotSockets")))
		{
			FScriptArrayHelper H(Arr, Arr->ContainerPtrToValuePtr<void>(CDO));
			H.Resize(Sockets.Num());
			for (int32 i = 0; i < Sockets.Num(); ++i) *reinterpret_cast<FName*>(H.GetRawPtr(i)) = Sockets[i];
		}

		// Desired placement of each item in the mannequin's reference pose (mesh component space: X lateral, Y forward, Z up).
		struct FSlotPlacement { FVector Loc; FRotator Rot; FVector Scale; };
		const TArray<FSlotPlacement> Placement = {
			{ FVector(0, -0.8, 169.6), FRotator::ZeroRotator, FVector(0.78) },                 // Head
			{ FVector(0, -0.6, 133.0), FRotator::ZeroRotator, FVector(0.64) },                 // Body
			{ FVector(0, 2.6, 80.8), FRotator::ZeroRotator, FVector(0.78) },                   // Legs
			{ FVector(0.0, -1.1, 2.1), FRotator::ZeroRotator, FVector(1.10, 0.85, 0.82) },     // Shoes
			{ FVector(0, -16.8, 126.1), FRotator::ZeroRotator, FVector(0.80) }                 // Accessory
		};
		TArray<FTransform> RelTransforms;
		RelTransforms.SetNum(NumSlots);
		if (Skel)
		{
			const FReferenceSkeleton& RS = Skel->GetRefSkeleton();
			const TArray<FTransform>& Local = RS.GetRefBonePose();
			TArray<FTransform> Comp;
			Comp.SetNum(Local.Num());
			for (int32 i = 0; i < Local.Num(); ++i)
			{
				const int32 P = RS.GetParentIndex(i);
				Comp[i] = P >= 0 ? Local[i] * Comp[P] : Local[i];
			}
			for (int32 i = 0; i < NumSlots; ++i)
			{
				const int32 BoneIdx = RS.FindBoneIndex(Sockets[i]);
				const FTransform Desired(Placement[i].Rot, Placement[i].Loc, Placement[i].Scale);
				RelTransforms[i] = BoneIdx != INDEX_NONE ? Desired.GetRelativeTransform(Comp[BoneIdx]) : Desired;
			}
		}
		if (FArrayProperty* Arr = FindFProperty<FArrayProperty>(Cls, TEXT("SlotTransforms")))
		{
			FScriptArrayHelper H(Arr, Arr->ContainerPtrToValuePtr<void>(CDO));
			H.Resize(RelTransforms.Num());
			for (int32 i = 0; i < RelTransforms.Num(); ++i) *reinterpret_cast<FTransform*>(H.GetRawPtr(i)) = RelTransforms[i];
		}
		UE_LOG(LogInvComp, Display, TEXT("CDO configured: table=%s slots=%d"), *GetNameSafe(ItemTable), NumSlots);
	}

	UK2Node_VariableGet* ExternalVarGet(FBPGraphBuilder& B, UEdGraph* G, FName VarName, UClass* OwnerClass, UEdGraphPin* Target)
	{
		UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(G);
		N->VariableReference.SetExternalMember(VarName, OwnerClass);
		N->AllocateDefaultPins();
		B.Place(N, G);
		if (Target)
		{
			UEdGraphPin* SelfPin = FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self);
			if (!SelfPin) SelfPin = FBPGraphBuilder::Input(N, TEXT("self"));
			if (SelfPin) FBPGraphBuilder::LinkChecked(Target, SelfPin, FString::Printf(TEXT("ExternalVar %s"), *VarName.ToString()));
		}
		return N;
	}
}

void LogRigInfoForBuilder()
{
	if (UDataTable* DT = LoadObject<UDataTable>(nullptr, TEXT("/Game/BPs/DT_ClothingItems.DT_ClothingItems")))
	{
		if (const UScriptStruct* RS = DT->GetRowStruct())
		{
			for (TFieldIterator<FProperty> It(RS); It; ++It)
			{
				UE_LOG(LogInvComp, Display, TEXT("DT_FIELD %s : %s"), *It->GetName(), *It->GetCPPType());
			}
			for (const auto& Pair : DT->GetRowMap())
			{
				FString IconVal, NameVal;
				if (FProperty* IP = RS->FindPropertyByName(TEXT("Icon_17_987A1CEE4174F7EACEB594AA10BF4E24"))) IP->ExportText_InContainer(0, IconVal, Pair.Value, RS, nullptr, PPF_None);
				if (FProperty* NP = RS->FindPropertyByName(TEXT("ItemName_2_E4DDA3274AD3D3066D4E8AA9B33653FB"))) NP->ExportText_InContainer(0, NameVal, Pair.Value, RS, nullptr, PPF_None);
				UE_LOG(LogInvComp, Display, TEXT("DT_ROW %s name=%s icon=%s"), *Pair.Key.ToString(), *NameVal, *IconVal);
			}
		}
	}
	USkeletalMesh* Skel = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
	if (Skel)
	{
		const FBoxSphereBounds B = Skel->GetBounds();
		UE_LOG(LogInvComp, Display, TEXT("RIG bounds origin=(%.1f,%.1f,%.1f) extent=(%.1f,%.1f,%.1f)"), B.Origin.X, B.Origin.Y, B.Origin.Z, B.BoxExtent.X, B.BoxExtent.Y, B.BoxExtent.Z);
		const FReferenceSkeleton& RS = Skel->GetRefSkeleton();
		const TArray<FTransform>& Local = RS.GetRefBonePose();
		TArray<FTransform> Comp;
		Comp.SetNum(Local.Num());
		for (int32 i = 0; i < Local.Num(); ++i)
		{
			const int32 P = RS.GetParentIndex(i);
			Comp[i] = P >= 0 ? Local[i] * Comp[P] : Local[i];
		}
		for (const TCHAR* BoneName : { TEXT("root"), TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("ball_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("clavicle_l"), TEXT("upperarm_l") })
		{
			const int32 Idx = RS.FindBoneIndex(FName(BoneName));
			if (Idx != INDEX_NONE)
			{
				const FTransform& T = Comp[Idx];
				const FVector L = T.GetLocation(); const FRotator R = T.Rotator(); const FVector S = T.GetScale3D();
				UE_LOG(LogInvComp, Display, TEXT("RIG %s loc=(%.1f,%.1f,%.1f) rot=(P%.1f,Y%.1f,R%.1f) scale=(%.2f,%.2f,%.2f)"), BoneName, L.X, L.Y, L.Z, R.Pitch, R.Yaw, R.Roll, S.X, S.Y, S.Z);
			}
		}
	}
	for (const TCHAR* Path : {
		TEXT("/Game/BPs/Data/Meshes/SM_Helmet_Iron.SM_Helmet_Iron"),
		TEXT("/Game/BPs/Data/Meshes/SM_Chestplate_Iron.SM_Chestplate_Iron"),
		TEXT("/Game/BPs/Data/Meshes/SM_Leggings_Iron.SM_Leggings_Iron"),
		TEXT("/Game/BPs/Data/Meshes/SM_Boots_Iron.SM_Boots_Iron"),
		TEXT("/Game/BPs/Data/Meshes/SM_Backpack_Large.SM_Backpack_Large"),
		TEXT("/Game/BPs/Data/Meshes/SM_Backpack_Small.SM_Backpack_Small") })
	{
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Path);
		if (M)
		{
			const FBoxSphereBounds B = M->GetBounds();
			UE_LOG(LogInvComp, Display, TEXT("MESH %s origin=(%.1f,%.1f,%.1f) extent=(%.1f,%.1f,%.1f)"), *M->GetName(), B.Origin.X, B.Origin.Y, B.Origin.Z, B.BoxExtent.X, B.BoxExtent.Y, B.BoxExtent.Z);
		}
	}
}

UBlueprint* BuildCustomizationComponent()
{
	using namespace InvBuilder;

	UEnum* SlotEnum = LoadObject<UEnum>(nullptr, TEXT("/Game/BPs/E_EquipmentSlot.E_EquipmentSlot"));
	UScriptStruct* ItemStruct = LoadObject<UScriptStruct>(nullptr, TEXT("/Game/BPs/ST_Customization.ST_Customization"));
	UDataTable* ItemTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/BPs/DT_ClothingItems.DT_ClothingItems"));
	check(SlotEnum && ItemStruct && ItemTable);

	UBlueprint* BP = CreateBlueprintAsset(GPackage, TEXT("BP_CustomizationComponent"), UActorComponent::StaticClass());
	FBPGraphBuilder B(BP);
	UEdGraph* EG = B.EventGraph();
	check(EG);

	const FEdGraphPinType TSlot = InvTypes::Enum(SlotEnum);
	const FEdGraphPinType TItemData = InvTypes::Struct(ItemStruct);

	// ---- Variables -------------------------------------------------------------
	B.AddVar("ItemTable", InvTypes::Object(UDataTable::StaticClass()));
	B.AddVar("InventoryItems", InvTypes::Array(InvTypes::Name()));
	B.AddVar("RequestedMesh", InvTypes::SoftObject(UStaticMesh::StaticClass()));
	B.AddVar("EquippedItems", InvTypes::Map(TSlot, InvTypes::Name()));
	B.AddVar("PendingItems", InvTypes::Map(TSlot, InvTypes::Name()));
	B.AddVar("MeshComponents", InvTypes::Map(TSlot, InvTypes::Object(UStaticMeshComponent::StaticClass())));
	B.AddVar("SlotOrder", InvTypes::Array(TSlot));
	B.AddVar("SlotIndexByType", InvTypes::Map(TSlot, InvTypes::Int()));
	B.AddVar("SlotLabels", InvTypes::Array(InvTypes::Text()));
	B.AddVar("SlotHints", InvTypes::Array(InvTypes::Text()));
	B.AddVar("SlotSockets", InvTypes::Array(InvTypes::Name()));
	B.AddVar("SlotTransforms", InvTypes::Array(InvTypes::Struct(TBaseStructure<FTransform>::Get())));

	// ---- Dispatcher and latent load event --------------------------------------
	B.AddEventDispatcher("OnEquipmentChanged");
	UK2Node_CustomEvent* EvStartLoad = B.AddCustomEvent(EG, "StartAsyncLoad");

	// ---- Function signatures ---------------------------------------------------
	FBPFunctionContext& FInit = B.AddFunction("InitializeInventory", {}, {});
	FBPFunctionContext& FGetData = B.AddFunction("GetItemData", { { "RowName", InvTypes::Name() } }, { { "ItemData", TItemData }, { "Found", InvTypes::Bool() } });
	FBPFunctionContext& FGetInv = B.AddFunction("GetInventoryItems", {}, { { "Items", InvTypes::Array(InvTypes::Name()) } });
	FBPFunctionContext& FGetSlots = B.AddFunction("GetSlotOrder", {}, { { "Slots", InvTypes::Array(TSlot) } });
	FBPFunctionContext& FSlotCount = B.AddFunction("GetSlotCount", {}, { { "Count", InvTypes::Int() } });
	FBPFunctionContext& FGetEquipped = B.AddFunction("GetEquippedItem", { { "Slot", TSlot } }, { { "ItemRow", InvTypes::Name() } });
	FBPFunctionContext& FGetPending = B.AddFunction("GetPendingItem", { { "Slot", TSlot } }, { { "ItemRow", InvTypes::Name() } });
	FBPFunctionContext& FEquippedCount = B.AddFunction("GetEquippedCount", {}, { { "Count", InvTypes::Int() } });
	FBPFunctionContext& FHasPending = B.AddFunction("HasPendingLoads", {}, { { "HasPending", InvTypes::Bool() } });
	FBPFunctionContext& FSlotIndex = B.AddFunction("GetSlotIndex", { { "Slot", TSlot } }, { { "Index", InvTypes::Int() } });
	FBPFunctionContext& FSlotLabel = B.AddFunction("GetSlotLabel", { { "Slot", TSlot } }, { { "Label", InvTypes::Text() } });
	FBPFunctionContext& FSlotHint = B.AddFunction("GetSlotHint", { { "Slot", TSlot } }, { { "Hint", InvTypes::Text() } });
	FBPFunctionContext& FSlotSocket = B.AddFunction("GetSlotSocket", { { "Slot", TSlot } }, { { "Socket", InvTypes::Name() } });
	FBPFunctionContext& FSlotTransform = B.AddFunction("GetSlotTransform", { { "Slot", TSlot } }, { { "Transform", InvTypes::Struct(TBaseStructure<FTransform>::Get()) } });
	FBPFunctionContext& FEquip = B.AddFunction("EquipItem", { { "RowName", InvTypes::Name() } }, {});
	FBPFunctionContext& FFinish = B.AddFunction("FinishEquip", { { "LoadedObject", InvTypes::Object(UObject::StaticClass()) } }, {});
	FBPFunctionContext& FAttach = B.AddFunction("AttachLoadedMesh", { { "Slot", TSlot }, { "RowName", InvTypes::Name() }, { "LoadedObject", InvTypes::Object(UObject::StaticClass()) } }, {});
	FBPFunctionContext& FRemoveMesh = B.AddFunction("RemoveSlotMesh", { { "Slot", TSlot } }, {});
	FBPFunctionContext& FUnequipSlot = B.AddFunction("UnequipSlot", { { "Slot", TSlot } }, {});
	FBPFunctionContext& FUnequipAll = B.AddFunction("UnequipAll", {}, {});

	// ---- Skeleton compile so self-calls resolve --------------------------------
	if (!CompileBP(BP, true))
	{
		UE_LOG(LogInvComp, Error, TEXT("Component skeleton compile failed"));
		return BP;
	}

	// ============================================================================
	// InitializeInventory
	// ============================================================================
	{
		UEdGraph* G = FInit.Graph;
		UEdGraphPin* Cur = StartBody(FInit);
		auto* RowNames = B.CallNative(G, UDataTableFunctionLibrary::StaticClass(), FName("GetDataTableRowNames"));
		FBPGraphBuilder::LinkChecked(Cur, RowNames->GetExecPin(), TEXT("Init GetRowNames exec"));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, "ItemTable"), FBPGraphBuilder::Input(RowNames, "Table"), TEXT("Init table"));
		auto* SetInv = B.SetSelfVar(G, "InventoryItems", FBPGraphBuilder::Output(RowNames, "OutRowNames"), RowNames->GetThenPin());
		Cur = SetInv->GetThenPin();
		for (FName MapName : { FName("EquippedItems"), FName("PendingItems"), FName("MeshComponents") })
		{
			auto* Clr = B.CallNative(G, UBlueprintMapLibrary::StaticClass(), FName("Map_Clear"));
			FBPGraphBuilder::LinkChecked(Cur, Clr->GetExecPin(), TEXT("Init clear exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(B, G, MapName), FBPGraphBuilder::Input(Clr, "TargetMap"), TEXT("Init clear target"));
			Cur = Clr->GetThenPin();
		}
		FinishAt(B, FInit, Cur, TEXT("Init end"));
	}

	// ============================================================================
	// GetItemData
	// ============================================================================
	{
		UEdGraph* G = FGetData.Graph;
		UEdGraphPin* Cur = StartBody(FGetData);
		auto* Row = B.GetDataTableRow(G, ItemTable, Cur, FGetData.ParamIn("RowName"));
		UEdGraphPin* DataOut = FGetData.ParamOut("ItemData");
		UEdGraphPin* FoundOut = FGetData.ParamOut("Found");
		FBPGraphBuilder::SetDef(FoundOut, TEXT("true"));
		FBPGraphBuilder::LinkChecked(Row->GetResultPin(), DataOut, TEXT("GetItemData result"));
		FBPGraphBuilder::LinkChecked(Row->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output), FGetData.ExecOut(), TEXT("GetItemData found"));
		auto* Fail = AddExtraResult(B, FGetData);
		if (UEdGraphPin* FF = FBPGraphBuilder::Input(Fail, "Found")) FBPGraphBuilder::SetDef(FF, TEXT("false"));
		FBPGraphBuilder::LinkChecked(Row->GetRowNotFoundPin(), FBPGraphBuilder::Input(Fail, UEdGraphSchema_K2::PN_Execute), TEXT("GetItemData notfound"));
	}

	// ============================================================================
	// Simple getters
	// ============================================================================
	{
		UEdGraph* G = FGetInv.Graph;
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, "InventoryItems"), FGetInv.ParamOut("Items"), TEXT("GetInventoryItems"));
	}
	{
		UEdGraph* G = FGetSlots.Graph;
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, "SlotOrder"), FGetSlots.ParamOut("Slots"), TEXT("GetSlotOrder"));
	}
	{
		UEdGraph* G = FSlotCount.Graph;
		auto* Len = ArrayLength(B, G, "SlotOrder");
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Len, "ReturnValue"), FSlotCount.ParamOut("Count"), TEXT("GetSlotCount"));
	}
	{
		UEdGraph* G = FGetEquipped.Graph;
		auto* Find = MapFind(B, G, "EquippedItems", FGetEquipped.ParamIn("Slot"));
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Find, "Value"), FGetEquipped.ParamOut("ItemRow"), TEXT("GetEquippedItem"));
	}
	{
		UEdGraph* G = FGetPending.Graph;
		auto* Find = MapFind(B, G, "PendingItems", FGetPending.ParamIn("Slot"));
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Find, "Value"), FGetPending.ParamOut("ItemRow"), TEXT("GetPendingItem"));
	}
	{
		UEdGraph* G = FEquippedCount.Graph;
		auto* Len = MapLength(B, G, "EquippedItems");
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Len, "ReturnValue"), FEquippedCount.ParamOut("Count"), TEXT("GetEquippedCount"));
	}
	{
		UEdGraph* G = FHasPending.Graph;
		auto* Len = MapLength(B, G, "PendingItems");
		auto* Gt = B.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Greater_IntInt"));
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Len, "ReturnValue"), FBPGraphBuilder::Input(Gt, "A"), TEXT("HasPending A"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(Gt, "B"), TEXT("0"));
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Gt, "ReturnValue"), FHasPending.ParamOut("HasPending"), TEXT("HasPending"));
	}
	{
		UEdGraph* G = FSlotIndex.Graph;
		auto* Find = MapFind(B, G, "SlotIndexByType", FSlotIndex.ParamIn("Slot"));
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Find, "Value"), FSlotIndex.ParamOut("Index"), TEXT("GetSlotIndex"));
	}

	auto BuildSlotLookup = [&](FBPFunctionContext& F, FName ArrayVar, FName OutName)
	{
		UEdGraph* G = F.Graph;
		UEdGraphPin* Cur = StartBody(F);
		auto* Idx = B.CallSelf(G, "GetSlotIndex", Cur);
		FBPGraphBuilder::LinkChecked(F.ParamIn("Slot"), FBPGraphBuilder::Input(Idx, "Slot"), TEXT("SlotLookup index slot"));
		Cur = Idx->GetThenPin();
		auto* Get = ArrayGet(B, G, ArrayVar, FBPGraphBuilder::Output(Idx, "Index"));
		FBPGraphBuilder::LinkChecked(Cur, F.ExecOut(), TEXT("SlotLookup end"));
		FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Get, "Item"), F.ParamOut(OutName), TEXT("SlotLookup value"));
	};
	BuildSlotLookup(FSlotLabel, "SlotLabels", "Label");
	BuildSlotLookup(FSlotHint, "SlotHints", "Hint");
	BuildSlotLookup(FSlotSocket, "SlotSockets", "Socket");
	BuildSlotLookup(FSlotTransform, "SlotTransforms", "Transform");

	// ============================================================================
	// EquipItem
	// ============================================================================
	{
		UEdGraph* G = FEquip.Graph;
		UEdGraphPin* Cur = StartBody(FEquip);
		auto* GetData = B.CallSelf(G, "GetItemData", Cur);
		FBPGraphBuilder::LinkChecked(FEquip.ParamIn("RowName"), FBPGraphBuilder::Input(GetData, "RowName"), TEXT("Equip GetData row"));
		Cur = GetData->GetThenPin();
		auto* DataBr = B.Branch(G, Cur, FBPGraphBuilder::Output(GetData, "Found"));
		FBPGraphBuilder::LinkChecked(DataBr->GetElsePin(), FEquip.ExecOut(), TEXT("Equip not found"));

		auto* Brk = B.Break(G, ItemStruct, FBPGraphBuilder::Output(GetData, "ItemData"));
		UEdGraphPin* SlotPin = StructOut(Brk, "SlotType");

		auto* GetEq = B.CallSelf(G, "GetEquippedItem", DataBr->GetThenPin());
		FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetEq, "Slot"), TEXT("Equip GetEquipped slot"));
		Cur = GetEq->GetThenPin();
		auto* Ne = NameNotEqual(B, G, FBPGraphBuilder::Output(GetEq, "ItemRow"), FEquip.ParamIn("RowName"));
		auto* SameBr = B.Branch(G, Cur, FBPGraphBuilder::Output(Ne, "ReturnValue"));
		FBPGraphBuilder::LinkChecked(SameBr->GetElsePin(), FEquip.ExecOut(), TEXT("Equip already equipped"));

		auto* RemoveMesh = B.CallSelf(G, "RemoveSlotMesh", SameBr->GetThenPin());
		FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(RemoveMesh, "Slot"), TEXT("Equip RemoveMesh slot"));
		Cur = RemoveMesh->GetThenPin();
		auto* AddEq = MapAdd(B, G, "EquippedItems", SlotPin, FEquip.ParamIn("RowName"), Cur);
		Cur = AddEq->GetThenPin();
		auto* AddPend = MapAdd(B, G, "PendingItems", SlotPin, FEquip.ParamIn("RowName"), Cur);
		Cur = AddPend->GetThenPin();
		auto* CallChanged = B.CallDelegateSelf(G, "OnEquipmentChanged", Cur);
		Cur = CallChanged->GetThenPin();
		auto* SetReq = B.SetSelfVar(G, "RequestedMesh", StructOut(Brk, "ClothingMesh"), Cur);
		Cur = SetReq->GetThenPin();
		auto* StartLoad = B.CallSelf(G, "StartAsyncLoad", Cur);
		Cur = StartLoad->GetThenPin();
		FBPGraphBuilder::LinkChecked(Cur, FEquip.ExecOut(), TEXT("Equip end"));
	}

	// ============================================================================
	// StartAsyncLoad (Event Graph: latent on-demand load)
	// ============================================================================
	{
		UEdGraphPin* Cur = FBPGraphBuilder::Output(EvStartLoad, UEdGraphSchema_K2::PN_Then);
		auto* Load = B.AsyncLoadAsset(EG, Cur, SelfVar(B, EG, "RequestedMesh"));
		if (Load)
		{
			UEdGraphPin* Completed = FBPGraphBuilder::Output(Load, TEXT("Completed"));
			auto* Finish = B.CallSelf(EG, "FinishEquip", Completed);
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Load, TEXT("Object")), FBPGraphBuilder::Input(Finish, "LoadedObject"), TEXT("Load Finish object"));
		}
		else
		{
			UE_LOG(LogInvComp, Error, TEXT("AsyncLoadAsset node creation failed"));
		}
	}

	// ============================================================================
	// FinishEquip - matches a completed async load against the pending slot(s)
	// ============================================================================
	{
		UEdGraph* G = FFinish.Graph;
		UEdGraphPin* Cur = StartBody(FFinish);
		auto* Loop = B.ForEachLoop(G, Cur, SelfVar(B, G, "SlotOrder"));
		if (Loop)
		{
			UEdGraphPin* Body = FBPGraphBuilder::Output(Loop, "LoopBody");
			UEdGraphPin* SlotPin = FBPGraphBuilder::Output(Loop, "Array Element");
			UEdGraphPin* Completed = FBPGraphBuilder::Output(Loop, "Completed");

			auto* GetPend = B.CallSelf(G, "GetPendingItem", Body);
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetPend, "Slot"), TEXT("Finish GetPend slot"));
			auto* HasPend = NameNotEqualLit(B, G, FBPGraphBuilder::Output(GetPend, "ItemRow"), TEXT("None"));
			auto* BrPend = B.Branch(G, GetPend->GetThenPin(), FBPGraphBuilder::Output(HasPend, "ReturnValue"));

			auto* GetData = B.CallSelf(G, "GetItemData", BrPend->GetThenPin());
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetPend, "ItemRow"), FBPGraphBuilder::Input(GetData, "RowName"), TEXT("Finish GetData row"));
			auto* BrFound = B.Branch(G, GetData->GetThenPin(), FBPGraphBuilder::Output(GetData, "Found"));

			auto* Brk = B.Break(G, ItemStruct, FBPGraphBuilder::Output(GetData, "ItemData"));
			auto* SoftStr = B.CallNative(G, UKismetSystemLibrary::StaticClass(), FName("Conv_SoftObjectReferenceToString"));
			FBPGraphBuilder::LinkChecked(StructOut(Brk, "ClothingMesh"), FBPGraphBuilder::Input(SoftStr, "SoftObjectReference"), TEXT("Finish softstr in"));
			auto* Path = B.CallNative(G, UKismetSystemLibrary::StaticClass(), FName("GetPathName"));
			FBPGraphBuilder::LinkChecked(FFinish.ParamIn("LoadedObject"), FBPGraphBuilder::Input(Path, "Object"), TEXT("Finish path object"));
			auto* Eq = B.CallNative(G, UKismetStringLibrary::StaticClass(), FName("EqualEqual_StrStr"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(SoftStr, "ReturnValue"), FBPGraphBuilder::Input(Eq, "A"), TEXT("Finish match A"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Path, "ReturnValue"), FBPGraphBuilder::Input(Eq, "B"), TEXT("Finish match B"));
			auto* BrMatch = B.Branch(G, BrFound->GetThenPin(), FBPGraphBuilder::Output(Eq, "ReturnValue"));

			auto* Attach = B.CallSelf(G, "AttachLoadedMesh", BrMatch->GetThenPin());
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(Attach, "Slot"), TEXT("Finish Attach slot"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetPend, "ItemRow"), FBPGraphBuilder::Input(Attach, "RowName"), TEXT("Finish Attach row"));
			FBPGraphBuilder::LinkChecked(FFinish.ParamIn("LoadedObject"), FBPGraphBuilder::Input(Attach, "LoadedObject"), TEXT("Finish Attach obj"));

			FBPGraphBuilder::LinkChecked(Completed, FFinish.ExecOut(), TEXT("Finish completed"));
		}
		else
		{
			FBPGraphBuilder::LinkChecked(Cur, FFinish.ExecOut(), TEXT("Finish loop fallback"));
		}
	}

	// ============================================================================
	// AttachLoadedMesh - creates the runtime StaticMeshComponent and attaches it
	// to the character skeleton socket configured for the slot
	// ============================================================================
	{
		UEdGraph* G = FAttach.Graph;
		UEdGraphPin* Cur = StartBody(FAttach);
		auto* GetEq = B.CallSelf(G, "GetEquippedItem", Cur);
		FBPGraphBuilder::LinkChecked(FAttach.ParamIn("Slot"), FBPGraphBuilder::Input(GetEq, "Slot"), TEXT("Attach GetEq slot"));
		Cur = GetEq->GetThenPin();
		auto* Ne = NameNotEqual(B, G, FBPGraphBuilder::Output(GetEq, "ItemRow"), FAttach.ParamIn("RowName"));
		auto* BrStale = B.Branch(G, Cur, FBPGraphBuilder::Output(Ne, "ReturnValue"));
		FBPGraphBuilder::LinkChecked(BrStale->GetThenPin(), FAttach.ExecOut(), TEXT("Attach stale"));

		// This request is current: clear its pending marker.
		auto* RemPend = MapRemove(B, G, "PendingItems", FAttach.ParamIn("Slot"), BrStale->GetElsePin());
		Cur = RemPend->GetThenPin();

		// Cast loaded object to StaticMesh.
		auto* MeshCast = B.MakeCast(G, UStaticMesh::StaticClass(), FAttach.ParamIn("LoadedObject"), Cur, false);
		UEdGraphPin* MeshOk = MeshCast->GetValidCastPin();
		UEdGraphPin* MeshBad = MeshCast->GetInvalidCastPin();

		// Failure path: roll back equipped state.
		auto* BadRemove = MapRemove(B, G, "EquippedItems", FAttach.ParamIn("Slot"), MeshBad);
		auto* BadChanged = B.CallDelegateSelf(G, "OnEquipmentChanged", BadRemove->GetThenPin());
		FBPGraphBuilder::LinkChecked(BadChanged->GetThenPin(), FAttach.ExecOut(), TEXT("Attach bad end"));

		// Valid mesh path.
		auto* SocketCall = B.CallSelf(G, "GetSlotSocket", MeshOk);
		FBPGraphBuilder::LinkChecked(FAttach.ParamIn("Slot"), FBPGraphBuilder::Input(SocketCall, "Slot"), TEXT("Attach Socket slot"));
		Cur = SocketCall->GetThenPin();
		auto* TransCall = B.CallSelf(G, "GetSlotTransform", Cur);
		FBPGraphBuilder::LinkChecked(FAttach.ParamIn("Slot"), FBPGraphBuilder::Input(TransCall, "Slot"), TEXT("Attach Transform slot"));
		Cur = TransCall->GetThenPin();
		UEdGraphPin* SocketPin = FBPGraphBuilder::Output(SocketCall, "Socket");
		UEdGraphPin* TransformPin = FBPGraphBuilder::Output(TransCall, "Transform");

		auto* Owner = B.CallNative(G, UActorComponent::StaticClass(), FName("GetOwner"));
		UEdGraphPin* OwnerPin = FBPGraphBuilder::Output(Owner, "ReturnValue");

		auto* AddComp = B.CallNative(G, AActor::StaticClass(), FName("AddComponentByClass"));
		FBPGraphBuilder::LinkChecked(Cur, AddComp->GetExecPin(), TEXT("Attach AddComp exec"));
		FBPGraphBuilder::LinkChecked(OwnerPin, FBPGraphBuilder::Input(AddComp, UEdGraphSchema_K2::PN_Self), TEXT("Attach AddComp target"));
		if (UEdGraphPin* P = FBPGraphBuilder::Input(AddComp, "Class")) P->DefaultObject = UStaticMeshComponent::StaticClass();
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(AddComp, "bManualAttachment"), TEXT("true"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(AddComp, "bDeferredFinish"), TEXT("false"));
		FBPGraphBuilder::LinkChecked(TransformPin, FBPGraphBuilder::Input(AddComp, "RelativeTransform"), TEXT("Attach AddComp xf"));
		Cur = AddComp->GetThenPin();

		auto* MeshCompCast = B.MakeCast(G, UStaticMeshComponent::StaticClass(), FBPGraphBuilder::Output(AddComp, "ReturnValue"), nullptr, true);
		UEdGraphPin* CompPin = MeshCompCast->GetCastResultPin();

		auto* SetMesh = B.CallNative(G, UStaticMeshComponent::StaticClass(), FName("SetStaticMesh"));
		FBPGraphBuilder::LinkChecked(Cur, SetMesh->GetExecPin(), TEXT("Attach SetMesh exec"));
		FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(SetMesh, UEdGraphSchema_K2::PN_Self), TEXT("Attach SetMesh target"));
		FBPGraphBuilder::LinkChecked(MeshCast->GetCastResultPin(), FBPGraphBuilder::Input(SetMesh, "NewMesh"), TEXT("Attach SetMesh mesh"));
		Cur = SetMesh->GetThenPin();

		auto* SetCollision = B.CallNative(G, UPrimitiveComponent::StaticClass(), FName("SetCollisionProfileName"));
		FBPGraphBuilder::LinkChecked(Cur, SetCollision->GetExecPin(), TEXT("Attach SetCollision exec"));
		FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(SetCollision, UEdGraphSchema_K2::PN_Self), TEXT("Attach SetCollision target"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetCollision, "InCollisionProfileName"), TEXT("NoCollision"));
		Cur = SetCollision->GetThenPin();

		auto* CharCast = B.MakeCast(G, ACharacter::StaticClass(), OwnerPin, Cur, false);
		UEdGraphPin* CharPin = CharCast->GetCastResultPin();
		auto* MeshVar = ExternalVarGet(B, G, "Mesh", ACharacter::StaticClass(), CharPin);
		UEdGraphPin* SkelMesh = FBPGraphBuilder::Output(MeshVar, "Mesh");

		auto* Attach = B.CallNative(G, USceneComponent::StaticClass(), FName("K2_AttachToComponent"));
		FBPGraphBuilder::LinkChecked(CharCast->GetValidCastPin(), Attach->GetExecPin(), TEXT("Attach attach exec"));
		FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(Attach, UEdGraphSchema_K2::PN_Self), TEXT("Attach attach target"));
		FBPGraphBuilder::LinkChecked(SkelMesh, FBPGraphBuilder::Input(Attach, "Parent"), TEXT("Attach attach parent"));
		FBPGraphBuilder::LinkChecked(SocketPin, FBPGraphBuilder::Input(Attach, "SocketName"), TEXT("Attach attach socket"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(Attach, "LocationRule"), TEXT("SnapToTarget"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(Attach, "RotationRule"), TEXT("SnapToTarget"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(Attach, "ScaleRule"), TEXT("SnapToTarget"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(Attach, "bWeldSimulatedBodies"), TEXT("false"));
		Cur = Attach->GetThenPin();

		auto* SetRel = B.CallNative(G, USceneComponent::StaticClass(), FName("K2_SetRelativeTransform"));
		FBPGraphBuilder::LinkChecked(Cur, SetRel->GetExecPin(), TEXT("Attach SetRel exec"));
		FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(SetRel, UEdGraphSchema_K2::PN_Self), TEXT("Attach SetRel target"));
		FBPGraphBuilder::LinkChecked(TransformPin, FBPGraphBuilder::Input(SetRel, "NewTransform"), TEXT("Attach SetRel xf"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetRel, "bSweep"), TEXT("false"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetRel, "bTeleport"), TEXT("false"));
		Cur = SetRel->GetThenPin();

		auto* AddMeshMap = MapAdd(B, G, "MeshComponents", FAttach.ParamIn("Slot"), CompPin, Cur);
		Cur = AddMeshMap->GetThenPin();
		auto* Changed = B.CallDelegateSelf(G, "OnEquipmentChanged", Cur);
		Cur = Changed->GetThenPin();
		FBPGraphBuilder::LinkChecked(Cur, FAttach.ExecOut(), TEXT("Attach ok end"));

		// Character cast failure: treat as failed attach.
		FBPGraphBuilder::LinkChecked(CharCast->GetInvalidCastPin(), BadRemove->GetExecPin(), TEXT("Attach char cast failed"));
	}

	// ============================================================================
	// RemoveSlotMesh
	// ============================================================================
	{
		UEdGraph* G = FRemoveMesh.Graph;
		UEdGraphPin* Cur = StartBody(FRemoveMesh);
		auto* Find = MapFind(B, G, "MeshComponents", FRemoveMesh.ParamIn("Slot"));
		UEdGraphPin* HasComp = FBPGraphBuilder::Output(Find, "ReturnValue");
		UEdGraphPin* CompPin = FBPGraphBuilder::Output(Find, "Value");
		auto* Br = B.Branch(G, Cur, HasComp);

		auto* Destroy = B.CallNative(G, UActorComponent::StaticClass(), FName("K2_DestroyComponent"));
		FBPGraphBuilder::LinkChecked(Br->GetThenPin(), Destroy->GetExecPin(), TEXT("RemoveMesh destroy exec"));
		FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(Destroy, UEdGraphSchema_K2::PN_Self), TEXT("RemoveMesh destroy target"));
		if (UEdGraphPin* ObjPin = FBPGraphBuilder::Input(Destroy, "Object")) FBPGraphBuilder::LinkChecked(CompPin, ObjPin, TEXT("RemoveMesh destroy object"));
		UEdGraphPin* DestroyThen = Destroy->GetThenPin();

		auto* Remove = MapRemove(B, G, "MeshComponents", FRemoveMesh.ParamIn("Slot"), Br->GetElsePin());
		FBPGraphBuilder::LinkChecked(DestroyThen, Remove->GetExecPin(), TEXT("RemoveMesh merge"));
		FBPGraphBuilder::LinkChecked(Remove->GetThenPin(), FRemoveMesh.ExecOut(), TEXT("RemoveMesh end"));
	}

	// ============================================================================
	// UnequipSlot
	// ============================================================================
	{
		UEdGraph* G = FUnequipSlot.Graph;
		UEdGraphPin* Cur = StartBody(FUnequipSlot);
		auto* RemoveMesh = B.CallSelf(G, "RemoveSlotMesh", Cur);
		FBPGraphBuilder::LinkChecked(FUnequipSlot.ParamIn("Slot"), FBPGraphBuilder::Input(RemoveMesh, "Slot"), TEXT("UnequipSlot mesh slot"));
		Cur = RemoveMesh->GetThenPin();
		auto* RemEq = MapRemove(B, G, "EquippedItems", FUnequipSlot.ParamIn("Slot"), Cur);
		Cur = RemEq->GetThenPin();
		auto* RemPend = MapRemove(B, G, "PendingItems", FUnequipSlot.ParamIn("Slot"), Cur);
		Cur = RemPend->GetThenPin();
		auto* Changed = B.CallDelegateSelf(G, "OnEquipmentChanged", Cur);
		Cur = Changed->GetThenPin();
		FBPGraphBuilder::LinkChecked(Cur, FUnequipSlot.ExecOut(), TEXT("UnequipSlot end"));
	}

	// ============================================================================
	// UnequipAll
	// ============================================================================
	{
		UEdGraph* G = FUnequipAll.Graph;
		UEdGraphPin* Cur = StartBody(FUnequipAll);
		auto* Loop = B.ForEachLoop(G, Cur, SelfVar(B, G, "SlotOrder"));
		if (Loop)
		{
			UE_LOG(LogInvComp, Display, TEXT("ForEachLoop pins: %s"), *FString::JoinBy(Loop->Pins, TEXT(","), [](UEdGraphPin* P) { return P->PinName.ToString(); }));
			UEdGraphPin* Body = FBPGraphBuilder::Output(Loop, "LoopBody");
			UEdGraphPin* Completed = FBPGraphBuilder::Output(Loop, "Completed");
			auto* Unequip = B.CallSelf(G, "UnequipSlot", Body);
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Loop, "Array Element"), FBPGraphBuilder::Input(Unequip, "Slot"), TEXT("UnequipAll element"));
			FBPGraphBuilder::LinkChecked(Completed, FUnequipAll.ExecOut(), TEXT("UnequipAll end"));
		}
		else
		{
			FBPGraphBuilder::LinkChecked(Cur, FUnequipAll.ExecOut(), TEXT("UnequipAll fallback"));
		}
	}

	// ---- Full compile -----------------------------------------------------------
	if (CompileBP(BP, false))
	{
		USkeletalMesh* Quinn = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
		ConfigureComponentCDO(BP, ItemTable, Quinn);
	}
	return BP;
}


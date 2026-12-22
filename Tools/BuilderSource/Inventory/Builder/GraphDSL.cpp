#include "GraphDSL.h"

#include "BlueprintEditorLibrary.h"
#include "EdGraphSchema_K2.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/MemberReference.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallDelegate.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_EnumEquality.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetDataTableRow.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_LoadAsset.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Select.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvBuilder, Log, All);

namespace InvTypes
{
	FEdGraphPinType Int() { return UBlueprintEditorLibrary::GetBasicTypeByName(UEdGraphSchema_K2::PC_Int); }
	FEdGraphPinType Bool() { return UBlueprintEditorLibrary::GetBasicTypeByName(UEdGraphSchema_K2::PC_Boolean); }
	FEdGraphPinType Float() { return UBlueprintEditorLibrary::GetBasicTypeByName(UEdGraphSchema_K2::PC_Real); }
	FEdGraphPinType Byte() { FEdGraphPinType T; T.PinCategory = UEdGraphSchema_K2::PC_Byte; return T; }
	FEdGraphPinType Name() { return UBlueprintEditorLibrary::GetBasicTypeByName(UEdGraphSchema_K2::PC_Name); }
	FEdGraphPinType String() { return UBlueprintEditorLibrary::GetBasicTypeByName(UEdGraphSchema_K2::PC_String); }
	FEdGraphPinType Text() { return UBlueprintEditorLibrary::GetBasicTypeByName(UEdGraphSchema_K2::PC_Text); }
	FEdGraphPinType Struct(UScriptStruct* Struct) { return UBlueprintEditorLibrary::GetStructType(Struct); }
	FEdGraphPinType Object(UClass* Class) { return UBlueprintEditorLibrary::GetObjectReferenceType(Class); }
	FEdGraphPinType ClassRef(UClass* Class) { return UBlueprintEditorLibrary::GetClassReferenceType(Class); }
	FEdGraphPinType Enum(UEnum* Enum) { FEdGraphPinType T; T.PinCategory = UEdGraphSchema_K2::PC_Byte; T.PinSubCategoryObject = Enum; return T; }
	FEdGraphPinType SoftObject(UClass* Class) { FEdGraphPinType T; T.PinCategory = UEdGraphSchema_K2::PC_SoftObject; T.PinSubCategoryObject = Class; return T; }
	FEdGraphPinType Array(const FEdGraphPinType& Inner) { return UBlueprintEditorLibrary::GetArrayType(Inner); }
	FEdGraphPinType Map(const FEdGraphPinType& Key, const FEdGraphPinType& Value) { return UBlueprintEditorLibrary::GetMapType(Key, Value); }
}

UEdGraphPin* FBPFunctionContext::ExecIn() const { return Entry ? FBPGraphBuilder::Output(Entry, UEdGraphSchema_K2::PN_Then) : nullptr; }
UEdGraphPin* FBPFunctionContext::ExecOut() const { return Result ? FBPGraphBuilder::Input(Result, UEdGraphSchema_K2::PN_Execute) : nullptr; }
UEdGraphPin* FBPFunctionContext::ParamIn(FName PinName) const { return Entry ? FBPGraphBuilder::Output(Entry, PinName) : nullptr; }
UEdGraphPin* FBPFunctionContext::ParamOut(FName PinName) const { return Result ? FBPGraphBuilder::Input(Result, PinName) : nullptr; }

FBPGraphBuilder::FBPGraphBuilder(UBlueprint* InBP) : BP(InBP)
{
}

FBPGraphBuilder::~FBPGraphBuilder()
{
}

UEdGraph* FBPGraphBuilder::EventGraph() const
{
	return BP && BP->UbergraphPages.Num() > 0 ? BP->UbergraphPages[0] : nullptr;
}

void FBPGraphBuilder::Place(UEdGraphNode* Node, UEdGraph* InGraph)
{
	if (!Node) return;
	if (!InGraph) InGraph = Node->GetGraph();
	check(InGraph);
	Node->CreateNewGuid();
	Node->PostPlacedNewNode();
	Node->SetFlags(RF_Transactional);
	if (!InGraph->Nodes.Contains(Node)) InGraph->AddNode(Node, true, false);
	Node->NodePosX = CursorX;
	Node->NodePosY = CursorY;
	CursorX += 280;
	if (CursorX > 2800)
	{
		CursorX = 200;
		CursorY += 240;
	}
}

bool FBPGraphBuilder::AddVar(FName Name, const FEdGraphPinType& Type, const FString& DefaultValue)
{
	const bool bOk = FBlueprintEditorUtils::AddMemberVariable(BP, Name, Type, DefaultValue);
	if (!bOk) UE_LOG(LogInvBuilder, Error, TEXT("AddVar failed: %s on %s"), *Name.ToString(), *BP->GetName());
	return bOk;
}

UK2Node_VariableGet* FBPGraphBuilder::GetSelfVar(UEdGraph* Graph, FName Name)
{
	UK2Node_VariableGet* Node = NewObject<UK2Node_VariableGet>(Graph);
	Node->VariableReference.SetSelfMember(Name);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	return Node;
}

UK2Node_VariableSet* FBPGraphBuilder::SetSelfVar(UEdGraph* Graph, FName Name, UEdGraphPin* Value, UEdGraphPin* ExecIn)
{
	UK2Node_VariableSet* Node = NewObject<UK2Node_VariableSet>(Graph);
	Node->VariableReference.SetSelfMember(Name);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), FString::Printf(TEXT("SetSelfVar %s exec"), *Name.ToString()));
	if (Value) LinkChecked(Value, Node->FindPin(Name, EGPD_Input), FString::Printf(TEXT("SetSelfVar %s value"), *Name.ToString()));
	return Node;
}

FBPFunctionContext& FBPGraphBuilder::AddFunction(FName Name,
	const TArray<TPair<FName, FEdGraphPinType>>& Inputs,
	const TArray<TPair<FName, FEdGraphPinType>>& Outputs)
{
	UEdGraph* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, Name, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UFunction>(BP, Graph, true, nullptr);

	UK2Node_FunctionEntry* Entry = nullptr;
	for (UEdGraphNode* N : Graph->Nodes)
	{
		UK2Node_FunctionEntry* E = Cast<UK2Node_FunctionEntry>(N);
		if (E) { Entry = E; break; }
	}
	check(Entry);

	UK2Node_FunctionResult* Result = NewObject<UK2Node_FunctionResult>(Graph);
	Result->FunctionReference = Entry->FunctionReference;
	Result->CreateNewGuid();
	Result->AllocateDefaultPins();
	Graph->AddNode(Result, true, false);
	Result->NodePosX = 620;
	Result->NodePosY = 0;

	for (const TPair<FName, FEdGraphPinType>& In : Inputs)
	{
		UEdGraphPin* Pin = Entry->CreateUserDefinedPin(In.Key, In.Value, EGPD_Output);
		check(Pin);
	}
	for (const TPair<FName, FEdGraphPinType>& Out : Outputs)
	{
		UEdGraphPin* Pin = Result->CreateUserDefinedPin(Out.Key, Out.Value, EGPD_Input);
		check(Pin);
	}
	// Default body: straight from entry to result.
	Link(Output(Entry, UEdGraphSchema_K2::PN_Then), Input(Result, UEdGraphSchema_K2::PN_Execute));

	FBPFunctionContext* Ctx = new FBPFunctionContext();
	Ctx->Name = Name;
	Ctx->Graph = Graph;
	Ctx->Entry = Entry;
	Ctx->Result = Result;
	Functions.Add(TUniquePtr<FBPFunctionContext>(Ctx));
	FunctionMap.Add(Name, Ctx);
	return *Ctx;
}

FBPFunctionContext* FBPGraphBuilder::FindFunction(FName Name) const
{
	FBPFunctionContext* const* Found = FunctionMap.Find(Name);
	return Found ? *Found : nullptr;
}

UK2Node_Event* FBPGraphBuilder::AddOverrideEvent(UEdGraph* Graph, FName FunctionName, UClass* OwnerClass)
{
	int32 PosY = 0;
	for (UEdGraphNode* N : Graph->Nodes) PosY = FMath::Max(PosY, N->NodePosY + 240);
	UK2Node_Event* Node = FKismetEditorUtilities::AddDefaultEventNode(BP, Graph, FunctionName, OwnerClass, PosY);
	if (Node) Node->NodePosX = 0;
	return Node;
}

UK2Node_CustomEvent* FBPGraphBuilder::AddCustomEvent(UEdGraph* Graph, FName Name,
	const TArray<TPair<FName, FEdGraphPinType>>& Params)
{
	UK2Node_CustomEvent* Node = NewObject<UK2Node_CustomEvent>(Graph);
	Node->CustomFunctionName = Name;
	Node->CreateNewGuid();
	Node->PostPlacedNewNode();
	Node->AllocateDefaultPins();
	for (const TPair<FName, FEdGraphPinType>& P : Params)
	{
		Node->CreateUserDefinedPin(P.Key, P.Value, EGPD_Output, false);
	}
	Graph->AddNode(Node, true, false);
	Node->NodePosX = 0;
	Node->NodePosY = 500 + 300 * FMath::Max(0, Graph->Nodes.Num() - 2);
	return Node;
}

UK2Node_ComponentBoundEvent* FBPGraphBuilder::AddComponentBoundEvent(UEdGraph* Graph, FName EventName, FName ComponentPropertyName, UClass* ComponentClass)
{
	UClass* BPClass = BP->SkeletonGeneratedClass ? BP->SkeletonGeneratedClass.Get() : BP->GeneratedClass.Get();
	FObjectProperty* CompProp = FindFProperty<FObjectProperty>(BPClass, ComponentPropertyName);
	FMulticastDelegateProperty* DelProp = FindFProperty<FMulticastDelegateProperty>(ComponentClass, EventName);
	if (!CompProp || !DelProp)
	{
		UE_LOG(LogInvBuilder, Error, TEXT("BoundEvent failed: %s.%s on %s (compProp=%d delProp=%d)"), *ComponentPropertyName.ToString(), *EventName.ToString(), *BP->GetName(), CompProp != nullptr, DelProp != nullptr);
		return nullptr;
	}
	UK2Node_ComponentBoundEvent* Node = NewObject<UK2Node_ComponentBoundEvent>(Graph);
	Node->InitializeComponentBoundEventParams(CompProp, DelProp);
	Node->CreateNewGuid();
	Node->PostPlacedNewNode();
	Node->AllocateDefaultPins();
	Graph->AddNode(Node, true, false);
	Node->NodePosX = 0;
	Node->NodePosY = 900 + 300 * FMath::Max(0, Graph->Nodes.Num() - 2);
	return Node;
}

bool FBPGraphBuilder::AddEventDispatcher(FName Name, const TArray<TPair<FName, FEdGraphPinType>>& Params)
{
	const UEdGraphSchema_K2* K2Schema = GetDefault<UEdGraphSchema_K2>();
	FEdGraphPinType DelegateType;
	DelegateType.PinCategory = UEdGraphSchema_K2::PC_MCDelegate;
	if (!FBlueprintEditorUtils::AddMemberVariable(BP, Name, DelegateType))
	{
		UE_LOG(LogInvBuilder, Error, TEXT("AddEventDispatcher failed: %s"), *Name.ToString());
		return false;
	}
	UEdGraph* NewGraph = FBlueprintEditorUtils::CreateNewGraph(BP, Name, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
	NewGraph->bEditable = false;
	K2Schema->CreateDefaultNodesForGraph(*NewGraph);
	K2Schema->CreateFunctionGraphTerminators(*NewGraph, (UClass*)nullptr);
	K2Schema->AddExtraFunctionFlags(NewGraph, (FUNC_BlueprintCallable | FUNC_BlueprintEvent | FUNC_Public));
	K2Schema->MarkFunctionEntryAsEditable(NewGraph, true);
	UK2Node_FunctionEntry* Entry = nullptr;
	for (UEdGraphNode* N : NewGraph->Nodes)
	{
		UK2Node_FunctionEntry* E = Cast<UK2Node_FunctionEntry>(N);
		if (E) { Entry = E; break; }
	}
	if (Entry)
	{
		for (const TPair<FName, FEdGraphPinType>& P : Params)
		{
			Entry->CreateUserDefinedPin(P.Key, P.Value, EGPD_Output, false);
		}
	}
	BP->DelegateSignatureGraphs.Add(NewGraph);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
	return true;
}

UK2Node_CallFunction* FBPGraphBuilder::CallNative(UEdGraph* Graph, UClass* Class, FName FunctionName)
{
	UFunction* Fn = Class ? Class->FindFunctionByName(FunctionName) : nullptr;
	if (!Fn)
	{
		UE_LOG(LogInvBuilder, Error, TEXT("CallNative: function %s::%s not found"), Class ? *Class->GetName() : TEXT("null"), *FunctionName.ToString());
		return nullptr;
	}
	UK2Node_CallFunction* Node = NewObject<UK2Node_CallFunction>(Graph);
	Node->SetFromFunction(Fn);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	return Node;
}

UK2Node_CallFunction* FBPGraphBuilder::CallSelf(UEdGraph* Graph, FName FunctionName)
{
	UK2Node_CallFunction* Node = NewObject<UK2Node_CallFunction>(Graph);
	Node->FunctionReference.SetSelfMember(FunctionName);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	return Node;
}

UK2Node_CallFunction* FBPGraphBuilder::CallExternal(UEdGraph* Graph, UClass* Class, FName FunctionName)
{
	UFunction* Fn = Class ? Class->FindFunctionByName(FunctionName) : nullptr;
	UK2Node_CallFunction* Node = NewObject<UK2Node_CallFunction>(Graph);
	if (Fn)
	{
		Node->SetFromFunction(Fn);
	}
	else
	{
		UE_LOG(LogInvBuilder, Error, TEXT("CallExternal: function %s::%s not found"), Class ? *Class->GetName() : TEXT("null"), *FunctionName.ToString());
		Node->FunctionReference.SetExternalMember(FunctionName, Class);
	}
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	return Node;
}

UK2Node_CallFunction* FBPGraphBuilder::CallFunction(UEdGraph* Graph, UK2Node_CallFunction* Node, UEdGraphPin* ExecIn)
{
	if (Node && ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), TEXT("CallFunction exec"));
	return Node;
}

UK2Node_CallFunction* FBPGraphBuilder::Call(UEdGraph* Graph, UClass* Class, FName FunctionName)
{
	return CallNative(Graph, Class, FunctionName);
}

UK2Node_CallFunction* FBPGraphBuilder::CallSelf(UEdGraph* Graph, FName FunctionName, UEdGraphPin* ExecIn)
{
	UK2Node_CallFunction* N = CallSelf(Graph, FunctionName);
	if (N && ExecIn) LinkChecked(ExecIn, N->GetExecPin(), FString::Printf(TEXT("CallSelf %s exec"), *FunctionName.ToString()));
	return N;
}

UK2Node_CallFunction* FBPGraphBuilder::Call(UEdGraph* Graph, UClass* Class, FName FunctionName, UEdGraphPin* ExecIn)
{
	UK2Node_CallFunction* N = CallNative(Graph, Class, FunctionName);
	if (N && ExecIn) LinkChecked(ExecIn, N->GetExecPin(), FString::Printf(TEXT("Call %s::%s exec"), *Class->GetName(), *FunctionName.ToString()));
	return N;
}

UK2Node_IfThenElse* FBPGraphBuilder::Branch(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* Condition)
{
	UK2Node_IfThenElse* Node = NewObject<UK2Node_IfThenElse>(Graph);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), TEXT("Branch exec"));
	if (Condition) LinkChecked(Condition, Node->GetConditionPin(), TEXT("Branch cond"));
	return Node;
}

UK2Node_ExecutionSequence* FBPGraphBuilder::Sequence(UEdGraph* Graph, UEdGraphPin* ExecIn, int32 NumOutputs)
{
	UK2Node_ExecutionSequence* Node = NewObject<UK2Node_ExecutionSequence>(Graph);
	Node->AllocateDefaultPins();
	for (int32 i = 2; i < NumOutputs; ++i) Node->AddInputPin();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), TEXT("Sequence exec"));
	return Node;
}

UK2Node_DynamicCast* FBPGraphBuilder::MakeCast(UEdGraph* Graph, UClass* TargetClass, UEdGraphPin* ObjectPin, UEdGraphPin* ExecIn, bool bPure)
{
	UK2Node_DynamicCast* Node = NewObject<UK2Node_DynamicCast>(Graph);
	Node->TargetType = TargetClass;
	Node->SetPurity(bPure);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), FString::Printf(TEXT("Cast %s exec"), *TargetClass->GetName()));
	if (ObjectPin) LinkChecked(ObjectPin, Node->GetCastSourcePin(), FString::Printf(TEXT("Cast %s object"), *TargetClass->GetName()));
	return Node;
}

UK2Node_BreakStruct* FBPGraphBuilder::Break(UEdGraph* Graph, UScriptStruct* StructType, UEdGraphPin* StructPin)
{
	UK2Node_BreakStruct* Node = NewObject<UK2Node_BreakStruct>(Graph);
	Node->StructType = StructType;
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	UE_LOG(LogInvBuilder, Display, TEXT("Break %s pins: %s"), *StructType->GetName(), *FString::JoinBy(Node->Pins, TEXT(","), [](UEdGraphPin* P) { return P->PinName.ToString(); }));
	if (StructPin) LinkChecked(StructPin, Node->FindPin(StructType->GetFName(), EGPD_Input), FString::Printf(TEXT("Break %s"), *StructType->GetName()));
	return Node;
}

UK2Node_MacroInstance* FBPGraphBuilder::ForEachLoop(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* ArrayPin)
{
	static TWeakObjectPtr<UEdGraph> CachedMacro;
	UEdGraph* Macro = CachedMacro.Get();
	if (!Macro)
	{
		Macro = LoadObject<UEdGraph>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:ForEachLoop"));
		CachedMacro = Macro;
	}
	if (!Macro)
	{
		UE_LOG(LogInvBuilder, Error, TEXT("ForEachLoop macro not found"));
		return nullptr;
	}
	UK2Node_MacroInstance* Node = NewObject<UK2Node_MacroInstance>(Graph);
	Node->SetMacroGraph(Macro);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	UEdGraphPin* ExecPin = Node->FindPin(TEXT("Exec"), EGPD_Input);
	if (!ExecPin) ExecPin = Node->FindPin(TEXT("Execute"), EGPD_Input);
	if (ExecIn && ExecPin) LinkChecked(ExecIn, ExecPin, TEXT("ForEach exec"));
	UEdGraphPin* ArrPin = Node->FindPin(TEXT("Array"), EGPD_Input);
	if (ArrayPin && ArrPin) LinkChecked(ArrayPin, ArrPin, TEXT("ForEach array"));
	return Node;
}

UK2Node_GetDataTableRow* FBPGraphBuilder::GetDataTableRow(UEdGraph* Graph, UDataTable* Table, UEdGraphPin* ExecIn, UEdGraphPin* RowNamePin)
{
	UK2Node_GetDataTableRow* Node = NewObject<UK2Node_GetDataTableRow>(Graph);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	UEdGraphPin* TablePin = Node->GetDataTablePin();
	if (TablePin)
	{
		TablePin->DefaultObject = Table;
		Node->PinDefaultValueChanged(TablePin);
	}
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), TEXT("GetDataTableRow exec"));
	if (RowNamePin) LinkChecked(RowNamePin, Node->GetRowNamePin(), TEXT("GetDataTableRow row"));
	return Node;
}

UK2Node_LoadAsset* FBPGraphBuilder::AsyncLoadAsset(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* SoftObjectPin)
{
	UK2Node_LoadAsset* Node = NewObject<UK2Node_LoadAsset>(Graph);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), TEXT("LoadAsset exec"));
	if (SoftObjectPin) LinkChecked(SoftObjectPin, Node->FindPin(TEXT("Asset"), EGPD_Input), TEXT("LoadAsset asset"));
	return Node;
}

UK2Node_Select* FBPGraphBuilder::SelectBool(UEdGraph* Graph, UEdGraphPin* IndexPin, const FEdGraphPinType& OptionType, const FString& FalseValue, const FString& TrueValue)
{
	UK2Node_Select* Node = NewObject<UK2Node_Select>(Graph);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	UEdGraphPin* Idx = Node->GetIndexPin();
	if (Idx && IndexPin) LinkChecked(IndexPin, Idx, TEXT("Select index"));
	UEdGraphPin* Opt0 = Node->FindPin(TEXT("Option 0"), EGPD_Input);
	UEdGraphPin* Opt1 = Node->FindPin(TEXT("Option 1"), EGPD_Input);
	if (Opt0) { Opt0->PinType = OptionType; Opt0->DefaultValue = FalseValue; }
	if (Opt1) { Opt1->PinType = OptionType; Opt1->DefaultValue = TrueValue; }
	UEdGraphPin* Ret = Node->GetReturnValuePin();
	if (Ret) Ret->PinType = OptionType;
	return Node;
}

UK2Node_EnumEquality* FBPGraphBuilder::EnumEquals(UEdGraph* Graph, UEdGraphPin* A, const FString& EnumEntryB)
{
	UK2Node_EnumEquality* Node = NewObject<UK2Node_EnumEquality>(Graph);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	UEdGraphPin* PinA = Node->GetInput1Pin();
	UEdGraphPin* PinB = Node->GetInput2Pin();
	if (A && PinA) LinkChecked(A, PinA, TEXT("EnumEquals A"));
	if (PinB) PinB->DefaultValue = EnumEntryB;
	return Node;
}

UK2Node_Self* FBPGraphBuilder::AddSelf(UEdGraph* Graph)
{
	UK2Node_Self* Node = NewObject<UK2Node_Self>(Graph);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	return Node;
}

UK2Node_CreateDelegate* FBPGraphBuilder::MakeDelegate(UEdGraph* Graph, FName FunctionName)
{
	UK2Node_CreateDelegate* Node = NewObject<UK2Node_CreateDelegate>(Graph);
	Node->SetFunction(FunctionName);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	return Node;
}

UK2Node_AddDelegate* FBPGraphBuilder::BindDelegate(UEdGraph* Graph, UClass* OwnerClass, FName DelegateName, UEdGraphPin* TargetObject, UEdGraphPin* EventNodeDelegatePin, UEdGraphPin* ExecIn)
{
	UK2Node_AddDelegate* Node = NewObject<UK2Node_AddDelegate>(Graph);
	Node->DelegateReference.SetExternalMember(DelegateName, OwnerClass);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), FString::Printf(TEXT("Bind %s exec"), *DelegateName.ToString()));
	if (TargetObject) LinkChecked(TargetObject, Node->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input), FString::Printf(TEXT("Bind %s target"), *DelegateName.ToString()));
	if (EventNodeDelegatePin) LinkChecked(EventNodeDelegatePin, Node->FindPin(TEXT("Delegate"), EGPD_Input), FString::Printf(TEXT("Bind %s event"), *DelegateName.ToString()));
	return Node;
}

UK2Node_CallDelegate* FBPGraphBuilder::CallDelegateSelf(UEdGraph* Graph, FName DelegateName, UEdGraphPin* ExecIn)
{
	UK2Node_CallDelegate* Node = NewObject<UK2Node_CallDelegate>(Graph);
	Node->DelegateReference.SetSelfMember(DelegateName);
	Node->AllocateDefaultPins();
	Place(Node, Graph);
	if (ExecIn) LinkChecked(ExecIn, Node->GetExecPin(), FString::Printf(TEXT("CallDelegate %s exec"), *DelegateName.ToString()));
	return Node;
}

UEdGraphPin* FBPGraphBuilder::Pin(UEdGraphNode* Node, FName Name, EEdGraphPinDirection Dir)
{
	if (!Node) return nullptr;
	for (UEdGraphPin* P : Node->Pins)
	{
		if (P && P->PinName == Name && P->Direction == Dir) return P;
	}
	return nullptr;
}

UEdGraphPin* FBPGraphBuilder::Output(UEdGraphNode* Node, FName Name) { return Pin(Node, Name, EGPD_Output); }
UEdGraphPin* FBPGraphBuilder::Input(UEdGraphNode* Node, FName Name) { return Pin(Node, Name, EGPD_Input); }

bool FBPGraphBuilder::Link(UEdGraphPin* A, UEdGraphPin* B)
{
	if (!A || !B) return false;
	UEdGraphPin* From = A->Direction == EGPD_Output ? A : B;
	UEdGraphPin* To = A->Direction == EGPD_Output ? B : A;
	if (From->Direction != EGPD_Output) return false;
	const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
	const bool bOk = Schema->TryCreateConnection(From, To);
	return bOk;
}

bool FBPGraphBuilder::LinkChecked(UEdGraphPin* A, UEdGraphPin* B, const FString& Context)
{
	if (!A || !B)
	{
		UE_LOG(LogInvBuilder, Error, TEXT("Link failed (null pin) %s: A=%s B=%s"), *Context,
			A ? *FString::Printf(TEXT("%s:%s"), *A->GetOwningNode()->GetName(), *A->PinName.ToString()) : TEXT("null"),
			B ? *FString::Printf(TEXT("%s:%s"), *B->GetOwningNode()->GetName(), *B->PinName.ToString()) : TEXT("null"));
		return false;
	}
	if (!Link(A, B))
	{
		UE_LOG(LogInvBuilder, Error, TEXT("Link failed %s: %s.%s (%s/%s) -> %s.%s (%s/%s)"), *Context,
			*A->GetOwningNode()->GetName(), *A->PinName.ToString(), *A->PinType.PinCategory.ToString(), *A->PinType.PinSubCategory.ToString(),
			*B->GetOwningNode()->GetName(), *B->PinName.ToString(), *B->PinType.PinCategory.ToString(), *B->PinType.PinSubCategory.ToString());
		return false;
	}
	return true;
}

void FBPGraphBuilder::SetDef(UEdGraphPin* Pin, const FString& Value)
{
	if (Pin) Pin->DefaultValue = Value;
}

void FBPGraphBuilder::SetObj(UEdGraphPin* Pin, UObject* Object)
{
	if (Pin) Pin->DefaultObject = Object;
}

FString FBPGraphBuilder::EnumEntry(UEnum* Enum, int64 Value)
{
	if (!Enum) return FString();
	return Enum->GetNameStringByValue(Value);
}

UEdGraphPin* FExecFlow::Step(UK2Node* Node)
{
	if (!Node) return Cur;
	if (Cur) FBPGraphBuilder::LinkChecked(Cur, Node->GetExecPin(), TEXT("ExecFlow step"));
	Cur = Node->GetThenPin();
	return Cur;
}

UEdGraphPin* FExecFlow::StepIf(UK2Node* Node)
{
	if (!Node) return Cur;
	if (Cur) FBPGraphBuilder::LinkChecked(Cur, Node->GetExecPin(), TEXT("ExecFlow stepIf"));
	Cur = Node->GetThenPin();
	return Cur;
}


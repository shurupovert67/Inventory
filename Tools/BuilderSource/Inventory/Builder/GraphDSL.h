#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphNode.h"
#include "Engine/Blueprint.h"
#include "EdGraphSchema_K2.h"

class UK2Node_CallFunction;
class UK2Node_Event;
class UK2Node_CustomEvent;
class UK2Node_IfThenElse;
class UK2Node_ExecutionSequence;
class UK2Node_DynamicCast;
class UK2Node_BreakStruct;
class UK2Node_MacroInstance;
class UK2Node_GetDataTableRow;
class UK2Node_LoadAsset;
class UK2Node_VariableGet;
class UK2Node_VariableSet;
class UK2Node_ComponentBoundEvent;
class UK2Node_FunctionEntry;
class UK2Node_FunctionResult;
class UK2Node_AddDelegate;
class UK2Node_CallDelegate;
class UK2Node_Select;
class UK2Node_EnumEquality;
class UK2Node_Self;
class UK2Node_CreateDelegate;

namespace InvTypes
{
	FEdGraphPinType Int();
	FEdGraphPinType Bool();
	FEdGraphPinType Float(); // double-backed real
	FEdGraphPinType Byte();
	FEdGraphPinType Name();
	FEdGraphPinType String();
	FEdGraphPinType Text();
	FEdGraphPinType Struct(UScriptStruct* Struct);
	FEdGraphPinType Object(UClass* Class);
	FEdGraphPinType ClassRef(UClass* Class);
	FEdGraphPinType Enum(UEnum* Enum);
	FEdGraphPinType SoftObject(UClass* Class);
	FEdGraphPinType Array(const FEdGraphPinType& Inner);
	FEdGraphPinType Map(const FEdGraphPinType& Key, const FEdGraphPinType& Value);
}

struct FBPFunctionContext
{
	FName Name;
	UEdGraph* Graph = nullptr;
	UK2Node_FunctionEntry* Entry = nullptr;
	UK2Node_FunctionResult* Result = nullptr;
	UEdGraphPin* ExecIn() const;
	UEdGraphPin* ExecOut() const;
	UEdGraphPin* ParamIn(FName PinName) const;   // entry pin (available inside graph)
	UEdGraphPin* ParamOut(FName PinName) const;  // result pin (write before return)
};

class FBPGraphBuilder
{
public:
	UBlueprint* BP = nullptr;
	TArray<TUniquePtr<FBPFunctionContext>> Functions;
	TMap<FName, FBPFunctionContext*> FunctionMap;
	int32 CursorX = 200;
	int32 CursorY = 0;

	explicit FBPGraphBuilder(UBlueprint* InBP);
	~FBPGraphBuilder();

	UEdGraph* EventGraph() const;

	// Places a newly created node on the current graph. If the node isn't on a graph yet it is added.
	void Place(UEdGraphNode* Node, UEdGraph* InGraph = nullptr);

	// Variables -----------------------------------------------------------------
	bool AddVar(FName Name, const FEdGraphPinType& Type, const FString& DefaultValue = FString());
	UK2Node_VariableGet* GetSelfVar(UEdGraph* Graph, FName Name);
	UK2Node_VariableSet* SetSelfVar(UEdGraph* Graph, FName Name, UEdGraphPin* Value = nullptr, UEdGraphPin* ExecIn = nullptr);

	// Functions -----------------------------------------------------------------
	FBPFunctionContext& AddFunction(FName Name,
		const TArray<TPair<FName, FEdGraphPinType>>& Inputs,
		const TArray<TPair<FName, FEdGraphPinType>>& Outputs);
	FBPFunctionContext* FindFunction(FName Name) const;

	// Events --------------------------------------------------------------------
	UK2Node_Event* AddOverrideEvent(UEdGraph* Graph, FName FunctionName, UClass* OwnerClass);
	UK2Node_CustomEvent* AddCustomEvent(UEdGraph* Graph, FName Name,
		const TArray<TPair<FName, FEdGraphPinType>>& Params = {});
	UK2Node_ComponentBoundEvent* AddComponentBoundEvent(UEdGraph* Graph, FName EventName, FName ComponentPropertyName, UClass* ComponentClass);
	bool AddEventDispatcher(FName Name, const TArray<TPair<FName, FEdGraphPinType>>& Params = {});

	// Function calls ------------------------------------------------------------
	UK2Node_CallFunction* CallNative(UEdGraph* Graph, UClass* Class, FName FunctionName);
	UK2Node_CallFunction* CallSelf(UEdGraph* Graph, FName FunctionName);
	UK2Node_CallFunction* CallExternal(UEdGraph* Graph, UClass* Class, FName FunctionName);
	UK2Node_CallFunction* CallFunction(UEdGraph* Graph, UK2Node_CallFunction* Node, UEdGraphPin* ExecIn);

	// Helpers for common calls (all placed automatically) ------------------------
	UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Class, FName FunctionName);
	UK2Node_CallFunction* CallSelf(UEdGraph* Graph, FName FunctionName, UEdGraphPin* ExecIn);
	UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Class, FName FunctionName, UEdGraphPin* ExecIn);

	// Specialized nodes ----------------------------------------------------------
	UK2Node_IfThenElse* Branch(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* Condition);
	UK2Node_ExecutionSequence* Sequence(UEdGraph* Graph, UEdGraphPin* ExecIn, int32 NumOutputs = 2);
	UK2Node_DynamicCast* MakeCast(UEdGraph* Graph, UClass* TargetClass, UEdGraphPin* ObjectPin, UEdGraphPin* ExecIn = nullptr, bool bPure = false);
	UK2Node_BreakStruct* Break(UEdGraph* Graph, UScriptStruct* StructType, UEdGraphPin* StructPin);
	UK2Node_MacroInstance* ForEachLoop(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* ArrayPin);
	UK2Node_GetDataTableRow* GetDataTableRow(UEdGraph* Graph, UDataTable* Table, UEdGraphPin* ExecIn, UEdGraphPin* RowNamePin);
	UK2Node_LoadAsset* AsyncLoadAsset(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* SoftObjectPin);
	UK2Node_Select* SelectBool(UEdGraph* Graph, UEdGraphPin* IndexPin, const FEdGraphPinType& OptionType, const FString& FalseValue, const FString& TrueValue);
	UK2Node_EnumEquality* EnumEquals(UEdGraph* Graph, UEdGraphPin* A, const FString& EnumEntryB);
	UK2Node_Self* AddSelf(UEdGraph* Graph);
	UK2Node_CreateDelegate* MakeDelegate(UEdGraph* Graph, FName FunctionName);
	UK2Node_AddDelegate* BindDelegate(UEdGraph* Graph, UClass* OwnerClass, FName DelegateName, UEdGraphPin* TargetObject, UEdGraphPin* EventNodeDelegatePin, UEdGraphPin* ExecIn);
	UK2Node_CallDelegate* CallDelegateSelf(UEdGraph* Graph, FName DelegateName, UEdGraphPin* ExecIn);

	// Pins ----------------------------------------------------------------------
	static UEdGraphPin* Pin(UEdGraphNode* Node, FName Name, EEdGraphPinDirection Dir);
	static UEdGraphPin* Output(UEdGraphNode* Node, FName Name);
	static UEdGraphPin* Input(UEdGraphNode* Node, FName Name);
	static bool Link(UEdGraphPin* A, UEdGraphPin* B);
	static bool LinkChecked(UEdGraphPin* A, UEdGraphPin* B, const FString& Context = FString());
	static void SetDef(UEdGraphPin* Pin, const FString& Value);
	static void SetObj(UEdGraphPin* Pin, UObject* Object);
	static FString EnumEntry(UEnum* Enum, int64 Value);
};

// Small flow convenience: tracks the current exec pin while chaining impure calls.
struct FExecFlow
{
	UEdGraphPin* Cur = nullptr;
	FExecFlow(UEdGraphPin* In) : Cur(In) {}
	UEdGraphPin* Step(UK2Node* Node);
	UEdGraphPin* StepIf(UK2Node* Node);
};


#include "BuilderCommon.h"
#include "GraphDSL.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "Engine/SkeletalMesh.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvChar, Log, All);

namespace
{
	UEdGraphPin* SelfVar(FBPGraphBuilder& B, UEdGraph* G, FName Var)
	{
		return FBPGraphBuilder::Output(B.GetSelfVar(G, Var), Var);
	}
}

bool BuildCharacterIntegration(UBlueprint* ComponentBP, UBlueprint* HudBP)
{
	using namespace InvBuilder;
	if (!ComponentBP || !HudBP) return false;
	UClass* CompClass = ComponentBP->GeneratedClass;
	UClass* HudClass = HudBP->GeneratedClass;
	check(CompClass && HudClass);

	UBlueprint* CharBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter.BP_ThirdPersonCharacter"));
	if (!CharBP)
	{
		UE_LOG(LogInvChar, Error, TEXT("BP_ThirdPersonCharacter not found"));
		return false;
	}

	FBPGraphBuilder B(CharBP);
	B.AddVar("CustomizationComponent", InvTypes::Object(CompClass));
	B.AddVar("CustomizationHUD", InvTypes::Object(HudClass));

	UEdGraph* G = B.EventGraph();
	UK2Node_Event* BeginPlay = B.AddOverrideEvent(G, FName("ReceiveBeginPlay"), AActor::StaticClass());
	check(BeginPlay);
	UEdGraphPin* Cur = FBPGraphBuilder::Output(BeginPlay, UEdGraphSchema_K2::PN_Then);
	if (!Cur)
	{
		// Event nodes may name the exec output "then".
		Cur = FBPGraphBuilder::Output(BeginPlay, UEdGraphSchema_K2::PN_Then);
	}
	UK2Node_Self* SelfNode = B.AddSelf(G);
	UEdGraphPin* SelfPin = FBPGraphBuilder::Output(SelfNode, UEdGraphSchema_K2::PN_Self);

	// ---- Add the customization component ----------------------------------------
	auto* AddComp = B.CallNative(G, AActor::StaticClass(), FName("AddComponentByClass"));
	FBPGraphBuilder::LinkChecked(Cur, AddComp->GetExecPin(), TEXT("Char AddComp exec"));
	FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(AddComp, UEdGraphSchema_K2::PN_Self), TEXT("Char AddComp self"));
	if (UEdGraphPin* ClassPin = FBPGraphBuilder::Input(AddComp, "Class")) ClassPin->DefaultObject = CompClass;
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(AddComp, "bManualAttachment"), TEXT("false"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(AddComp, "bDeferredFinish"), TEXT("false"));
	auto* MakeXf = B.CallNative(G, UKismetMathLibrary::StaticClass(), FName("MakeTransform"));
	FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(MakeXf, "ReturnValue"), FBPGraphBuilder::Input(AddComp, "RelativeTransform"), TEXT("Char AddComp xf"));
	Cur = AddComp->GetThenPin();

	auto* CompCast = B.MakeCast(G, CompClass, FBPGraphBuilder::Output(AddComp, "ReturnValue"), nullptr, true);
	Cur = B.SetSelfVar(G, "CustomizationComponent", CompCast->GetCastResultPin(), Cur)->GetThenPin();

	auto* InitInv = B.CallExternal(G, CompClass, FName("InitializeInventory"));
	FBPGraphBuilder::LinkChecked(Cur, InitInv->GetExecPin(), TEXT("Char InitInv exec"));
	FBPGraphBuilder::LinkChecked(SelfVar(B, G, "CustomizationComponent"), FBPGraphBuilder::Input(InitInv, UEdGraphSchema_K2::PN_Self), TEXT("Char InitInv target"));
	Cur = InitInv->GetThenPin();

	// ---- Display mannequin: drop the locomotion AnimBP so the outfit is shown in a stable reference pose
	auto* MeshVar = NewObject<UK2Node_VariableGet>(G);
	MeshVar->VariableReference.SetExternalMember(FName("Mesh"), ACharacter::StaticClass());
	MeshVar->AllocateDefaultPins();
	B.Place(MeshVar, G);
	FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(MeshVar, UEdGraphSchema_K2::PN_Self), TEXT("Char MeshVar self"));
	auto* SetAnim = B.CallNative(G, USkeletalMeshComponent::StaticClass(), FName("SetAnimInstanceClass"));
	FBPGraphBuilder::LinkChecked(Cur, SetAnim->GetExecPin(), TEXT("Char SetAnim exec"));
	FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(MeshVar, "Mesh"), FBPGraphBuilder::Input(SetAnim, UEdGraphSchema_K2::PN_Self), TEXT("Char SetAnim self"));
	Cur = SetAnim->GetThenPin();

	// ---- Get player controller ----------------------------------------------------
	auto* GetCtrl = B.CallNative(G, APawn::StaticClass(), FName("GetController"));
	FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(GetCtrl, UEdGraphSchema_K2::PN_Self), TEXT("Char GetController self"));
	auto* PcCast = B.MakeCast(G, APlayerController::StaticClass(), FBPGraphBuilder::Output(GetCtrl, "ReturnValue"), nullptr, true);
	UEdGraphPin* PcPin = PcCast->GetCastResultPin();

	// ---- Create HUD widget ---------------------------------------------------------
	auto* CreateHud = B.CallNative(G, UWidgetBlueprintLibrary::StaticClass(), FName("Create"));
	FBPGraphBuilder::LinkChecked(Cur, CreateHud->GetExecPin(), TEXT("Char CreateHud exec"));
	FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(CreateHud, "WorldContextObject"), TEXT("Char CreateHud world"));
	if (UEdGraphPin* TypePin = FBPGraphBuilder::Input(CreateHud, "WidgetType")) TypePin->DefaultObject = HudClass;
	FBPGraphBuilder::LinkChecked(PcPin, FBPGraphBuilder::Input(CreateHud, "OwningPlayer"), TEXT("Char CreateHud player"));
	Cur = CreateHud->GetThenPin();

	auto* HudCast = B.MakeCast(G, HudClass, FBPGraphBuilder::Output(CreateHud, "ReturnValue"), nullptr, true);
	Cur = B.SetSelfVar(G, "CustomizationHUD", HudCast->GetCastResultPin(), Cur)->GetThenPin();

	auto* AddViewport = B.CallNative(G, UUserWidget::StaticClass(), FName("AddToViewport"));
	FBPGraphBuilder::LinkChecked(Cur, AddViewport->GetExecPin(), TEXT("Char AddViewport exec"));
	FBPGraphBuilder::LinkChecked(SelfVar(B, G, "CustomizationHUD"), FBPGraphBuilder::Input(AddViewport, UEdGraphSchema_K2::PN_Self), TEXT("Char AddViewport target"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(AddViewport, "ZOrder"), TEXT("0"));
	Cur = AddViewport->GetThenPin();

	auto* InitHud = B.CallExternal(G, HudClass, FName("InitializeHUD"));
	FBPGraphBuilder::LinkChecked(Cur, InitHud->GetExecPin(), TEXT("Char InitHud exec"));
	FBPGraphBuilder::LinkChecked(SelfVar(B, G, "CustomizationHUD"), FBPGraphBuilder::Input(InitHud, UEdGraphSchema_K2::PN_Self), TEXT("Char InitHud target"));
	FBPGraphBuilder::LinkChecked(SelfVar(B, G, "CustomizationComponent"), FBPGraphBuilder::Input(InitHud, "Component"), TEXT("Char InitHud comp"));
	Cur = InitHud->GetThenPin();

	// ---- Mouse cursor + UI input mode ----------------------------------------------
	UK2Node_VariableSet* ShowCursor = NewObject<UK2Node_VariableSet>(G);
	ShowCursor->VariableReference.SetExternalMember(FName("bShowMouseCursor"), APlayerController::StaticClass());
	ShowCursor->AllocateDefaultPins();
	B.Place(ShowCursor, G);
	FBPGraphBuilder::LinkChecked(Cur, ShowCursor->GetExecPin(), TEXT("Char cursor exec"));
	FBPGraphBuilder::LinkChecked(PcPin, FBPGraphBuilder::Input(ShowCursor, UEdGraphSchema_K2::PN_Self), TEXT("Char cursor self"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(ShowCursor, "bShowMouseCursor"), TEXT("true"));
	Cur = ShowCursor->GetThenPin();

	auto* SetUi = B.CallNative(G, UWidgetBlueprintLibrary::StaticClass(), FName("SetInputMode_UIOnlyEx"));
	FBPGraphBuilder::LinkChecked(Cur, SetUi->GetExecPin(), TEXT("Char SetUI exec"));
	FBPGraphBuilder::LinkChecked(PcPin, FBPGraphBuilder::Input(SetUi, "PlayerController"), TEXT("Char SetUI pc"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetUi, "InMouseLockMode"), TEXT("DoNotLock"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetUi, "bFlushInput"), TEXT("false"));
	Cur = SetUi->GetThenPin();

	// ---- Presentation camera (if the level provides a CameraActor) -----------------
	auto* GetCam = B.CallNative(G, UGameplayStatics::StaticClass(), FName("GetActorOfClass"));
	FBPGraphBuilder::LinkChecked(Cur, GetCam->GetExecPin(), TEXT("Char GetCam exec"));
	FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(GetCam, "WorldContextObject"), TEXT("Char GetCam world"));
	if (UEdGraphPin* ActorClassPin = FBPGraphBuilder::Input(GetCam, "ActorClass")) ActorClassPin->DefaultObject = ACameraActor::StaticClass();
	Cur = GetCam->GetThenPin();

	auto* IsValidCam = B.CallNative(G, UKismetSystemLibrary::StaticClass(), FName("IsValid"));
	FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetCam, "ReturnValue"), FBPGraphBuilder::Input(IsValidCam, "Object"), TEXT("Char IsValidCam"));
	auto* BrCam = B.Branch(G, Cur, FBPGraphBuilder::Output(IsValidCam, "ReturnValue"));
	auto* SetView = B.CallNative(G, APlayerController::StaticClass(), FName("SetViewTargetWithBlend"));
	FBPGraphBuilder::LinkChecked(BrCam->GetThenPin(), SetView->GetExecPin(), TEXT("Char SetView exec"));
	FBPGraphBuilder::LinkChecked(PcPin, FBPGraphBuilder::Input(SetView, UEdGraphSchema_K2::PN_Self), TEXT("Char SetView pc"));
	FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetCam, "ReturnValue"), FBPGraphBuilder::Input(SetView, "NewViewTarget"), TEXT("Char SetView cam"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetView, "BlendTime"), TEXT("0.0"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetView, "BlendFunc"), TEXT("VTBlend_Linear"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetView, "BlendExp"), TEXT("0.0"));
	FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetView, "bLockOutgoing"), TEXT("false"));

	const bool bCompiled = CompileBP(CharBP, false);
	SaveAsset(CharBP);
	return bCompiled;
}

#include "BuilderCommon.h"
#include "GraphDSL.h"
#include "WidgetDSL.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallDelegate.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Misc/Paths.h"
#include "WidgetBlueprint.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvUIBuild, Log, All);

namespace
{
	using namespace InvUI;
	const TCHAR* GUIPackage = TEXT("/Game/Customization/UI");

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

	UEdGraphPin* TextLiteral(FBPGraphBuilder& B, UEdGraph* G, const FString& Value)
	{
		auto* N = B.CallNative(G, UKismetTextLibrary::StaticClass(), FName("Conv_StringToText"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "InString"), Value);
		return FBPGraphBuilder::Output(N, "ReturnValue");
	}

	UEdGraphPin* BuildStringInt(FBPGraphBuilder& B, UEdGraph* G, UEdGraphPin* AppendTo, const FString& Prefix, UEdGraphPin* IntValue, const FString& Suffix)
	{
		auto* N = B.CallNative(G, UKismetStringLibrary::StaticClass(), FName("BuildString_Int"));
		if (AppendTo) FBPGraphBuilder::LinkChecked(AppendTo, FBPGraphBuilder::Input(N, "AppendTo"), TEXT("BuildString append"));
		else FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "AppendTo"), TEXT(""));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "Prefix"), Prefix);
		if (IntValue) FBPGraphBuilder::LinkChecked(IntValue, FBPGraphBuilder::Input(N, "InInt"), TEXT("BuildString int"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "Suffix"), Suffix);
		return FBPGraphBuilder::Output(N, "ReturnValue");
	}

	UEdGraphPin* IntToString(FBPGraphBuilder& B, UEdGraph* G, UEdGraphPin* IntValue)
	{
		auto* N = B.CallNative(G, UKismetStringLibrary::StaticClass(), FName("Conv_IntToString"));
		FBPGraphBuilder::LinkChecked(IntValue, FBPGraphBuilder::Input(N, "InInt"), TEXT("IntToString"));
		return FBPGraphBuilder::Output(N, "ReturnValue");
	}

	UEdGraphPin* Concat(FBPGraphBuilder& B, UEdGraph* G, UEdGraphPin* A, UEdGraphPin* Bp)
	{
		auto* N = B.CallNative(G, UKismetStringLibrary::StaticClass(), FName("Concat_StrStr"));
		FBPGraphBuilder::LinkChecked(A, FBPGraphBuilder::Input(N, "A"), TEXT("Concat A"));
		FBPGraphBuilder::LinkChecked(Bp, FBPGraphBuilder::Input(N, "B"), TEXT("Concat B"));
		return FBPGraphBuilder::Output(N, "ReturnValue");
	}

	UEdGraphPin* StringToText(FBPGraphBuilder& B, UEdGraph* G, UEdGraphPin* StrPin)
	{
		auto* N = B.CallNative(G, UKismetTextLibrary::StaticClass(), FName("Conv_StringToText"));
		FBPGraphBuilder::LinkChecked(StrPin, FBPGraphBuilder::Input(N, "InString"), TEXT("StringToText"));
		return FBPGraphBuilder::Output(N, "ReturnValue");
	}

	UEdGraphPin* SetTextStep(FBPGraphBuilder& B, UEdGraph* G, FName TextVar, UEdGraphPin* TextPin, UEdGraphPin* ExecIn)
	{
		auto* N = B.CallNative(G, UTextBlock::StaticClass(), FName("SetText"));
		FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), FString::Printf(TEXT("SetText %s exec"), *TextVar.ToString()));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, TextVar), FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), FString::Printf(TEXT("SetText %s target"), *TextVar.ToString()));
		FBPGraphBuilder::LinkChecked(TextPin, FBPGraphBuilder::Input(N, "InText"), FString::Printf(TEXT("SetText %s value"), *TextVar.ToString()));
		return N->GetThenPin();
	}

	UK2Node_CallArrayFunction* ArrayCall(FBPGraphBuilder& B, UEdGraph* G, FName FuncName)
	{
		UFunction* Fn = UKismetArrayLibrary::StaticClass()->FindFunctionByName(FuncName);
		UK2Node_CallArrayFunction* N = NewObject<UK2Node_CallArrayFunction>(G);
		N->SetFromFunction(Fn);
		N->AllocateDefaultPins();
		B.Place(N, G);
		return N;
	}

	UEdGraphPin* SetVisStep(FBPGraphBuilder& B, UEdGraph* G, FName WidgetVar, const TCHAR* Vis, UEdGraphPin* ExecIn)
	{
		auto* N = B.CallNative(G, UWidget::StaticClass(), FName("SetVisibility"));
		FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), FString::Printf(TEXT("SetVis %s exec"), *WidgetVar.ToString()));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, WidgetVar), FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), FString::Printf(TEXT("SetVis %s target"), *WidgetVar.ToString()));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "InVisibility"), Vis);
		return N->GetThenPin();
	}

	UEdGraphPin* SetImageStep(FBPGraphBuilder& B, UEdGraph* G, FName ImageVar, UEdGraphPin* TexturePin, UEdGraphPin* ExecIn)
	{
		auto* N = B.CallNative(G, UImage::StaticClass(), FName("SetBrushFromTexture"));
		FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), FString::Printf(TEXT("SetImage %s exec"), *ImageVar.ToString()));
		FBPGraphBuilder::LinkChecked(SelfVar(B, G, ImageVar), FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), FString::Printf(TEXT("SetImage %s target"), *ImageVar.ToString()));
		FBPGraphBuilder::LinkChecked(TexturePin, FBPGraphBuilder::Input(N, "Texture"), TEXT("SetImage texture"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "bMatchSize"), TEXT("false"));
		return N->GetThenPin();
	}

	UEdGraphPin* DebugPrint(FBPGraphBuilder& B, UEdGraph* G, const FString& Message, UEdGraphPin* ExecIn)
	{
		auto* N = B.CallNative(G, UKismetSystemLibrary::StaticClass(), FName("PrintString"));
		FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), TEXT("DebugPrint exec"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "InString"), Message);
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "bPrintToScreen"), TEXT("false"));
		FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(N, "bPrintToLog"), TEXT("true"));
		return N->GetThenPin();
	}

	UEdGraphPin* SetImageFromSoftIcon(FBPGraphBuilder& B, UEdGraph* G, FName ImageVar, UEdGraphPin* SoftIconPin, UEdGraphPin* ExecIn)
	{
		auto* Load = B.CallNative(G, UKismetSystemLibrary::StaticClass(), FName("LoadAsset_Blocking"));
		FBPGraphBuilder::LinkChecked(ExecIn, Load->GetExecPin(), FString::Printf(TEXT("LoadIcon %s exec"), *ImageVar.ToString()));
		FBPGraphBuilder::LinkChecked(SoftIconPin, FBPGraphBuilder::Input(Load, "Asset"), FString::Printf(TEXT("LoadIcon %s asset"), *ImageVar.ToString()));
		auto* TexCast = B.MakeCast(G, UTexture2D::StaticClass(), FBPGraphBuilder::Output(Load, "ReturnValue"), nullptr, true);
		return SetImageStep(B, G, ImageVar, TexCast->GetCastResultPin(), Load->GetThenPin());
	}

	// ============================================================================
	// Widget trees
	// ============================================================================

	void BuildCardTree(UWidgetBlueprint* WBP, UScriptStruct* ItemStruct)
	{
		USizeBox* CardSize = MakeSized(WBP, "CardSize", 0, 176, true);
		WBP->WidgetTree->RootWidget = CardSize;

		UOverlay* CardRoot = Make<UOverlay>(WBP, "CardRoot", true);
		CardSize->SetContent(CardRoot);

		UImage* CardBg = MakeBg(WBP, "CardBg", BoxBrush("T_UI_Card", 20, 96));
		AddOverlay(CardRoot, CardBg);
		UImage* CardHoverBg = MakeBg(WBP, "CardHoverBg", BoxBrush("T_UI_CardHover", 20, 96));
		CardHoverBg->SetVisibility(ESlateVisibility::Collapsed);
		AddOverlay(CardRoot, CardHoverBg);
		UImage* CardEquippedBg = MakeBg(WBP, "CardEquippedBg", BoxBrush("T_UI_CardEquipped", 20, 96));
		CardEquippedBg->SetVisibility(ESlateVisibility::Collapsed);
		AddOverlay(CardRoot, CardEquippedBg);
		UImage* CardEquippedHoverBg = MakeBg(WBP, "CardEquippedHoverBg", BoxBrush("T_UI_CardEquippedHover", 20, 96));
		CardEquippedHoverBg->SetVisibility(ESlateVisibility::Collapsed);
		AddOverlay(CardRoot, CardEquippedHoverBg);

		UVerticalBox* Content = Make<UVerticalBox>(WBP, "CardContent", true);
		Content->SetVisibility(ESlateVisibility::HitTestInvisible);
		AddOverlay(CardRoot, Content, FMargin(10, 10, 10, 8));

		USizeBox* IconSize = MakeSized(WBP, "CardIconSize", 104, 104, false);
		AddVBox(Content, IconSize, FMargin(0, 0, 0, 4), HAlign_Center, VAlign_Fill);
		UImage* ItemIcon = Make<UImage>(WBP, "ItemIcon", true);
		ItemIcon->SetBrush(EmptyImageBrush());
		IconSize->SetContent(ItemIcon);

		UTextBlock* NameText = MakeText(WBP, "ItemNameText", TEXT("Название"), "F_PTSans_Bold", 11.0f, Col(HexInk), ETextJustify::Center, false, true);
		AddVBox(Content, NameText, FMargin(0, 0, 0, 1), HAlign_Fill, VAlign_Fill);

		UTextBlock* SlotText = MakeText(WBP, "SlotText", TEXT("Слот"), "F_PTSans_Regular", 8.5f, Col(HexInkSecondary), ETextJustify::Center, false, true);
		AddVBox(Content, SlotText, FMargin(0), HAlign_Fill, VAlign_Fill);

		UBorder* EquipBadge = Make<UBorder>(WBP, "EquipBadge", true);
		EquipBadge->SetBrush(BoxBrush("T_UI_Stamp", 10, 64));
		EquipBadge->SetPadding(FMargin(9, 3, 9, 4));
		UTextBlock* BadgeText = MakeText(WBP, "EquipBadgeText", TEXT("надето"), "F_PTSans_Bold", 8.0f, Col(0xF8EFE2), ETextJustify::Center, false, false);
		EquipBadge->SetContent(BadgeText);
		EquipBadge->SetVisibility(ESlateVisibility::Collapsed);
		EquipBadge->SetRenderTransformAngle(-4.0f);
		EquipBadge->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		AddOverlay(CardRoot, EquipBadge, FMargin(10, 10, 0, 0), HAlign_Left, VAlign_Top);

		UButton* CardButton = Make<UButton>(WBP, "CardButton", true);
		CardButton->SetStyle(TransparentButtonStyle());
		AddOverlay(CardRoot, CardButton);
	}

	void BuildRowTree(UWidgetBlueprint* WBP)
	{
		USizeBox* RowSize = MakeSized(WBP, "RowSize", 0, 124, true);
		WBP->WidgetTree->RootWidget = RowSize;

		UOverlay* RowRoot = Make<UOverlay>(WBP, "RowRoot", true);
		RowSize->SetContent(RowRoot);

		USizeBox* RowCardSize = MakeSized(WBP, "RowCardSize", 0, 112, false);
		AddOverlay(RowRoot, RowCardSize, FMargin(0), HAlign_Fill, VAlign_Top);

		UOverlay* CardOverlay = Make<UOverlay>(WBP, "RowCardOverlay", false);
		RowCardSize->SetContent(CardOverlay);

		UImage* RowEmptyBg = MakeBg(WBP, "RowEmptyBg", BoxBrush("T_UI_RowEmpty", 24, 96));
		AddOverlay(CardOverlay, RowEmptyBg);
		UImage* RowActiveBg = MakeBg(WBP, "RowActiveBg", BoxBrush("T_UI_RowFilled", 24, 96));
		RowActiveBg->SetVisibility(ESlateVisibility::Collapsed);
		AddOverlay(CardOverlay, RowActiveBg);

		UHorizontalBox* Content = Make<UHorizontalBox>(WBP, "RowContent", false);
		Content->SetVisibility(ESlateVisibility::HitTestInvisible);
		AddOverlay(CardOverlay, Content, FMargin(12, 10, 14, 10));

		UTextBlock* NumberText = MakeText(WBP, "SlotNumberText", TEXT("#1"), "F_Oswald_Medium", 11.0f, Col(HexMuted), ETextJustify::Left, false, true);
		AddHBox(Content, NumberText, FMargin(0, 0, 9, 0), HAlign_Left, VAlign_Center);

		USizeBox* IconBox = MakeSized(WBP, "RowIconBox", 64, 64, false);
		AddHBox(Content, IconBox, FMargin(0, 0, 14, 0), HAlign_Left, VAlign_Center);
		UOverlay* IconOverlay = Make<UOverlay>(WBP, "RowIconOverlay", false);
		IconBox->SetContent(IconOverlay);

		UImage* IconTileBg = MakeBg(WBP, "RowIconTileBg", BoxBrush("T_UI_IconTile", 20, 64));
		AddOverlay(IconOverlay, IconTileBg);
		UImage* EmptyTileBg = MakeBg(WBP, "RowEmptyTileBg", BoxBrush("T_UI_IconTileEmpty", 20, 64));
		EmptyTileBg->SetVisibility(ESlateVisibility::Collapsed);
		AddOverlay(IconOverlay, EmptyTileBg);
		UImage* ItemIcon = Make<UImage>(WBP, "RowItemIcon", true);
		ItemIcon->SetBrush(EmptyImageBrush());
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
		AddOverlay(IconOverlay, ItemIcon, FMargin(5));
		UTextBlock* EmptyMark = MakeText(WBP, "RowEmptyMark", TEXT("—"), "F_Oswald_Medium", 17.0f, Col(HexMuted), ETextJustify::Center, false, true);
		AddOverlay(IconOverlay, EmptyMark, FMargin(0), HAlign_Center, VAlign_Center);

		UVerticalBox* Texts = Make<UVerticalBox>(WBP, "RowTexts", false);
		AddHBox(Content, Texts, FMargin(0, 0, 6, 0), HAlign_Fill, VAlign_Center, true, 1.0f);

		UTextBlock* LabelText = MakeText(WBP, "SlotLabelText", TEXT("Слот"), "F_PTSans_Bold", 13.0f, Col(HexBone), ETextJustify::Left, false, true);
		AddVBox(Texts, LabelText, FMargin(0, 0, 0, 0));
		UTextBlock* ItemName = MakeText(WBP, "ItemNameText", TEXT("Название"), "F_PTSans_Regular", 10.5f, Col(HexSecondary), ETextJustify::Left, false, true);
		AddVBox(Texts, ItemName, FMargin(0, 1, 0, 0));
		UTextBlock* EmptyName = MakeText(WBP, "EmptyNameText", TEXT("Пусто"), "F_PTSans_Regular", 10.5f, Col(HexMuted), ETextJustify::Left, false, true);
		AddVBox(Texts, EmptyName, FMargin(0, 1, 0, 0));
		UTextBlock* StatusFilled = MakeText(WBP, "StatusFilledText", TEXT("Надето"), "F_PTSans_Bold", 8.5f, Col(HexAccent), ETextJustify::Left, false, true);
		AddVBox(Texts, StatusFilled, FMargin(0, 3, 0, 0));
		UTextBlock* StatusLoading = MakeText(WBP, "StatusLoadingText", TEXT("Загружается…"), "F_PTSans_Bold", 8.5f, Col(0xEDB27E), ETextJustify::Left, false, true);
		StatusLoading->SetVisibility(ESlateVisibility::Collapsed);
		AddVBox(Texts, StatusLoading, FMargin(0, 3, 0, 0));
		UTextBlock* StatusEmpty = MakeText(WBP, "StatusEmptyText", TEXT("Не выбрано"), "F_PTSans_Regular", 8.5f, Col(HexFaint), ETextJustify::Left, false, true);
		AddVBox(Texts, StatusEmpty, FMargin(0, 3, 0, 0));

		UTextBlock* HintText = MakeText(WBP, "SlotHintText", TEXT("Head"), "F_Oswald_Medium", 8.5f, Col(HexMuted), ETextJustify::Right, false, true);
		AddHBox(Content, HintText, FMargin(0, 2, 0, 0), HAlign_Right, VAlign_Top);
	}

	void BuildTooltipTree(UWidgetBlueprint* WBP)
	{
		USizeBox* TooltipSize = MakeSized(WBP, "TooltipSize", 384, 0, true);
		WBP->WidgetTree->RootWidget = TooltipSize;

		UOverlay* TooltipRoot = Make<UOverlay>(WBP, "TooltipRoot", true);
		TooltipSize->SetContent(TooltipRoot);

		UImage* Bg = MakeBg(WBP, "TooltipBg", BoxBrush("T_UI_Tooltip", 24, 96));
		AddOverlay(TooltipRoot, Bg);

		UVerticalBox* Content = Make<UVerticalBox>(WBP, "TooltipContent", false);
		AddOverlay(TooltipRoot, Content, FMargin(20, 18, 20, 18));

		UHorizontalBox* TopRow = Make<UHorizontalBox>(WBP, "TooltipTopRow", false);
		AddVBox(Content, TopRow, FMargin(0), HAlign_Fill, VAlign_Fill);

		USizeBox* IconTile = MakeSized(WBP, "TooltipIconTile", 76, 76, false);
		AddHBox(TopRow, IconTile, FMargin(0, 0, 16, 0), HAlign_Left, VAlign_Top);
		UOverlay* IconOverlay = Make<UOverlay>(WBP, "TooltipIconOverlay", false);
		IconTile->SetContent(IconOverlay);
		UImage* IconBg = MakeBg(WBP, "TooltipIconBg", BoxBrush("T_UI_IconTile", 20, 64));
		AddOverlay(IconOverlay, IconBg);
		UImage* Icon = Make<UImage>(WBP, "TooltipIcon", true);
		Icon->SetBrush(EmptyImageBrush());
		AddOverlay(IconOverlay, Icon, FMargin(6));

		UVerticalBox* Texts = Make<UVerticalBox>(WBP, "TooltipTexts", false);
		AddHBox(TopRow, Texts, FMargin(0), HAlign_Fill, VAlign_Center, true, 1.0f);
		UTextBlock* SlotText = MakeText(WBP, "TooltipSlotText", TEXT("Слот"), "F_PTSans_Bold", 8.5f, Col(HexAccent), ETextJustify::Left, false, true);
		AddVBox(Texts, SlotText, FMargin(0, 0, 0, 3));
		UTextBlock* NameText = MakeText(WBP, "TooltipNameText", TEXT("Название предмета"), "F_PTSans_Bold", 16.0f, Col(HexBone), ETextJustify::Left, true, true);
		NameText->SetLineHeightPercentage(1.0f);
		AddVBox(Texts, NameText, FMargin(0));

		UTextBlock* DescText = MakeText(WBP, "TooltipDescText", TEXT("Описание предмета"), "F_PTSans_Regular", 10.5f, Col(HexSecondary), ETextJustify::Left, true, true);
		AddVBox(Content, DescText, FMargin(0, 14, 0, 0));

		USizeBox* Divider = MakeDivider(WBP, "TooltipDivider", FLinearColor(1, 1, 1, 0.09f), false);
		AddVBox(Content, Divider, FMargin(0, 14, 0, 10));

		UTextBlock* ActionText = MakeText(WBP, "TooltipActionText", TEXT("Нажмите, чтобы надеть"), "F_PTSans_Bold", 9.0f, Col(HexAccent), ETextJustify::Left, false, true);
		AddVBox(Content, ActionText, FMargin(0));
	}

	void BuildHUDTree(UWidgetBlueprint* WBP)
	{
		UCanvasPanel* Root = Make<UCanvasPanel>(WBP, "RootCanvas", true);
		Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WBP->WidgetTree->RootWidget = Root;

		// ---- Inventory panel (left) -------------------------------------------
		UOverlay* InventoryPanel = Make<UOverlay>(WBP, "InventoryPanel", true);
		AddCanvas(Root, InventoryPanel, FAnchors(0.f, 0.f, 0.f, 1.f), FMargin(28, 28, 552, 28));
		UImage* InvBg = MakeBg(WBP, "InventoryPanelBg", BoxBrush("T_UI_Panel", 28, 96));
		AddOverlay(InventoryPanel, InvBg);

		UVerticalBox* InvContent = Make<UVerticalBox>(WBP, "InventoryContent", false);
		AddOverlay(InventoryPanel, InvContent, FMargin(24, 22, 24, 18));

		UHorizontalBox* InvHeader = Make<UHorizontalBox>(WBP, "InventoryHeader", false);
		AddVBox(InvContent, InvHeader, FMargin(0), HAlign_Fill, VAlign_Fill);
		UTextBlock* Title = MakeText(WBP, "TitleText", TEXT("Гардероб"), "F_Oswald_SemiBold", 26.0f, Col(HexBone), ETextJustify::Left, false, true);
		AddHBox(InvHeader, Title, FMargin(0), HAlign_Left, VAlign_Bottom, true, 1.0f);
		UTextBlock* Meta = MakeText(WBP, "MetaText", TEXT("В инвентаре: 10  ·  слотов: 5"), "F_PTSans_Regular", 9.0f, Col(HexSecondary), ETextJustify::Right, false, true);
		AddHBox(InvHeader, Meta, FMargin(0, 0, 0, 6), HAlign_Right, VAlign_Bottom);

		USizeBox* InvDivider = MakeDivider(WBP, "InventoryDivider", FLinearColor(1, 1, 1, 0.09f), false);
		AddVBox(InvContent, InvDivider, FMargin(0, 14, 0, 16));

		UUniformGridPanel* Grid = Make<UUniformGridPanel>(WBP, "InventoryGrid", true);
		Grid->SetSlotPadding(FMargin(0, 0, 12, 12));
		AddVBox(InvContent, Grid, FMargin(0), HAlign_Fill, VAlign_Fill, true, 1.0f);

		USizeBox* FooterLine = MakeDivider(WBP, "InventoryFooterLine", FLinearColor(1, 1, 1, 0.07f), false);
		AddVBox(InvContent, FooterLine, FMargin(0, 0, 0, 12));

		UHorizontalBox* Footer = Make<UHorizontalBox>(WBP, "InventoryFooter", false);
		AddVBox(InvContent, Footer, FMargin(0), HAlign_Fill, VAlign_Fill);
		UTextBlock* FooterCount = MakeText(WBP, "FooterCountText", TEXT("Надето: 0 из 5"), "F_PTSans_Bold", 9.5f, Col(HexBone), ETextJustify::Left, false, true);
		AddHBox(Footer, FooterCount, FMargin(0), HAlign_Left, VAlign_Center, true, 1.0f);
		UTextBlock* Collection = MakeText(WBP, "CollectionText", TEXT("коллекция 01"), "F_PTSans_Regular", 9.0f, Col(HexMuted), ETextJustify::Right, false, true);
		AddHBox(Footer, Collection, FMargin(0), HAlign_Right, VAlign_Center);

		// ---- Equipment panel (right) ------------------------------------------
		UOverlay* EquipmentPanel = Make<UOverlay>(WBP, "EquipmentPanel", true);
		AddCanvas(Root, EquipmentPanel, FAnchors(1.f, 0.f, 1.f, 1.f), FMargin(-388, 28, 360, 28));
		UImage* EquipBg = MakeBg(WBP, "EquipmentPanelBg", BoxBrush("T_UI_Panel", 28, 96));
		AddOverlay(EquipmentPanel, EquipBg);

		UVerticalBox* EquipContent = Make<UVerticalBox>(WBP, "EquipmentContent", false);
		AddOverlay(EquipmentPanel, EquipContent, FMargin(24, 22, 24, 20));

		UHorizontalBox* EquipHeader = Make<UHorizontalBox>(WBP, "EquipmentHeader", false);
		AddVBox(EquipContent, EquipHeader, FMargin(0), HAlign_Fill, VAlign_Fill);
		UVerticalBox* EquipTitles = Make<UVerticalBox>(WBP, "EquipmentTitles", false);
		AddHBox(EquipHeader, EquipTitles, FMargin(0), HAlign_Fill, VAlign_Center, true, 1.0f);
		UTextBlock* EquipTitle = MakeText(WBP, "EquipTitleText", TEXT("Экипировка"), "F_Oswald_SemiBold", 23.0f, Col(HexBone), ETextJustify::Left, false, true);
		AddVBox(EquipTitles, EquipTitle, FMargin(0));
		UTextBlock* EquipSubtitle = MakeText(WBP, "EquipSubtitleText", TEXT("Слоты образа"), "F_PTSans_Regular", 8.5f, Col(HexMuted), ETextJustify::Left, false, true);
		AddVBox(EquipTitles, EquipSubtitle, FMargin(0, 1, 0, 0));
		UTextBlock* HeaderCount = MakeText(WBP, "HeaderCountText", TEXT("0 / 5"), "F_Oswald_Medium", 15.0f, Col(HexAccent), ETextJustify::Right, false, true);
		AddHBox(EquipHeader, HeaderCount, FMargin(0, 0, 0, 3), HAlign_Right, VAlign_Bottom);

		USizeBox* EquipDivider = MakeDivider(WBP, "EquipmentDivider", FLinearColor(1, 1, 1, 0.09f), false);
		AddVBox(EquipContent, EquipDivider, FMargin(0, 13, 0, 16));

		UVerticalBox* Rows = Make<UVerticalBox>(WBP, "EquipmentRows", true);
		AddVBox(EquipContent, Rows, FMargin(0), HAlign_Fill, VAlign_Fill);

		USpacer* FlexSpacer = Make<USpacer>(WBP, "EquipFlexSpacer", false);
		FlexSpacer->SetSize(FVector2D(0, 0));
		AddVBox(EquipContent, FlexSpacer, FMargin(0), HAlign_Fill, VAlign_Fill, true, 1.0f);

		USizeBox* EquipFooterLine = MakeDivider(WBP, "EquipmentFooterLine", FLinearColor(1, 1, 1, 0.07f), false);
		AddVBox(EquipContent, EquipFooterLine, FMargin(0, 0, 0, 12));

		UHorizontalBox* Summary = Make<UHorizontalBox>(WBP, "EquipmentSummary", false);
		AddVBox(EquipContent, Summary, FMargin(0), HAlign_Fill, VAlign_Fill);
		UTextBlock* SummaryLabel = MakeText(WBP, "SummaryLabelText", TEXT("Укомплектовано"), "F_PTSans_Regular", 9.5f, Col(HexSecondary), ETextJustify::Left, false, true);
		AddHBox(Summary, SummaryLabel, FMargin(0), HAlign_Left, VAlign_Center, true, 1.0f);
		UTextBlock* SummaryValue = MakeText(WBP, "SummaryValueText", TEXT("0 / 5"), "F_PTSans_Bold", 9.5f, Col(HexBone), ETextJustify::Right, false, true);
		AddHBox(Summary, SummaryValue, FMargin(0), HAlign_Right, VAlign_Center);

		USizeBox* ProgressSize = MakeSized(WBP, "ProgressSize", 0, 8, false);
		AddVBox(EquipContent, ProgressSize, FMargin(0, 10, 0, 14), HAlign_Fill, VAlign_Fill);
		UProgressBar* Progress = Make<UProgressBar>(WBP, "LoadoutProgressBar", true);
		FProgressBarStyle ProgressStyle;
		ProgressStyle.SetBackgroundImage(PillBrush(Col(0x3B4335), 9, 24));
		ProgressStyle.SetFillImage(PillBrush(FLinearColor::White, 9, 24));
		ProgressStyle.SetMarqueeImage(PillBrush(FLinearColor::White, 9, 24));
		Progress->SetWidgetStyle(ProgressStyle);
		Progress->SetFillColorAndOpacity(Col(0xC9673D));
		Progress->SetPercent(0.0f);
		ProgressSize->SetContent(Progress);

		UButton* ClearButton = Make<UButton>(WBP, "ClearButton", true);
		ClearButton->SetStyle(TexturedButtonStyle());
		UTextBlock* ClearText = MakeText(WBP, "ClearButtonText", TEXT("Снять всё"), "F_PTSans_Bold", 9.5f, Col(HexBone), ETextJustify::Center, false, true);
		ClearButton->AddChild(ClearText);
		AddVBox(EquipContent, ClearButton, FMargin(0), HAlign_Fill, VAlign_Fill);

		// ---- Centre hint -------------------------------------------------------
		UBorder* Hint = Make<UBorder>(WBP, "BottomHint", true);
		Hint->SetBrush(BoxBrush("T_UI_HintPill", 24, 64));
		Hint->SetPadding(FMargin(18, 9, 18, 10));
		UTextBlock* HintText = MakeText(WBP, "BottomHintText", TEXT("Выберите предмет, чтобы примерить его на персонажа"), "F_PTSans_Regular", 9.5f, Col(HexSecondary), ETextJustify::Center, false, true);
		Hint->SetContent(HintText);
		Hint->SetVisibility(ESlateVisibility::HitTestInvisible);
		AddCanvas(Root, Hint, FAnchors(0.5f, 1.f, 0.5f, 1.f), FMargin(0, -20, 0, 0), true, FVector2D(0.5f, 1.0f));
	}
}

// ============================================================================
// Graph builders and orchestration
// ============================================================================

UBlueprint* BuildCustomizationUI(UBlueprint* ComponentBP)
{
	using namespace InvBuilder;
	check(ComponentBP && ComponentBP->GeneratedClass);

	UEnum* SlotEnum = LoadObject<UEnum>(nullptr, TEXT("/Game/BPs/E_EquipmentSlot.E_EquipmentSlot"));
	UScriptStruct* ItemStruct = LoadObject<UScriptStruct>(nullptr, TEXT("/Game/BPs/ST_Customization.ST_Customization"));
	check(SlotEnum && ItemStruct);
	UClass* CompClass = ComponentBP->GeneratedClass;
	const FEdGraphPinType TSlot = InvTypes::Enum(SlotEnum);
	const FEdGraphPinType TItemData = InvTypes::Struct(ItemStruct);

	if (!EnsureFontAssets()) { UE_LOG(LogInvUIBuild, Error, TEXT("Font assets missing")); }

	// ---- Create assets and widget trees ---------------------------------------
	UWidgetBlueprint* WCard = CreateWidgetBlueprintAsset(GUIPackage, TEXT("WBP_InventoryCard"));
	UWidgetBlueprint* WRow = CreateWidgetBlueprintAsset(GUIPackage, TEXT("WBP_EquipmentRow"));
	UWidgetBlueprint* WTip = CreateWidgetBlueprintAsset(GUIPackage, TEXT("WBP_ItemTooltip"));
	UWidgetBlueprint* WHud = CreateWidgetBlueprintAsset(GUIPackage, TEXT("WBP_CustomizationHUD"));
	check(WCard && WRow && WTip && WHud);

	WCard->WidgetVariableNameToGuidMap.Empty();
	WRow->WidgetVariableNameToGuidMap.Empty();
	WTip->WidgetVariableNameToGuidMap.Empty();
	WHud->WidgetVariableNameToGuidMap.Empty();
	BuildCardTree(WCard, ItemStruct);
	BuildRowTree(WRow);
	BuildTooltipTree(WTip);
	BuildHUDTree(WHud);

	// ---- Card: variables, dispatchers, functions -------------------------------
	FBPGraphBuilder BCard(WCard);
	BCard.AddVar("RowName", InvTypes::Name());
	BCard.AddVar("ItemData", TItemData);
	BCard.AddVar("bHovered", InvTypes::Bool(), TEXT("false"));
	BCard.AddVar("bEquipped", InvTypes::Bool(), TEXT("false"));
	BCard.AddEventDispatcher("OnCardClicked", { { "RowName", InvTypes::Name() } });
	BCard.AddEventDispatcher("OnCardHovered", { { "RowName", InvTypes::Name() } });
	BCard.AddEventDispatcher("OnCardUnhovered", { { "RowName", InvTypes::Name() } });
	FBPFunctionContext& FCardSetup = BCard.AddFunction("SetupCard", { { "InRowName", InvTypes::Name() }, { "InItemData", TItemData } }, {});
	FBPFunctionContext& FCardRefresh = BCard.AddFunction("RefreshFromComponent", { { "Comp", InvTypes::Object(CompClass) } }, {});
	FBPFunctionContext& FCardVisuals = BCard.AddFunction("RefreshVisuals", {}, {});

	// ---- Row: variables, functions ---------------------------------------------
	FBPGraphBuilder BRow(WRow);
	BRow.AddVar("SlotType", TSlot);
	BRow.AddVar("SlotNumber", InvTypes::Int(), TEXT("1"));
	FBPFunctionContext& FRowSetup = BRow.AddFunction("SetupRow", { { "InSlot", TSlot }, { "InNumber", InvTypes::Int() } }, {});
	FBPFunctionContext& FRowRefresh = BRow.AddFunction("RefreshFromComponent", { { "Comp", InvTypes::Object(CompClass) } }, {});

	// ---- Tooltip -----------------------------------------------------------------
	FBPGraphBuilder BTip(WTip);
	FBPFunctionContext& FTipSetup = BTip.AddFunction("SetupTooltip", {
		{ "InName", InvTypes::Text() }, { "InDescription", InvTypes::Text() }, { "InIcon", InvTypes::Object(UTexture2D::StaticClass()) },
		{ "InSlotLabel", InvTypes::Text() }, { "bInEquipped", InvTypes::Bool() }, { "bInLoading", InvTypes::Bool() }
	}, {});

	// ---- HUD: variables and functions --------------------------------------------
	FBPGraphBuilder BHud(WHud);
	BHud.AddVar("CustomizationComponent", InvTypes::Object(CompClass));
	BHud.AddVar("ItemCards", InvTypes::Array(InvTypes::Object(WCard->GeneratedClass)));
	BHud.AddVar("SlotRows", InvTypes::Array(InvTypes::Object(WRow->GeneratedClass)));
	BHud.AddVar("ItemTooltip", InvTypes::Object(WTip->GeneratedClass));
	BHud.AddVar("HoveredRow", InvTypes::Name(), TEXT("None"));
	BHud.AddVar("TempCard", InvTypes::Object(WCard->GeneratedClass));
	BHud.AddVar("TempRow", InvTypes::Object(WRow->GeneratedClass));

	UEdGraph* HudEG = BHud.EventGraph();
	check(HudEG);

	FBPFunctionContext& FHudInit = BHud.AddFunction("InitializeHUD", { { "Component", InvTypes::Object(CompClass) } }, {});
	FBPFunctionContext& FHudRefresh = BHud.AddFunction("RefreshHUD", {}, {});
	FBPFunctionContext& FHudShowTip = BHud.AddFunction("ShowTooltip", { { "RowName", InvTypes::Name() } }, {});
	FBPFunctionContext& FHudClicked = BHud.AddFunction("HandleCardClicked", { { "RowName", InvTypes::Name() } }, {});
	FBPFunctionContext& FHudHovered = BHud.AddFunction("HandleCardHovered", { { "RowName", InvTypes::Name() } }, {});
	FBPFunctionContext& FHudUnhovered = BHud.AddFunction("HandleCardUnhovered", { { "RowName", InvTypes::Name() } }, {});

	// ---- Skeleton compile all widgets -------------------------------------------
	CompileBP(WCard, true);
	CompileBP(WRow, true);
	CompileBP(WTip, true);
	CompileBP(WHud, true);

	UClass* CardClass = WCard->GeneratedClass;
	UClass* RowClass = WRow->GeneratedClass;
	UClass* TipClass = WTip->GeneratedClass;
	check(CardClass && RowClass && TipClass);

	// ============================================================================
	// Card graph
	// ============================================================================
	{
		// SetupCard
		{
			UEdGraph* G = FCardSetup.Graph;
			UEdGraphPin* Cur = StartBody(FCardSetup);
			Cur = BCard.SetSelfVar(G, "RowName", FCardSetup.ParamIn("InRowName"), Cur)->GetThenPin();
			Cur = BCard.SetSelfVar(G, "ItemData", FCardSetup.ParamIn("InItemData"), Cur)->GetThenPin();
			auto* Brk = BCard.Break(G, ItemStruct, SelfVar(BCard, G, "ItemData"));
			UEdGraphPin* ItemName = FBPGraphBuilder::Output(Brk, FName("ItemName_2_E4DDA3274AD3D3066D4E8AA9B33653FB"));
			UEdGraphPin* Icon = FBPGraphBuilder::Output(Brk, FName("Icon_17_987A1CEE4174F7EACEB594AA10BF4E24"));
			// Resolve by prefix to be robust to struct property ids.
			for (UEdGraphPin* P : Brk->Pins)
			{
				if (!P || P->Direction != EGPD_Output) continue;
				if (P->PinName.ToString().StartsWith(TEXT("ItemName_"))) ItemName = P;
				if (P->PinName.ToString().StartsWith(TEXT("Icon_"))) Icon = P;
			}
			Cur = SetTextStep(BCard, G, "ItemNameText", ItemName, Cur);
			Cur = SetImageFromSoftIcon(BCard, G, "ItemIcon", Icon, Cur);
			FBPGraphBuilder::LinkChecked(Cur, FCardSetup.ExecOut(), TEXT("CardSetup end"));
		}

		// RefreshFromComponent
		{
			UEdGraph* G = FCardRefresh.Graph;
			UEdGraphPin* Cur = StartBody(FCardRefresh);
			auto* Brk = BCard.Break(G, ItemStruct, SelfVar(BCard, G, "ItemData"));
			UEdGraphPin* SlotPin = nullptr;
			for (UEdGraphPin* P : Brk->Pins) if (P && P->Direction == EGPD_Output && P->PinName.ToString().StartsWith(TEXT("SlotType_"))) SlotPin = P;

			auto* GetEq = BCard.CallExternal(G, CompClass, FName("GetEquippedItem"));
			FBPGraphBuilder::LinkChecked(Cur, GetEq->GetExecPin(), TEXT("Card GetEq exec"));
			FBPGraphBuilder::LinkChecked(FCardRefresh.ParamIn("Comp"), FBPGraphBuilder::Input(GetEq, UEdGraphSchema_K2::PN_Self), TEXT("Card GetEq target"));
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetEq, "Slot"), TEXT("Card GetEq slot"));
			Cur = GetEq->GetThenPin();

			auto* EqName = BCard.CallNative(G, UKismetMathLibrary::StaticClass(), FName("EqualEqual_NameName"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetEq, "ItemRow"), FBPGraphBuilder::Input(EqName, "A"), TEXT("Card EqName A"));
			FBPGraphBuilder::LinkChecked(SelfVar(BCard, G, "RowName"), FBPGraphBuilder::Input(EqName, "B"), TEXT("Card EqName B"));
			Cur = BCard.SetSelfVar(G, "bEquipped", FBPGraphBuilder::Output(EqName, "ReturnValue"), Cur)->GetThenPin();

			auto* GetLabel = BCard.CallExternal(G, CompClass, FName("GetSlotLabel"));
			FBPGraphBuilder::LinkChecked(Cur, GetLabel->GetExecPin(), TEXT("Card GetLabel exec"));
			FBPGraphBuilder::LinkChecked(FCardRefresh.ParamIn("Comp"), FBPGraphBuilder::Input(GetLabel, UEdGraphSchema_K2::PN_Self), TEXT("Card GetLabel target"));
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetLabel, "Slot"), TEXT("Card GetLabel slot"));
			Cur = GetLabel->GetThenPin();
			Cur = SetTextStep(BCard, G, "SlotText", FBPGraphBuilder::Output(GetLabel, "Label"), Cur);

			auto* Vis = BCard.CallSelf(G, "RefreshVisuals", Cur);
			Cur = Vis->GetThenPin();
			FBPGraphBuilder::LinkChecked(Cur, FCardRefresh.ExecOut(), TEXT("CardRefresh end"));
		}

		// RefreshVisuals
		{
			UEdGraph* G = FCardVisuals.Graph;
			UEdGraphPin* Cur = StartBody(FCardVisuals);
			UEdGraphPin* EquippedPin = SelfVar(BCard, G, "bEquipped");
			UEdGraphPin* HoveredPin = SelfVar(BCard, G, "bHovered");
			auto* BrEq = BCard.Branch(G, Cur, EquippedPin);

			auto Chain = [&](UEdGraphPin* Exec, std::initializer_list<TPair<FName, const TCHAR*>> Sets) -> UEdGraphPin*
			{
				UEdGraphPin* C = Exec;
				for (const auto& S : Sets) C = SetVisStep(BCard, G, S.Key, S.Value, C);
				return C;
			};

			// Equipped -> hovered?
			auto* BrEqHover = BCard.Branch(G, BrEq->GetThenPin(), HoveredPin);
			UEdGraphPin* C1 = Chain(BrEqHover->GetThenPin(), {
				{ "CardBg", TEXT("Collapsed") }, { "CardHoverBg", TEXT("Collapsed") }, { "CardEquippedBg", TEXT("Collapsed") },
				{ "CardEquippedHoverBg", TEXT("Visible") }, { "EquipBadge", TEXT("Visible") } });
			FBPGraphBuilder::LinkChecked(C1, FCardVisuals.ExecOut(), TEXT("CardVis eq+hover"));
			UEdGraphPin* C2 = Chain(BrEqHover->GetElsePin(), {
				{ "CardBg", TEXT("Collapsed") }, { "CardHoverBg", TEXT("Collapsed") }, { "CardEquippedBg", TEXT("Visible") },
				{ "CardEquippedHoverBg", TEXT("Collapsed") }, { "EquipBadge", TEXT("Visible") } });
			FBPGraphBuilder::LinkChecked(C2, FCardVisuals.ExecOut(), TEXT("CardVis eq"));

			// Not equipped -> hovered?
			auto* BrNoHover = BCard.Branch(G, BrEq->GetElsePin(), HoveredPin);
			UEdGraphPin* C3 = Chain(BrNoHover->GetThenPin(), {
				{ "CardBg", TEXT("Collapsed") }, { "CardHoverBg", TEXT("Visible") }, { "CardEquippedBg", TEXT("Collapsed") },
				{ "CardEquippedHoverBg", TEXT("Collapsed") }, { "EquipBadge", TEXT("Collapsed") } });
			FBPGraphBuilder::LinkChecked(C3, FCardVisuals.ExecOut(), TEXT("CardVis hover"));
			UEdGraphPin* C4 = Chain(BrNoHover->GetElsePin(), {
				{ "CardBg", TEXT("Visible") }, { "CardHoverBg", TEXT("Collapsed") }, { "CardEquippedBg", TEXT("Collapsed") },
				{ "CardEquippedHoverBg", TEXT("Collapsed") }, { "EquipBadge", TEXT("Collapsed") } });
			FBPGraphBuilder::LinkChecked(C4, FCardVisuals.ExecOut(), TEXT("CardVis none"));
		}

		// Button events
		{
			UEdGraph* G = BCard.EventGraph();
			auto* EvClick = BCard.AddComponentBoundEvent(G, "OnClicked", "CardButton", UButton::StaticClass());
			if (EvClick)
			{
				UEdGraphPin* Cur = FBPGraphBuilder::Output(EvClick, UEdGraphSchema_K2::PN_Then);
				auto* Call = BCard.CallDelegateSelf(G, "OnCardClicked", Cur);
				FBPGraphBuilder::LinkChecked(SelfVar(BCard, G, "RowName"), FBPGraphBuilder::Input(Call, "RowName"), TEXT("Card click row"));
			}
			auto* EvHover = BCard.AddComponentBoundEvent(G, "OnHovered", "CardButton", UButton::StaticClass());
			if (EvHover)
			{
				UEdGraphPin* Cur = FBPGraphBuilder::Output(EvHover, UEdGraphSchema_K2::PN_Then);
				auto* SetH = BCard.SetSelfVar(G, "bHovered", nullptr, Cur);
				FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetH, "bHovered"), TEXT("true"));
				Cur = SetH->GetThenPin();
				Cur = BCard.CallSelf(G, "RefreshVisuals", Cur)->GetThenPin();
				auto* Call = BCard.CallDelegateSelf(G, "OnCardHovered", Cur);
				FBPGraphBuilder::LinkChecked(SelfVar(BCard, G, "RowName"), FBPGraphBuilder::Input(Call, "RowName"), TEXT("Card hover row"));
			}
			auto* EvUnhover = BCard.AddComponentBoundEvent(G, "OnUnhovered", "CardButton", UButton::StaticClass());
			if (EvUnhover)
			{
				UEdGraphPin* Cur = FBPGraphBuilder::Output(EvUnhover, UEdGraphSchema_K2::PN_Then);
				auto* SetH = BCard.SetSelfVar(G, "bHovered", nullptr, Cur);
				FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetH, "bHovered"), TEXT("false"));
				Cur = SetH->GetThenPin();
				Cur = BCard.CallSelf(G, "RefreshVisuals", Cur)->GetThenPin();
				auto* Call = BCard.CallDelegateSelf(G, "OnCardUnhovered", Cur);
				FBPGraphBuilder::LinkChecked(SelfVar(BCard, G, "RowName"), FBPGraphBuilder::Input(Call, "RowName"), TEXT("Card unhover row"));
			}
		}
	}
	CompileBP(WCard, false);

	// ============================================================================
	// Row graph
	// ============================================================================
	{
		// SetupRow
		{
			UEdGraph* G = FRowSetup.Graph;
			UEdGraphPin* Cur = StartBody(FRowSetup);
			Cur = BRow.SetSelfVar(G, "SlotType", FRowSetup.ParamIn("InSlot"), Cur)->GetThenPin();
			Cur = BRow.SetSelfVar(G, "SlotNumber", FRowSetup.ParamIn("InNumber"), Cur)->GetThenPin();
			UEdGraphPin* NumStr = BuildStringInt(BRow, G, nullptr, TEXT("#"), FRowSetup.ParamIn("InNumber"), TEXT(""));
			Cur = SetTextStep(BRow, G, "SlotNumberText", StringToText(BRow, G, NumStr), Cur);
			FBPGraphBuilder::LinkChecked(Cur, FRowSetup.ExecOut(), TEXT("RowSetup end"));
		}

		// RefreshFromComponent
		{
			UEdGraph* G = FRowRefresh.Graph;
			UEdGraphPin* Cur = StartBody(FRowRefresh);
			UEdGraphPin* SlotVar = SelfVar(BRow, G, "SlotType");
			UEdGraphPin* CompPin = FRowRefresh.ParamIn("Comp");

			auto CallComp = [&](FName Fn, UEdGraphPin* InExec) -> UK2Node_CallFunction*
			{
				auto* N = BRow.CallExternal(G, CompClass, Fn);
				FBPGraphBuilder::LinkChecked(InExec, N->GetExecPin(), FString::Printf(TEXT("Row %s exec"), *Fn.ToString()));
				FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), FString::Printf(TEXT("Row %s target"), *Fn.ToString()));
				return N;
			};

			auto* GetLabel = CallComp("GetSlotLabel", Cur);
			FBPGraphBuilder::LinkChecked(SlotVar, FBPGraphBuilder::Input(GetLabel, "Slot"), TEXT("Row label slot"));
			Cur = SetTextStep(BRow, G, "SlotLabelText", FBPGraphBuilder::Output(GetLabel, "Label"), GetLabel->GetThenPin());

			auto* GetHint = CallComp("GetSlotHint", Cur);
			FBPGraphBuilder::LinkChecked(SlotVar, FBPGraphBuilder::Input(GetHint, "Slot"), TEXT("Row hint slot"));
			Cur = SetTextStep(BRow, G, "SlotHintText", FBPGraphBuilder::Output(GetHint, "Hint"), GetHint->GetThenPin());

			auto* GetEq = CallComp("GetEquippedItem", Cur);
			FBPGraphBuilder::LinkChecked(SlotVar, FBPGraphBuilder::Input(GetEq, "Slot"), TEXT("Row eq slot"));
			Cur = GetEq->GetThenPin();
			auto* NeEmpty = BRow.CallNative(G, UKismetMathLibrary::StaticClass(), FName("NotEqual_NameName"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetEq, "ItemRow"), FBPGraphBuilder::Input(NeEmpty, "A"), TEXT("Row ne A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(NeEmpty, "B"), TEXT("None"));
			auto* BrHas = BRow.Branch(G, Cur, FBPGraphBuilder::Output(NeEmpty, "ReturnValue"));

			auto ChainVis = [&](UEdGraphPin* Exec, std::initializer_list<TPair<FName, const TCHAR*>> Sets) -> UEdGraphPin*
			{
				UEdGraphPin* C = Exec;
				for (const auto& S : Sets) C = SetVisStep(BRow, G, S.Key, S.Value, C);
				return C;
			};

			// ---- Filled branch
			{
				UEdGraphPin* FCur = BrHas->GetThenPin();
				auto* GetPend = CallComp("GetPendingItem", FCur);
				FBPGraphBuilder::LinkChecked(SlotVar, FBPGraphBuilder::Input(GetPend, "Slot"), TEXT("Row pend slot"));
				FCur = GetPend->GetThenPin();
				auto* NePend = BRow.CallNative(G, UKismetMathLibrary::StaticClass(), FName("NotEqual_NameName"));
				FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetPend, "ItemRow"), FBPGraphBuilder::Input(NePend, "A"), TEXT("Row pend A"));
				FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(NePend, "B"), TEXT("None"));

				auto* GetData = CallComp("GetItemData", FCur);
				FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetEq, "ItemRow"), FBPGraphBuilder::Input(GetData, "RowName"), TEXT("Row data row"));
				FCur = GetData->GetThenPin();
				auto* Brk = BRow.Break(G, ItemStruct, FBPGraphBuilder::Output(GetData, "ItemData"));
				UEdGraphPin* ItemName = nullptr; UEdGraphPin* Icon = nullptr;
				for (UEdGraphPin* P : Brk->Pins)
				{
					if (!P || P->Direction != EGPD_Output) continue;
					if (P->PinName.ToString().StartsWith(TEXT("ItemName_"))) ItemName = P;
					if (P->PinName.ToString().StartsWith(TEXT("Icon_"))) Icon = P;
				}
				FCur = SetTextStep(BRow, G, "ItemNameText", ItemName, FCur);
				FCur = SetImageFromSoftIcon(BRow, G, "RowItemIcon", Icon, FCur);

				auto* BrLoad = BRow.Branch(G, FCur, FBPGraphBuilder::Output(NePend, "ReturnValue"));
				// loading
				UEdGraphPin* L1 = ChainVis(BrLoad->GetThenPin(), {
					{ "StatusLoadingText", TEXT("Visible") }, { "StatusFilledText", TEXT("Collapsed") }, { "StatusEmptyText", TEXT("Collapsed") },
					{ "RowActiveBg", TEXT("Visible") }, { "RowEmptyBg", TEXT("Collapsed") }, { "RowIconTileBg", TEXT("Visible") }, { "RowEmptyTileBg", TEXT("Collapsed") },
					{ "RowItemIcon", TEXT("Visible") }, { "RowEmptyMark", TEXT("Collapsed") }, { "ItemNameText", TEXT("Visible") }, { "EmptyNameText", TEXT("Collapsed") } });
				FBPGraphBuilder::LinkChecked(L1, FRowRefresh.ExecOut(), TEXT("Row filled loading end"));
				// loaded
				UEdGraphPin* L2 = ChainVis(BrLoad->GetElsePin(), {
					{ "StatusLoadingText", TEXT("Collapsed") }, { "StatusFilledText", TEXT("Visible") }, { "StatusEmptyText", TEXT("Collapsed") },
					{ "RowActiveBg", TEXT("Visible") }, { "RowEmptyBg", TEXT("Collapsed") }, { "RowIconTileBg", TEXT("Visible") }, { "RowEmptyTileBg", TEXT("Collapsed") },
					{ "RowItemIcon", TEXT("Visible") }, { "RowEmptyMark", TEXT("Collapsed") }, { "ItemNameText", TEXT("Visible") }, { "EmptyNameText", TEXT("Collapsed") } });
				FBPGraphBuilder::LinkChecked(L2, FRowRefresh.ExecOut(), TEXT("Row filled loaded end"));
			}

			// ---- Empty branch
			{
				UEdGraphPin* ECur = ChainVis(BrHas->GetElsePin(), {
					{ "StatusLoadingText", TEXT("Collapsed") }, { "StatusFilledText", TEXT("Collapsed") }, { "StatusEmptyText", TEXT("Visible") },
					{ "RowActiveBg", TEXT("Collapsed") }, { "RowEmptyBg", TEXT("Visible") }, { "RowIconTileBg", TEXT("Collapsed") }, { "RowEmptyTileBg", TEXT("Visible") },
					{ "RowItemIcon", TEXT("Collapsed") }, { "RowEmptyMark", TEXT("Visible") }, { "ItemNameText", TEXT("Collapsed") }, { "EmptyNameText", TEXT("Visible") } });
				FBPGraphBuilder::LinkChecked(ECur, FRowRefresh.ExecOut(), TEXT("Row empty end"));
			}
		}
	}
	CompileBP(WRow, false);

	// ============================================================================
	// Tooltip graph
	// ============================================================================
	{
		UEdGraph* G = FTipSetup.Graph;
		UEdGraphPin* Cur = StartBody(FTipSetup);
		Cur = SetTextStep(BTip, G, "TooltipNameText", FTipSetup.ParamIn("InName"), Cur);
		Cur = SetTextStep(BTip, G, "TooltipDescText", FTipSetup.ParamIn("InDescription"), Cur);
		Cur = SetTextStep(BTip, G, "TooltipSlotText", FTipSetup.ParamIn("InSlotLabel"), Cur);
		Cur = SetImageStep(BTip, G, "TooltipIcon", FTipSetup.ParamIn("InIcon"), Cur);

		auto* BrLoad = BTip.Branch(G, Cur, FTipSetup.ParamIn("bInLoading"));
		Cur = SetTextStep(BTip, G, "TooltipActionText", TextLiteral(BTip, G, TEXT("Загружается модель…")), BrLoad->GetThenPin());
		FBPGraphBuilder::LinkChecked(Cur, FTipSetup.ExecOut(), TEXT("Tooltip loading end"));

		auto* BrEq = BTip.Branch(G, BrLoad->GetElsePin(), FTipSetup.ParamIn("bInEquipped"));
		UEdGraphPin* C1 = SetTextStep(BTip, G, "TooltipActionText", TextLiteral(BTip, G, TEXT("Уже надето")), BrEq->GetThenPin());
		FBPGraphBuilder::LinkChecked(C1, FTipSetup.ExecOut(), TEXT("Tooltip equipped end"));
		UEdGraphPin* C2 = SetTextStep(BTip, G, "TooltipActionText", TextLiteral(BTip, G, TEXT("Нажмите, чтобы надеть")), BrEq->GetElsePin());
		FBPGraphBuilder::LinkChecked(C2, FTipSetup.ExecOut(), TEXT("Tooltip idle end"));
	}
	CompileBP(WTip, false);

	// ============================================================================
	// HUD graph
	// ============================================================================
	{
		UClass* CompClassLocal = CompClass;
		auto CallComp = [&](UEdGraph* G, FName Fn, UEdGraphPin* ExecIn, const FString& Ctx) -> UK2Node_CallFunction*
		{
			auto* N = BHud.CallExternal(G, CompClassLocal, Fn);
			FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), Ctx + TEXT(" exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "CustomizationComponent"), FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), Ctx + TEXT(" target"));
			return N;
		};

		auto MakeWidgetCall = [&](UEdGraph* G, UClass* Cls, UEdGraphPin* ExecIn, UEdGraphPin*& WidgetPin, const FString& Ctx) -> UEdGraphPin*
		{
			auto* Create = BHud.CallNative(G, UWidgetBlueprintLibrary::StaticClass(), FName("Create"));
			FBPGraphBuilder::LinkChecked(ExecIn, Create->GetExecPin(), Ctx + TEXT(" create exec"));
			auto* SelfNode = BHud.AddSelf(G);
			UEdGraphPin* SelfPin = FBPGraphBuilder::Output(SelfNode, UEdGraphSchema_K2::PN_Self);
			FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(Create, "WorldContextObject"), Ctx + TEXT(" create world"));
			auto* Owning = BHud.CallNative(G, UUserWidget::StaticClass(), FName("GetOwningPlayer"));
			FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(Owning, UEdGraphSchema_K2::PN_Self), Ctx + TEXT(" owning self"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Owning, "ReturnValue"), FBPGraphBuilder::Input(Create, "OwningPlayer"), Ctx + TEXT(" owning player"));
			if (UEdGraphPin* TypePin = FBPGraphBuilder::Input(Create, "WidgetType")) TypePin->DefaultObject = Cls;
			auto* CastNode = BHud.MakeCast(G, Cls, FBPGraphBuilder::Output(Create, "ReturnValue"), nullptr, true);
			WidgetPin = CastNode->GetCastResultPin();
			return Create->GetThenPin();
		};

		auto CardCall = [&](UEdGraph* G, FName Fn, UEdGraphPin* ExecIn, const FString& Ctx) -> UK2Node_CallFunction*
		{
			auto* N = BHud.CallExternal(G, CardClass, Fn);
			FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), Ctx + TEXT(" exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "TempCard"), FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), Ctx + TEXT(" target"));
			return N;
		};

		auto RowCall = [&](UEdGraph* G, FName Fn, UEdGraphPin* ExecIn, const FString& Ctx) -> UK2Node_CallFunction*
		{
			auto* N = BHud.CallExternal(G, RowClass, Fn);
			FBPGraphBuilder::LinkChecked(ExecIn, N->GetExecPin(), Ctx + TEXT(" exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "TempRow"), FBPGraphBuilder::Input(N, UEdGraphSchema_K2::PN_Self), Ctx + TEXT(" target"));
			return N;
		};

		// ---- Event graph: clear button ---------------------------------------------
		{
			UEdGraph* G = HudEG;
			auto* EvClear = BHud.AddComponentBoundEvent(G, "OnClicked", "ClearButton", UButton::StaticClass());
			if (EvClear)
			{
				UEdGraphPin* Cur = FBPGraphBuilder::Output(EvClear, UEdGraphSchema_K2::PN_Then);
				auto* Clear = CallComp(G, "UnequipAll", Cur, TEXT("Clear click"));
			}
		}

		// ---- InitializeHUD --------------------------------------------------------
		{
			UEdGraph* G = FHudInit.Graph;
			UEdGraphPin* Cur = StartBody(FHudInit);
			auto* SetComp = BHud.SetSelfVar(G, "CustomizationComponent", FHudInit.ParamIn("Component"), Cur);
			Cur = SetComp->GetThenPin();
			auto* SetHover = BHud.SetSelfVar(G, "HoveredRow", nullptr, Cur);
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetHover, "HoveredRow"), TEXT("None"));
			Cur = SetHover->GetThenPin();

			// Bind component event.
			auto* DelRefresh = BHud.MakeDelegate(G, "RefreshHUD");
			Cur = BHud.BindDelegate(G, CompClass, "OnEquipmentChanged", FHudInit.ParamIn("Component"), DelRefresh->GetDelegateOutPin(), Cur)->GetThenPin();

			// Create tooltip widget.
			UEdGraphPin* TipPin = nullptr;
			Cur = MakeWidgetCall(G, TipClass, Cur, TipPin, TEXT("tooltip"));
			Cur = BHud.SetSelfVar(G, "ItemTooltip", TipPin, Cur)->GetThenPin();
			auto* AddTip = BHud.CallNative(G, UUserWidget::StaticClass(), FName("AddToViewport"));
			FBPGraphBuilder::LinkChecked(Cur, AddTip->GetExecPin(), TEXT("tooltip add exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ItemTooltip"), FBPGraphBuilder::Input(AddTip, UEdGraphSchema_K2::PN_Self), TEXT("tooltip add target"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(AddTip, "ZOrder"), TEXT("50"));
			Cur = AddTip->GetThenPin();
			Cur = SetVisStep(BHud, G, "ItemTooltip", TEXT("Collapsed"), Cur);

			// ---- Inventory cards loop
			auto* GetItems = CallComp(G, "GetInventoryItems", Cur, TEXT("GetInventoryItems"));
			Cur = GetItems->GetThenPin();
			auto* CardLoop = BHud.ForEachLoop(G, Cur, FBPGraphBuilder::Output(GetItems, "Items"));
			UEdGraphPin* CardBody = FBPGraphBuilder::Output(CardLoop, "LoopBody");
			UEdGraphPin* ItemRowName = FBPGraphBuilder::Output(CardLoop, "Array Element");
			UEdGraphPin* ItemIndex = FBPGraphBuilder::Output(CardLoop, "Array Index");
			UEdGraphPin* CardsDone = FBPGraphBuilder::Output(CardLoop, "Completed");

			auto* DelClicked = BHud.MakeDelegate(G, "HandleCardClicked");
			auto* DelHovered = BHud.MakeDelegate(G, "HandleCardHovered");
			auto* DelUnhovered = BHud.MakeDelegate(G, "HandleCardUnhovered");

			UEdGraphPin* CardPin = nullptr;
			UEdGraphPin* CCur = MakeWidgetCall(G, CardClass, CardBody, CardPin, TEXT("card"));
			CCur = BHud.SetSelfVar(G, "TempCard", CardPin, CCur)->GetThenPin();
			UEdGraphPin* TempCardPin = SelfVar(BHud, G, "TempCard");
			CCur = BHud.BindDelegate(G, CardClass, "OnCardClicked", TempCardPin, DelClicked->GetDelegateOutPin(), CCur)->GetThenPin();
			TempCardPin = SelfVar(BHud, G, "TempCard");
			CCur = BHud.BindDelegate(G, CardClass, "OnCardHovered", TempCardPin, DelHovered->GetDelegateOutPin(), CCur)->GetThenPin();
			TempCardPin = SelfVar(BHud, G, "TempCard");
			CCur = BHud.BindDelegate(G, CardClass, "OnCardUnhovered", TempCardPin, DelUnhovered->GetDelegateOutPin(), CCur)->GetThenPin();

			auto* GetData = CallComp(G, "GetItemData", CCur, TEXT("GetItemData"));
			FBPGraphBuilder::LinkChecked(ItemRowName, FBPGraphBuilder::Input(GetData, "RowName"), TEXT("card data row"));
			CCur = GetData->GetThenPin();
			auto* Setup = CardCall(G, "SetupCard", CCur, TEXT("SetupCard"));
			FBPGraphBuilder::LinkChecked(ItemRowName, FBPGraphBuilder::Input(Setup, "InRowName"), TEXT("card setup row"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetData, "ItemData"), FBPGraphBuilder::Input(Setup, "InItemData"), TEXT("card setup data"));
			CCur = Setup->GetThenPin();

			auto* RowCalc = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Divide_IntInt"));
			FBPGraphBuilder::LinkChecked(ItemIndex, FBPGraphBuilder::Input(RowCalc, "A"), TEXT("rowcalc A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(RowCalc, "B"), TEXT("3"));
			auto* ColCalc = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Percent_IntInt"));
			FBPGraphBuilder::LinkChecked(ItemIndex, FBPGraphBuilder::Input(ColCalc, "A"), TEXT("colcalc A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(ColCalc, "B"), TEXT("3"));

			auto* AddToGrid = BHud.CallNative(G, UUniformGridPanel::StaticClass(), FName("AddChildToUniformGrid"));
			FBPGraphBuilder::LinkChecked(CCur, AddToGrid->GetExecPin(), TEXT("AddGrid exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "InventoryGrid"), FBPGraphBuilder::Input(AddToGrid, UEdGraphSchema_K2::PN_Self), TEXT("AddGrid target"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "TempCard"), FBPGraphBuilder::Input(AddToGrid, "Content"), TEXT("AddGrid content"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(RowCalc, "ReturnValue"), FBPGraphBuilder::Input(AddToGrid, "InRow"), TEXT("AddGrid row"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(ColCalc, "ReturnValue"), FBPGraphBuilder::Input(AddToGrid, "InColumn"), TEXT("AddGrid col"));
			CCur = AddToGrid->GetThenPin();

			auto* ArrAdd = ArrayCall(BHud, G, FName("Array_Add"));
			FBPGraphBuilder::LinkChecked(CCur, ArrAdd->GetExecPin(), TEXT("Card array add exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ItemCards"), FBPGraphBuilder::Input(ArrAdd, "TargetArray"), TEXT("Card array target"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "TempCard"), FBPGraphBuilder::Input(ArrAdd, "NewItem"), TEXT("Card array item"));
			CCur = ArrAdd->GetThenPin();

			// ---- Slot rows loop (starts when card loop completes)
			auto* GetSlots = CallComp(G, "GetSlotOrder", CardsDone, TEXT("GetSlotOrder"));
			auto* RowLoop = BHud.ForEachLoop(G, GetSlots->GetThenPin(), FBPGraphBuilder::Output(GetSlots, "Slots"));
			UEdGraphPin* RowBody = FBPGraphBuilder::Output(RowLoop, "LoopBody");
			UEdGraphPin* SlotElement = FBPGraphBuilder::Output(RowLoop, "Array Element");
			UEdGraphPin* SlotIndex = FBPGraphBuilder::Output(RowLoop, "Array Index");
			UEdGraphPin* RowsDone = FBPGraphBuilder::Output(RowLoop, "Completed");

			UEdGraphPin* RowPin = nullptr;
			UEdGraphPin* RCur = MakeWidgetCall(G, RowClass, RowBody, RowPin, TEXT("row"));
			RCur = BHud.SetSelfVar(G, "TempRow", RowPin, RCur)->GetThenPin();

			auto* PlusOne = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Add_IntInt"));
			FBPGraphBuilder::LinkChecked(SlotIndex, FBPGraphBuilder::Input(PlusOne, "A"), TEXT("slot idx +1 A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(PlusOne, "B"), TEXT("1"));

			auto* SetupRow = RowCall(G, "SetupRow", RCur, TEXT("SetupRow"));
			FBPGraphBuilder::LinkChecked(SlotElement, FBPGraphBuilder::Input(SetupRow, "InSlot"), TEXT("row setup slot"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(PlusOne, "ReturnValue"), FBPGraphBuilder::Input(SetupRow, "InNumber"), TEXT("row setup num"));
			RCur = SetupRow->GetThenPin();

			auto* AddRow = BHud.CallNative(G, UVerticalBox::StaticClass(), FName("AddChildToVerticalBox"));
			FBPGraphBuilder::LinkChecked(RCur, AddRow->GetExecPin(), TEXT("AddRow exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "EquipmentRows"), FBPGraphBuilder::Input(AddRow, UEdGraphSchema_K2::PN_Self), TEXT("AddRow target"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "TempRow"), FBPGraphBuilder::Input(AddRow, "Content"), TEXT("AddRow content"));
			RCur = AddRow->GetThenPin();

			auto* RowArrAdd = ArrayCall(BHud, G, FName("Array_Add"));
			FBPGraphBuilder::LinkChecked(RCur, RowArrAdd->GetExecPin(), TEXT("Row array add exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "SlotRows"), FBPGraphBuilder::Input(RowArrAdd, "TargetArray"), TEXT("Row array target"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "TempRow"), FBPGraphBuilder::Input(RowArrAdd, "NewItem"), TEXT("Row array item"));
			RCur = RowArrAdd->GetThenPin();

			auto* Refresh = BHud.CallSelf(G, "RefreshHUD", RowsDone);
			FBPGraphBuilder::LinkChecked(Refresh->GetThenPin(), FHudInit.ExecOut(), TEXT("HUD init end"));
		}

		// ---- RefreshHUD ------------------------------------------------------------
		{
			UEdGraph* G = FHudRefresh.Graph;
			UEdGraphPin* Cur = StartBody(FHudRefresh);
			UEdGraphPin* CompPin = SelfVar(BHud, G, "CustomizationComponent");

			// Cards
			auto* CardLoop = BHud.ForEachLoop(G, Cur, SelfVar(BHud, G, "ItemCards"));
			UEdGraphPin* CardBody = FBPGraphBuilder::Output(CardLoop, "LoopBody");
			UEdGraphPin* CardElem = FBPGraphBuilder::Output(CardLoop, "Array Element");
			UEdGraphPin* AfterCards = FBPGraphBuilder::Output(CardLoop, "Completed");

			auto* CardRefresh = BHud.CallExternal(G, CardClass, FName("RefreshFromComponent"));
			FBPGraphBuilder::LinkChecked(CardBody, CardRefresh->GetExecPin(), TEXT("Refresh card exec"));
			FBPGraphBuilder::LinkChecked(CardElem, FBPGraphBuilder::Input(CardRefresh, UEdGraphSchema_K2::PN_Self), TEXT("Refresh card target"));
			FBPGraphBuilder::LinkChecked(CompPin, FBPGraphBuilder::Input(CardRefresh, "Comp"), TEXT("Refresh card comp"));

			// Rows
			auto* RowLoop = BHud.ForEachLoop(G, AfterCards, SelfVar(BHud, G, "SlotRows"));
			UEdGraphPin* RowBody = FBPGraphBuilder::Output(RowLoop, "LoopBody");
			UEdGraphPin* RowElem = FBPGraphBuilder::Output(RowLoop, "Array Element");
			UEdGraphPin* AfterRows = FBPGraphBuilder::Output(RowLoop, "Completed");

			auto* RowRefresh = BHud.CallExternal(G, RowClass, FName("RefreshFromComponent"));
			FBPGraphBuilder::LinkChecked(RowBody, RowRefresh->GetExecPin(), TEXT("Refresh row exec"));
			FBPGraphBuilder::LinkChecked(RowElem, FBPGraphBuilder::Input(RowRefresh, UEdGraphSchema_K2::PN_Self), TEXT("Refresh row target"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "CustomizationComponent"), FBPGraphBuilder::Input(RowRefresh, "Comp"), TEXT("Refresh row comp"));

			UEdGraphPin* RCur = AfterRows;
			auto* GetCount = CallComp(G, "GetEquippedCount", RCur, TEXT("GetEquippedCount"));
			RCur = GetCount->GetThenPin();
			auto* GetTotal = CallComp(G, "GetSlotCount", RCur, TEXT("GetSlotCount"));
			RCur = GetTotal->GetThenPin();
			UEdGraphPin* CountVal = FBPGraphBuilder::Output(GetCount, "Count");
			UEdGraphPin* TotalVal = FBPGraphBuilder::Output(GetTotal, "Count");

			// "count / total"
			UEdGraphPin* CountSlash = BuildStringInt(BHud, G, nullptr, TEXT(""), CountVal, TEXT(" / "));
			UEdGraphPin* RatioStr = Concat(BHud, G, CountSlash, IntToString(BHud, G, TotalVal));
			UEdGraphPin* RatioText = StringToText(BHud, G, RatioStr);
			RCur = SetTextStep(BHud, G, "HeaderCountText", RatioText, RCur);
			RCur = SetTextStep(BHud, G, "SummaryValueText", RatioText, RCur);

			// meta: "В инвентаре: N  ·  слотов: M"
			auto* ItemCardsLen = ArrayCall(BHud, G, FName("Array_Length"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ItemCards"), FBPGraphBuilder::Input(ItemCardsLen, "TargetArray"), TEXT("Meta len target"));
			UEdGraphPin* MetaA = BuildStringInt(BHud, G, nullptr, TEXT("В инвентаре: "), FBPGraphBuilder::Output(ItemCardsLen, "ReturnValue"), TEXT("  ·  слотов: "));
			UEdGraphPin* MetaStr = Concat(BHud, G, MetaA, IntToString(BHud, G, TotalVal));
			RCur = SetTextStep(BHud, G, "MetaText", StringToText(BHud, G, MetaStr), RCur);

			// footer: "Надето: N из M"
			UEdGraphPin* FootA = BuildStringInt(BHud, G, nullptr, TEXT("Надето: "), CountVal, TEXT(" из "));
			UEdGraphPin* FootStr = Concat(BHud, G, FootA, IntToString(BHud, G, TotalVal));
			RCur = SetTextStep(BHud, G, "FooterCountText", StringToText(BHud, G, FootStr), RCur);

			// progress
			auto* ToDoubleA = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Conv_IntToDouble"));
			FBPGraphBuilder::LinkChecked(CountVal, FBPGraphBuilder::Input(ToDoubleA, "InInt"), TEXT("pct A"));
			auto* ToDoubleB = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Conv_IntToDouble"));
			FBPGraphBuilder::LinkChecked(TotalVal, FBPGraphBuilder::Input(ToDoubleB, "InInt"), TEXT("pct B"));
			auto* Div = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Divide_DoubleDouble"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(ToDoubleA, "ReturnValue"), FBPGraphBuilder::Input(Div, "A"), TEXT("pct div A"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(ToDoubleB, "ReturnValue"), FBPGraphBuilder::Input(Div, "B"), TEXT("pct div B"));
			auto* SetPct = BHud.CallNative(G, UProgressBar::StaticClass(), FName("SetPercent"));
			FBPGraphBuilder::LinkChecked(RCur, SetPct->GetExecPin(), TEXT("pct exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "LoadoutProgressBar"), FBPGraphBuilder::Input(SetPct, UEdGraphSchema_K2::PN_Self), TEXT("pct target"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Div, "ReturnValue"), FBPGraphBuilder::Input(SetPct, "InPercent"), TEXT("pct value"));
			RCur = SetPct->GetThenPin();

			// clear button enabled if count > 0
			auto* GtZero = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Greater_IntInt"));
			FBPGraphBuilder::LinkChecked(CountVal, FBPGraphBuilder::Input(GtZero, "A"), TEXT("enable A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(GtZero, "B"), TEXT("0"));
			auto* SetEn = BHud.CallNative(G, UWidget::StaticClass(), FName("SetIsEnabled"));
			FBPGraphBuilder::LinkChecked(RCur, SetEn->GetExecPin(), TEXT("enable exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ClearButton"), FBPGraphBuilder::Input(SetEn, UEdGraphSchema_K2::PN_Self), TEXT("enable target"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GtZero, "ReturnValue"), FBPGraphBuilder::Input(SetEn, "bInIsEnabled"), TEXT("enable value"));
			RCur = SetEn->GetThenPin();

			// refresh tooltip if an item is hovered
			auto* HasHover = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("NotEqual_NameName"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "HoveredRow"), FBPGraphBuilder::Input(HasHover, "A"), TEXT("hover check A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(HasHover, "B"), TEXT("None"));
			auto* BrHover = BHud.Branch(G, RCur, FBPGraphBuilder::Output(HasHover, "ReturnValue"));
			auto* Show = BHud.CallSelf(G, "ShowTooltip", BrHover->GetThenPin());
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "HoveredRow"), FBPGraphBuilder::Input(Show, "RowName"), TEXT("hover tooltip row"));
			FBPGraphBuilder::LinkChecked(Show->GetThenPin(), FHudRefresh.ExecOut(), TEXT("Refresh hover end"));
			FBPGraphBuilder::LinkChecked(BrHover->GetElsePin(), FHudRefresh.ExecOut(), TEXT("Refresh end"));
		}

		// ---- ShowTooltip -----------------------------------------------------------
		{
			UEdGraph* G = FHudShowTip.Graph;
			UEdGraphPin* Cur = StartBody(FHudShowTip);
			auto* GetData = CallComp(G, "GetItemData", Cur, TEXT("Tip GetItemData"));
			FBPGraphBuilder::LinkChecked(FHudShowTip.ParamIn("RowName"), FBPGraphBuilder::Input(GetData, "RowName"), TEXT("Tip data row"));
			Cur = GetData->GetThenPin();
			auto* BrFound = BHud.Branch(G, Cur, FBPGraphBuilder::Output(GetData, "Found"));
			FBPGraphBuilder::LinkChecked(BrFound->GetElsePin(), FHudShowTip.ExecOut(), TEXT("Tip not found"));

			UEdGraphPin* Cur2 = BrFound->GetThenPin();
			auto* Brk = BHud.Break(G, ItemStruct, FBPGraphBuilder::Output(GetData, "ItemData"));
			UEdGraphPin* ItemName = nullptr; UEdGraphPin* Desc = nullptr; UEdGraphPin* Icon = nullptr; UEdGraphPin* SlotPin = nullptr;
			for (UEdGraphPin* P : Brk->Pins)
			{
				if (!P || P->Direction != EGPD_Output) continue;
				const FString N = P->PinName.ToString();
				if (N.StartsWith(TEXT("ItemName_"))) ItemName = P;
				else if (N.StartsWith(TEXT("Description_"))) Desc = P;
				else if (N.StartsWith(TEXT("Icon_"))) Icon = P;
				else if (N.StartsWith(TEXT("SlotType_"))) SlotPin = P;
			}

			auto* GetLabel = CallComp(G, "GetSlotLabel", Cur2, TEXT("Tip GetLabel"));
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetLabel, "Slot"), TEXT("Tip label slot"));
			Cur2 = GetLabel->GetThenPin();

			auto* GetEq = CallComp(G, "GetEquippedItem", Cur2, TEXT("Tip GetEquipped"));
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetEq, "Slot"), TEXT("Tip eq slot"));
			Cur2 = GetEq->GetThenPin();
			auto* EqName = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("EqualEqual_NameName"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetEq, "ItemRow"), FBPGraphBuilder::Input(EqName, "A"), TEXT("Tip eq A"));
			FBPGraphBuilder::LinkChecked(FHudShowTip.ParamIn("RowName"), FBPGraphBuilder::Input(EqName, "B"), TEXT("Tip eq B"));

			auto* GetPend = CallComp(G, "GetPendingItem", Cur2, TEXT("Tip GetPending"));
			FBPGraphBuilder::LinkChecked(SlotPin, FBPGraphBuilder::Input(GetPend, "Slot"), TEXT("Tip pend slot"));
			Cur2 = GetPend->GetThenPin();
			auto* EqPend = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("EqualEqual_NameName"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetPend, "ItemRow"), FBPGraphBuilder::Input(EqPend, "A"), TEXT("Tip pend A"));
			FBPGraphBuilder::LinkChecked(FHudShowTip.ParamIn("RowName"), FBPGraphBuilder::Input(EqPend, "B"), TEXT("Tip pend B"));

			auto* LoadIcon = BHud.CallNative(G, UKismetSystemLibrary::StaticClass(), FName("LoadAsset_Blocking"));
			FBPGraphBuilder::LinkChecked(Cur2, LoadIcon->GetExecPin(), TEXT("Tip icon load exec"));
			FBPGraphBuilder::LinkChecked(Icon, FBPGraphBuilder::Input(LoadIcon, "Asset"), TEXT("Tip icon load asset"));
			auto* TipTexCast = BHud.MakeCast(G, UTexture2D::StaticClass(), FBPGraphBuilder::Output(LoadIcon, "ReturnValue"), nullptr, true);
			Cur2 = LoadIcon->GetThenPin();

			auto* Setup = BHud.CallExternal(G, TipClass, FName("SetupTooltip"));
			FBPGraphBuilder::LinkChecked(Cur2, Setup->GetExecPin(), TEXT("Tip setup exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ItemTooltip"), FBPGraphBuilder::Input(Setup, UEdGraphSchema_K2::PN_Self), TEXT("Tip setup target"));
			FBPGraphBuilder::LinkChecked(ItemName, FBPGraphBuilder::Input(Setup, "InName"), TEXT("Tip setup name"));
			FBPGraphBuilder::LinkChecked(Desc, FBPGraphBuilder::Input(Setup, "InDescription"), TEXT("Tip setup desc"));
			FBPGraphBuilder::LinkChecked(TipTexCast->GetCastResultPin(), FBPGraphBuilder::Input(Setup, "InIcon"), TEXT("Tip setup icon"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(GetLabel, "Label"), FBPGraphBuilder::Input(Setup, "InSlotLabel"), TEXT("Tip setup slot"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(EqName, "ReturnValue"), FBPGraphBuilder::Input(Setup, "bInEquipped"), TEXT("Tip setup equipped"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(EqPend, "ReturnValue"), FBPGraphBuilder::Input(Setup, "bInLoading"), TEXT("Tip setup loading"));
			Cur2 = Setup->GetThenPin();

			Cur2 = SetVisStep(BHud, G, "ItemTooltip", TEXT("HitTestInvisible"), Cur2);

			// Mouse position + viewport size
			auto* SelfNode = BHud.AddSelf(G);
			UEdGraphPin* SelfPin = FBPGraphBuilder::Output(SelfNode, UEdGraphSchema_K2::PN_Self);
			auto* Mouse = BHud.CallNative(G, UWidgetLayoutLibrary::StaticClass(), FName("GetMousePositionOnViewport"));
			FBPGraphBuilder::LinkChecked(Cur2, Mouse->GetExecPin(), TEXT("Tip mouse exec"));
			FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(Mouse, "WorldContextObject"), TEXT("Tip mouse world"));
			Cur2 = Mouse->GetThenPin();
			auto* MouseBreak = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("BreakVector2D"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Mouse, "ReturnValue"), FBPGraphBuilder::Input(MouseBreak, "InVec"), TEXT("Tip mouse break"));
			auto* VP = BHud.CallNative(G, UWidgetLayoutLibrary::StaticClass(), FName("GetViewportSize"));
			FBPGraphBuilder::LinkChecked(SelfPin, FBPGraphBuilder::Input(VP, "WorldContextObject"), TEXT("Tip vp world"));
			auto* VPBreak = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("BreakVector2D"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(VP, "ReturnValue"), FBPGraphBuilder::Input(VPBreak, "InVec"), TEXT("Tip vp break"));

			UEdGraphPin* MouseX = FBPGraphBuilder::Output(MouseBreak, "X");
			UEdGraphPin* MouseY = FBPGraphBuilder::Output(MouseBreak, "Y");
			UEdGraphPin* VpH = FBPGraphBuilder::Output(VPBreak, "Y");

			auto* PosX = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Add_DoubleDouble"));
			FBPGraphBuilder::LinkChecked(MouseX, FBPGraphBuilder::Input(PosX, "A"), TEXT("Tip x A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(PosX, "B"), TEXT("22.0"));

			auto* Threshold = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Subtract_DoubleDouble"));
			FBPGraphBuilder::LinkChecked(VpH, FBPGraphBuilder::Input(Threshold, "A"), TEXT("Tip thresh A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(Threshold, "B"), TEXT("252.0"));
			auto* TooLow = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Greater_DoubleDouble"));
			FBPGraphBuilder::LinkChecked(MouseY, FBPGraphBuilder::Input(TooLow, "A"), TEXT("Tip low A"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(Threshold, "ReturnValue"), FBPGraphBuilder::Input(TooLow, "B"), TEXT("Tip low B"));
			auto* BrLow = BHud.Branch(G, Cur2, FBPGraphBuilder::Output(TooLow, "ReturnValue"));

			// Too low: Y = mouseY - 242
			auto* PosYUp = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Subtract_DoubleDouble"));
			FBPGraphBuilder::LinkChecked(MouseY, FBPGraphBuilder::Input(PosYUp, "A"), TEXT("Tip yup A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(PosYUp, "B"), TEXT("244.0"));
			auto* MakeUp = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("MakeVector2D"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(PosX, "ReturnValue"), FBPGraphBuilder::Input(MakeUp, "X"), TEXT("Tip makeup X"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(PosYUp, "ReturnValue"), FBPGraphBuilder::Input(MakeUp, "Y"), TEXT("Tip makeup Y"));
			auto* SetPosUp = BHud.CallNative(G, UUserWidget::StaticClass(), FName("SetPositionInViewport"));
			FBPGraphBuilder::LinkChecked(BrLow->GetThenPin(), SetPosUp->GetExecPin(), TEXT("Tip setup pos up exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ItemTooltip"), FBPGraphBuilder::Input(SetPosUp, UEdGraphSchema_K2::PN_Self), TEXT("Tip pos up target"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(MakeUp, "ReturnValue"), FBPGraphBuilder::Input(SetPosUp, "Position"), TEXT("Tip pos up value"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetPosUp, "bRemoveDPIScale"), TEXT("false"));
			FBPGraphBuilder::LinkChecked(SetPosUp->GetThenPin(), FHudShowTip.ExecOut(), TEXT("Tip up end"));

			// Normal: Y = mouseY + 22
			auto* PosYDown = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("Add_DoubleDouble"));
			FBPGraphBuilder::LinkChecked(MouseY, FBPGraphBuilder::Input(PosYDown, "A"), TEXT("Tip ydown A"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(PosYDown, "B"), TEXT("22.0"));
			auto* MakeDown = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("MakeVector2D"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(PosX, "ReturnValue"), FBPGraphBuilder::Input(MakeDown, "X"), TEXT("Tip makeup2 X"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(PosYDown, "ReturnValue"), FBPGraphBuilder::Input(MakeDown, "Y"), TEXT("Tip makeup2 Y"));
			auto* SetPosDown = BHud.CallNative(G, UUserWidget::StaticClass(), FName("SetPositionInViewport"));
			FBPGraphBuilder::LinkChecked(BrLow->GetElsePin(), SetPosDown->GetExecPin(), TEXT("Tip setup pos down exec"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "ItemTooltip"), FBPGraphBuilder::Input(SetPosDown, UEdGraphSchema_K2::PN_Self), TEXT("Tip pos down target"));
			FBPGraphBuilder::LinkChecked(FBPGraphBuilder::Output(MakeDown, "ReturnValue"), FBPGraphBuilder::Input(SetPosDown, "Position"), TEXT("Tip pos down value"));
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetPosDown, "bRemoveDPIScale"), TEXT("false"));
			FBPGraphBuilder::LinkChecked(SetPosDown->GetThenPin(), FHudShowTip.ExecOut(), TEXT("Tip down end"));
		}

		// ---- HandleCardClicked ------------------------------------------------------
		{
			UEdGraph* G = FHudClicked.Graph;
			UEdGraphPin* Cur = StartBody(FHudClicked);
			Cur = BHud.SetSelfVar(G, "HoveredRow", FHudClicked.ParamIn("RowName"), Cur)->GetThenPin();
			auto* Equip = CallComp(G, "EquipItem", Cur, TEXT("Click EquipItem"));
			FBPGraphBuilder::LinkChecked(FHudClicked.ParamIn("RowName"), FBPGraphBuilder::Input(Equip, "RowName"), TEXT("Click equip row"));
			Cur = Equip->GetThenPin();
			Cur = BHud.CallSelf(G, "RefreshHUD", Cur)->GetThenPin();
			FBPGraphBuilder::LinkChecked(Cur, FHudClicked.ExecOut(), TEXT("Clicked end"));
		}

		// ---- HandleCardHovered ------------------------------------------------------
		{
			UEdGraph* G = FHudHovered.Graph;
			UEdGraphPin* Cur = StartBody(FHudHovered);
			Cur = BHud.SetSelfVar(G, "HoveredRow", FHudHovered.ParamIn("RowName"), Cur)->GetThenPin();
			auto* Show = BHud.CallSelf(G, "ShowTooltip", Cur);
			FBPGraphBuilder::LinkChecked(FHudHovered.ParamIn("RowName"), FBPGraphBuilder::Input(Show, "RowName"), TEXT("Hovered tooltip row"));
			Cur = Show->GetThenPin();
			FBPGraphBuilder::LinkChecked(Cur, FHudHovered.ExecOut(), TEXT("Hovered end"));
		}

		// ---- HandleCardUnhovered ----------------------------------------------------
		{
			UEdGraph* G = FHudUnhovered.Graph;
			UEdGraphPin* Cur = StartBody(FHudUnhovered);
			auto* Same = BHud.CallNative(G, UKismetMathLibrary::StaticClass(), FName("EqualEqual_NameName"));
			FBPGraphBuilder::LinkChecked(SelfVar(BHud, G, "HoveredRow"), FBPGraphBuilder::Input(Same, "A"), TEXT("Unhover eq A"));
			FBPGraphBuilder::LinkChecked(FHudUnhovered.ParamIn("RowName"), FBPGraphBuilder::Input(Same, "B"), TEXT("Unhover eq B"));
			auto* Br = BHud.Branch(G, Cur, FBPGraphBuilder::Output(Same, "ReturnValue"));
			UEdGraphPin* TCur = Br->GetThenPin();
			auto* SetH = BHud.SetSelfVar(G, "HoveredRow", nullptr, TCur);
			FBPGraphBuilder::SetDef(FBPGraphBuilder::Input(SetH, "HoveredRow"), TEXT("None"));
			TCur = SetH->GetThenPin();
			TCur = SetVisStep(BHud, G, "ItemTooltip", TEXT("Collapsed"), TCur);
			FBPGraphBuilder::LinkChecked(TCur, FHudUnhovered.ExecOut(), TEXT("Unhover end"));
			FBPGraphBuilder::LinkChecked(Br->GetElsePin(), FHudUnhovered.ExecOut(), TEXT("Unhover else end"));
		}
	}
	CompileBP(WHud, false);

	SaveAsset(WCard);
	SaveAsset(WRow);
	SaveAsset(WTip);
	SaveAsset(WHud);
	return WHud;
}

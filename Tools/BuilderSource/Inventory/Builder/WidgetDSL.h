#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/UniformGridPanel.h"
#include "Components/Button.h"
#include "Components/Spacer.h"
#include "Components/ProgressBar.h"
#include "Blueprint/WidgetTree.h"
#include "WidgetBlueprint.h"

namespace InvUI
{
	FLinearColor Col(uint32 HexRGB, float A = 1.0f);
	UTexture2D* Tex(FName Name);
	bool EnsureFontAssets();
	UObject* FontObj(FName FaceName);
	FSlateFontInfo Font(FName FaceName, float Size);

	FSlateBrush BoxBrush(FName TexName, float MarginPx, float TexSize, FLinearColor Tint = FLinearColor::White);
	FSlateBrush PillBrush(const FLinearColor& Tint, float MarginPx = 10.0f, float TexSize = 32.0f);
	FSlateBrush ImageBrush(FName TexName);
	FSlateBrush EmptyBrush();
	FSlateBrush EmptyImageBrush();
	FButtonStyle TransparentButtonStyle();
	FButtonStyle TexturedButtonStyle();

	template <typename T>
	T* Make(UWidgetBlueprint* WBP, FName Name, bool bVariable = true)
	{
		T* W = WBP->WidgetTree->ConstructWidget<T>(T::StaticClass(), Name);
		if (W && bVariable)
		{
			W->bIsVariable = true;
			WBP->OnVariableAdded(Name);
		}
		return W;
	}

	UTextBlock* MakeText(UWidgetBlueprint* WBP, FName Name, const FString& Text, FName FaceName, float Size, const FLinearColor& Color,
		ETextJustify::Type Justify = ETextJustify::Left, bool bWrap = false, bool bVariable = true);
	UImage* MakeBg(UWidgetBlueprint* WBP, FName Name, const FSlateBrush& Brush, bool bVariable = true);
	USizeBox* MakeSized(UWidgetBlueprint* WBP, FName Name, float Width, float Height, bool bVariable = false);
	USizeBox* MakeDivider(UWidgetBlueprint* WBP, FName Name, const FLinearColor& Color, bool bVariable = false);

	UCanvasPanelSlot* AddCanvas(UCanvasPanel* Root, UWidget* Child, const FAnchors& Anchors, const FMargin& Offsets, bool bAutoSize = false, const FVector2D& Alignment = FVector2D::ZeroVector);
	UOverlaySlot* AddOverlay(UOverlay* Parent, UWidget* Child, const FMargin& Padding = FMargin(0), EHorizontalAlignment H = HAlign_Fill, EVerticalAlignment V = VAlign_Fill);
	UVerticalBoxSlot* AddVBox(UVerticalBox* Parent, UWidget* Child, const FMargin& Padding = FMargin(0), EHorizontalAlignment H = HAlign_Fill, EVerticalAlignment V = VAlign_Fill, bool bFill = false, float FillValue = 1.0f);
	UHorizontalBoxSlot* AddHBox(UHorizontalBox* Parent, UWidget* Child, const FMargin& Padding = FMargin(0), EHorizontalAlignment H = HAlign_Fill, EVerticalAlignment V = VAlign_Fill, bool bFill = false, float FillValue = 1.0f);

	constexpr uint32 HexBone = 0xEEE7D7;
	constexpr uint32 HexSecondary = 0xBCBDAD;
	constexpr uint32 HexMuted = 0x8C9280;
	constexpr uint32 HexFaint = 0x626A5B;
	constexpr uint32 HexAccent = 0xDD9059;
	constexpr uint32 HexAccentDeep = 0xB85A34;
	constexpr uint32 HexAccentInk = 0x9E4A2A;
	constexpr uint32 HexInk = 0x252A21;
	constexpr uint32 HexInkSecondary = 0x5F6555;
	constexpr uint32 HexInkMuted = 0x898675;
	constexpr uint32 HexPaper = 0xE8E1D0;
}

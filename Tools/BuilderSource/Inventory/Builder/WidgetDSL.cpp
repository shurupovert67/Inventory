#include "WidgetDSL.h"
#include "WidgetBlueprint.h"
#include "BuilderCommon.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/Border.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvUI, Log, All);

namespace InvUI
{
	FLinearColor Col(uint32 HexRGB, float A)
	{
		FColor C((HexRGB >> 16) & 0xFF, (HexRGB >> 8) & 0xFF, HexRGB & 0xFF, 255);
		FLinearColor L = FLinearColor::FromSRGBColor(C);
		L.A = A;
		return L;
	}

	UTexture2D* Tex(FName Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Customization/UI/Textures/%s.%s"), *Name.ToString(), *Name.ToString());
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, *Path);
		if (!T) UE_LOG(LogInvUI, Error, TEXT("Missing UI texture %s"), *Path);
		return T;
	}

	bool EnsureFontAssets()
	{
		const TArray<FName> Faces = { FName("F_Oswald_SemiBold"), FName("F_Oswald_Medium"), FName("F_PTSans_Regular"), FName("F_PTSans_Bold") };
		bool bAllOk = true;
		for (FName FaceName : Faces)
		{
			const FString FontAssetName = FString::Printf(TEXT("Font_%s"), *FaceName.ToString().RightChop(2));
			const FString FontPkgPath = FString::Printf(TEXT("/Game/Customization/UI/Fonts/%s"), *FontAssetName);
			if (LoadObject<UFont>(nullptr, *FString::Printf(TEXT("%s.%s"), *FontPkgPath, *FontAssetName))) continue;

			const FString FacePath = FString::Printf(TEXT("/Game/Customization/UI/Fonts/%s.%s"), *FaceName.ToString(), *FaceName.ToString());
			UFontFace* Face = LoadObject<UFontFace>(nullptr, *FacePath);
			if (!Face)
			{
				UE_LOG(LogInvUI, Error, TEXT("Missing font face asset %s"), *FacePath);
				bAllOk = false;
				continue;
			}
			UPackage* Package = CreatePackage(*FontPkgPath);
			UFont* FontAsset = NewObject<UFont>(Package, FName(*FontAssetName), RF_Public | RF_Standalone);
			FontAsset->FontCacheType = EFontCacheType::Runtime;
			FCompositeFont Composite;
			FTypefaceEntry Entry(FName("Regular"));
			Entry.Font = FFontData(Face);
			Composite.DefaultTypeface.Fonts.Add(Entry);
			FontAsset->GetMutableInternalCompositeFont() = Composite;
			FAssetRegistryModule::AssetCreated(FontAsset);
			Package->MarkPackageDirty();
			InvBuilder::SaveAsset(FontAsset);
			UE_LOG(LogInvUI, Display, TEXT("Created composite font %s from %s"), *FontPkgPath, *Face->GetName());
		}
		return bAllOk;
	}

	UObject* FontObj(FName FaceName)
	{
		const FString FontAssetName = FString::Printf(TEXT("Font_%s"), *FaceName.ToString().RightChop(2));
		const FString Path = FString::Printf(TEXT("/Game/Customization/UI/Fonts/%s.%s"), *FontAssetName, *FontAssetName);
		UObject* F = LoadObject<UObject>(nullptr, *Path);
		if (!F) UE_LOG(LogInvUI, Error, TEXT("Missing composite font %s"), *Path);
		return F;
	}

	FSlateFontInfo Font(FName FaceName, float Size)
	{
		UObject* Face = FontObj(FaceName);
		FSlateFontInfo Info(Face, Size, FName("Regular"));
		return Info;
	}

	FSlateBrush BoxBrush(FName TexName, float MarginPx, float TexSize, FLinearColor Tint)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::Box;
		B.SetResourceObject(Tex(TexName));
		B.Margin = FMargin(MarginPx / TexSize);
		B.TintColor = FSlateColor(Tint);
		B.ImageSize = FVector2D(TexSize, TexSize);
		return B;
	}

	FSlateBrush PillBrush(const FLinearColor& Tint, float MarginPx, float TexSize)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::Box;
		B.SetResourceObject(Tex("T_UI_Pill"));
		B.Margin = FMargin(MarginPx / TexSize);
		B.TintColor = FSlateColor(Tint);
		B.ImageSize = FVector2D(TexSize, TexSize);
		return B;
	}

	FSlateBrush ImageBrush(FName TexName)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::Image;
		B.SetResourceObject(Tex(TexName));
		B.ImageSize = FVector2D(64, 64);
		return B;
	}

	FSlateBrush EmptyBrush()
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::NoDrawType;
		B.TintColor = FSlateColor(FLinearColor::Transparent);
		return B;
	}

	FSlateBrush EmptyImageBrush()
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::Image;
		B.ImageSize = FVector2D(64, 64);
		return B;
	}

	FButtonStyle TransparentButtonStyle()
	{
		FButtonStyle S;
		S.SetNormal(EmptyBrush());
		S.SetHovered(EmptyBrush());
		S.SetPressed(EmptyBrush());
		S.SetDisabled(EmptyBrush());
		S.SetNormalPadding(FMargin(0));
		S.SetPressedPadding(FMargin(0));
		return S;
	}

	FButtonStyle TexturedButtonStyle()
	{
		FButtonStyle S;
		S.SetNormal(BoxBrush("T_UI_Button", 20, 64));
		S.SetHovered(BoxBrush("T_UI_ButtonHover", 20, 64));
		S.SetPressed(BoxBrush("T_UI_ButtonPressed", 20, 64));
		S.SetDisabled(BoxBrush("T_UI_ButtonDisabled", 20, 64));
		S.SetNormalPadding(FMargin(14, 10, 14, 10));
		S.SetPressedPadding(FMargin(14, 11, 14, 9));
		return S;
	}

	UTextBlock* MakeText(UWidgetBlueprint* WBP, FName Name, const FString& Text, FName FaceName, float Size, const FLinearColor& Color,
		ETextJustify::Type Justify, bool bWrap, bool bVariable)
	{
		UTextBlock* T = Make<UTextBlock>(WBP, Name, bVariable);
		T->SetText(FText::FromString(Text));
		T->SetFont(Font(FaceName, Size));
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetJustification(Justify);
		T->SetAutoWrapText(bWrap);
		if (bWrap) T->SetLineHeightPercentage(1.12f);
		return T;
	}

	UImage* MakeBg(UWidgetBlueprint* WBP, FName Name, const FSlateBrush& Brush, bool bVariable)
	{
		UImage* I = Make<UImage>(WBP, Name, bVariable);
		I->SetBrush(Brush);
		I->SetVisibility(ESlateVisibility::Visible);
		return I;
	}

	USizeBox* MakeSized(UWidgetBlueprint* WBP, FName Name, float Width, float Height, bool bVariable)
	{
		USizeBox* S = Make<USizeBox>(WBP, Name, bVariable);
		if (Width > 0) S->SetWidthOverride(Width);
		if (Height > 0) S->SetHeightOverride(Height);
		return S;
	}

	USizeBox* MakeDivider(UWidgetBlueprint* WBP, FName Name, const FLinearColor& Color, bool bVariable)
	{
		USizeBox* S = MakeSized(WBP, Name, 0, 1, bVariable);
		UImage* Line = MakeBg(WBP, FName(*(Name.ToString() + TEXT("_Fill"))), PillBrush(Color, 4, 16), false);
		S->SetContent(Line);
		return S;
	}

	UCanvasPanelSlot* AddCanvas(UCanvasPanel* Root, UWidget* Child, const FAnchors& Anchors, const FMargin& Offsets, bool bAutoSize, const FVector2D& Alignment)
	{
		UCanvasPanelSlot* Slot = Root->AddChildToCanvas(Child);
		Slot->SetAnchors(Anchors);
		Slot->SetOffsets(Offsets);
		Slot->SetAlignment(Alignment);
		Slot->SetAutoSize(bAutoSize);
		const FAnchors A = Slot->GetAnchors();
		UE_LOG(LogInvUI, Display, TEXT("CanvasSlot %s anchors=(%.1f,%.1f)-(%.1f,%.1f) offsets=(%.0f,%.0f,%.0f,%.0f) auto=%d"), *Child->GetName(), A.Minimum.X, A.Minimum.Y, A.Maximum.X, A.Maximum.Y, Offsets.Left, Offsets.Top, Offsets.Right, Offsets.Bottom, bAutoSize ? 1 : 0);
		return Slot;
	}

	UOverlaySlot* AddOverlay(UOverlay* Parent, UWidget* Child, const FMargin& Padding, EHorizontalAlignment H, EVerticalAlignment V)
	{
		UOverlaySlot* Slot = Parent->AddChildToOverlay(Child);
		Slot->SetPadding(Padding);
		Slot->SetHorizontalAlignment(H);
		Slot->SetVerticalAlignment(V);
		return Slot;
	}

	UVerticalBoxSlot* AddVBox(UVerticalBox* Parent, UWidget* Child, const FMargin& Padding, EHorizontalAlignment H, EVerticalAlignment V, bool bFill, float FillValue)
	{
		UVerticalBoxSlot* Slot = Parent->AddChildToVerticalBox(Child);
		Slot->SetPadding(Padding);
		Slot->SetHorizontalAlignment(H);
		Slot->SetVerticalAlignment(V);
		if (bFill)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = FillValue;
			Slot->SetSize(Size);
		}
		return Slot;
	}

	UHorizontalBoxSlot* AddHBox(UHorizontalBox* Parent, UWidget* Child, const FMargin& Padding, EHorizontalAlignment H, EVerticalAlignment V, bool bFill, float FillValue)
	{
		UHorizontalBoxSlot* Slot = Parent->AddChildToHorizontalBox(Child);
		Slot->SetPadding(Padding);
		Slot->SetHorizontalAlignment(H);
		Slot->SetVerticalAlignment(V);
		if (bFill)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = FillValue;
			Slot->SetSize(Size);
		}
		return Slot;
	}
}

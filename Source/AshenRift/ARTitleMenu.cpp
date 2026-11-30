#include "ARGameWidget.h"

#include "ARRunGameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"

namespace
{
    const FLinearColor Ivory(.93f, .87f, .77f);
    const FLinearColor Brass(.86f, .65f, .43f);
    const FLinearColor Mist(.63f, .76f, .82f);

    void StyleTitleButton(UARActionButton& Button, bool bPrimary, float Height)
    {
        const FLinearColor Normal = bPrimary ? FLinearColor(.34f, .17f, .080f, .97f) :
            FLinearColor(.025f, .045f, .058f, .83f);
        const FLinearColor Hovered = bPrimary ? FLinearColor(.52f, .27f, .11f, 1.f) :
            FLinearColor(.08f, .14f, .16f, .99f);
        FButtonStyle Style;
        Style.SetNormal(FSlateColorBrush(Normal));
        Style.SetHovered(FSlateColorBrush(Hovered));
        Style.SetPressed(FSlateColorBrush(FLinearColor(.21f, .12f, .067f)));
        Style.SetNormalPadding(FMargin(0.f));
        Style.SetPressedPadding(FMargin(0.f));
        Button.SetStyle(Style);
        Button.SetBackgroundColor(FLinearColor::White);
        CastChecked<USizeBox>(Button.GetParent())->SetHeightOverride(Height);
        auto* Label = CastChecked<UTextBlock>(Button.GetChildAt(0));
        Label->SetJustification(ETextJustify::Left);
        Label->SetColorAndOpacity(FSlateColor(Ivory));
        Label->SetFont(FCoreStyle::GetDefaultFontStyle(bPrimary ? "Bold" : "Regular", bPrimary ? 22 : 18));
        CastChecked<UButtonSlot>(Label->Slot)->SetPadding(FMargin(17.f, 0.f));
    }
}

void UARGameWidget::BuildTitleBackdrop(UOverlay* Root)
{
    TitleBackdrop = WidgetTree->ConstructWidget<UBorder>();
    TitleBackdrop->SetPadding(FMargin(0.f));
    TitleBackdrop->SetBrushColor(FLinearColor(.013f, .025f, .033f));
    TitleBackdrop->SetClipping(EWidgetClipping::ClipToBoundsAlways);
    TitleBackdrop->SetVisibility(ESlateVisibility::Collapsed);
    auto* BackdropSlot = Root->AddChildToOverlay(TitleBackdrop);
    BackdropSlot->SetHorizontalAlignment(HAlign_Fill);
    BackdropSlot->SetVerticalAlignment(VAlign_Fill);
    auto* Cover = WidgetTree->ConstructWidget<UScaleBox>();
    Cover->SetStretch(EStretch::ScaleToFill);
    TitleBackdrop->SetContent(Cover);
    TitleArt = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TitleEnvironment"));
    Cover->AddChild(TitleArt);
}

void UARGameWidget::SetTitleBackdropVisible(bool bVisible)
{
    if (bVisible && !bTitleArtLoaded)
    {
        auto* Art = LoadObject<UTexture2D>(nullptr, TEXT("/Game/AshenRift/UI/T_AR_TitleEnvironment.T_AR_TitleEnvironment"));
        if (Art) TitleArt->SetBrushFromTexture(Art, true);
        bTitleArtLoaded = true;
    }
    TitleBackdrop->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UARGameWidget::BuildTitleMenu()
{
    auto* Layout = WidgetTree->ConstructWidget<UCanvasPanel>();
    ModalBody->AddChildToVerticalBox(Layout)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    const auto PlaceColumn = [this, Layout](FVector2D At, FVector2D Size)
    {
        auto* Frame = Panel(Layout, At, Size, FLinearColor::Transparent);
        Frame->SetPadding(FMargin(0.f));
        auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Column);
        return Column;
    };

    if (const auto* State = Run())
        if (State->UsesSaveSlotPicker())
        {
            const int32 Index = State->ActiveSaveSlot();
            const FString SaveLabel = State->SaveSlotInfo(Index).bReadable ?
                FString::Printf(TEXT("存档 %02d  /  管理 [S]"), Index) : FString(TEXT("管理存档 [S]"));
            auto* Save = PlaceColumn(FVector2D(82, 45), FVector2D(245, 58));
            StyleTitleButton(*Button(Save, SaveLabel, TEXT("ManageSaves")), false, 38.f);
        }

    FString Version;
    if (GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni))
    {
        auto* VersionColumn = PlaceColumn(FVector2D(1075, 48), FVector2D(153, 36));
        auto* Label = Text(VersionColumn, TEXT("v") + Version, 14, Ivory);
        Label->SetJustification(ETextJustify::Right);
        Label->SetShadowOffset(FVector2D(1.f, 1.f));
        Label->SetShadowColorAndOpacity(FLinearColor(.005f, .009f, .014f, .9f));
    }

    auto* Wordmark = PlaceColumn(FVector2D(82, 163), FVector2D(520, 155));
    auto* English = Text(Wordmark, TEXT("ASHEN RIFT"), 63, Ivory);
    auto EnglishFont = FCoreStyle::GetDefaultFontStyle("Bold", 63);
    EnglishFont.LetterSpacing = 36;
    English->SetFont(EnglishFont);
    auto* Chinese = Text(Wordmark, TEXT("失落边境"), 34, Brass);
    auto ChineseFont = FCoreStyle::GetDefaultFontStyle("Regular", 34);
    ChineseFont.LetterSpacing = 142;
    Chinese->SetFont(ChineseFont);
    Panel(Layout, FVector2D(83, 326), FVector2D(70, 2), Brass);

    auto* Nav = PlaceColumn(FVector2D(82, 345), FVector2D(334, 300));
    StyleTitleButton(*Button(Nav, TEXT("单人游戏  [Enter]"), TEXT("Start")), true, 54.f);
    StyleTitleButton(*Button(Nav, TEXT("设置  [O]"), TEXT("TitleSettings")), false, 45.f);
    StyleTitleButton(*Button(Nav, TEXT("出征指南  [G]"), TEXT("TitleGuide")), false, 45.f);
    StyleTitleButton(*Button(Nav, TEXT("退出游戏"), TEXT("Quit")), false, 45.f);
    Text(Nav, FString(), 14, Brass, TEXT("ModalNotice"));
}

void UARGameWidget::BuildTitleSettings()
{
    Text(ModalBody, TEXT("设置"), 32, Ivory);
    Gap(ModalBody, 16);
    BuildAudioControls();
    Gap(ModalBody, 12);
    Button(ModalBody, TEXT("返回主界面 [Esc]"), TEXT("TitleBack"));
}

void UARGameWidget::BuildTitleGuide()
{
    Text(ModalBody, TEXT("出征指南"), 32, Ivory);
    Gap(ModalBody, 15);
    Text(ModalBody, TEXT("营地准备"), 21, Brass);
    Text(ModalBody, TEXT("在营地按 B 选择职业、补给和难度。\n点击价格购买补给，按 + 选择携带。"), 16, Mist);
    Gap(ModalBody, 10);
    Text(ModalBody, TEXT("地牢战斗"), 21, Brass);
    Text(ModalBody, TEXT("WASD 移动，左键普攻，F 释放技能，Shift 闪避。\nQ 使用药水，Tab 打开背包。"), 16, Mist);
    Gap(ModalBody, 10);
    Text(ModalBody, TEXT("撤离与结算"), 21, Brass);
    Text(ModalBody, TEXT("在随机遗迹按 M 查看路线。到撤离阵按 E 并留在阵内。\n成功撤离后战利品入库，阵亡会失去携带物品。"), 16, Mist);
    Gap(ModalBody, 17);
    Button(ModalBody, TEXT("返回主界面 [Esc]"), TEXT("TitleBack"));
}

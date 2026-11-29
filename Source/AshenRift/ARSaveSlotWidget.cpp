#include "ARGameWidget.h"

#include "ARRunGameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Internationalization/Internationalization.h"

namespace
{
    const FLinearColor Brass(.91f, .68f, .37f);
    const FLinearColor Pale(.78f, .86f, .89f);
    const FLinearColor Slate(.48f, .62f, .68f);
    const FLinearColor Rust(.35f, .11f, .08f);

    FString PlayDuration(int64 Seconds)
    {
        return FString::Printf(TEXT("%02lld:%02lld:%02lld"), static_cast<long long>(Seconds / 3600),
            static_cast<long long>((Seconds / 60) % 60), static_cast<long long>(Seconds % 60));
    }
}

void UARGameWidget::BuildSaveSlots()
{
    const auto* State = Run();
    if (!State) return;
    const auto Chinese = FInternationalization::Get().GetCulture(TEXT("zh-Hans"));
    Text(ModalBody, TEXT("选择存档"), 36, Brass);
    Text(ModalBody, SaveSlotNotice.IsEmpty() ? TEXT("每个存档独立保存战利品、天赋和已解锁的难度。") : SaveSlotNotice,
        16, SaveSlotNotice.IsEmpty() ? Slate : Brass);
    Gap(ModalBody, 18);

    auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    ModalBody->AddChild(Row);
    for (int32 Index = 1; Index <= UARRunGameInstance::SaveSlotCount; ++Index)
    {
        const FARSaveSlotInfo Info = State->SaveSlotInfo(Index);
        const bool bActive = Info.bReadable && Index == State->ActiveSaveSlot();
        auto* Frame = WidgetTree->ConstructWidget<UBorder>();
        Frame->SetBrushColor(bActive ? FLinearColor(.35f, .21f, .10f) : FLinearColor(.07f, .12f, .16f));
        Frame->SetPadding(FMargin(2, 3, 2, 2));
        auto* Column = Row->AddChildToHorizontalBox(Frame);
        Column->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Column->SetPadding(FMargin(0, 0, Index < UARRunGameInstance::SaveSlotCount ? 14 : 0, 0));
        auto* Panel = WidgetTree->ConstructWidget<UBorder>();
        Panel->SetBrushColor(FLinearColor(.022f, .039f, .053f));
        Panel->SetPadding(FMargin(16, 12));
        Frame->SetContent(Panel);

        auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
        Panel->SetContent(Content);
        Text(Content, FString::Printf(TEXT("%02d   存档%s"), Index, bActive ? TEXT("  ·  当前") : TEXT("")), 22, Brass);
        Gap(Content, 9);

        auto* Details = WidgetTree->ConstructWidget<USizeBox>();
        Details->SetHeightOverride(174);
        Content->AddChild(Details);
        auto* DetailsFrame = WidgetTree->ConstructWidget<UBorder>();
        DetailsFrame->SetBrushColor(FLinearColor(.035f, .063f, .081f));
        DetailsFrame->SetPadding(FMargin(12, 8));
        Details->AddChild(DetailsFrame);
        auto* Lines = WidgetTree->ConstructWidget<UVerticalBox>();
        DetailsFrame->SetVerticalAlignment(VAlign_Center);
        DetailsFrame->SetContent(Lines);
        if (Info.bReadable)
        {
            Text(Lines, TEXT("游玩时长"), 13, Slate);
            Text(Lines, Info.bHasPlayTime ? PlayDuration(Info.PlaySeconds) : TEXT("旧档时长未记录"), 22, Pale);
            Text(Lines, TEXT("最近保存"), 13, Slate);
            Text(Lines, Info.LastSavedUtc == FDateTime::MinValue() ? TEXT("未知") :
                FText::AsDateTime(Info.LastSavedUtc, EDateTimeStyle::Short, EDateTimeStyle::Short, TEXT(""), Chinese).ToString(),
                16, Pale);
            Text(Lines, FString::Printf(TEXT("%d 档  /  金币 %d  /  符文 %d"), Info.HighestTier,
                Info.BankGold, Info.BankRunes), 14, Info.bRecoveredBackup ? Brass : Slate);
            if (Info.bRecoveredBackup) Text(Lines, TEXT("可从备份读取"), 13, Brass);
        }
        else
        {
            auto* Status = Text(Lines, Info.bExists ? TEXT("此存档无法读取") : TEXT("空存档"), 22, Pale);
            Status->SetJustification(ETextJustify::Center);
        }

        Gap(Content, 5);
        auto* Open = Button(Content, Info.bExists ? TEXT("继续游玩") : TEXT("新建游戏"), TEXT("OpenSaveSlot"), Index);
        Open->SetIsEnabled(!Info.bExists || Info.bReadable);
        if (bActive) Open->SetBackgroundColor(FLinearColor(.34f, .20f, .095f));
        if (Info.bExists)
            Button(Content, TEXT("删除存档"), TEXT("AskDeleteSave"), Index)->SetBackgroundColor(Rust);
        else Gap(Content, 50);
    }

    Gap(ModalBody, 12);
    auto* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
    ModalBody->AddChild(Footer);
    Button(Footer, TEXT("返回主菜单 [Esc]"), TEXT("SaveBack"));
    Text(Footer, TEXT("按 1 / 2 / 3 直接进入对应存档"), 14, Slate)->SetJustification(ETextJustify::Right);
}

void UARGameWidget::BuildDeleteSave()
{
    Text(ModalBody, FString::Printf(TEXT("删除 %d 号存档？"), PendingSlotDelete), 30, Brass);
    Gap(ModalBody, 12);
    Text(ModalBody, TEXT("仓库、天赋、难度进度和备份将一并删除。\n此操作无法撤销。"), 17, Pale);
    Gap(ModalBody, 16);
    auto* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
    ModalBody->AddChild(Buttons);
    Button(Buttons, TEXT("取消 [Esc]"), TEXT("SaveBack"));
    Button(Buttons, TEXT("确认删除"), TEXT("ConfirmDeleteSave"))->SetBackgroundColor(Rust);
}

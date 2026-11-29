#include "ARGameWidget.h"

#include "ARProfile.h"
#include "ARPrototype.h"
#include "ARRunGameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"

void UARGameWidget::BuildFirstReturnGuide(UVerticalBox* Left)
{
    auto* Frame = WidgetTree->ConstructWidget<UBorder>();
    Frame->SetBrushColor(FLinearColor(.032f, .057f, .069f));
    Frame->SetPadding(FMargin(12.f, 8.f));
    Left->AddChild(Frame);
    auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
    Frame->SetContent(Body);
    Text(Body, TEXT("首次回城  /  准备下一局"), 21, FLinearColor(.93f, .72f, .42f));
    Text(Body, FString(), 16, FLinearColor::White, TEXT("FirstReturnDeposit"));
    Text(Body, FString(), 14, FLinearColor(.58f, .78f, .83f), TEXT("FirstReturnSupplies"));
    Text(Body, FString(), 14, FLinearColor(.58f, .78f, .83f), TEXT("FirstReturnCarry"));
    Text(Body, FString(), 15, FLinearColor(.93f, .72f, .42f), TEXT("FirstReturnTier"));
    Button(Body, TEXT("完成引导 · 查看职业与天赋"), TEXT("ReviewFirstReturn"));
    Gap(Left, 10);
}

FString UARGameWidget::FirstReturnLabel(FName Key, const UARRunGameInstance& State, const AARPlayerCharacter& Player) const
{
    if (!State.HasFirstReturnGuide()) return FString();
    const auto& Report = State.Profile->FirstReturn;
    if (Key == TEXT("FirstReturnDeposit"))
    {
        FString Line = FString::Printf(TEXT("首次入库  +%d 金币 / +%d 符文"), Report.Gold, Report.Runes);
        TArray<FName> Items;
        Report.Loot.GetKeys(Items);
        Items.Sort(FNameLexicalLess());
        TArray<FString> Entries;
        for (int32 Index = 0; Index < FMath::Min(Items.Num(), 2); ++Index)
            Entries.Add(FString::Printf(TEXT("%s ×%d"), *ItemName(Items[Index]), Report.Loot.FindRef(Items[Index])));
        if (Items.Num() > 2) Entries.Add(FString::Printf(TEXT("另 %d 种"), Items.Num() - 2));
        if (Entries.Num() > 0) Line += TEXT("\n") + FString::Join(Entries, TEXT(" · "));
        return Line;
    }
    if (Key == TEXT("FirstReturnSupplies"))
    {
        const FName Weapon = Player.SelectedClass == EARPlayerClass::Mage ? TEXT("OakStaff") : TEXT("IronSword");
        TArray<FString> Available;
        for (const FName Item : { FName(TEXT("Potion")), Weapon, FName(TEXT("LeatherArmor")) })
            if (State.CampSupplyStatus(Item, &Player) == EARCampSupplyStatus::Available)
                Available.Add(FString::Printf(TEXT("%s %d"), *ItemName(Item), UARRunGameInstance::CampSupplyPrice(Item)));
        return Available.Num() ? TEXT("右侧可购  ") + FString::Join(Available, TEXT(" / ")) + TEXT(" 金币") :
            FString(TEXT("目前无可购补给，可查看右侧库存。"));
    }
    if (Key == TEXT("FirstReturnCarry"))
    {
        int32 Count = 0;
        for (const auto& Item : State.PreparedLoadout) Count += Item.Value;
        return FString::Printf(TEXT("在右侧按 + 准备携带。已准备 %d 件。"), Count);
    }
    if (Key == TEXT("FirstReturnTier"))
    {
        return Report.UnlockedTier > 0 ?
            FString::Printf(TEXT("已解锁 %d 档 · 下次出征选中 %d 档"), Report.UnlockedTier, State.SelectedExpeditionTier()) :
            FString::Printf(TEXT("下次出征选中 %d 档 · 最高可选 %d 档"), State.SelectedExpeditionTier(), State.HighestExpeditionTier());
    }
    return FString();
}

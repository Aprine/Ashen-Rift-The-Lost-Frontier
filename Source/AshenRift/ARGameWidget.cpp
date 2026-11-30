#include "ARGameWidget.h"
#include "ARPrototype.h"
#include "ARBranchWing.h"
#include "ARRuinsAltar.h"
#include "ARRuinsTreatment.h"
#include "ARProgression.h"
#include "AREnemyVariants.h"
#include "ARDungeon.h"
#include "ARHealthComponent.h"
#include "ARInventoryComponent.h"
#include "AREquipmentComponent.h"
#include "ARRunGameInstance.h"
#include "ARProfile.h"
#include "ARCombatFeedback.h"
#include "ARExpeditionSite.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/ScaleBox.h"
#include "Components/Spacer.h"
#include "Components/ScrollBox.h"
#include "Engine/GameViewportClient.h"
#include "Slate/SceneViewport.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"

namespace
{
    const FVector2D HudDesignSize(1280, 720);
    const FSlateRect StatusBounds(22, 20, 396, 225);
    const FSlateRect PromptBounds(22, 570, 742, 658);
    const FSlateRect GuidedPromptBounds(22, 552, 742, 658);
    const FSlateRect FooterBounds(22, 668, 1258, 708);
    const FSlateRect BossBounds(440, 22, 1040, 98);
    const FLinearColor Gold(.86f, .67f, .36f);
    const FLinearColor Muted(.63f, .69f, .75f);
    const FLinearColor Cyan(.36f, .76f, .86f);
    const FLinearColor Ink(.018f, .027f, .041f, .97f);

    const TCHAR* RouteName(EARExpeditionRoute Route)
    {
        switch (Route)
        {
        case EARExpeditionRoute::Supplies: return TEXT("补给路线");
        case EARExpeditionRoute::Elite: return TEXT("精英路线");
        case EARExpeditionRoute::Extract: return TEXT("撤离路线");
        default: return TEXT("路线牌");
        }
    }

    const UNavigationPath* FindRoutePath(AARPlayerCharacter* Player, const FVector& Goal)
    {
        const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
            Player, Player->GetActorLocation(), Goal, Player);
        return Path && Path->IsValid() && !Path->IsPartial() ? Path : nullptr;
    }

    AARExpeditionBranchWing* FindCurrentWing(const AARPlayerCharacter* Player)
    {
        for (TActorIterator<AARExpeditionBranchWing> It(Player->GetWorld()); It; ++It)
            if (It->RoomAt(Player->GetActorLocation()) != INDEX_NONE) return *It;
        return nullptr;
    }

    FString DescribeGuidance(AARPlayerCharacter* Player, const FVector& Goal, const TCHAR* Name)
    {
        const FVector From = Player->GetActorLocation();
        if (FVector::DistSquared2D(From, Goal) < FMath::Square(210.f))
            return FString::Printf(TEXT("%s · 已接近目的地"), Name);
        const auto* Path = FindRoutePath(Player, Goal);
        if (!Path) return FString();
        FVector Step = Goal;
        for (const FVector& Corner : Path->PathPoints)
            if (FVector::DistSquared2D(Corner, From) > FMath::Square(110.f)) { Step = Corner; break; }
        const float Bearing = FMath::FindDeltaAngleDegrees(Player->GetControlRotation().Yaw, (Step - From).Rotation().Yaw);
        const TCHAR* Direction = FMath::Abs(Bearing) <= 44.f ? TEXT("前方") :
            FMath::Abs(Bearing) >= 136.f ? TEXT("后方") : Bearing > 0 ? TEXT("右侧") : TEXT("左侧");
        return FString::Printf(TEXT("%s · %s · 步行约 %d 米"), Name, Direction, FMath::RoundToInt(Path->GetPathLength() / 100.f));
    }
}
void UARActionButton::InvokeAction() { if (IsValid(Screen)) Screen->ExecuteAction(Action, Payload); }
AARPlayerCharacter* UARGameWidget::Player() const { return Cast<AARPlayerCharacter>(GetOwningPlayerPawn()); }
UARRunGameInstance* UARGameWidget::Run() const { return Cast<UARRunGameInstance>(GetGameInstance()); }
bool UARGameWidget::BlocksGameplayInput() const
{
    auto* P = Player(); auto* S = Run();
    return bMainMenu || bPaused || OpenBoard.IsValid() || OpenBranch.IsValid() ||
        (S && (S->Phase == EARRunPhase::Result || S->Phase == EARRunPhase::Settling)) ||
        (P && (P->bCampOpen || P->bInventoryVisible || P->bShopOpen));
}

bool UARGameWidget::OpenRouteBoard(AARExpeditionRouteBoard* Board)
{
    auto* P = Player();
    if (View != EARUIScreen::Game || !IsValid(Board) || !Board->CanOpen(P)) return false;
    OpenBoard = Board;
    RouteDistances.Reset();
    const FName Keys[] = { TEXT("RouteSupplies"), TEXT("RouteElite"), TEXT("RouteExtract") };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Keys); ++Index)
    {
        const FVector Goal = Board->Target(static_cast<EARExpeditionRoute>(Index + 1));
        const auto* Path = FindRoutePath(P, Goal);
        const float Distance = Path ? Path->GetPathLength() : FVector::Dist2D(P->GetActorLocation(), Goal);
        RouteDistances.Add(Keys[Index], FString::Printf(TEXT("%s约 %d 米"), Path ? TEXT("步行") : TEXT("直线"), FMath::RoundToInt(Distance / 100.f)));
    }
    Refresh();
    return true;
}

void UARGameWidget::CloseRouteBoard()
{
    if (!OpenBoard.IsValid() && !OpenBranch.IsValid()) return;
    OpenBoard.Reset();
    OpenBranch.Reset();
    Refresh();
}

bool UARGameWidget::ToggleBranchMap()
{
    if (View == EARUIScreen::BranchMap)
    {
        CloseRouteBoard();
        return true;
    }
    auto* P = Player();
    auto* S = Run();
    if (!P || !S || S->Phase != EARRunPhase::InDungeon || (View != EARUIScreen::Game && View != EARUIScreen::Routes))
        return false;
    auto* Wing = FindCurrentWing(P);
    if (!Wing)
    {
        for (TActorIterator<AARExpeditionRouteBoard> It(GetWorld()); It; ++It)
        {
            auto* Candidate = It->BranchWing;
            if (IsValid(Candidate) && Candidate->IsPrepared() && IsValid(Candidate->Entrance) &&
                (It->CanOpen(P) || Candidate->Entrance->CanUse(P)))
            { Wing = Candidate; break; }
        }
    }
    if (!Wing) return false;
    OpenBoard.Reset();
    OpenBranch = Wing;
    Wing->RecordVisit(P->GetActorLocation());
    Refresh();
    return true;
}

void UARGameWidget::UpdateRouteGuidance(AARPlayerCharacter* P, const UARRunGameInstance* State)
{
    if (State->Phase != EARRunPhase::InDungeon)
    {
        RouteGuidance.Reset();
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    if (Now < NextRouteUpdate) return;
    NextRouteUpdate = Now + .45f;
    RouteGuidance.Reset();
    if (const auto* Wing = FindCurrentWing(P))
    {
        const bool bTrackGuideExit = TrackedBranchRoom == INDEX_NONE && Wing->bStandalone &&
            State->FirstRuinsStep() == EARFirstRuinsStep::Extract;
        const int32 TrackingRoom = bTrackGuideExit ? static_cast<int32>(EARBranchRoom::Exit) : TrackedBranchRoom;
        if (TrackingRoom != INDEX_NONE)
            RouteGuidance = DescribeGuidance(P, Wing->Goal(TrackingRoom),
                bTrackGuideExit ? TEXT("蓝色撤离点") : Wing->Name(TrackingRoom));
        if (RouteGuidance.IsEmpty())
            RouteGuidance = Wing->bStandalone ? TEXT("随机遗迹 · [M] 查看本局路线图") : TEXT("随机支路 · [M] 查看本局路线图");
        else RouteGuidance += TEXT("  ·  [M] 路线图");
        return;
    }
    for (TActorIterator<AARExpeditionRouteBoard> It(GetWorld()); It; ++It)
    {
        const auto* Wing = It->BranchWing;
        if (IsValid(Wing) && Wing->IsPrepared() && TrackedBranchRoom != INDEX_NONE && IsValid(Wing->Entrance))
        {
            RouteGuidance = DescribeGuidance(P, Wing->Entrance->GetActorLocation(), TEXT("随机支路入口"));
            return;
        }
        if (TrackedRoute == EARExpeditionRoute::Elite && It->HasClearedElite())
        {
            RouteGuidance = TEXT("精英已击败 · 拾取掉落后可回路线牌或前往撤离点");
            return;
        }
        RouteGuidance = DescribeGuidance(P, It->Target(TrackedRoute), RouteName(TrackedRoute));
        return;
    }
}

void UARGameWidget::BuildBranchMap()
{
    if (!OpenBranch.IsValid()) return;
    const auto& Plan = OpenBranch->Plan();
    Text(ModalBody, OpenBranch->bStandalone ? TEXT("随机遗迹路线图") : TEXT("本局路线图"), 30, Gold);
    Text(ModalBody, TEXT(""), 17, Cyan, TEXT("RouteStatus"));
    Text(ModalBody, TEXT(""), 15, Muted, TEXT("RouteCargo"));
    auto* Sizing = WidgetTree->ConstructWidget<USizeBox>();
    Sizing->SetHeightOverride(258);
    ModalBody->AddChild(Sizing);
    auto* Map = WidgetTree->ConstructWidget<UCanvasPanel>();
    Sizing->AddChild(Map);
    FIntPoint Min = Plan.Cells[0], Max = Plan.Cells[0];
    for (const FIntPoint& Cell : Plan.Cells)
    {
        Min.X = FMath::Min(Min.X, Cell.X);
        Min.Y = FMath::Min(Min.Y, Cell.Y);
        Max.X = FMath::Max(Max.X, Cell.X);
        Max.Y = FMath::Max(Max.Y, Cell.Y);
    }
    const float StepX = FMath::Min(134.f, 474.f / FMath::Max(1, Max.X - Min.X));
    const float StepY = FMath::Min(60.f, 200.f / FMath::Max(1, Max.Y - Min.Y));
    const auto Position = [&](int32 Room)
    {
        const FIntPoint Cell = Plan.Cells[Room];
        return FVector2D(304 + (Cell.X - (Min.X + Max.X) * .5f) * StepX,
            128 - (Cell.Y - (Min.Y + Max.Y) * .5f) * StepY);
    };
    for (const FIntPoint& Edge : Plan.Edges)
    {
        const FVector2D A = Position(Edge.X), B = Position(Edge.Y);
        const FVector2D Size(FMath::Abs(A.X - B.X) + 4, FMath::Abs(A.Y - B.Y) + 4);
        Panel(Map, FVector2D(FMath::Min(A.X, B.X) - 2, FMath::Min(A.Y, B.Y) - 2), Size,
            FLinearColor(.33f, .45f, .52f))->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    for (int32 Room = 0; Room < Plan.Cells.Num(); ++Room)
    {
        auto* Node = Panel(Map, Position(Room) - FVector2D(53, 22), FVector2D(106, 44), Ink);
        Node->SetPadding(FMargin(0));
        auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
        Node->AddChild(Body);
        auto* Action = Button(Body, TEXT(""), TEXT("TrackBranchRoom"), Room, FName(*FString::Printf(TEXT("BranchNode%d"), Room)));
        if (auto* Size = Cast<USizeBox>(Action->GetParent())) Size->SetHeightOverride(36);
        if (Room == static_cast<int32>(EARBranchRoom::Elite)) Action->SetBackgroundColor(FLinearColor(.45f, .16f, .12f));
        if (Room == static_cast<int32>(EARBranchRoom::Exit)) Action->SetBackgroundColor(FLinearColor(.10f, .32f, .43f));
        if (Room == static_cast<int32>(EARBranchRoom::Cache)) Action->SetBackgroundColor(FLinearColor(.27f, .34f, .13f));
        if (Room == static_cast<int32>(EARBranchRoom::Boss)) Action->SetBackgroundColor(FLinearColor(.40f, .20f, .42f));
        if (Room == static_cast<int32>(EARBranchRoom::DeepExit)) Action->SetBackgroundColor(FLinearColor(.50f, .32f, .09f));
        if (Room == static_cast<int32>(EARBranchRoom::SideRoom))
            Action->SetBackgroundColor(Plan.SideRoom == EARRuinsSideRoom::Reliquary ?
                FLinearColor(.32f, .21f, .47f) : FLinearColor(.12f, .37f, .30f));
    }
    Text(ModalBody, TEXT(""), 15, Cyan, TEXT("BranchEnemies"));
    Text(ModalBody, TEXT(""), 16, Gold, TEXT("BranchReward"));
    if (OpenBranch->bStandalone)
    {
        Text(ModalBody, TEXT(""), 15, Cyan, TEXT("RuinsSideRoomStatus"));
        if (IsValid(OpenBranch->RuinsAltar())) Text(ModalBody, TEXT(""), 15, Gold, TEXT("RuinsAltarStatus"));
        if (IsValid(OpenBranch->RuinsTreatment())) Text(ModalBody, TEXT(""), 15, Cyan, TEXT("RuinsTreatmentStatus"));
        Text(ModalBody, TEXT(""), 15, Muted, TEXT("BossRouteStatus"));
        Text(ModalBody, TEXT(""), 15, Gold, TEXT("DeepExitStatus"));
    }
    Text(ModalBody, OpenBranch->bStandalone ?
        TEXT("点击房间追踪。● 当前  · 已到过  ✓ 威胁已清／支路奖励已领") :
        TEXT("每条连线可往返，点击房间追踪。● 当前  · 已到过  ✓ 威胁已清"), 15, Muted);
    Button(ModalBody, TEXT("关闭路线图 [M / Esc]"), TEXT("Close"));
}

UTextBlock* UARGameWidget::Text(UPanelWidget* Parent, const FString& Value, int32 Size, FLinearColor Color, FName Key)
{
    auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Value));
    Label->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", Size));
    Label->SetColorAndOpacity(FSlateColor(Color));
    Label->SetAutoWrapText(true);
    auto* ChildSlot = Parent->AddChild(Label);
    if (auto* Vertical = Cast<UVerticalBoxSlot>(ChildSlot)) Vertical->SetPadding(FMargin(0, 3));
    if (auto* Horizontal = Cast<UHorizontalBoxSlot>(ChildSlot))
    { Horizontal->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); Horizontal->SetVerticalAlignment(VAlign_Center); Horizontal->SetPadding(FMargin(0, 3, 8, 3)); }
    if (!Key.IsNone()) Labels.Add(Key, Label);
    return Label;
}
UARActionButton* UARGameWidget::Button(UPanelWidget* Parent, const FString& Value, FName Action, int32 Payload, FName LabelKey)
{
    auto* Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetHeightOverride(42);
    auto* ChildSlot = Parent->AddChild(Box);
    if (auto* Vertical = Cast<UVerticalBoxSlot>(ChildSlot)) Vertical->SetPadding(FMargin(0, 4));
    if (auto* Horizontal = Cast<UHorizontalBoxSlot>(ChildSlot))
    {
        Horizontal->SetPadding(FMargin(3, 4));
        if (Action == TEXT("PreparePlus") || Action == TEXT("PrepareMinus")) Box->SetWidthOverride(42);
        else if (Action == TEXT("CampPurchase")) Box->SetWidthOverride(104);
        else Horizontal->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    auto* Click = WidgetTree->ConstructWidget<UARActionButton>();
    Box->AddChild(Click);
    Click->Screen = this; Click->Action = Action; Click->Payload = Payload;
    Click->SetBackgroundColor(FLinearColor(.12f, .19f, .24f));
    Click->OnClicked.AddDynamic(Click, &UARActionButton::InvokeAction);
    auto* Caption = Text(Click, Value, 16, Gold, LabelKey);
    Caption->SetAutoWrapText(false);
    Caption->SetJustification(ETextJustify::Center);
    if (auto* ContentSlot = Cast<UButtonSlot>(Caption->Slot)) { ContentSlot->SetHorizontalAlignment(HAlign_Fill); ContentSlot->SetVerticalAlignment(VAlign_Center); }
    Actions.Add(FName(*(Action.ToString() + FString::FromInt(Payload))), Click);
    return Click;
}
void UARGameWidget::Gap(UPanelWidget* Parent, float Height)
{
    auto* Space = WidgetTree->ConstructWidget<USpacer>();
    Space->SetSize(FVector2D(1, Height));
    Parent->AddChild(Space);
}
void UARGameWidget::BuildAudioControls()
{
    auto* Audio = UARFeedbackSubsystem::Get(this);
    if (!Audio) return;
    const auto AddSlider = [this](FName LabelKey, float Value)
    {
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        ModalBody->AddChild(Row);
        Text(Row, FString(), 16, Cyan, LabelKey);
        auto* Space = WidgetTree->ConstructWidget<USizeBox>();
        Space->SetHeightOverride(29);
        auto* Slot = Row->AddChildToHorizontalBox(Space);
        Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* Slider = WidgetTree->ConstructWidget<USlider>();
        Slider->SetSliderBarColor(FLinearColor(.27f, .40f, .46f));
        Slider->SetSliderHandleColor(Gold);
        Slider->SetStepSize(.05f);
        Slider->SetValue(Value);
        Space->AddChild(Slider);
        return Slider;
    };
    AddSlider(TEXT("EffectsVolumeLabel"), Audio->GetEffectsVolume())
        ->OnValueChanged.AddDynamic(this, &UARGameWidget::EffectsVolumeChanged);
    AddSlider(TEXT("AmbienceVolumeLabel"), Audio->GetAmbienceVolume())
        ->OnValueChanged.AddDynamic(this, &UARGameWidget::AmbienceVolumeChanged);
    Button(ModalBody, FString(), TEXT("Sound"), 0, TEXT("SoundLabel"));
}
void UARGameWidget::EffectsVolumeChanged(float Value)
{
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->SetEffectsVolume(Value);
}
void UARGameWidget::AmbienceVolumeChanged(float Value)
{
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->SetAmbienceVolume(Value);
}
UBorder* UARGameWidget::Panel(UCanvasPanel* Parent, FVector2D Position, FVector2D Size, FLinearColor Color)
{
    auto* Border = WidgetTree->ConstructWidget<UBorder>();
    Border->SetBrushColor(Color);
    Border->SetPadding(FMargin(16));
    auto* ChildSlot = Parent->AddChildToCanvas(Border);
    ChildSlot->SetPosition(Position); ChildSlot->SetSize(Size);
    return Border;
}
void UARGameWidget::BuildRoot()
{
    WidgetTree = NewObject<UWidgetTree>(this, TEXT("GameWidgetTree"));
    auto* Layer = WidgetTree->ConstructWidget<UOverlay>();
    Layer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget = Layer;
    BuildTitleBackdrop(Layer);
    auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
    Scale->SetStretch(EStretch::ScaleToFit);
    auto* Foreground = Layer->AddChildToOverlay(Scale);
    Foreground->SetHorizontalAlignment(HAlign_Fill);
    Foreground->SetVerticalAlignment(VAlign_Fill);
    auto* Design = WidgetTree->ConstructWidget<USizeBox>();
    Design->SetWidthOverride(HudDesignSize.X); Design->SetHeightOverride(HudDesignSize.Y);
    Scale->AddChild(Design);
    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
    RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Design->AddChild(RootCanvas);
    StatusPanel = Panel(RootCanvas, StatusBounds.GetTopLeft(), StatusBounds.GetSize(), Ink);
    auto* Stats = WidgetTree->ConstructWidget<UVerticalBox>(); StatusPanel->AddChild(Stats);
    Text(Stats, TEXT("ASHEN RIFT  /  失落边境"), 17, Gold);
    Text(Stats, TEXT(""), 16, FLinearColor::White, TEXT("HudHealth"));
    HealthBar = WidgetTree->ConstructWidget<UProgressBar>();
    HealthBar->SetFillColorAndOpacity(FLinearColor(.74f, .12f, .12f));
    auto* HealthSize = WidgetTree->ConstructWidget<USizeBox>(); HealthSize->SetHeightOverride(8); HealthSize->AddChild(HealthBar); Stats->AddChild(HealthSize);
    Text(Stats, TEXT(""), 14, Cyan, TEXT("HudCombat"));
    ManaBar = WidgetTree->ConstructWidget<UProgressBar>(); ManaBar->SetFillColorAndOpacity(Cyan);
    auto* ManaSize = WidgetTree->ConstructWidget<USizeBox>(); ManaSize->SetHeightOverride(5); ManaSize->AddChild(ManaBar); Stats->AddChild(ManaSize);
    Text(Stats, TEXT(""), 14, FLinearColor::White, TEXT("HudWallet"));
    Text(Stats, TEXT(""), 13, Muted, TEXT("HudSkill"));
    Text(Stats, TEXT(""), 13, Cyan, TEXT("HudDodge"));
    PromptPanel = Panel(RootCanvas, PromptBounds.GetTopLeft(), PromptBounds.GetSize(), FLinearColor(.018f, .027f, .041f, .82f));
    auto* PromptBody = WidgetTree->ConstructWidget<UVerticalBox>(); PromptPanel->AddChild(PromptBody);
    Text(PromptBody, TEXT(""), 15, FLinearColor(.89f, .96f, 1.f), TEXT("HudFirstRuins"))->SetVisibility(ESlateVisibility::Collapsed);
    Text(PromptBody, TEXT(""), 15, Gold, TEXT("HudNotice"));
    Text(PromptBody, TEXT(""), 14, Cyan, TEXT("HudContext"));
    FooterPanel = Panel(RootCanvas, FooterBounds.GetTopLeft(), FooterBounds.GetSize(), Ink); FooterPanel->SetPadding(FMargin(10, 5));
    Text(FooterPanel, TEXT(""), 12, Muted, TEXT("HudRoute"));
    BossPanel = Panel(RootCanvas, BossBounds.GetTopLeft(), BossBounds.GetSize(), Ink);
    auto* BossBody = WidgetTree->ConstructWidget<UVerticalBox>(); BossPanel->AddChild(BossBody);
    Text(BossBody, TEXT(""), 17, Gold, TEXT("HudBoss"));
    BossBar = WidgetTree->ConstructWidget<UProgressBar>(); BossBar->SetFillColorAndOpacity(FLinearColor(.7f, .09f, .13f));
    auto* BossSize = WidgetTree->ConstructWidget<USizeBox>(); BossSize->SetHeightOverride(10); BossSize->AddChild(BossBar); BossBody->AddChild(BossSize);
    // The modal layer is last so its buttons always receive clicks above the HUD.
    Dimmer = Panel(RootCanvas, FVector2D::ZeroVector, FVector2D(1280, 720), FLinearColor(.003f, .006f, .012f, .7f));
    Modal = Panel(RootCanvas, FVector2D(110, 40), FVector2D(1060, 640), FLinearColor(.018f, .027f, .041f, 1));
    Modal->SetPadding(FMargin(24));
    ModalBody = WidgetTree->ConstructWidget<UVerticalBox>(); Modal->AddChild(ModalBody);
    bBuilt = true;
}
void UARGameWidget::NativeConstruct()
{
    Super::NativeConstruct();
    bIsFocusable = true;
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    BuildScreen(EARUIScreen::AwaitingPlayer);
    Refresh();
}
TSharedRef<SWidget> UARGameWidget::RebuildWidget()
{
    if (!bBuilt) BuildRoot();
    return Super::RebuildWidget();
}
void UARGameWidget::BuildScreen(EARUIScreen Screen)
{
    View = Screen;
    for (auto It = Labels.CreateIterator(); It; ++It) if (!It.Key().ToString().StartsWith(TEXT("Hud"))) It.RemoveCurrent();
    Actions.Empty(); ModalBody->ClearChildren();
    const bool bTitle = Screen == EARUIScreen::MainMenu || Screen == EARUIScreen::SaveSlots ||
        Screen == EARUIScreen::ConfirmDeleteSave || Screen == EARUIScreen::TitleSettings || Screen == EARUIScreen::TitleGuide;
    SetTitleBackdropVisible(bTitle);
    const bool bHome = Screen == EARUIScreen::MainMenu;
    const bool bWaiting = Screen == EARUIScreen::AwaitingPlayer;
    Modal->SetVisibility(Screen == EARUIScreen::Game ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (bWaiting) Modal->SetVisibility(ESlateVisibility::HitTestInvisible);
    Modal->SetPadding(FMargin(bHome ? 0 : 24));
    Modal->SetBrushColor(bHome ? FLinearColor::Transparent : FLinearColor(.018f, .027f, .041f, 1));
    Dimmer->SetVisibility(Screen == EARUIScreen::Game || bHome || bWaiting ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    const bool bSide = Screen == EARUIScreen::Inventory || Screen == EARUIScreen::Shop;
    Dimmer->SetBrushColor(FLinearColor(.003f, .006f, .012f, bSide ? .3f : .7f));
    FVector2D Size = bSide ? FVector2D(500, 660) : FVector2D(640, 600);
    if (bHome) Size = HudDesignSize;
    if (bWaiting) Size = FVector2D(580, 122);
    if (Screen == EARUIScreen::Camp) Size = FVector2D(1060, 684);
    if (Screen == EARUIScreen::TitleSettings) Size = FVector2D(630, 315);
    if (Screen == EARUIScreen::TitleGuide) Size = FVector2D(770, 500);
    if (Screen == EARUIScreen::Result) Size.Y = 472;
    if (Screen == EARUIScreen::SaveSlots) Size = FVector2D(1120, 564);
    if (Screen == EARUIScreen::ConfirmDeleteSave) Size = FVector2D(560, 234);
    if (Screen == EARUIScreen::BranchMap && OpenBranch.IsValid() && OpenBranch->bStandalone)
        Size.Y = IsValid(OpenBranch->RuinsAltar()) || IsValid(OpenBranch->RuinsTreatment()) ? 684 : 660;
    auto* ModalSlot = Cast<UCanvasPanelSlot>(Modal->Slot);
    ModalSlot->SetPosition(bSide ? FVector2D(758, 30) : (FVector2D(1280, 720) - Size) * .5f); ModalSlot->SetSize(Size);
    if (bWaiting)
    {
        StatusPanel->SetVisibility(ESlateVisibility::Hidden);
        PromptPanel->SetVisibility(ESlateVisibility::Hidden);
        FooterPanel->SetVisibility(ESlateVisibility::Hidden);
        BossPanel->SetVisibility(ESlateVisibility::Collapsed);
        const bool bEditorPlay = GetWorld() && GetWorld()->WorldType == EWorldType::PIE;
        Text(ModalBody, TEXT("等待接管角色"), 25, Gold);
        Gap(ModalBody, 8);
        Text(ModalBody, bEditorPlay ? TEXT("在 UE4 工具栏点击「接管」，或按 F8 进入游戏。")
            : TEXT("角色生成后将打开游戏界面。"), 17, Cyan);
    }
    else if (bHome) BuildTitleMenu();
    else if (Screen == EARUIScreen::TitleSettings) BuildTitleSettings();
    else if (Screen == EARUIScreen::TitleGuide) BuildTitleGuide();
    else if (Screen == EARUIScreen::SaveSlots) BuildSaveSlots();
    else if (Screen == EARUIScreen::ConfirmDeleteSave) BuildDeleteSave();
    else if (Screen == EARUIScreen::Camp)
    {
        Text(ModalBody, TEXT("营地  /  远征准备"), 28, Gold);
        Text(ModalBody, TEXT(""), 16, Cyan, TEXT("CampBank"));
        Gap(ModalBody, 8);
        auto* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(); ModalBody->AddChild(Columns);
        auto* Left = WidgetTree->ConstructWidget<UVerticalBox>();
        UWidget* LeftContent = Left;
        const auto* State = Run();
        const bool bShowFirstReturn = State && State->HasFirstReturnGuide();
        if (bShowFirstReturn)
        {
            auto* GuideColumn = WidgetTree->ConstructWidget<USizeBox>();
            GuideColumn->SetHeightOverride(378);
            auto* GuideScroll = WidgetTree->ConstructWidget<UScrollBox>();
            GuideColumn->AddChild(GuideScroll);
            GuideScroll->AddChild(Left);
            LeftContent = GuideColumn;
            BuildFirstReturnGuide(Left);
        }
        auto* LeftSlot = Columns->AddChildToHorizontalBox(LeftContent); LeftSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); LeftSlot->SetPadding(FMargin(0, 0, 30, 0));
        auto* Right = WidgetTree->ConstructWidget<UVerticalBox>(); Columns->AddChildToHorizontalBox(Right)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Text(Left, TEXT("选择职业"), 20, FLinearColor::White);
        auto* Classes = WidgetTree->ConstructWidget<UHorizontalBox>(); Left->AddChild(Classes);
        Button(Classes, TEXT("战士 [1]"), TEXT("Warrior"), 0, TEXT("ClassWarrior")); Button(Classes, TEXT("法师 [2]"), TEXT("Mage"), 0, TEXT("ClassMage"));
        Text(Left, TEXT(""), 14, Cyan, TEXT("ClassDescription"));
        Gap(Left, bShowFirstReturn ? 16 : 8);
        Text(Left, TEXT("永久天赋  /  两职业共享"), 20, FLinearColor::White);
        Button(Left, TEXT(""), TEXT("Vitality"), 0, TEXT("VitalityLabel"));
        Button(Left, TEXT(""), TEXT("Might"), 0, TEXT("MightLabel"));
        Text(Left, TEXT(""), 15, Cyan, TEXT("TalentBonus"));
        Text(Left, TEXT("每级生命 +10 或伤害 +2。升级花费已存符文，死亡后保留。"), 14, Muted);
        Gap(Left, 8);
        Text(Left, TEXT("出发时才扣除携带物品；成功撤离会存回剩余物品，死亡不会退还。"), 14, Gold);
        Text(Right, TEXT("仓库与主城补给"), 20, FLinearColor::White);
        Text(Right, TEXT("点击价格用入库金币购买，按 + 选择携带。"), 14, Muted);
        for (int32 Row = 0; Row < 5; ++Row)
        {
            auto* Line = WidgetTree->ConstructWidget<UHorizontalBox>(); Right->AddChild(Line);
            Text(Line, TEXT(""), 16, FLinearColor::White, FName(*FString::Printf(TEXT("Stash%d"), Row)));
            Button(Line, TEXT("−"), TEXT("PrepareMinus"), Row); Button(Line, TEXT("+"), TEXT("PreparePlus"), Row);
            if (UARRunGameInstance::CampSupplyPrice(AARPlayerCharacter::CampItem(Row)) > 0)
            {
                auto* Buy = Button(Line, TEXT(""), TEXT("CampPurchase"), Row, FName(*FString::Printf(TEXT("CampOffer%d"), Row)));
                Buy->SetBackgroundColor(FLinearColor(.18f, .32f, .26f));
            }
            else
            {
                auto* Space = WidgetTree->ConstructWidget<USizeBox>();
                Space->SetWidthOverride(104);
                Line->AddChildToHorizontalBox(Space)->SetPadding(FMargin(3, 4));
            }
        }
        Gap(Right, 10);
        Text(Right, TEXT("↑↓ 选物品，←→ 调整数量；T / Y 升级天赋。"), 14, Muted);
        Text(Right, TEXT(""), 13, Gold, TEXT("ModalNotice"));
        Gap(ModalBody, 12);
        auto* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(); ModalBody->AddChild(Footer);
        Button(Footer, TEXT("关闭准备 [B]"), TEXT("Close"));
        if (const auto* S = Run())
            if (S->UsesSaveSlotPicker()) Button(Footer, TEXT("返回主菜单"), TEXT("ReturnToTitle"));
        const auto* Mode = GetWorld()->GetAuthGameMode<AARPrototypeGameMode>();
        if (Mode && Mode->IsExpeditionTown())
        {
            Button(Footer, TEXT("前往地牢一"), TEXT("Deploy"));
            Button(Footer, TEXT("前往地牢二"), TEXT("DeploySecond"));
            Button(Footer, TEXT("前往地牢三"), TEXT("DeployThird"));
            Gap(ModalBody, 8);
            Text(ModalBody, TEXT(""), 16, Cyan, TEXT("ExpeditionDifficulty"));
            Text(ModalBody, TEXT(""), 15, Cyan, TEXT("RuinsDifficulty"));
            auto* Tiers = WidgetTree->ConstructWidget<UHorizontalBox>();
            ModalBody->AddChild(Tiers);
            const FName TierKeys[] = { TEXT("Tier1"), TEXT("Tier2"), TEXT("Tier3") };
            for (int32 Tier = 1; Tier <= UARRunGameInstance::MaxExpeditionTier; ++Tier)
                Button(Tiers, TEXT(""), TEXT("SelectTier"), Tier, TierKeys[Tier - 1]);
            Button(Tiers, TEXT("随机出征 [E]"), TEXT("DeployRandom"));
            Button(Tiers, TEXT(""), TEXT("DeployRuins"), 0, TEXT("DeployRuinsLabel"));
        }
        else Button(Footer, TEXT("携带所选物品出发 [E]"), TEXT("Deploy"));
    }
    else if (Screen == EARUIScreen::Routes)
    {
        Text(ModalBody, TEXT("选择接下来的路线"), 30, Gold);
        Text(ModalBody, TEXT(""), 17, Cyan, TEXT("RouteStatus"));
        Text(ModalBody, TEXT(""), 16, Muted, TEXT("RouteCargo"));
        Gap(ModalBody, 12);
        Button(ModalBody, TEXT("补给路线 [1]"), TEXT("TrackRoute"), static_cast<int32>(EARExpeditionRoute::Supplies));
        Text(ModalBody, TEXT(""), 16, Muted, TEXT("RouteSupplies"));
        Button(ModalBody, TEXT("精英路线 [2]"), TEXT("TrackRoute"), static_cast<int32>(EARExpeditionRoute::Elite));
        Text(ModalBody, TEXT(""), 16, Muted, TEXT("RouteElite"));
        Button(ModalBody, TEXT("撤离路线 [3]"), TEXT("TrackRoute"), static_cast<int32>(EARExpeditionRoute::Extract));
        Text(ModalBody, TEXT(""), 16, Muted, TEXT("RouteExtract"));
        if (OpenBoard.IsValid() && IsValid(OpenBoard->BranchWing) && OpenBoard->BranchWing->IsPrepared())
            Button(ModalBody, TEXT("预览随机支路 [4]"), TEXT("BranchMap"));
        Gap(ModalBody, 12);
        Button(ModalBody, TEXT("关闭路线牌 [E / Esc]"), TEXT("Close"));
    }
    else if (Screen == EARUIScreen::BranchMap) BuildBranchMap();
    else if (Screen == EARUIScreen::Inventory)
    {
        Text(ModalBody, TEXT("装备与背包"), 28, Gold);
        Text(ModalBody, TEXT(""), 16, Cyan, TEXT("GearBonus"));
        Button(ModalBody, TEXT(""), TEXT("Equip"), 0, TEXT("GearWeapon"));
        Button(ModalBody, TEXT(""), TEXT("Equip"), 1, TEXT("GearArmor"));
        Button(ModalBody, TEXT(""), TEXT("Equip"), 2, TEXT("GearCharm"));
        Text(ModalBody, TEXT("持有物品"), 18, FLinearColor::White);
        auto* ScrollSize = WidgetTree->ConstructWidget<USizeBox>(); ScrollSize->SetHeightOverride(110); ModalBody->AddChild(ScrollSize);
        auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(); ScrollSize->AddChild(Scroll);
        Text(Scroll, TEXT(""), 16, FLinearColor::White, TEXT("OwnedItems"));
        Button(ModalBody, TEXT("使用药水 [Q]  ·  恢复 30 生命"), TEXT("Potion"));
        Text(ModalBody, TEXT("背包不会暂停战斗。装备按钮可装卸持有的对应装备。"), 14, Gold);
        Button(ModalBody, TEXT("关闭 [Tab / Esc]"), TEXT("Close"));
    }
    else if (Screen == EARUIScreen::Shop)
    {
        Text(ModalBody, TEXT("地牢商人"), 28, Gold);
        Text(ModalBody, TEXT(""), 18, Cyan, TEXT("ShopGold"));
        Gap(ModalBody, 16);
        Button(ModalBody, TEXT(""), TEXT("BuyPotion"), 0, TEXT("ShopPotion"));
        Button(ModalBody, TEXT(""), TEXT("BuyPower"), 0, TEXT("ShopPower"));
        Gap(ModalBody, 16);
        Text(ModalBody, TEXT("强化仅在本局有效，花费本局金币。商店不暂停战斗，受伤或走远会关闭。"), 16, Muted);
        Button(ModalBody, TEXT("离开商店 [E / Esc]"), TEXT("Close"));
    }
    else if (Screen == EARUIScreen::Result)
    {
        Text(ModalBody, TEXT(""), 28, Gold, TEXT("ResultTitle"));
        Text(ModalBody, TEXT(""), 17, FLinearColor::White, TEXT("ResultMoney"));
        Text(ModalBody, TEXT(""), 16, Cyan, TEXT("ResultBank"));
        Text(ModalBody, TEXT(""), 16, Muted, TEXT("ResultBoss"));
        Gap(ModalBody, 12);
        auto* ScrollSize = WidgetTree->ConstructWidget<USizeBox>(); ScrollSize->SetHeightOverride(132); ModalBody->AddChild(ScrollSize);
        auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(); ScrollSize->AddChild(Scroll);
        Text(Scroll, TEXT(""), 16, FLinearColor::White, TEXT("ResultLoot"));
        Text(ModalBody, TEXT(""), 15, Gold, TEXT("ResultHint"));
        auto* ActionsRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        ModalBody->AddChild(ActionsRow);
        Button(ActionsRow, TEXT("回城准备下一局 [R]"), TEXT("PrepareNextRun"))->SetBackgroundColor(FLinearColor(.22f, .35f, .30f));
        Button(ActionsRow, TEXT(""), TEXT("Return"), 0, TEXT("ResultReturn"));
    }
    else if (Screen == EARUIScreen::Pause)
    {
        Text(ModalBody, TEXT("游戏已暂停"), 30, Gold);
        Text(ModalBody, TEXT("战斗、弹体与技能冷却均已冻结。"), 16, Cyan);
        Gap(ModalBody, 16);
        Button(ModalBody, TEXT("继续游戏 [Esc]"), TEXT("Resume"));
        Text(ModalBody, TEXT("WASD 移动 · 鼠标观察 · 空格跳跃 · Shift 闪避\n左键攻击 · F 职业技能 · Q 药水\nE 交互 / 撤离 · Tab 背包 · Z/X/C 装卸\n营地 B 准备 · 1/2 选职业 · T/Y 天赋"), 17, Muted);
        Gap(ModalBody, 18);
        Text(ModalBody, TEXT("退出时不会保存未撤离物品，已带入装备不会退还。"), 16, Gold);
        BuildAudioControls();
        Button(ModalBody, TEXT("退出游戏"), TEXT("Quit"));
    }
    ApplyInputMode();
}
void UARGameWidget::ApplyInputMode()
{
    if (View == EARUIScreen::AwaitingPlayer) return;
    auto* Controller = GetOwningPlayer(); if (!Controller) return;
    Controller->bShowMouseCursor = View != EARUIScreen::Game;
    if (View == EARUIScreen::Game)
    { Controller->SetInputMode(FInputModeGameOnly()); UWidgetBlueprintLibrary::SetFocusToGameViewport(); }
    else if (bMainMenu)
    {
        FInputModeUIOnly Mode;
        Mode.SetWidgetToFocus(TakeWidget());
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Controller->SetInputMode(Mode);
        SetUserFocus(Controller);
    }
    else
    {
        FInputModeGameAndUI Mode; Mode.SetWidgetToFocus(TakeWidget()); Mode.SetHideCursorDuringCapture(false); Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Controller->SetInputMode(Mode); SetUserFocus(Controller);
    }
}
void UARGameWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{ Super::NativeTick(Geometry, DeltaSeconds); Refresh(); }

void UARGameWidget::Refresh()
{
    if (!bBuilt) return;
    auto* P = Player();
    auto* S = Run();
    const auto* World = GetWorld();
    const auto* Viewport = World ? World->GetGameViewport() : nullptr;
    const auto* SceneViewport = Viewport ? Viewport->GetGameViewport() : nullptr;
    if (!P || (SceneViewport && SceneViewport->GetPlayInEditorIsSimulate()))
    {
        if (View != EARUIScreen::AwaitingPlayer) BuildScreen(EARUIScreen::AwaitingPlayer);
        if (S) S->SetPlayClockRunning(false);
        return;
    }
    if (!S) return;
    if (S->Phase != EARRunPhase::Hub) bMainMenu = false;
    if (bPaused && (S->Phase == EARRunPhase::Result || S->Phase == EARRunPhase::Settling))
    { bPaused = false; UGameplayStatics::SetGamePaused(this, false); }
    if (OpenBoard.IsValid() && !OpenBoard->CanOpen(P)) OpenBoard.Reset();
    if (S->Phase != EARRunPhase::InDungeon) OpenBranch.Reset();
    UpdateRouteGuidance(P, S);
    const EARUIScreen Desired = S->Phase == EARRunPhase::Result || S->Phase == EARRunPhase::Settling ? EARUIScreen::Result :
        bMainMenu ? TitleScreen : bPaused ? EARUIScreen::Pause : P->bCampOpen ? EARUIScreen::Camp :
        OpenBranch.IsValid() ? EARUIScreen::BranchMap : OpenBoard.IsValid() ? EARUIScreen::Routes :
        P->bShopOpen ? EARUIScreen::Shop : P->bInventoryVisible ? EARUIScreen::Inventory : EARUIScreen::Game;
    S->SetPlayClockRunning(!bMainMenu && !bPaused &&
        S->Phase != EARRunPhase::Result && S->Phase != EARRunPhase::Settling);
    if (View != Desired) BuildScreen(Desired);
    if (View == EARUIScreen::Result)
        if (auto* Prepare = FindAction(TEXT("PrepareNextRun")))
            Prepare->GetParent()->SetVisibility(S->CanPrepareAfterReturn() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (View == EARUIScreen::Camp)
        for (int32 Row = 0; Row < 5; ++Row)
            if (auto* Buy = FindAction(TEXT("CampPurchase"), Row))
            {
                const bool bAvailable = S->CampSupplyStatus(AARPlayerCharacter::CampItem(Row), P) == EARCampSupplyStatus::Available;
                if (Buy->GetIsEnabled() != bAvailable) Buy->SetIsEnabled(bAvailable);
            }
    VisibleBoss.Reset();
    if (View == EARUIScreen::Game && P->CanPlay())
    {
        for (TActorIterator<AARBoss> It(GetWorld()); It; ++It)
            if (IsEnemyVisible(**It)) { VisibleBoss = *It; break; }
    }
    for (const auto& Pair : Labels)
    {
        const FString Value = LabelText(Pair.Key);
        if (Pair.Value->GetText().ToString() != Value) Pair.Value->SetText(FText::FromString(Value));
        if (Pair.Key == TEXT("HudFirstRuins"))
        {
            const auto GuideVisibility = Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
            if (Pair.Value->GetVisibility() != GuideVisibility)
            {
                Pair.Value->SetVisibility(GuideVisibility);
                const auto& Bounds = Value.IsEmpty() ? PromptBounds : GuidedPromptBounds;
                auto* GuideSlot = CastChecked<UCanvasPanelSlot>(PromptPanel->Slot);
                GuideSlot->SetPosition(Bounds.GetTopLeft());
                GuideSlot->SetSize(Bounds.GetSize());
            }
        }
    }
    HealthBar->SetPercent(P->Health->CurrentHealth / P->Health->MaxHealth); ManaBar->SetPercent(P->Mana / 100);
    const bool bShowStatus = View == EARUIScreen::Game || View == EARUIScreen::Inventory || View == EARUIScreen::Shop;
    StatusPanel->SetVisibility(bShowStatus ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
    PromptPanel->SetVisibility(bShowStatus ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
    FooterPanel->SetVisibility(View == EARUIScreen::Game ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
    BossPanel->SetVisibility(ESlateVisibility::Collapsed);
    if (const auto* Boss = VisibleBoss.Get())
    {
        BossPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        BossBar->SetPercent(Boss->Health->CurrentHealth / Boss->Health->MaxHealth);
    }
}

bool UARGameWidget::IsEnemyVisible(const AAREnemy& Enemy) const
{
    const auto* Controller = GetOwningPlayer();
    const auto* P = Player();
    const FVector Target = Enemy.GetActorLocation();
    if (!Controller || !P || Enemy.Health->bDead || Enemy.IsHidden() ||
        FVector::DistSquared(P->GetActorLocation(), Target) > FMath::Square(1800.f)) return false;

    FVector Eye;
    FRotator ViewRotation;
    Controller->GetPlayerViewPoint(Eye, ViewRotation);
    int32 Width, Height;
    Controller->GetViewportSize(Width, Height);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(AREnemyHud), true, P);
    const float UpperBody = Enemy.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * .45f;
    for (float HeightOffset : {0.f, UpperBody})
    {
        const FVector Point = Target + FVector(0.f, 0.f, HeightOffset);
        FVector2D Screen;
        if (!Controller->ProjectWorldLocationToScreen(Point, Screen, true) ||
            Screen.X < 0.f || Screen.Y < 0.f || Screen.X >= Width || Screen.Y >= Height) continue;
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Query) || Hit.GetActor() == &Enemy)
            return true;
    }
    return false;
}

FString UARGameWidget::ItemName(FName Item)
{
    if (Item.IsNone()) return TEXT("未装备");
    if (Item == TEXT("IronSword")) return TEXT("铁剑");
    if (Item == TEXT("OakStaff")) return TEXT("橡木法杖");
    if (Item == TEXT("LeatherArmor")) return TEXT("皮甲");
    if (Item == TEXT("RunicCharm")) return TEXT("符文护符");
    if (Item == TEXT("Potion")) return TEXT("治疗药水");
    if (Item == TEXT("Rune")) return TEXT("符文");
    if (Item == TEXT("Gold")) return TEXT("金币");
    return Item.ToString();
}
FString UARGameWidget::LabelText(FName Key) const
{
    auto* P = Player(); auto* S = Run(); if (!P || !S) return FString();
    const bool Mage = P->SelectedClass == EARPlayerClass::Mage;
    const int32 BankGold = S->Profile ? S->Profile->BankGold : 0;
    const int32 BankRunes = S->Profile ? S->Profile->BankRunes : 0;
    const FString K = Key.ToString();
    if (Key == TEXT("SoundLabel") || Key == TEXT("EffectsVolumeLabel") || Key == TEXT("AmbienceVolumeLabel"))
    {
        const auto* Audio = UARFeedbackSubsystem::Get(this);
        if (!Audio) return FString();
        if (Key == TEXT("SoundLabel")) return Audio->bSoundEnabled ? TEXT("总声音：开启") : TEXT("总声音：静音");
        const bool bEffects = Key == TEXT("EffectsVolumeLabel");
        return FString::Printf(TEXT("%s  %d%%"), bEffects ? TEXT("战斗与界面音效") : TEXT("环境声"),
            FMath::RoundToInt(100.f * (bEffects ? Audio->GetEffectsVolume() : Audio->GetAmbienceVolume())));
    }
    auto ItemList = [](const TMap<FName, int32>& Items)
    {
        TArray<FName> Keys; Items.GetKeys(Keys); Keys.Sort(FNameLexicalLess());
        FString Result;
        for (FName Item : Keys) Result += FString::Printf(TEXT("%s  × %d\n"), *ItemName(Item), Items.FindRef(Item));
        return Result.IsEmpty() ? FString(TEXT("暂无物品")) : Result;
    };
    if (Key == TEXT("HudHealth")) return FString::Printf(TEXT("生命  %.0f / %.0f"), P->Health->CurrentHealth, P->Health->MaxHealth);
    if (Key == TEXT("HudCombat")) return FString::Printf(TEXT("%s  ·  伤害加成 +%d  ·  法力 %.0f"), Mage ? TEXT("法师") : TEXT("战士"), P->TotalDamageBonus(), P->Mana);
    if (Key == TEXT("HudWallet")) return FString::Printf(TEXT("金币 %d    符文 %d    药水 %d"), S->RunGold, S->RunRunes, P->Inventory->Count(TEXT("Potion")));
    if (Key == TEXT("HudSkill")) return FString::Printf(TEXT("[F] %s  ·  %s"), Mage ? TEXT("奥术爆发") : TEXT("旋风斩"), P->SkillRemaining() > 0 ? *FString::Printf(TEXT("冷却 %.1f 秒"), P->SkillRemaining()) : TEXT("就绪"));
    if (Key == TEXT("HudDodge") && P->CanPlay())
    {
        if (P->IsDodging()) return TEXT("[Shift] 闪避中");
        const float Remaining = P->DodgeCooldownRemaining();
        return Remaining > 0.f ? FString::Printf(TEXT("[Shift] 闪避  ·  冷却 %.1f 秒"), Remaining)
            : FString(TEXT("[Shift] 闪避  ·  就绪"));
    }
    if (Key == TEXT("HudFirstRuins") && View == EARUIScreen::Game)
    {
        const EARFirstRuinsStep Step = S->FirstRuinsStep();
        if (S->Phase == EARRunPhase::Extracting)
            return Step == EARFirstRuinsStep::Extract ? TEXT("首次出征 3/3  ·  留在传送阵内，等待撤离完成。") : FString();
        switch (Step)
        {
        case EARFirstRuinsStep::Dodge: return TEXT("首次出征 1/3  ·  落地后按住 WASD 移动，再按 Shift 闪避。");
        case EARFirstRuinsStep::Loot: return TEXT("首次出征 2/3  ·  走近入口的药水或敌人掉落，自动拾取。");
        case EARFirstRuinsStep::Extract: return TEXT("首次出征 3/3  ·  按 M 看路线，到蓝色撤离阵内按 E。");
        default: return FString();
        }
    }
    if (Key == TEXT("HudNotice") || Key == TEXT("ModalNotice")) return !S->LastError.IsEmpty() ? TranslateNotice(S->LastError) : TranslateNotice(P->Notice);
    if (Key == TEXT("HudContext"))
    {
        if (S->Phase == EARRunPhase::Hub) return TEXT("[B] 营地准备  ·  [1/2] 选择职业  ·  [E] 出发");
        if (S->Phase == EARRunPhase::Extracting) return FString::Printf(TEXT("正在撤离 %.1f 秒  ·  离开传送阵或受伤会中断"), P->ExtractionRemaining());
        if (S->Phase == EARRunPhase::Result || S->Phase == EARRunPhase::Settling) return TEXT("[R] 返回营地或重试保存");
        const AARRuinsAltar* NearbyAltar = nullptr;
        for (TActorIterator<AARRuinsAltar> It(GetWorld()); It; ++It)
        {
            if (!It->ShowsPrompt(P)) continue;
            if (It->IsCharging()) return It->Prompt(P);
            NearbyAltar = *It;
        }
        for (TActorIterator<AARShop> It(GetWorld()); It; ++It) if (It->CanTrade(P)) return TEXT("[E] 与商人交易  ·  使用本局金币补给");
        for (TActorIterator<AARBranchCache> It(GetWorld()); It; ++It)
            if (It->IsNearby(P)) return TEXT("[E] ") + It->Prompt();
        if (NearbyAltar) return NearbyAltar->Prompt(P);
        for (TActorIterator<AARRuinsTreatment> It(GetWorld()); It; ++It)
            if (It->IsNearby(P)) return It->Prompt(P);
        for (TActorIterator<AARExpeditionPassage> It(GetWorld()); It; ++It)
            if (It->CanUse(P)) return FString::Printf(TEXT("[E] %s"), *It->Prompt.ToString());
        for (TActorIterator<AARPortal> It(GetWorld()); It; ++It) if (It->IsNearby(P)) return It->Prompt();
        for (TActorIterator<AARExpeditionRouteBoard> It(GetWorld()); It; ++It)
            if (It->CanOpen(P)) return TEXT("[E] 查看路线  ·  补给、精英或撤离");
        return TEXT("[F] 技能  ·  [Q] 药水  ·  [Tab] 背包  ·  [Esc] 暂停");
    }
    if (Key == TEXT("HudRoute"))
    {
        if (!RouteGuidance.IsEmpty()) return RouteGuidance;
        if (S->Phase == EARRunPhase::InDungeon && S->ExpeditionTier > 0)
            return FString::Printf(TEXT("随机出征 · 难度 %d  ·  本局种子 %d"), S->ExpeditionTier, S->Seed);
        for (TActorIterator<AARDungeonDirector> It(GetWorld()); It; ++It)
            if (P->CanPlay() && It->RoomOrder.Num() == 3)
            {
                auto Room = [&](int32 CombatSlot) -> FString {
                    const FString Name = It->SlotDisplayName(CombatSlot);
                    return Name == TEXT("Pillars") ? TEXT("石柱厅") : Name == TEXT("Barricade") ? TEXT("屏障厅") : Name == TEXT("Cross") ? TEXT("交错厅") : Name;
                };
                return FString::Printf(TEXT("种子 %d  /  %s → %s → 补给与撤离 → %s → 灰烬守望者"), S->Seed, *Room(0), *Room(1), *Room(2));
            }
        return TEXT("WASD 移动 · 鼠标观察 · 左键攻击 · 空格跳跃   /   成功撤离才会保存本局战利品");
    }
    if (Key == TEXT("HudBoss"))
        if (const auto* Boss = VisibleBoss.Get())
            {
                const TCHAR* Move = nullptr;
                const TCHAR* Exit = nullptr;
                switch (Boss->WindingAttack())
                {
                case EARWardenAttack::Slam: Move = TEXT("砸地"); Exit = TEXT("离开圆圈"); break;
                case EARWardenAttack::Sweep: Move = TEXT("横扫"); Exit = TEXT("离开扇形"); break;
                case EARWardenAttack::Punch: Move = TEXT("近身重击"); Exit = TEXT("向侧面闪避"); break;
                default: break;
                }
                if (!Move) return TEXT("灰烬守望者");
                const float Left = FMath::Max(0.f, Boss->WarningImpactAt() - GetWorld()->GetTimeSeconds());
                return FString::Printf(TEXT("灰烬守望者  /  %s  %.2f 秒  ·  %s"), Move, Left,
                    Boss->WarningFootprint().Contains2D(P->GetActorLocation()) ? Exit : TEXT("已在地面标记外"));
            }
    if (Key == TEXT("ClassWarrior")) return Mage ? TEXT("选择战士 [1]") : TEXT("✓ 战士 [1]");
    if (Key == TEXT("ClassMage")) return Mage ? TEXT("✓ 法师 [2]") : TEXT("选择法师 [2]");
    if (Key == TEXT("ClassDescription")) return FString::Printf(TEXT("%s  ·  基础生命 %.0f"), Mage ? TEXT("法师：远程法术与奥术爆发") : TEXT("战士：近战攻击与旋风斩"), P->BaseMaxHealth());
    if (Key == TEXT("CampBank")) return FString::Printf(TEXT("入库金币 %d  /  符文 %d"), BankGold, BankRunes);
    if (K.StartsWith(TEXT("FirstReturn"))) return FirstReturnLabel(Key, *S, *P);
    if (Key == TEXT("ExpeditionDifficulty"))
    {
        const int32 Tier = S->SelectedExpeditionTier();
        return FString::Printf(TEXT("随机出征 %d 档 · 精英 %d 名 · 敌方生命 +%d%% · 金币 +%d%% · 装备掉率 %d%%"),
            Tier, Tier - 1, 20 * (Tier - 1), ARExpedition::GoldPercent(Tier) - 100, ARExpedition::EquipmentChance(Tier));
    }
    if (Key == TEXT("DeployRuinsLabel"))
        return S->Profile && !S->Profile->bCompletedFirstRuinsGuide ? TEXT("随机遗迹 · 新手引导") : TEXT("随机遗迹");
    if (Key == TEXT("RuinsDifficulty"))
    {
        const int32 Tier = S->SelectedExpeditionTier();
        return FString::Printf(TEXT("随机遗迹 %d 档 · 敌方生命 +%d%% · 伤害 +%d%% · 金币 +%d%% · 金阵额外 %d 符文"),
            Tier, ARExpedition::RuinsHealthBonusPercent(Tier), ARExpedition::RuinsDamageBonusPercent(Tier),
            ARExpedition::GoldPercent(Tier) - 100, ARExpedition::DeepExtractionBonusRunes(Tier));
    }
    if (Key == TEXT("Tier1") || Key == TEXT("Tier2") || Key == TEXT("Tier3"))
    {
        const int32 Tier = FCString::Atoi(*K.Right(1));
        return FString::Printf(TEXT("%s%d 档%s"), Tier == S->SelectedExpeditionTier() ? TEXT("✓ ") : TEXT(""),
            Tier, Tier > S->HighestExpeditionTier() ? TEXT("（锁定）") : TEXT(""));
    }
    if (Key == TEXT("RouteStatus"))
        return FString::Printf(TEXT("生命 %.0f/%.0f · 金币 %d · 符文 %d · 药水 %d · 背包 %d/%d"),
            P->Health->CurrentHealth, P->Health->MaxHealth, S->RunGold, S->RunRunes,
            P->Inventory->Count(TEXT("Potion")), P->Inventory->Items.Num(), P->Inventory->Capacity);
    if (Key == TEXT("RouteCargo"))
    {
        TArray<FString> Gear;
        for (FName Item : { FName(TEXT("IronSword")), FName(TEXT("OakStaff")), FName(TEXT("LeatherArmor")), FName(TEXT("RunicCharm")) })
            if (P->Inventory->Count(Item) > 0) Gear.Add(ItemName(Item));
        return Gear.Num() > 0 ? TEXT("携带装备 · ") + FString::Join(Gear, TEXT("、")) : TEXT("携带装备 · 无");
    }
    if (Key == TEXT("RouteSupplies"))
        return RouteDistances.FindRef(Key) + TEXT(" · 金色传送点 · 药水 8 金币，攻击强化 15 金币");
    if (Key == TEXT("RouteElite") && OpenBoard.IsValid())
    {
        const FString Reward = ItemName(OpenBoard->EliteReward());
        return FString::Printf(TEXT("%s · %s · 掉落 %s"),
            *RouteDistances.FindRef(Key), OpenBoard->HasClearedElite() ? TEXT("精英已击败") : TEXT("挑战一名精英"), *Reward);
    }
    if (Key == TEXT("RouteExtract"))
        return RouteDistances.FindRef(Key) + TEXT(" · 蓝色传送阵 · 停留 3 秒带出当前战利品");
    if (K.StartsWith(TEXT("BranchNode")) && OpenBranch.IsValid())
    {
        const int32 Room = FCString::Atoi(*K.Mid(10));
        const TCHAR* Marker = TEXT("");
        if (OpenBranch->RoomAt(P->GetActorLocation()) == Room) Marker = TEXT("● ");
        else if (Room == static_cast<int32>(EARBranchRoom::SideRoom) ? OpenBranch->WasSideRewardClaimed() :
            OpenBranch->IsEncounter(Room) && OpenBranch->LivingEnemies(Room) == 0) Marker = TEXT("✓ ");
        else if (OpenBranch->WasVisited(Room)) Marker = TEXT("· ");
        return FString::Printf(TEXT("%s%s"), Marker, OpenBranch->Name(Room));
    }
    if (Key == TEXT("BranchEnemies") && OpenBranch.IsValid())
    {
        FString Counts = FString::Printf(TEXT("剩余敌人  ·  战斗 %d  /  精英 %d  /  储藏 %d"),
            OpenBranch->LivingEnemies(static_cast<int32>(EARBranchRoom::Guard)),
            OpenBranch->LivingEnemies(static_cast<int32>(EARBranchRoom::Elite)),
            OpenBranch->LivingEnemies(static_cast<int32>(EARBranchRoom::Cache)));
        if (OpenBranch->bStandalone)
            Counts += FString::Printf(TEXT("  /  首领 %d  /  深层 %d"),
                OpenBranch->LivingEnemies(static_cast<int32>(EARBranchRoom::Boss)),
                OpenBranch->LivingEnemies(static_cast<int32>(EARBranchRoom::DeepExit)));
        return Counts;
    }
    if (Key == TEXT("RuinsSideRoomStatus") && OpenBranch.IsValid())
    {
        const int32 SideRoom = static_cast<int32>(EARBranchRoom::SideRoom);
        const bool bRunes = OpenBranch->Plan().SideRoom == EARRuinsSideRoom::Reliquary;
        const TCHAR* Reward = bRunes ? TEXT("2 枚符文") : TEXT("2 瓶治疗药水");
        const TCHAR* Availability = OpenBranch->WasSideRewardClaimed() ? TEXT("已领取") :
            OpenBranch->LivingEnemies(SideRoom) > 0 ? TEXT("有守卫") : TEXT("可领取");
        return FString::Printf(TEXT("%s  ·  %s  ·  %s"), OpenBranch->Name(SideRoom), Reward, Availability);
    }
    if (Key == TEXT("RuinsAltarStatus") && OpenBranch.IsValid() && IsValid(OpenBranch->RuinsAltar()))
        return OpenBranch->RuinsAltar()->MapStatus();
    if (Key == TEXT("RuinsTreatmentStatus") && OpenBranch.IsValid() && IsValid(OpenBranch->RuinsTreatment()))
        return OpenBranch->RuinsTreatment()->MapStatus(P);
    if (Key == TEXT("BossRouteStatus") && OpenBranch.IsValid() && OpenBranch->bStandalone)
        return S->bBossDefeated ? FString(TEXT("蓝阵 3 秒  ·  守望者已击败")) :
            FString::Printf(TEXT("蓝阵 3 秒  ·  守望者可绕行  ·  击败掉落 %s"), *ItemName(OpenBranch->BossReward()));
    if (Key == TEXT("DeepExitStatus") && OpenBranch.IsValid())
    {
        if (const auto* Portal = OpenBranch->DeepExtractionPortal())
            return FString::Printf(TEXT("金阵%s  ·  5 秒撤离  ·  额外 %d 枚符文"),
                Portal->IsSealed() ? TEXT("封印（击败精英）") : TEXT("已解封"), Portal->BonusRunes());
    }
    if (Key == TEXT("BranchReward") && OpenBranch.IsValid())
    {
        const TCHAR* Cache = OpenBranch->WasCacheClaimed() ? TEXT("已领取") :
            OpenBranch->CacheHoldsRunes() ? TEXT("2 枚符文") : TEXT("2 瓶治疗药水");
        return FString::Printf(TEXT("精英掉落 %s  ·  储藏箱 %s"), *ItemName(OpenBranch->EliteReward()), Cache);
    }
    if (Key == TEXT("VitalityLabel") || Key == TEXT("MightLabel"))
    {
        const bool Vitality = Key == TEXT("VitalityLabel"); const FName Talent = Vitality ? FName(TEXT("Vitality")) : FName(TEXT("Might"));
        return FString::Printf(TEXT("%s [%d/3]  ·  %s"), Vitality ? TEXT("生命天赋 [T]") : TEXT("攻击天赋 [Y]"), S->TalentRank(Talent),
            S->TalentRank(Talent) == 3 ? TEXT("已满级") : *FString::Printf(TEXT("升级 %d 符文"), S->TalentCost(Talent)));
    }
    if (Key == TEXT("TalentBonus")) return FString::Printf(TEXT("永久加成：生命 +%d / 伤害 +%d"), S->PermanentHealthBonus(), S->PermanentDamageBonus());
    if (K.StartsWith(TEXT("CampOffer")))
    {
        const FName Item = AARPlayerCharacter::CampItem(FCString::Atoi(*K.Mid(9)));
        const int32 Price = UARRunGameInstance::CampSupplyPrice(Item);
        switch (S->CampSupplyStatus(Item, P))
        {
        case EARCampSupplyStatus::Available: return FString::Printf(TEXT("%d 金币"), Price);
        case EARCampSupplyStatus::InsufficientGold: return FString::Printf(TEXT("需 %d 金币"), Price);
        case EARCampSupplyStatus::StashLimit: return TEXT("库存已足");
        case EARCampSupplyStatus::WrongClass: return TEXT("职业不符");
        default: return TEXT("暂不可购买");
        }
    }
    if (K.StartsWith(TEXT("Stash")))
    {
        const int32 Row = FCString::Atoi(*K.Mid(5)); const FName Item = AARPlayerCharacter::CampItem(Row);
        return FString::Printf(TEXT("%s%s  库存 %d / 携带 %d"), Row == P->CampRow ? TEXT("› ") : TEXT(""), *ItemName(Item), S->Profile ? S->Profile->Stash.FindRef(Item) : 0, S->PreparedLoadout.FindRef(Item));
    }
    if (Key == TEXT("GearBonus")) return FString::Printf(TEXT("生命 %.0f/%.0f · 装备伤害 +%d / 生命 +%d"), P->Health->CurrentHealth, P->Health->MaxHealth, P->Equipment->DamageBonus(), P->Equipment->HealthBonus());
    if (Key == TEXT("GearWeapon")) return TEXT("武器 [Z]  ·  ") + ItemName(P->Equipment->Weapon);
    if (Key == TEXT("GearArmor")) return TEXT("护甲 [X]  ·  ") + ItemName(P->Equipment->Armor);
    if (Key == TEXT("GearCharm")) return TEXT("饰品 [C]  ·  ") + ItemName(P->Equipment->Charm);
    if (Key == TEXT("OwnedItems")) return ItemList(P->Inventory->Items);
    if (Key == TEXT("ShopGold")) return FString::Printf(TEXT("本局金币：%d  ·  攻击强化 +%d"), S->RunGold, P->RunPowerBonus);
    if (Key == TEXT("ShopPotion")) return FString::Printf(TEXT("[1] 治疗药水  ·  8 金币  ·  剩余 %d"), IsValid(P->ActiveShop) ? 5 - P->ActiveShop->PotionsSold : 0);
    if (Key == TEXT("ShopPower")) return FString::Printf(TEXT("[2] 攻击 +5  ·  15 金币  ·  剩余 %d"), IsValid(P->ActiveShop) ? 3 - P->ActiveShop->UpgradesSold : 0);
    if (Key == TEXT("ResultTitle")) return S->Phase == EARRunPhase::Settling ? TEXT("正在等待保存") : S->Summary.bSuccess ? TEXT("撤离成功") : TEXT("挑战失败  /  本局物品已失去");
    if (Key == TEXT("ResultMoney")) return FString::Printf(TEXT("获得 %d  ·  花费 %d  ·  %s %d  ·  损失 %d 金币"),
        S->Summary.EarnedGold, S->Summary.SpentGold, S->Phase == EARRunPhase::Settling ? TEXT("待入库") : TEXT("带出"),
        S->Summary.BankedGold, S->Summary.LostGold);
    if (Key == TEXT("ResultBank"))
    {
        const TCHAR* Runes = S->Phase == EARRunPhase::Settling ? TEXT("待入库") : S->Summary.bSuccess ? TEXT("带出") : TEXT("损失");
        FString Line = FString::Printf(TEXT("仓库余额  %d 金币 / %d 符文  ·  本局%s符文 %d"), BankGold, BankRunes, Runes, S->Summary.EarnedRunes);
        if (S->Summary.ExtractionBonusRunes > 0)
            Line += FString::Printf(TEXT("  ·  深层奖励 +%d"), S->Summary.ExtractionBonusRunes);
        return Line;
    }
    if (Key == TEXT("ResultBoss")) return S->Summary.bBossDefeated ? TEXT("灰烬守望者已击败") : TEXT("灰烬守望者未击败");
    if (Key == TEXT("ResultLoot"))
    {
        const TCHAR* Heading = S->Phase == EARRunPhase::Settling ? TEXT("待入库物品\n") :
            S->Summary.bSuccess ? TEXT("已入库物品\n") : TEXT("损失物品\n");
        return FString(Heading) + ItemList(S->Summary.Loot);
    }
    if (Key == TEXT("ResultReturn"))
        return S->Phase == EARRunPhase::Settling ? TEXT("重试保存 [R]") :
            S->CanPrepareAfterReturn() ? TEXT("先返回营地") : TEXT("返回营地 [R]");
    if (Key == TEXT("ResultHint"))
    {
        if (S->Phase == EARRunPhase::Settling) return TranslateNotice(S->LastError);
        if (S->Summary.bFirstRuinsGuideCompleted)
            return S->Summary.UnlockedTier > 0 ? FString::Printf(TEXT("首次出征已完成 · 战利品已保存 · 已解锁难度 %d 档"),
                S->Summary.UnlockedTier) : FString(TEXT("首次出征已完成 · 战利品已保存"));
        if (S->Summary.UnlockedTier > 0) return FString::Printf(TEXT("战利品已保存 · 已解锁随机出征 %d 档"), S->Summary.UnlockedTier);
        return S->Summary.bSuccess ? TEXT("战利品已保存，可在营地准备下一次挑战。") : TEXT("仓库物品、永久天赋和已解锁的难度仍然保留。");
    }
    return FString();
}

bool UARGameWidget::ExecuteAction(FName Action, int32 Payload)
{
    auto* P = Player(); auto* S = Run(); if (!P || !S) return false;
    bool Done = false;
    if ((Action == TEXT("Start") || Action == TEXT("ManageSaves")) && View == EARUIScreen::MainMenu)
    {
        if (S->UsesSaveSlotPicker())
        {
            SaveSlotNotice.Empty();
            TitleScreen = EARUIScreen::SaveSlots;
            Done = true;
        }
        else if (Action == TEXT("Start") && S->Profile) { bMainMenu = false; P->bCampOpen = true; Done = true; }
    }
    else if ((Action == TEXT("TitleSettings") || Action == TEXT("TitleGuide")) && View == EARUIScreen::MainMenu)
    {
        TitleScreen = Action == TEXT("TitleSettings") ? EARUIScreen::TitleSettings : EARUIScreen::TitleGuide;
        Done = true;
    }
    else if (Action == TEXT("TitleBack") && (View == EARUIScreen::TitleSettings || View == EARUIScreen::TitleGuide))
    {
        TitleScreen = EARUIScreen::MainMenu;
        Done = true;
    }
    else if (Action == TEXT("OpenSaveSlot") && View == EARUIScreen::SaveSlots)
    {
        Done = S->OpenSaveSlot(Payload, P);
        if (Done)
        {
            bMainMenu = false;
            P->bCampOpen = true;
        }
        else
        {
            SaveSlotNotice = S->LastError;
            BuildScreen(View);
        }
    }
    else if (Action == TEXT("AskDeleteSave") && View == EARUIScreen::SaveSlots && S->SaveSlotInfo(Payload).bExists)
    {
        PendingSlotDelete = Payload;
        TitleScreen = EARUIScreen::ConfirmDeleteSave;
        Done = true;
    }
    else if (Action == TEXT("ConfirmDeleteSave") && View == EARUIScreen::ConfirmDeleteSave && PendingSlotDelete > 0)
    {
        Done = S->DeleteSaveSlot(PendingSlotDelete);
        SaveSlotNotice = Done ? FString::Printf(TEXT("已删除 %d 号存档。"), PendingSlotDelete) : S->LastError;
        PendingSlotDelete = 0;
        TitleScreen = EARUIScreen::SaveSlots;
    }
    else if (Action == TEXT("SaveBack") && (View == EARUIScreen::SaveSlots || View == EARUIScreen::ConfirmDeleteSave))
    {
        PendingSlotDelete = 0;
        SaveSlotNotice.Empty();
        TitleScreen = View == EARUIScreen::ConfirmDeleteSave ? EARUIScreen::SaveSlots : EARUIScreen::MainMenu;
        Done = true;
    }
    else if (Action == TEXT("ReturnToTitle") && View == EARUIScreen::Camp)
    {
        if (!S->SavePlayTime()) P->ShowNotice(S->LastError);
        else Done = OpenMainMenu();
    }
    else if ((Action == TEXT("Warrior") || Action == TEXT("Mage")) && View == EARUIScreen::Camp)
        Done = P->SelectClass(Action == TEXT("Mage") ? EARPlayerClass::Mage : EARPlayerClass::Warrior);
    else if ((Action == TEXT("Deploy") || Action == TEXT("DeploySecond") || Action == TEXT("DeployThird") ||
        Action == TEXT("DeployRandom") || Action == TEXT("DeployRuins")) && View == EARUIScreen::Camp)
    {
        auto* Mode = GetWorld()->GetAuthGameMode<AARPrototypeGameMode>();
        if (Mode && Mode->IsExpeditionTown())
        {
            int32 Destination = 0;
            if (Action == TEXT("DeploySecond")) Destination = 1;
            if (Action == TEXT("DeployThird")) Destination = 2;
            if (Action == TEXT("DeployRandom")) Destination = INDEX_NONE;
            if (Action == TEXT("DeployRuins")) Destination = AARPrototypeGameMode::RandomRuinsDeparture;
            Done = Mode->DepartTown(P, Destination);
        }
        else if (Action == TEXT("Deploy")) { P->Interact(); Done = S->Phase == EARRunPhase::InDungeon; }
    }
    else if (Action == TEXT("SelectTier") && View == EARUIScreen::Camp)
    {
        Done = S->SelectExpeditionTier(Payload);
        if (!Done) P->ShowNotice(TEXT("在已解锁的最高档成功撤离后开放下一档。"));
    }
    else if (Action == TEXT("TrackRoute") && View == EARUIScreen::Routes && OpenBoard.IsValid() && Payload >= 1 && Payload <= 3)
    {
        const auto Route = static_cast<EARExpeditionRoute>(Payload);
        Done = OpenBoard->Choose(Route, P);
        if (Done)
        {
            TrackedRoute = Route;
            TrackedBranchRoom = INDEX_NONE;
            NextRouteUpdate = 0;
            OpenBoard.Reset();
        }
    }
    else if (Action == TEXT("BranchMap") && View == EARUIScreen::Routes)
        return ToggleBranchMap();
    else if (Action == TEXT("TrackBranchRoom") && View == EARUIScreen::BranchMap && OpenBranch.IsValid() &&
        OpenBranch->Plan().Cells.IsValidIndex(Payload))
    {
        TrackedBranchRoom = Payload;
        NextRouteUpdate = 0;
        OpenBranch.Reset();
        Done = true;
    }
    else if ((Action == TEXT("PreparePlus") || Action == TEXT("PrepareMinus")) && View == EARUIScreen::Camp && Payload >= 0 && Payload < 5)
    {
        P->CampRow = Payload;
        Done = S->AdjustLoadout(AARPlayerCharacter::CampItem(Payload), Action == TEXT("PreparePlus") ? 1 : -1, P);
        if (!Done) P->ShowNotice(TEXT("无法准备：请检查库存、职业与携带上限。"));
    }
    else if ((Action == TEXT("Vitality") || Action == TEXT("Might")) && View == EARUIScreen::Camp)
    {
        Done = S->PurchaseTalent(Action, P);
        P->ShowNotice(Done ? TEXT("永久天赋已升级并保存。") : TEXT("无法升级：符文不足或天赋已满级。"));
    }
    else if (Action == TEXT("CampPurchase") && View == EARUIScreen::Camp && Payload >= 0 && Payload < 5)
    {
        const FName Item = AARPlayerCharacter::CampItem(Payload);
        Done = S->BuyCampSupply(Item, P);
        if (Done)
        {
            P->CampRow = Payload;
            P->ShowNotice(FString::Printf(TEXT("已购入 %s，按 + 可带入下一局。"), *ItemName(Item)));
        }
    }
    else if (Action == TEXT("Equip") && View == EARUIScreen::Inventory && Payload >= 0 && Payload < 3)
    {
        const FName Item = Payload == 0 ? (P->SelectedClass == EARPlayerClass::Mage ? FName(TEXT("OakStaff")) : FName(TEXT("IronSword"))) : Payload == 1 ? FName(TEXT("LeatherArmor")) : FName(TEXT("RunicCharm"));
        Done = P->Equipment->ToggleEquip(Item);
        if (!Done) P->ShowNotice(TEXT("背包中没有可装备的对应物品。"));
    }
    else if (Action == TEXT("Potion") && View == EARUIScreen::Inventory)
    { const int32 Before = P->Inventory->Count(TEXT("Potion")); P->UsePotion(); Done = Before > P->Inventory->Count(TEXT("Potion")); }
    else if ((Action == TEXT("BuyPotion") || Action == TEXT("BuyPower")) && View == EARUIScreen::Shop && IsValid(P->ActiveShop))
        Done = P->ActiveShop->Purchase(P, Action == TEXT("BuyPotion") ? 1 : 2);
    else if (Action == TEXT("Close"))
    {
        if (View == EARUIScreen::Camp) { P->bCampOpen = false; Done = true; }
        if (View == EARUIScreen::Inventory) { P->bInventoryVisible = false; Done = true; }
        if (View == EARUIScreen::Shop) { P->bShopOpen = false; P->ActiveShop = nullptr; Done = true; }
        if (View == EARUIScreen::Routes || View == EARUIScreen::BranchMap) { CloseRouteBoard(); Done = true; }
    }
    else if (Action == TEXT("Return") && View == EARUIScreen::Result)
    { P->ReturnOrRetry(); Done = S->Phase != EARRunPhase::Settling; }
    else if (Action == TEXT("PrepareNextRun") && View == EARUIScreen::Result && S->RequestCampPreparation())
    { P->ReturnOrRetry(); Done = S->Phase == EARRunPhase::Hub; }
    else if (Action == TEXT("ReviewFirstReturn") && View == EARUIScreen::Camp)
    {
        Done = S->ReviewFirstReturn(P);
        if (Done) BuildScreen(View);
        else P->ShowNotice(S->LastError);
    }
    else if (Action == TEXT("Resume") && View == EARUIScreen::Pause) { TogglePause(); return true; }
    else if (Action == TEXT("Sound") && (View == EARUIScreen::TitleSettings || View == EARUIScreen::Pause))
    { if (auto* Audio = UARFeedbackSubsystem::Get(this)) { Audio->SetSoundEnabled(!Audio->bSoundEnabled); Done = true; } }
    else if (Action == TEXT("Quit") && (View == EARUIScreen::MainMenu || View == EARUIScreen::Pause))
    { UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); return true; }
    Refresh();
    if (Done) if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Click, FVector::ZeroVector, true);
    return Done;
}
bool UARGameWidget::OpenMainMenu()
{
    auto* S = Run(); auto* P = Player(); if (!S || !P || S->Phase != EARRunPhase::Hub) return false;
    if (bPaused) UGameplayStatics::SetGamePaused(this, false);
    bPaused = false; bMainMenu = true; TitleScreen = EARUIScreen::MainMenu;
    P->bCampOpen = P->bInventoryVisible = P->bShopOpen = false; P->ActiveShop = nullptr;
    Refresh(); return true;
}
void UARGameWidget::TogglePause()
{
    auto* S = Run(); if (!S || bMainMenu || (View != EARUIScreen::Game && View != EARUIScreen::Pause) || S->Phase == EARRunPhase::Result || S->Phase == EARRunPhase::Settling) return;
    bPaused = !bPaused; UGameplayStatics::SetGamePaused(this, bPaused); Refresh();
}
FReply UARGameWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey(); auto* P = Player(); if (!P) return Super::NativeOnKeyDown(Geometry, Event);
    if (Key == EKeys::Escape)
    {
        if (View == EARUIScreen::Pause) ExecuteAction(TEXT("Resume"));
        else if (View == EARUIScreen::TitleSettings || View == EARUIScreen::TitleGuide) ExecuteAction(TEXT("TitleBack"));
        else if (View == EARUIScreen::SaveSlots || View == EARUIScreen::ConfirmDeleteSave) ExecuteAction(TEXT("SaveBack"));
        else if (View == EARUIScreen::Camp || View == EARUIScreen::Shop || View == EARUIScreen::Inventory ||
            View == EARUIScreen::Routes || View == EARUIScreen::BranchMap) ExecuteAction(TEXT("Close"));
        else if (View == EARUIScreen::Game) TogglePause();
        return FReply::Handled();
    }
    if (View == EARUIScreen::SaveSlots || View == EARUIScreen::ConfirmDeleteSave)
    {
        if (View == EARUIScreen::SaveSlots)
        {
            if (Key == EKeys::One) ExecuteAction(TEXT("OpenSaveSlot"), 1);
            if (Key == EKeys::Two) ExecuteAction(TEXT("OpenSaveSlot"), 2);
            if (Key == EKeys::Three) ExecuteAction(TEXT("OpenSaveSlot"), 3);
        }
        return FReply::Handled();
    }
    if (View == EARUIScreen::MainMenu)
    {
        if (Key == EKeys::Enter) ExecuteAction(TEXT("Start"));
        else if (Key == EKeys::S) ExecuteAction(TEXT("ManageSaves"));
        else if (Key == EKeys::O) ExecuteAction(TEXT("TitleSettings"));
        else if (Key == EKeys::G) ExecuteAction(TEXT("TitleGuide"));
        else return Super::NativeOnKeyDown(Geometry, Event);
        return FReply::Handled();
    }
    if (View == EARUIScreen::Pause) return FReply::Handled();
    if (View == EARUIScreen::Camp)
    {
        if (Key == EKeys::B) ExecuteAction(TEXT("Close"));
        else if (Key == EKeys::E) ExecuteAction(FindAction(TEXT("DeployRandom")) ? TEXT("DeployRandom") : TEXT("Deploy"));
        else if (Key == EKeys::One) ExecuteAction(TEXT("Warrior")); else if (Key == EKeys::Two) ExecuteAction(TEXT("Mage"));
        else if (Key == EKeys::T) ExecuteAction(TEXT("Vitality")); else if (Key == EKeys::Y) ExecuteAction(TEXT("Might"));
        else if (Key == EKeys::Up) P->CampPrevious(); else if (Key == EKeys::Down) P->CampNext();
        else if (Key == EKeys::Left) ExecuteAction(TEXT("PrepareMinus"), P->CampRow); else if (Key == EKeys::Right) ExecuteAction(TEXT("PreparePlus"), P->CampRow);
        Refresh(); return FReply::Handled();
    }
    if (View == EARUIScreen::Routes)
    {
        if (Key == EKeys::E) ExecuteAction(TEXT("Close"));
        else if (Key == EKeys::One) ExecuteAction(TEXT("TrackRoute"), 1);
        else if (Key == EKeys::Two) ExecuteAction(TEXT("TrackRoute"), 2);
        else if (Key == EKeys::Three) ExecuteAction(TEXT("TrackRoute"), 3);
        else if (Key == EKeys::Four || Key == EKeys::M) ExecuteAction(TEXT("BranchMap"));
        return FReply::Handled();
    }
    if (View == EARUIScreen::BranchMap)
    {
        if (Key == EKeys::M || Key == EKeys::E) ExecuteAction(TEXT("Close"));
        return FReply::Handled();
    }
    if (View == EARUIScreen::Inventory)
    {
        if (Key == EKeys::Tab) ExecuteAction(TEXT("Close")); else if (Key == EKeys::Z) ExecuteAction(TEXT("Equip"), 0);
        else if (Key == EKeys::X) ExecuteAction(TEXT("Equip"), 1); else if (Key == EKeys::C) ExecuteAction(TEXT("Equip"), 2); else if (Key == EKeys::Q) ExecuteAction(TEXT("Potion"));
        return FReply::Handled();
    }
    if (View == EARUIScreen::Shop)
    {
        if (Key == EKeys::E) ExecuteAction(TEXT("Close")); else if (Key == EKeys::One) ExecuteAction(TEXT("BuyPotion")); else if (Key == EKeys::Two) ExecuteAction(TEXT("BuyPower"));
        return FReply::Handled();
    }
    if (View == EARUIScreen::Result && Key == EKeys::R)
    {
        const auto* State = Run();
        ExecuteAction(State && State->CanPrepareAfterReturn() ? TEXT("PrepareNextRun") : TEXT("Return"));
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}

int32 UARGameWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
    FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, Elements, LayerId, Style, bParentEnabled) + 1;
    auto* P = Player(); if (!P || !P->CanPlay() || View != EARUIScreen::Game) return Layer;
    const float Scale = FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(GetWorld()));
    const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
    const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FMath::RoundToInt(13.f / Scale));
    // World projection uses viewport pixels. Map the fixed HUD design into
    // that same space, including the outer ScaleBox's letterboxing.
    int32 Width = 0, Height = 0;
    GetOwningPlayer()->GetViewportSize(Width, Height);
    const FVector2D Viewport(Width, Height);
    const float Fit = FMath::Min(Viewport.X / HudDesignSize.X, Viewport.Y / HudDesignSize.Y);
    const FVector2D HudOrigin = (Viewport - HudDesignSize * Fit) * .5f;
    TArray<FSlateRect> Occupied;
    const auto& VisiblePrompt = LabelText(TEXT("HudFirstRuins")).IsEmpty() ? PromptBounds : GuidedPromptBounds;
    TArray<FSlateRect, TInlineAllocator<4>> Panels = { StatusBounds, VisiblePrompt, FooterBounds };
    if (VisibleBoss.IsValid()) Panels.Add(BossBounds);
    for (const FSlateRect& Bounds : Panels)
    {
        const FVector2D Min = HudOrigin + Bounds.GetTopLeft() * Fit;
        const FVector2D Max = Min + Bounds.GetSize() * Fit;
        Occupied.Emplace(Min.X, Min.Y, Max.X, Max.Y);
    }
    TArray<AAREnemy*> Nearby;
    for (TActorIterator<AAREnemy> It(GetWorld()); It; ++It)
        if (!Cast<AARBoss>(*It) && !It->Health->bDead && FVector::DistSquared(P->GetActorLocation(), It->GetActorLocation()) <= FMath::Square(1800.f))
            Nearby.Add(*It);
    const FVector PlayerLocation = P->GetActorLocation();
    Nearby.Sort([&](const AAREnemy& A, const AAREnemy& B)
    { return FVector::DistSquared(PlayerLocation, A.GetActorLocation()) < FVector::DistSquared(PlayerLocation, B.GetActorLocation()); });
    for (const auto* Enemy : Nearby)
    {
        FVector2D Screen;
        if (!GetOwningPlayer()->ProjectWorldLocationToScreen(Enemy->GetActorLocation() + FVector(0, 0, 125), Screen, true)) continue;
        if (Screen.X < 0.f || Screen.Y < 23.f || Screen.X >= Width || Screen.Y >= Height || !IsEnemyVisible(*Enemy)) continue;
        const float Right = Enemy->bWindingAttack ? 90.f : 40.f;
        const FSlateRect Bounds(Screen.X - 40.f, Screen.Y - 23.f, Screen.X + Right, Screen.Y + 6.f);
        if (Occupied.ContainsByPredicate([&](const FSlateRect& Area) { return FSlateRect::DoRectanglesIntersect(Area, Bounds); })) continue;
        Occupied.Add(Bounds);
        Screen /= Scale;
        const bool bHexer = Enemy->IsA<AARRangedEnemy>();
        const FString Name = bHexer ? TEXT("术士") : Cast<AAREliteEnemy>(Enemy) ? TEXT("精英守卫") : TEXT("掠夺者");
        const TCHAR* Windup = !Enemy->bWindingAttack ? TEXT("") : bHexer ? TEXT(" · 瞄准") : TEXT(" · 蓄势");
        const FLinearColor LabelColor = !Enemy->bWindingAttack ? FLinearColor::White :
            bHexer ? FLinearColor(1.f, .58f, .14f) : Gold;
        FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(Screen + FVector2D(-40, -23) / Scale, FVector2D(180, 24) / Scale),
            FText::FromString(Name + Windup), Font, ESlateDrawEffect::None, LabelColor);
        FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Screen + FVector2D(-40, 0) / Scale, FVector2D(80, 6) / Scale), White, ESlateDrawEffect::None, FLinearColor(.12f, .03f, .03f));
        FSlateDrawElement::MakeBox(Elements, Layer + 1, Geometry.ToPaintGeometry(Screen + FVector2D(-40, 0) / Scale, FVector2D(80 * Enemy->Health->CurrentHealth / Enemy->Health->MaxHealth, 6) / Scale), White,
            ESlateDrawEffect::None, Enemy->bWindingAttack ? Gold : FLinearColor(.78f, .12f, .1f));
    }
    return Layer + 1;
}

FString UARGameWidget::TranslateNotice(const FString& Message)
{
    static const TMap<FString, FString> Messages = {
        {TEXT("Hit!"), TEXT("命中！")},
        {TEXT("Not enough mana"), TEXT("法力不足。")},
        {TEXT("Potion: restored health"), TEXT("已使用药水，恢复生命。")},
        {TEXT("Return to the camp to enter the dungeon"), TEXT("请回到营地附近再出发。")},
        {TEXT("Dungeon map is unavailable"), TEXT("当前构建缺少所选地牢地图。请重新烘焙并启动。")},
        {TEXT("Could not start the dungeon run"), TEXT("未能开始本局，请在主城重试。")},
        {TEXT("Extracting: stay inside the portal for 3 seconds"), TEXT("正在撤离：请在传送阵内停留 3 秒。")},
        {TEXT("Press E near the trader or inside the blue extraction portal"), TEXT("在商人旁或蓝色撤离阵内按 E。")},
        {TEXT("Extraction cancelled"), TEXT("撤离已中断。")},
        {TEXT("Taking damage!"), TEXT("正在受到攻击！")},
        {TEXT("Dungeon started. Defeat enemies or reach the blue extraction portal."), TEXT("远征开始：击败敌人，并及时前往蓝色传送阵撤离。")},
        {TEXT("Mage selected: ranged bolts, mana and Arcane Burst [F]"), TEXT("已选择法师：远程法术与奥术爆发 [F]。")},
        {TEXT("Warrior selected: sword and Whirlwind [F]"), TEXT("已选择战士：近战攻击与旋风斩 [F]。")},
        {TEXT("Whirlwind!"), TEXT("旋风斩！")},
        {TEXT("Arcane impact"), TEXT("奥术命中！")},
        {TEXT("WARDEN SLAM - leave the red circle!"), TEXT("守望者即将砸地，请离开红色预警圈！")},
        {TEXT("WARDEN SWEEP - leave the gold fan!"), TEXT("守望者即将横扫，请离开金色扇形！")},
        {TEXT("WARDEN PUNCH - sidestep the purple lane!"), TEXT("守望者即将近身重击，请向紫色区域两侧闪避！")},
        {TEXT("Purchase complete"), TEXT("购买成功。")},
        {TEXT("Cannot buy: check gold, stock or inventory space"), TEXT("无法购买：请检查金币、商店库存和背包空间。")},
        {TEXT("Equipment updated"), TEXT("装备已更新。")},
        {TEXT("Collect your class weapon, then press Z"), TEXT("拾取对应职业武器后按 Z 装备。")},
        {TEXT("Collect LeatherArmor, then press X"), TEXT("拾取皮甲后按 X 装备。")},
        {TEXT("Collect RunicCharm, then press C"), TEXT("拾取符文护符后按 C 装备。")},
        {TEXT("HEXER AIMING - move sideways to dodge the bolt"), TEXT("术士已锁定射线，向两侧闪避！")},
        {TEXT("Return to camp to manage talents and supplies"), TEXT("请回到营地管理天赋与补给。")},
        {TEXT("Could not save camp supply purchase. Try again."), TEXT("补给购买保存失败，金币与库存未变动。可以重试。")},
        {TEXT("Cannot prepare: check stash, class or carry limit"), TEXT("无法准备：请检查库存、职业和携带上限。")},
        {TEXT("Vitality permanently upgraded"), TEXT("永久生命天赋已升级。")},
        {TEXT("Might permanently upgraded"), TEXT("永久攻击天赋已升级。")},
        {TEXT("Cannot upgrade: check banked runes or rank cap"), TEXT("无法升级：已存符文不足或天赋已满级。")}
    };
    if (const FString* Localized = Messages.Find(Message)) return *Localized;
    if (Message.StartsWith(TEXT("Collected ")))
    {
        TArray<FString> Parts; Message.ParseIntoArrayWS(Parts);
        if (Parts.Num() == 3) return FString::Printf(TEXT("获得 %s × %s"), *ItemName(FName(*Parts[2])), *Parts[1]);
    }
    if (Message == TEXT("Recovered the previous valid profile backup.")) return TEXT("已从上一份有效存档恢复进度。");
    if (Message.Contains(TEXT("Profile"))) return TEXT("存档读取失败或数据不兼容，原存档未被覆盖。");
    if (Message.Contains(TEXT("overflow"))) return TEXT("存档数值超出范围，结算已锁定。");
    if (Message.Contains(TEXT("save")) || Message.Contains(TEXT("Save"))) return TEXT("保存未完成。请重试当前操作；尚未提交的扣除不会生效。");
    if (Message.StartsWith(TEXT("Cannot deploy"))) return TEXT("无法出发：请检查携带物品、职业、空背包与容量。");
    if (Message.Contains(TEXT("Invalid stash quantity"))) return TEXT("仓库数量异常，结算已锁定。");
    return Message;
}

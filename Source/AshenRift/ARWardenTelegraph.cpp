#include "ARWardenTelegraph.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

bool FARWardenFootprint::Contains2D(const FVector& Point) const
{
    const FVector Offset = Point - Center;
    const float DistanceSquared = Offset.SizeSquared2D();
    if (DistanceSquared > FMath::Square(Radius)) return false;
    const float MinDot = FMath::Cos(FMath::DegreesToRadians(HalfAngle));
    return HalfAngle >= 180.f || DistanceSquared <= SMALL_NUMBER ||
        FVector::DotProduct(Forward, Offset.GetSafeNormal2D()) >= MinDot;
}

UARWardenTelegraph::UARWardenTelegraph(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    SetAbsolute(true, true, true);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetVisibility(false);
    TranslucencySortPriority = 2;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Game/AshenRift/Materials/M_ARWardenTelegraph.M_ARWardenTelegraph"));
    if (Material.Succeeded()) SetMaterial(0, Material.Object);
}

bool UARWardenTelegraph::Show(const FARWardenFootprint& Footprint, const FLinearColor& Color, const AActor* Player)
{
    if (!WarningMaterial)
    {
        auto* Material = GetMaterial(0);
        if (!Material) return false;
        WarningMaterial = UMaterialInstanceDynamic::Create(Material, this);
        SetMaterial(0, WarningMaterial);
    }

    SetWorldLocationAndRotation(Footprint.Center, FRotator::ZeroRotator);
    const float Radius = Footprint.Radius;
    const float HalfAngle = Footprint.HalfAngle;
    const int32 Segments = FMath::CeilToInt(HalfAngle * 2.f / 5.f);
    const float Inner = Radius - 13.f;
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colors;
    FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(ARWardenWarningFloor), false, GetOwner());
    FloorQuery.AddIgnoredActor(Player);

    const auto AddVertex = [&](const FVector& Offset, float Opacity)
    {
        const FVector Center = Footprint.Center + Offset;
        FHitResult Ground;
        // KayKit's non-colliding floor tiles rise above the walkable surface.
        float Lift = 12.f;
        if (GetWorld()->LineTraceSingleByChannel(Ground, Center + FVector(0, 0, 75), Center - FVector(0, 0, 70),
            ECC_Visibility, FloorQuery) && Ground.ImpactNormal.Z > .55f)
            Lift += Ground.ImpactPoint.Z - Center.Z;
        const int32 Index = Vertices.Add(Offset + FVector(0, 0, Lift));
        UV.Emplace(Offset.Size2D() / Radius, 0.f);
        Colors.Emplace(Opacity, 0.f, 0.f, 1.f);
        return Index;
    };
    const auto Triangle = [&Indices](int32 A, int32 B, int32 C) { Indices.Append({A, B, C}); };
    const int32 Origin = AddVertex(FVector::ZeroVector, .16f);
    for (int32 Index = 0; Index <= Segments; ++Index)
    {
        const float Angle = FMath::Lerp(-HalfAngle, HalfAngle, float(Index) / Segments);
        const FVector Direction = Footprint.Forward.RotateAngleAxis(Angle, FVector::UpVector);
        const int32 Fill = AddVertex(Direction * Inner, .16f);
        const int32 Rim = AddVertex(Direction * Inner, .85f);
        const int32 Edge = AddVertex(Direction * Radius, .85f);
        if (Index == 0) continue;
        Triangle(Origin, Fill - 3, Fill);
        Triangle(Rim - 3, Edge - 3, Rim);
        Triangle(Edge - 3, Edge, Rim);
    }
    if (HalfAngle < 180.f)
    {
        // Keep both straight edges inside the same sector used for the hit.
        const float LineAngle = FMath::RadiansToDegrees(FMath::Atan2(13.f, Inner));
        for (float Sign : {-1.f, 1.f})
        {
            const int32 Tip = AddVertex(FVector::ZeroVector, .8f);
            const int32 Side = AddVertex(Footprint.Forward.RotateAngleAxis(Sign * HalfAngle, FVector::UpVector) * Radius, .85f);
            const int32 Inside = AddVertex(Footprint.Forward.RotateAngleAxis(Sign * (HalfAngle - LineAngle), FVector::UpVector) * Inner, .85f);
            Triangle(Tip, Side, Inside);
        }
    }

    CreateMeshSection_LinearColor(0, Vertices, Indices, {}, UV, Colors, {}, false);
    WarningMaterial->SetVectorParameterValue(TEXT("Tint"), Color);
    SetProgress(0.f);
    SetVisibility(true);
    return true;
}

void UARWardenTelegraph::SetProgress(float Progress)
{
    if (WarningMaterial) WarningMaterial->SetScalarParameterValue(TEXT("Progress"), FMath::Clamp(Progress, 0.f, 1.f));
}

void UARWardenTelegraph::Hide()
{
    SetVisibility(false);
}

#include "ARMageEffects.h"
#include "ARSpellMesh.h"

#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

using ARSpellMesh::Alpha;
using ARSpellMesh::FMesh;

namespace
{
    const FVector X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
}

AARMageEffect::AARMageEffect()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Shape = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SpellPattern"));
    ARSpellMesh::Configure(*Shape, RootComponent);

    Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("SpellGlow"));
    Light->SetupAttachment(RootComponent);
    Light->SetCastShadows(false);
    Light->SetAttenuationRadius(260.f);
    Light->SetIntensity(0.f);
}

FLinearColor AARMageEffect::Tint(bool bHeavy)
{
    return bHeavy ? FLinearColor(.39f, .075f, 1.f) : FLinearColor(.025f, .65f, 1.f);
}

AARMageEffect* AARMageEffect::Spawn(const UObject* Context, EARMageEffect Kind, bool bHeavy,
    FVector Location, FRotator Rotation, float Radius, float FloorOffset)
{
    const FTransform Transform(Rotation, Location);
    auto* VFX = Context->GetWorld()->SpawnActorDeferred<AARMageEffect>(StaticClass(), Transform);
    if (!VFX) return nullptr;
    VFX->Effect = Kind;
    VFX->bHeavySpell = bHeavy;
    VFX->DamageRadius = Radius;
    VFX->GroundZ = FloorOffset;
    UGameplayStatics::FinishSpawningActor(VFX, Transform);
    return VFX;
}

void AARMageEffect::BeginPlay()
{
    Super::BeginPlay();
    Light->SetLightColor(Tint(bHeavySpell));
    if (Effect == EARMageEffect::Charge)
    {
        // The caster supplies animation progress and clears interrupted windups.
        SetActorTickEnabled(false);
        SetLifeSpan(1.2f);
        return;
    }
    Duration = Effect == EARMageEffect::Release ? .20f : bHeavySpell ? .48f : .28f;
    SetLifeSpan(Duration + .02f);
    DrawPulse(0.f);
}

void AARMageEffect::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;
    DrawPulse(FMath::Clamp(Age / Duration, 0.f, 1.f));
}

void AARMageEffect::SetCharge(float Progress, FVector Floor, FVector Hand)
{
    Progress = FMath::Clamp(Progress, 0.f, 1.f);
    SetActorLocation(Floor);
    const FVector Orb = Hand - Floor;
    const float Radius = (bHeavySpell ? 110.f : 54.f) * FMath::Lerp(.72f, 1.f, Progress);
    const FLinearColor Color = Tint(bHeavySpell);
    FMesh Mesh;
    Mesh.Arc(FVector::ZeroVector, X, Y, Radius + 1.5f, bHeavySpell ? 7.f : 4.f, 0.f, 360.f,
        Alpha(FLinearColor(.065f, .025f, .19f), .80f));
    Mesh.Arc(Z * .4f, X, Y, Radius, 3.3f, 0.f, 360.f, Alpha(Color, .6f + Progress * .35f));
    Mesh.Arc(Z * .4f, X, Y, Radius * .84f, 5.5f, 0.f, 360.f * Progress,
        Alpha(bHeavySpell ? FLinearColor(.68f, .24f, 1.f) : Color, .93f));
    const int32 Marks = bHeavySpell ? 12 : 6;
    for (int32 Index = 0; Index < Marks; ++Index)
    {
        const float Segment = 360.f / Marks;
        const float Angle = Index * Segment - Progress * 100.f;
        Mesh.Arc(Z * 1.5f, X, Y, Radius + 10.f, 4.f, Angle, Angle + Segment * .48f, Alpha(Color, .61f));
        const FVector Direction = X.RotateAngleAxis(Angle, Z);
        const FVector Start = Orb + Direction * FMath::Lerp(bHeavySpell ? 62.f : 31.f, 8.f, Progress) +
            Z * (12.f + 11.f * FMath::Sin(Index * 2.3f));
        Mesh.Streak(Start, Orb, Z, bHeavySpell ? 2.8f : 1.6f, Alpha(Color, .72f), 0.f);
    }
    const float Focus = bHeavySpell ? 27.f : 15.f;
    Mesh.Arc(Orb, Y, Z, Focus, 3.f, Progress * 130.f, Progress * 130.f + 238.f, Alpha(Color, .90f));
    Mesh.Arc(Orb, X, Z, Focus * .78f, 2.f, -Progress * 120.f, 235.f - Progress * 120.f,
        Alpha(FLinearColor(.55f, .9f, 1.f), .65f));
    Mesh.Draw(*Shape);
    Light->SetRelativeLocation(Orb);
    Light->SetIntensity((bHeavySpell ? 510.f : 240.f) * Progress);
}

void AARMageEffect::DrawPulse(float Progress)
{
    const float Fade = (1.f - Progress) * (1.f - Progress);
    const float Travel = 1.f - FMath::Square(1.f - Progress);
    const bool bRelease = Effect == EARMageEffect::Release;
    const bool bBurst = !bRelease && DamageRadius > 0.f;
    const FLinearColor Color = Tint(bHeavySpell);
    const float Span = bRelease ? (bHeavySpell ? 59.f : 36.f) : (bHeavySpell ? 121.f : 59.f);
    FMesh Mesh;
    if (bBurst)
    {
        const FVector Floor = FVector(0, 0, GroundZ);
        const float Wave = DamageRadius * FMath::Lerp(.16f, 1.f, Travel);
        Mesh.Arc(Floor, X, Y, Wave + 2.f, 12.f, 0.f, 360.f,
            Alpha(FLinearColor(.095f, .025f, .28f), .88f * (1.f - Progress)));
        Mesh.Arc(Floor + Z * .7f, X, Y, Wave, 6.f, 0.f, 360.f, Alpha(Color, FMath::Min(1.f, 1.45f * (1.f - Progress))));
        Mesh.Arc(Floor + Z * 2, X, Y, Wave * .79f, 3.f, 0.f, 360.f, Alpha(Color, Fade * .7f));
        for (int32 Index = 0; Index < 12; ++Index)
        {
            const float Angle = Index * 30.f;
            Mesh.Arc(Floor, X, Y, DamageRadius, 3.f, Angle, Angle + 14.f, Alpha(Color, .85f * (1.f - Progress)));
        }
    }
    else
    {
        const float Ring = FMath::Lerp(8.f, Span, Travel);
        const FVector Center = bRelease ? X * Travel * 38.f : FVector::ZeroVector;
        Mesh.Arc(Center, Y, Z, Ring, 3.4f, 0.f, 360.f, Alpha(Color, Fade * .93f));
        Mesh.Arc(Center, Y, Z, Ring * .72f, 2.f, Progress * 150.f, Progress * 150.f + 220.f,
            Alpha(FLinearColor(.62f, .93f, 1.f), Fade * .68f));
    }
    const int32 Motes = bHeavySpell ? 16 : 8;
    for (int32 Index = 0; Index < Motes; ++Index)
    {
        const float Angle = Index * 360.f / Motes;
        const FVector Direction = (bRelease ? Y.RotateAngleAxis(Angle, X) + X * .7f :
            X.RotateAngleAxis(Angle, Z) + Z * (.28f + .11f * (Index % 5))).GetSafeNormal();
        const FVector Head = Direction * Span * FMath::Lerp(.15f, .98f, Travel);
        const FVector Side = FVector::CrossProduct(Direction, bRelease ? X : Z).GetSafeNormal();
        Mesh.Streak(Head, Head - Direction * (bHeavySpell ? 23.f : 14.f), Side, bHeavySpell ? 3.f : 2.f,
            Alpha(Index % 3 ? Color : FLinearColor(.76f, .94f, 1.f), Fade), 0.f);
    }
    Mesh.Draw(*Shape);
    Light->SetIntensity((bHeavySpell ? 940.f : 440.f) * Fade);
}

void AARMageEffect::DrawTrail(UProceduralMeshComponent& Mesh, bool bHeavy, float Distance, float Age)
{
    const float Length = FMath::Min(Distance, bHeavy ? 255.f : 145.f);
    const FLinearColor Color = Tint(bHeavy);
    FMesh Pattern;
    for (const FVector& Side : {Y, Z})
    {
        const float Width = bHeavy ? 27.f : 14.f;
        Pattern.Streak(X * 2.f, -X * Length, Side, Width, Alpha(Color, .26f), 0.f);
        Pattern.Streak(X * 3.f, -X * Length, Side, Width * .25f, Alpha(Color, .88f), 0.f);
    }
    const float Spin = Age * (bHeavy ? 570.f : 350.f);
    const float Orbit = bHeavy ? 37.f : 20.f;
    Pattern.Arc(X * 3.f, Y, Z, Orbit, 3.f, Spin, Spin + 122.f, Alpha(Color, .82f));
    Pattern.Arc(X * -4.f, Y, Z, Orbit * .85f, 2.f, Spin + 169.f, Spin + 285.f, Alpha(Color, .65f));
    if (bHeavy && Length > 0.f)
    {
        for (float Sign : {-1.f, 1.f})
        {
            FVector Last = FVector::ZeroVector;
            for (int32 Segment = 0; Segment <= 12; ++Segment)
            {
                const float Fraction = Segment / 12.f;
                const FVector Center = -X * Length * Fraction +
                    Y.RotateAngleAxis(Spin - Fraction * 390.f, X) * Sign * Orbit * (1.f - .65f * Fraction);
                if (Segment > 0)
                {
                    const float Fade = 1.f - Fraction;
                    const FVector Side = FVector::CrossProduct(Last - Center, X).GetSafeNormal();
                    Pattern.Streak(Last, Center, Side, 3.5f, Alpha(Color, .20f + Fade * .75f), Fade * .72f);
                }
                Last = Center;
            }
        }
    }
    Pattern.Draw(Mesh);
}

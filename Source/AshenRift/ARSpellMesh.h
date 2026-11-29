#pragma once

#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace ARSpellMesh
{
    inline void Configure(UProceduralMeshComponent& Mesh, USceneComponent* Parent)
    {
        Mesh.SetupAttachment(Parent);
        Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh.SetCanEverAffectNavigation(false);
        Mesh.SetCastShadow(false);
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
            TEXT("/Game/AshenRift/Materials/M_ARMageVFX.M_ARMageVFX"));
        Mesh.SetMaterial(0, Material.Object);
    }

    struct FMesh
    {
        TArray<FVector> Positions;
        TArray<int32> Indices;
        TArray<FLinearColor> Colors;

        void Quad(FVector A, FVector B, FVector C, FVector D, FLinearColor Start, FLinearColor End)
        {
            const int32 First = Positions.Num();
            Positions.Append({A, B, C, D});
            Indices.Append({First, First + 1, First + 2, First, First + 2, First + 3});
            Colors.Append({Start, Start, End, End});
        }

        void Arc(FVector Center, FVector U, FVector V, float Radius, float Width,
            float From, float To, FLinearColor Tint)
        {
            const int32 Segments = FMath::Max(1, FMath::CeilToInt((To - From) / 10.f));
            FVector Previous = FVector::ZeroVector;
            for (int32 Segment = 0; Segment <= Segments; ++Segment)
            {
                const float Angle = FMath::DegreesToRadians(FMath::Lerp(From, To, float(Segment) / Segments));
                const FVector Along = U * FMath::Cos(Angle) + V * FMath::Sin(Angle);
                if (Segment > 0)
                    Quad(Center + (Radius - Width) * Previous, Center + Radius * Previous,
                        Center + Radius * Along, Center + (Radius - Width) * Along, Tint, Tint);
                Previous = Along;
            }
        }

        void Streak(FVector From, FVector To, FVector Side, float Width, FLinearColor Tint, float EndAlpha)
        {
            const FVector Offset = Side * Width;
            FLinearColor End = Tint;
            End.A = EndAlpha;
            Quad(From - Offset, From + Offset, To + Offset * .4f, To - Offset * .4f, Tint, End);
        }

        void Draw(UProceduralMeshComponent& Target) const
        {
            const auto* Existing = Target.GetProcMeshSection(0);
            // Every quad has the same index layout, so a stable vertex count can update in place.
            if (Existing && Existing->ProcVertexBuffer.Num() == Positions.Num())
                Target.UpdateMeshSection_LinearColor(0, Positions, {}, {}, Colors, {});
            else
                Target.CreateMeshSection_LinearColor(0, Positions, Indices, {}, {}, Colors, {}, false);
        }
    };

    inline FLinearColor Alpha(FLinearColor Color, float Opacity)
    {
        Color.A = FMath::Clamp(Opacity, 0.f, 1.f);
        return Color;
    }
}

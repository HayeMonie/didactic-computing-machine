#include "BogWorkshopSkin.h"

#include "Brushes/SlateColorBrush.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"

namespace BogWorkshopSkin
{
namespace
{
struct FArtInfo
{
    const TCHAR* Name;
    FVector2D Size;
    FMargin Caps = FMargin(0);
};

const FArtInfo ArtInfo[] = {
    {TEXT("Backdrop"), {1600, 900}},
    {TEXT("Panel"), {336, 240}, {10, 11, 78, 11}},
    {TEXT("PanelFocus"), {336, 240}, {10, 11, 78, 11}},
    {TEXT("Button"), {164, 36}, {8, 6, 8, 6}},
    {TEXT("ButtonHover"), {164, 36}, {8, 6, 8, 6}},
    {TEXT("ButtonDown"), {164, 36}, {8, 6, 8, 6}},
    {TEXT("Primary"), {250, 36}, {8, 6, 8, 6}},
    {TEXT("Tab"), {106, 36}, {9, 6, 16, 6}},
    {TEXT("TabSelected"), {106, 36}, {9, 6, 16, 6}},
    {TEXT("Field"), {240, 36}, {5, 5, 5, 5}},
    {TEXT("HudFrame"), {480, 96}, {18, 12, 18, 12}},
    {TEXT("Roster"), {336, 500}, {10, 11, 56, 11}},
    {TEXT("RosterRow"), {302, 33}},
    {TEXT("RosterSelected"), {302, 31}, {9, 5, 9, 5}},
    {TEXT("ProgressTrack"), {400, 8}},
    {TEXT("ProgressFill"), {400, 8}},
};
static_assert(UE_ARRAY_COUNT(ArtInfo) == int32(EArt::Count));

struct FArtResource
{
    TStrongObjectPtr<UTexture2D> Texture;
    FSlateBrush Brush;
    bool bRequested = false;
};

FArtResource& Resource(EArt Art)
{
    static FArtResource Resources[int32(EArt::Count)];
    FArtResource& Resource = Resources[int32(Art)];
    if (!Resource.bRequested)
    {
        Resource.bRequested = true;
        const auto& Info = ArtInfo[int32(Art)];
        const FString Path = FPaths::ProjectContentDir() / TEXT("WorkshopUI") / (FString(Info.Name) + TEXT(".png"));
        Resource.Texture.Reset(FImageUtils::ImportFileAsTexture2D(Path));
        if (Resource.Texture.IsValid())
        {
            Resource.Brush.SetResourceObject(Resource.Texture.Get());
            Resource.Brush.SetImageSize(Info.Size);
            Resource.Brush.Margin = FMargin(Info.Caps.Left / Info.Size.X, Info.Caps.Top / Info.Size.Y,
                Info.Caps.Right / Info.Size.X, Info.Caps.Bottom / Info.Size.Y);
            Resource.Brush.DrawAs = Info.Caps == FMargin(0) ? ESlateBrushDrawType::Image : ESlateBrushDrawType::Box;
        }
        else
        {
            Resource.Brush = FSlateColorBrush(Art == EArt::Backdrop ? Shade : FLinearColor(.035f, .054f, .070f));
        }
    }
    return Resource;
}
}

const FSlateBrush* Brush(EArt Art)
{
    return &Resource(Art).Brush;
}

const FButtonStyle* Button(bool bPrimary)
{
    static const FButtonStyle Standard = FButtonStyle()
        .SetNormal(*Brush(EArt::Button)).SetHovered(*Brush(EArt::ButtonHover))
        .SetPressed(*Brush(EArt::ButtonDown))
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
    static const FButtonStyle Main = FButtonStyle(Standard).SetNormal(*Brush(EArt::Primary));
    return bPrimary ? &Main : &Standard;
}

const FEditableTextBoxStyle* Field()
{
    static const auto Style = FEditableTextBoxStyle(FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox"))
        .SetBackgroundImageNormal(*Brush(EArt::Field))
        .SetBackgroundImageHovered(*Brush(EArt::Tab))
        .SetBackgroundImageFocused(*Brush(EArt::TabSelected))
        .SetBackgroundImageReadOnly(*Brush(EArt::Field))
        .SetPadding(FMargin(6, 4))
        .SetForegroundColor(Paper).SetFocusedForegroundColor(Paper).SetReadOnlyForegroundColor(Muted);
    return &Style;
}

void Draw(UCanvas& Canvas, EArt Art, const FBox2D& Box, float Scale, FLinearColor Base)
{
    const FVector2D Size = Box.GetSize();
    if (Size.X <= 0 || Size.Y <= 0) return;
    const auto* Texture = Resource(Art).Texture.Get();
    const FTexture* TextureResource = Texture ? Texture->GetResource() : nullptr;
    if (Base.A > 0)
    {
        FCanvasTileItem Backing(Box.Min, Size, Base);
        Backing.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Backing);
    }
    if (!TextureResource) return;

    const auto Tile = [&](FVector2D Offset, FVector2D Extent, FVector2D UV0, FVector2D UV1)
    {
        if (Extent.X <= 0 || Extent.Y <= 0) return;
        FCanvasTileItem Item(Box.Min + Offset, TextureResource, Extent, UV0, UV1, FLinearColor::White);
        Item.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Item);
    };
    const auto& Info = ArtInfo[int32(Art)];
    const FMargin Caps = Info.Caps;
    if (Caps == FMargin(0))
    {
        Tile(FVector2D::ZeroVector, Size, FVector2D::ZeroVector, FVector2D(1, 1));
        return;
    }

    // Keep corners proportional to the HUD scale even on unusually small viewports.
    const double SX = FMath::Min<double>(Scale, Size.X / (Caps.Left + Caps.Right));
    const double SY = FMath::Min<double>(Scale, Size.Y / (Caps.Top + Caps.Bottom));
    const double X[] = {0, Caps.Left * SX, Size.X - Caps.Right * SX, Size.X};
    const double Y[] = {0, Caps.Top * SY, Size.Y - Caps.Bottom * SY, Size.Y};
    const double U[] = {0, Caps.Left / Info.Size.X, 1 - Caps.Right / Info.Size.X, 1};
    const double V[] = {0, Caps.Top / Info.Size.Y, 1 - Caps.Bottom / Info.Size.Y, 1};
    for (int32 Row = 0; Row < 3; ++Row)
        for (int32 Col = 0; Col < 3; ++Col)
            Tile({X[Col], Y[Row]}, {X[Col + 1] - X[Col], Y[Row + 1] - Y[Row]},
                {U[Col], V[Row]}, {U[Col + 1], V[Row + 1]});
}
}

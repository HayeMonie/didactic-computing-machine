#pragma once

#include "CoreMinimal.h"

class UCanvas;
struct FButtonStyle;
struct FEditableTextBoxStyle;
struct FSlateBrush;

namespace BogWorkshopSkin
{
enum class EArt : uint8
{
    Backdrop,
    Panel,
    PanelFocus,
    Button,
    ButtonHover,
    ButtonDown,
    Primary,
    Tab,
    TabSelected,
    Field,
    HudFrame,
    Roster,
    RosterRow,
    RosterSelected,
    ProgressTrack,
    ProgressFill,
    Count
};

inline const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(232, 240, 246));
inline const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(166, 187, 201));
inline const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(155, 235, 132));
inline const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255, 193, 99));
inline const FLinearColor Shade(.008f, .014f, .021f, .98f);
inline const FLinearColor HudShade(.009f, .016f, .024f, .94f);

const FSlateBrush* Brush(EArt Art);
const FButtonStyle* Button(bool bPrimary = false);
const FEditableTextBoxStyle* Field();
void Draw(UCanvas& Canvas, EArt Art, const FBox2D& Box, float Scale,
    FLinearColor Base = FLinearColor::Transparent);
}

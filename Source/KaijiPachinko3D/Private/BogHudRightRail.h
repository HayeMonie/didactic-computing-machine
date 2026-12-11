#pragma once

#include "CoreMinimal.h"

// Use the same palette bounds for the Canvas and mouse input.
struct FBogHudRightRail
{
    float Scale, Gutter, X, Width, FateHeight, BelowFate, ShopScale, FirstToolY;
    float FateScale, FateRight, FateHeaderWidth;
    int32 FateCount, FateColumns;
    static constexpr int32 MaxVisibleFate=7;
    static constexpr float FateTileWidth=94.f, FateTileHeight=149.f, FateGap=6.f, FateHeaderHeight=25.f;
    static constexpr float FateTileScale=.577350269f; // Square root of 1/3: both sides scale, area is one third.
    static constexpr float ToolRowHeight=36.f;

    FBogHudRightRail(float W,float H,int32 Cards,bool bShowFate,float SkillHeight=0.f)
    {
        Scale=FMath::Clamp(H/900.f,.68f,1.55f);
        Gutter=19.f*Scale;
        Width=FMath::Min(244.f*Scale,W*.42f);
        X=W-Gutter-Width;
        FateRight=W-Gutter;
        FateCount=bShowFate?FMath::Clamp(Cards,0,MaxVisibleFate):0;
        FateColumns=FMath::Clamp(FateCount,1,4);
        const int32 Rows=FMath::DivideAndRoundUp(FateCount,FateColumns);
        const float GridWidth=FateColumns*FateTileWidth+(FateColumns-1)*FateGap;
        FateScale=FMath::Min(Scale,W*.47f/FMath::Max(GridWidth,160.f))*FateTileScale;
        FateHeaderWidth=FateCount>0?FMath::Max(GridWidth*FateScale,FMath::Min(168.f*Scale,W*.40f)):
            FMath::Min(Width,206.f*Scale);
        FateHeight=!bShowFate?0.f:FateCount==0?52.f*Scale:
            FateHeaderHeight*Scale+Rows*(FateGap+FateTileHeight)*FateScale;
        BelowFate=Gutter+(FateHeight>0.f?FateHeight+8.f*Scale:0.f);
        BelowFate+=SkillHeight*Scale;
        const float Bottom=H-52.f*Scale;
        ShopScale=FMath::Clamp((Bottom-BelowFate-5.f*Scale)/481.f,.1f,Width/244.f);
        FirstToolY=BelowFate+111.f*ShopScale;
    }

    FBox2D FateTile(int32 Index) const
    {
        const int32 Row=Index/FateColumns, Col=Index%FateColumns;
        const int32 InRow=FMath::Min(FateColumns,FateCount-Row*FateColumns);
        const FVector2D P(FateRight-((InRow-Col)*FateTileWidth+(InRow-Col-1)*FateGap)*FateScale,
            Gutter+FateHeaderHeight*Scale+(FateGap+Row*(FateTileHeight+FateGap))*FateScale);
        return FBox2D(P,P+FVector2D(FateTileWidth,FateTileHeight)*FateScale);
    }

    int32 ToolAt(float MouseX,float MouseY) const
    {
        if(MouseX<X || MouseX>=X+Width || MouseY<FirstToolY) return INDEX_NONE;
        const int32 Index=FMath::FloorToInt((MouseY-FirstToolY)/(ToolRowHeight*ShopScale));
        return Index<8?Index:INDEX_NONE;
    }
};

#pragma once
#include "CoreMinimal.h"
#include "BogRaceRoster.h"
#include "GameFramework/SaveGame.h"
#include "MarbleWorkshop.generated.h"

class UTexture2D;
class UMaterialInstanceDynamic;
class UMaterialInterface;

UENUM()
enum class EBogTrailStyle : uint8
{
    Comet,
    Helix,
    Lightning,
    Starlight,
    Crystal,
    Ripple,
    Afterimage,
    Raster,
    Feather,
    Nebula,
    Count UMETA(Hidden)
};

constexpr EBogTrailStyle BogDefaultTrailForSlot(int32 Slot)
{
    return static_cast<EBogTrailStyle>(Slot%int32(EBogTrailStyle::Starlight));
}

USTRUCT()
struct FBogMarbleStats
{
    GENERATED_BODY()
    enum E { Size, Weight, Bounce, Slick, Accel, Turn, Top, Adapt, Num };
    UPROPERTY(SaveGame) TArray<int32> Points={6,6,5,6,6,6,6,5};
    // This is a property of the legacy profile only; not a paid or assignable perk.
    bool bLegacyInertia=false;

    int Get(int I) const{return Points.IsValidIndex(I)?Points[I]:5;}
    int Total() const;
    bool Legal(bool bComplete) const;
    double Radius() const {return (9.+Get(Size)*.75)*.49;}
    double Mass() const {return .6+Get(Weight)*.12+Get(Size)*.12;}
    double Restitution() const {return .28+Get(Bounce)*.035;}
    double Friction() const {return FMath::Max(.004,.1-Get(Slick)*.008);}
    double Slope(double GravityAlong,int Surface) const;
    double Landing(double NormalSpeed,double Grade) const;
    FVector Drag(FVector Velocity) const;
    double TerrainDrag(int Surface) const;
    double WindAcceleration() const {return .49*900./Mass();}
    static int Min(int I){return I<=Weight?3:2;}
    static FBogMarbleStats Classic(int I);
    static FBogMarbleStats Preset(int I);
};

USTRUCT()
struct FBogMarbleSpec
{
    GENERATED_BODY()
    UPROPERTY(SaveGame) FGuid Id;
    UPROPERTY(SaveGame) FString Name;
    UPROPERTY(SaveGame) FString Motto;
    UPROPERTY(SaveGame) FColor Primary=FColor(117,211,198);
    UPROPERTY(SaveGame) FColor Accent=FColor(224,155,78);
    UPROPERTY(SaveGame) int32 Pattern=1;
    UPROPERTY(SaveGame) int32 Face=1;
    UPROPERTY(SaveGame) EBogTrailStyle TrailStyle=EBogTrailStyle::Comet;
    UPROPERTY(SaveGame) FBogMarbleStats Stats;
    FLinearColor RaceColor() const;
    static FBogMarbleSpec Draft(int I=0);
    static FString LimitText(const FString& Raw,int Limit);
    bool Validate(bool bComplete) const;
};

// Each installed slot remembers its last explicitly applied card. Editing a library draft
// cannot implicitly change the next race, including after a restart.
UCLASS()
class UMarbleWorkshopSave : public USaveGame
{
    GENERATED_BODY()
public:
    static constexpr int Budget=46, Capacity=12, Lanes=BogRunnerCount, Version=1;
    UPROPERTY(SaveGame) int32 Schema=Version;
    UPROPERTY(SaveGame) TArray<FBogMarbleSpec> Library;
    UPROPERTY(SaveGame) TArray<FBogMarbleSpec> Slots;
    UPROPERTY(SaveGame) bool bWorkshopPhysics=false;
    bool bEphemeral=false;

    void Repair();
    bool Apply(int Slot,const FBogMarbleSpec& Spec);
    bool CanUsePerformance() const;
    int Index(FGuid Id) const;
    bool Remove(FGuid Id);
    static UMarbleWorkshopSave* Open();
    bool Write();
};

namespace BogMarblePaint
{
    UTexture2D* Bake(const FBogMarbleSpec& Spec);
    void Apply(UMaterialInstanceDynamic* Mat,UTexture2D* Texture);
    UMaterialInterface* Material();
}

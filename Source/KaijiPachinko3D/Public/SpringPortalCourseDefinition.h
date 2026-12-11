#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SpringPortalCourseDefinition.generated.h"

UCLASS(BlueprintType)
class USpringPortalCourseDefinition final : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Identity") FName ModuleId=TEXT("CrownFinale.DowndraftSpringPortal");
    UPROPERTY(EditAnywhere, Category="Identity") FText DisplayName=NSLOCTEXT("CourseModules","CrownFinaleDowndraftSpringPortal","王冠终盘 · 下吹风扇强簧传送槽");
    UPROPERTY(EditAnywhere, Category="Placement", meta=(ClampMin="0.55", ClampMax="0.68")) double RaceScale=.65;
    UPROPERTY(EditAnywhere, Category="Placement") double IntakeHeight=227.;
    UPROPERTY(EditAnywhere, Category="Portals") FVector2D Entrance={0.,176.};
    UPROPERTY(EditAnywhere, Category="Portals") FVector2D Exit={0.,-258.};
    UPROPERTY(EditAnywhere, Category="Portals", meta=(ClampMin="15", ClampMax="40")) double PortalHalfSize=15.;
    UPROPERTY(EditAnywhere, Category="Springs", meta=(ClampMin="0")) double SpringBoost=560.;
    UPROPERTY(EditAnywhere, Category="Wind") TArray<double> FanPositions={-126.,-87.,-47.,47.,87.,126.};
    UPROPERTY(EditAnywhere, Category="Wind", meta=(ClampMin="0")) double WindStrength=430.;
};

#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "PachinkoMaterialCommandlet.generated.h"

UCLASS()
class UPachinkoMaterialCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UPachinkoMaterialCommandlet();
    virtual int32 Main(const FString& Params) override;
};

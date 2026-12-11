#pragma once
#include "ProceduralMeshComponent.h"
#include "Misc/Crc.h"
#include "BogRoadMesh.generated.h"

// UE 5.9 keys a procedural body's cooked triangles separately from its simple collision.
// Two course revisions must not share a key just because their convex data is both empty.
UCLASS()
class UBogRoadMesh final : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    virtual void GetMeshId(FString& Out) override
    {
        uint32 crc=0;
        for(int32 s=0;s<GetNumSections();++s)
        {
            auto* sec=GetProcMeshSection(s);
            if(!sec || !sec->bEnableCollision)continue;
            for(const FProcMeshVertex& vertex:sec->ProcVertexBuffer)
                crc=FCrc::MemCrc32(&vertex.Position,sizeof(vertex.Position),crc);
            crc=FCrc::MemCrc32(sec->ProcIndexBuffer.GetData(),sec->ProcIndexBuffer.Num()*sizeof(uint32),crc);
        }
        Out=FString::Printf(TEXT("BogCorridor_tri_%08x"),crc);
    }
};
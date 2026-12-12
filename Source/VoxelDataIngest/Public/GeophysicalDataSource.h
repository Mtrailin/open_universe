// GeophysicalDataSource.h
#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "GeophysicalDataSource.generated.h"

UENUM(BlueprintType)
enum class EGeophysicalVariable : uint8
{
    MagneticTotalField,
    MagneticAnomaly,
    GravityFreeAir,
    GravityBouguer,
    GravityIsostatic,
    Radiometric,
    Custom
};

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Geophysical (Magnetic / Gravity)"))
class VOXELDATAINGEST_API UGeophysicalDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    UGeophysicalDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geophysical")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geophysical")
    TArray<EGeophysicalVariable> VariablesToLoad;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geophysical")
    bool bApplyReductionToPole = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geophysical")
    FString TargetCRS = TEXT("EPSG:3857");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geophysical")
    float NoDataValue = -9999.0f;

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;
};

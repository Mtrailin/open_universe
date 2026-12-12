// BathymetryDataSource.h
#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "BathymetryDataSource.generated.h"

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Bathymetry"))
class VOXELDATAINGEST_API UBathymetryDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    UBathymetryDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bathymetry")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bathymetry")
    FString TargetCRS = TEXT("EPSG:3857");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bathymetry")
    FString VerticalDatum = TEXT("MSL");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bathymetry")
    float NoDataValue = -9999.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bathymetry")
    bool bConvertToNegativeDepth = true;

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;
};

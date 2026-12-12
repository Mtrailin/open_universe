// SatelliteDataSource.h
#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "SatelliteDataSource.generated.h"

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Satellite Data Source"))
class VOXELDATAINGEST_API USatelliteDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    USatelliteDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Satellite")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Satellite")
    FString BandMapping = TEXT("B4,B3,B2");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Satellite")
    FString ElevationPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Satellite")
    FString TargetCRS = TEXT("EPSG:3857");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Satellite")
    float MaxNativeResolution = 0.5f;

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;
};

// ElevationDataSource.h
//
// REPLACEMENT for Source/VoxelWorldCore/Public/UElevationDataSource.h.
// The only change from the repo version: LoadGeoTIFFRegion is now
// declared. The repo's ElevationDataSource.cpp calls it, but the header
// never declares it, so the module does not compile as-is. Everything
// else is unchanged.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "ElevationDataSource.generated.h"

UENUM(BlueprintType)
enum class EElevationType : uint8
{
    DEM,    // Digital Elevation Model (bare earth)
    DSM,    // Digital Surface Model (includes buildings/trees)
    DTM,    // Digital Terrain Model
    Mixed
};

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Elevation (DEM/DSM/DTM)"))
class VOXELDATAINGEST_API UElevationDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    UElevationDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevation")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevation")
    EElevationType ElevationType = EElevationType::DEM;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevation")
    FString TargetCRS = TEXT("EPSG:3857");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevation")
    float NoDataValue = -9999.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevation")
    bool bFillNoData = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevation")
    float VerticalScale = 1.0f;          // useful for exaggeration

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;

private:
    // Load the .vhf heightfield at DataPath and voxelize the part of it
    // covered by Bounds at the requested Resolution. DataPath must point
    // to a .vhf file produced by tools/preprocess.py (not a raw GeoTIFF);
    // see BRIDGE_README.md. Returns an empty packet (not null) when the
    // region holds no data.
    UVoxelDataPacket* LoadGeoTIFFRegion(const FBox& Bounds, float Resolution) const;
};

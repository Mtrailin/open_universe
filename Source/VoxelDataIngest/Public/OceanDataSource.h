// OceanDataSource.h
#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "OceanDataSource.generated.h"

UENUM(BlueprintType)
enum class EOceanVariable : uint8
{
    SeaSurfaceTemperature,
    Salinity,
    CurrentU,
    CurrentV,
    WaveHeight,
    WaveDirection,
    WavePeriod,
    SeaIceConcentration,
    Chlorophyll,
    Custom
};

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Ocean / Sea Surface"))
class VOXELDATAINGEST_API UOceanDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    UOceanDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
    TArray<EOceanVariable> VariablesToLoad;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
    bool bRealtimeStreaming = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean", meta = (EditCondition = "bRealtimeStreaming"))
    float UpdateIntervalSeconds = 3600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
    FString TargetCRS = TEXT("EPSG:3857");

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;
};

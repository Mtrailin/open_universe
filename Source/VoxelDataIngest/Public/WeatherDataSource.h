// WeatherDataSource.h
#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "WeatherDataSource.generated.h"

UENUM(BlueprintType)
enum class EWeatherVariable : uint8
{
    Temperature,
    Humidity,
    Pressure,
    WindU,
    WindV,
    WindW,
    Precipitation,
    CloudCover,
    CloudWater,
    Visibility,
    RadarReflectivity,
    Custom
};

UENUM(BlueprintType)
enum class EWeatherDataFormat : uint8
{
    GRIB2,
    NetCDF,
    HDF5,
    CustomBinary,
    RealtimeAPI
};

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Weather / Atmosphere"))
class VOXELDATAINGEST_API UWeatherDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    UWeatherDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather")
    EWeatherDataFormat Format = EWeatherDataFormat::GRIB2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather")
    TArray<EWeatherVariable> VariablesToLoad;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather")
    TArray<float> VerticalLevels;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Time")
    bool bUseLatestAvailable = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Time", meta = (EditCondition = "!bUseLatestAvailable"))
    FDateTime SpecificForecastTime;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Time")
    float ForecastHorizonHours = 24.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Realtime")
    bool bRealtimeStreaming = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Realtime", meta = (EditCondition = "bRealtimeStreaming"))
    float UpdateIntervalSeconds = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather")
    bool bTrilinearInterpolation = true;

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;

    UFUNCTION(BlueprintCallable, Category = "Weather")
    void ForceRefresh();

protected:
    FTimerHandle RealtimeTimerHandle;
};

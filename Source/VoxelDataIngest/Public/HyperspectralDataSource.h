// HyperspectralDataSource.h
#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "HyperspectralDataSource.generated.h"

UCLASS(Blueprintable, EditInlineNew, meta = (DisplayName = "Hyperspectral"))
class VOXELDATAINGEST_API UHyperspectralDataSource : public UVoxelDataSourceBase
{
    GENERATED_BODY()

public:
    UHyperspectralDataSource();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hyperspectral")
    FString DataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hyperspectral")
    TArray<int32> BandsToLoad;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hyperspectral")
    bool bNormalizeBands = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hyperspectral")
    bool bGenerateFalseColor = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hyperspectral")
    FString TargetCRS = TEXT("EPSG:3857");

    virtual TFuture<UVoxelDataPacket*> LoadRegionAsync(const FVoxelLoadRequest& Request) override;
    virtual bool CanProvideData(const FBox& WorldBounds) const override;
};

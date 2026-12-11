// VoxelWorldSubsystem.cpp
//
// UVoxelWorldSubsystem implementation. See VoxelWorldSubsystem.h.
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "VoxelWorldSubsystem.h"
#include "VoxelWorldActor.h"
#include "VoxelVolumeComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AVoxelWorldActor* UVoxelWorldSubsystem::GetVoxelWorldActor()
{
    UWorld* World = GetWorld();
    if (!World) return nullptr;

    for (TActorIterator<AVoxelWorldActor> It(World); It; ++It)
    {
        return *It;
    }

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    return World->SpawnActor<AVoxelWorldActor>(AVoxelWorldActor::StaticClass(),
                                               FVector::ZeroVector, FRotator::ZeroRotator, Params);
}

UVoxelVolumeComponent* UVoxelWorldSubsystem::GetVolumeComponent()
{
    AVoxelWorldActor* Actor = GetVoxelWorldActor();
    return Actor ? Actor->Volume : nullptr;
}

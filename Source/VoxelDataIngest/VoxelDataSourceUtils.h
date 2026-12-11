// VoxelDataSourceUtils.h
//
// MISSING HEADER. Every VoxelDataIngest .cpp includes this file and calls
// RunLoadAsync(), but no VoxelDataSourceUtils.h exists anywhere in the
// repo (only VoxelDataSourceUtils.cpp). The module does not compile as-is.
// Drop this file next to VoxelDataSourceUtils.cpp.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"

class UVoxelDataPacket;

/**
 * Run a load function on the thread pool and return its future.
 * The load function must return a UVoxelDataPacket* (possibly an empty
 * packet when the requested region holds no data). The caller owns the
 * returned packet.
 */
TFuture<UVoxelDataPacket*> RunLoadAsync(TFunction<UVoxelDataPacket*()> LoadFunc);

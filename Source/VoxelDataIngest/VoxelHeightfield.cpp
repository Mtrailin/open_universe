// VoxelHeightfield.cpp
//
// Dependency-free implementation. See VoxelHeightfield.h for the format and
// coordinate-frame documentation. No Unreal headers are used here, so this
// file compiles with a plain C++ compiler (g++ -std=c++17).

#include "VoxelHeightfield.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace VoxelBridge {

namespace {

// Little-endian readers. The .vhf format is defined as little-endian; read
// field-by-field so the code does not depend on struct packing or host
// endianness.
bool ReadU32(std::ifstream& In, uint32_t& Out)
{
    unsigned char B[4];
    if (!In.read(reinterpret_cast<char*>(B), 4)) return false;
    Out = (uint32_t)B[0] | ((uint32_t)B[1] << 8) | ((uint32_t)B[2] << 16) | ((uint32_t)B[3] << 24);
    return true;
}

bool ReadF32(std::ifstream& In, float& Out)
{
    uint32_t U = 0;
    if (!ReadU32(In, U)) return false;
    std::memcpy(&Out, &U, 4);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Heightfield
// ---------------------------------------------------------------------------

bool Heightfield::Load(const std::string& Path)
{
    std::ifstream In(Path, std::ios::binary);
    if (!In) return false;

    char Magic[4];
    if (!In.read(Magic, 4)) return false;
    if (std::memcmp(Magic, "VHF1", 4) != 0) return false;

    Heightfield Tmp;
    if (!ReadU32(In, Tmp.Width))  return false;
    if (!ReadU32(In, Tmp.Height)) return false;
    if (!ReadF32(In, Tmp.OriginX))  return false;
    if (!ReadF32(In, Tmp.OriginY))  return false;
    if (!ReadF32(In, Tmp.CellSize)) return false;
    if (!ReadF32(In, Tmp.NoData))   return false;
    if (!ReadF32(In, Tmp.MinValue)) return false;
    if (!ReadF32(In, Tmp.MaxValue)) return false;

    if (Tmp.Width == 0 || Tmp.Height == 0) return false;
    if (Tmp.CellSize <= 0.0f) return false;
    // Sanity cap: a single tile must fit in memory on a build machine.
    // 100M cells * 4 bytes = 400 MB; anything larger is a bad tile, not data.
    const uint64_t CellCount = (uint64_t)Tmp.Width * Tmp.Height;
    if (CellCount > 100000000ULL) return false;

    Tmp.Values.resize((size_t)CellCount);
    if (!In.read(reinterpret_cast<char*>(Tmp.Values.data()), (std::streamsize)(CellCount * 4))) return false;

    *this = Tmp;
    return true;
}

uint64_t Heightfield::ValidCellCount() const
{
    uint64_t N = 0;
    for (float V : Values)
        if (V != NoData) ++N;
    return N;
}

void Heightfield::FillNoData()
{
    if (!IsValid()) return;

    // Iterative 4-neighbour mean fill. Each pass fills every NoData cell
    // that has at least one valid neighbour, using the neighbour values
    // from a snapshot taken at the start of that pass (so the fill
    // propagates one cell per pass). 64 passes is far more than any real
    // hole needs; a hole larger than that is a data problem, not a gap.
    for (int Pass = 0; Pass < 64; ++Pass)
    {
        const std::vector<float> Snapshot = Values;
        bool bAnyFilled = false;
        for (uint32_t Row = 0; Row < Height; ++Row)
        {
            for (uint32_t Col = 0; Col < Width; ++Col)
            {
                const size_t I = (size_t)Row * Width + Col;
                if (Snapshot[I] != NoData) continue;

                double Sum = 0.0;
                int Count = 0;
                const int DCol[4] = { -1, 1, 0, 0 };
                const int DRow[4] = { 0, 0, -1, 1 };
                for (int K = 0; K < 4; ++K)
                {
                    const int NC = (int)Col + DCol[K];
                    const int NR = (int)Row + DRow[K];
                    if (NC < 0 || NR < 0 || NC >= (int)Width || NR >= (int)Height) continue;
                    const float NV = Snapshot[(size_t)NR * Width + NC];
                    if (NV != NoData) { Sum += NV; ++Count; }
                }
                if (Count > 0)
                {
                    Values[I] = (float)(Sum / Count);
                    bAnyFilled = true;
                }
            }
        }
        if (!bAnyFilled) break;
    }
}

// ---------------------------------------------------------------------------
// VoxelGrid
// ---------------------------------------------------------------------------

uint64_t VoxelGrid::FilledVoxelCount(float VoxelSize) const
{
    if (!IsValid() || VoxelSize <= 0.0f) return 0;
    uint64_t Total = 0;
    for (size_t I = 0; I < TopZ.size(); ++I)
    {
        if (!HasData[I]) continue;
        const float H = TopZ[I] - BaseZ;
        if (H <= 0.0f) continue;
        Total += (uint64_t)std::ceil(H / VoxelSize);
    }
    return Total;
}

float VoxelGrid::MinTopZ() const
{
    float M = 0.0f;
    bool bFirst = true;
    for (size_t I = 0; I < TopZ.size(); ++I)
    {
        if (!HasData[I]) continue;
        if (bFirst || TopZ[I] < M) { M = TopZ[I]; bFirst = false; }
    }
    return M;
}

float VoxelGrid::MaxTopZ() const
{
    float M = 0.0f;
    bool bFirst = true;
    for (size_t I = 0; I < TopZ.size(); ++I)
    {
        if (!HasData[I]) continue;
        if (bFirst || TopZ[I] > M) { M = TopZ[I]; bFirst = false; }
    }
    return M;
}

uint64_t VoxelGrid::ValidColumnCount() const
{
    uint64_t N = 0;
    for (uint8_t B : HasData)
        if (B) ++N;
    return N;
}

// ---------------------------------------------------------------------------
// Voxelize
// ---------------------------------------------------------------------------

bool Voxelize(const Heightfield& Hf, float TargetCellSize, float VerticalScale,
              float BaseZ, bool bInvertSign, VoxelGrid& Out)
{
    if (!Hf.IsValid() || TargetCellSize <= 0.0f) return false;

    // Resample factor: how many source cells map to one output cell.
    // Factor >= 1 means downsampling (several source cells per output cell);
    // factor < 1 means upsampling. Nearest neighbour in both cases.
    const double Factor = (double)TargetCellSize / (double)Hf.CellSize;
    const uint32_t OutCols = (uint32_t)std::max(1.0, std::floor((double)Hf.Width / Factor));
    const uint32_t OutRows = (uint32_t)std::max(1.0, std::floor((double)Hf.Height / Factor));

    VoxelGrid Grid;
    Grid.Cols = OutCols;
    Grid.Rows = OutRows;
    Grid.OriginX = Hf.OriginX;
    Grid.OriginY = Hf.OriginY;
    Grid.CellSize = TargetCellSize;
    Grid.BaseZ = BaseZ;
    Grid.TopZ.assign((size_t)OutCols * OutRows, 0.0f);
    Grid.HasData.assign((size_t)OutCols * OutRows, 0);

    for (uint32_t Row = 0; Row < OutRows; ++Row)
    {
        for (uint32_t Col = 0; Col < OutCols; ++Col)
        {
            // Nearest source cell: the source cell whose centre is closest
            // to the output cell centre.
            const uint32_t SrcCol = (uint32_t)std::min(
                (double)(Hf.Width - 1),
                std::floor(((double)Col + 0.5) * Factor));
            const uint32_t SrcRow = (uint32_t)std::min(
                (double)(Hf.Height - 1),
                std::floor(((double)Row + 0.5) * Factor));

            const float V = Hf.At(SrcCol, SrcRow);
            const size_t I = (size_t)Row * OutCols + Col;
            if (V == Hf.NoData)
            {
                Grid.HasData[I] = 0;
                Grid.TopZ[I] = BaseZ;
            }
            else
            {
                Grid.HasData[I] = 1;
                Grid.TopZ[I] = (bInvertSign ? -V : V) * VerticalScale;
            }
        }
    }

    Out = Grid;
    return true;
}

// ---------------------------------------------------------------------------
// CropToBounds
// ---------------------------------------------------------------------------

bool CropToBounds(const Heightfield& In, float MinX, float MinY, float MaxX, float MaxY,
                  Heightfield& Out)
{
    if (!In.IsValid()) return false;
    if (MaxX <= MinX || MaxY <= MinY) return false;

    // Column range: col covers [OriginX + col*Cell, OriginX + (col+1)*Cell).
    const int Col0 = (int)std::floor((MinX - In.OriginX) / In.CellSize);
    const int Col1 = (int)std::ceil((MaxX - In.OriginX) / In.CellSize); // exclusive
    // Row range: row covers [OriginY - (row+1)*Cell, OriginY - row*Cell).
    // MaxY (north edge) maps to the first row, MinY (south edge) to the last.
    const int Row0 = (int)std::floor((In.OriginY - MaxY) / In.CellSize);
    const int Row1 = (int)std::ceil((In.OriginY - MinY) / In.CellSize); // exclusive

    const int C0 = std::max(0, Col0);
    const int C1 = std::min((int)In.Width, Col1);
    const int R0 = std::max(0, Row0);
    const int R1 = std::min((int)In.Height, Row1);
    if (C1 <= C0 || R1 <= R0) return false; // no intersection

    Heightfield Crop;
    Crop.Width = (uint32_t)(C1 - C0);
    Crop.Height = (uint32_t)(R1 - R0);
    Crop.OriginX = In.OriginX + (float)C0 * In.CellSize;
    Crop.OriginY = In.OriginY - (float)R0 * In.CellSize;
    Crop.CellSize = In.CellSize;
    Crop.NoData = In.NoData;
    Crop.Values.reserve((size_t)Crop.Width * Crop.Height);

    float MinV = 0.0f, MaxV = 0.0f;
    bool bFirst = true;
    for (int Row = R0; Row < R1; ++Row)
    {
        for (int Col = C0; Col < C1; ++Col)
        {
            const float V = In.At((uint32_t)Col, (uint32_t)Row);
            Crop.Values.push_back(V);
            if (V != In.NoData)
            {
                if (bFirst || V < MinV) MinV = V;
                if (bFirst || V > MaxV) MaxV = V;
                bFirst = false;
            }
        }
    }
    Crop.MinValue = bFirst ? 0.0f : MinV;
    Crop.MaxValue = bFirst ? 0.0f : MaxV;

    Out = Crop;
    return true;
}

} // namespace VoxelBridge

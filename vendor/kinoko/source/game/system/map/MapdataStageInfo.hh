#pragma once

#include "game/system/map/MapdataAccessorBase.hh"

#include <egg/util/Stream.hh>

namespace Kinoko::System {

class MapdataStageInfo {
public:
    struct SData {
        u8 lapCount;
        u8 polePosition;
        u8 translationMode;
        u8 _3[0xa - 0x3];
        u8 speedMod[2]; ///< Pulsar: the upper 16 bits of a float (big endian), 0 for none
    };
    STATIC_ASSERT(sizeof(SData) == 0xc);

    MapdataStageInfo(const SData *data);

    void read(EGG::Stream &stream);

    [[nodiscard]] u8 polePosition() const {
        return m_rawData->polePosition;
    }

    [[nodiscard]] u8 translationMode() const {
        return m_rawData->translationMode;
    }

    /// Retro Rewind (LapSpeedModifier.cpp LoadCustomLapCount): the race's laps.
    [[nodiscard]] u8 lapCount() const {
        return m_rawData->lapCount;
    }

    /// Retro Rewind (LapSpeedModifier.cpp ApplyStatChanges): the course's
    /// speed factor, 1.0 when the field is 0.
    [[nodiscard]] f32 speedFactor() const {
        const u32 bits = (static_cast<u32>(m_rawData->speedMod[0]) << 24) |
                (static_cast<u32>(m_rawData->speedMod[1]) << 16);
        f32 value;
        static_assert(sizeof(value) == sizeof(bits));
        __builtin_memcpy(&value, &bits, sizeof(value));
        return value == 0.0f ? 1.0f : value;
    }

private:
    const SData *m_rawData;
};

class MapdataStageInfoAccessor
    : public MapdataAccessorBase<MapdataStageInfo, MapdataStageInfo::SData> {
public:
    MapdataStageInfoAccessor(const MapSectionHeader *header);
    ~MapdataStageInfoAccessor() override;
};

} // namespace Kinoko::System

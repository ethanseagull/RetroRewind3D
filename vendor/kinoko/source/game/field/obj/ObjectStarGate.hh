#pragma once

#include "game/field/obj/ObjectKCL.hh"

namespace Kinoko::Field {

/// @brief starGate (object 0x210): retail's unused mission gate, a KCL object no retail
/// course places (GBA, GCN and DS Rainbow Road, Comet Starway). Ported from the USA retail
/// class: ctor 0x80878abc, vtable 0x808d8010, calc 0x80878f14.
/// States (+0x114): 0 hidden until the gate counter reaches setting 1, 1 shown, 2 open
/// (the only state with collision), 3 passed (entered from the item-trigger hit check when
/// setting 0 equals the gate to pass next; every placement in the pack has setting 0 = 0
/// while the first gate to pass is 1, so no RR track reaches it and it is not ported).
/// Collision answers only queries whose mask has a type of 0x0D070000 (walls, item walls,
/// types 0x18, 0x1A and 0x1B): shouldCheckColNoPush / Push, USA 0x8087a220 / 0x8087a240.
class ObjectStarGate final : public ObjectKCL {
public:
    ObjectStarGate(const System::MapdataGeoObj &params);
    ~ObjectStarGate() override;

    void init() override;
    void calc() override;

    /// @addr{0x8087a594} (USA)
    [[nodiscard]] u32 loadFlags() const override {
        return 1;
    }

#define STARGATE_POINT(fn, Info)                                                              \
    [[nodiscard]] bool fn(const EGG::Vector3f &pos, const EGG::Vector3f &prevPos,             \
            KCLTypeMask mask, Info *info, KCLTypeMask *maskOut) override {                     \
        return open(mask) && ObjectKCL::fn(pos, prevPos, mask, info, maskOut);                 \
    }
#define STARGATE_SPHERE(fn, Info)                                                             \
    [[nodiscard]] bool fn(f32 radius, const EGG::Vector3f &pos, const EGG::Vector3f &prevPos, \
            KCLTypeMask mask, Info *info, KCLTypeMask *maskOut, u32 timeOffset) override {     \
        return open(mask) && ObjectKCL::fn(radius, pos, prevPos, mask, info, maskOut,          \
                timeOffset);                                                                   \
    }
    STARGATE_POINT(checkPointPartial, CollisionInfoPartial)
    STARGATE_POINT(checkPointPartialPush, CollisionInfoPartial)
    STARGATE_POINT(checkPointFull, CollisionInfo)
    STARGATE_POINT(checkPointFullPush, CollisionInfo)
    STARGATE_POINT(checkPointCachedPartial, CollisionInfoPartial)
    STARGATE_POINT(checkPointCachedPartialPush, CollisionInfoPartial)
    STARGATE_POINT(checkPointCachedFull, CollisionInfo)
    STARGATE_POINT(checkPointCachedFullPush, CollisionInfo)
    STARGATE_SPHERE(checkSpherePartial, CollisionInfoPartial)
    STARGATE_SPHERE(checkSpherePartialPush, CollisionInfoPartial)
    STARGATE_SPHERE(checkSphereFull, CollisionInfo)
    STARGATE_SPHERE(checkSphereCachedPartial, CollisionInfoPartial)
    STARGATE_SPHERE(checkSphereCachedPartialPush, CollisionInfoPartial)
    STARGATE_SPHERE(checkSphereCachedFull, CollisionInfo)
    STARGATE_SPHERE(checkCollision, CollisionInfo)
    STARGATE_SPHERE(checkCollisionCached, CollisionInfo)
#undef STARGATE_POINT
#undef STARGATE_SPHERE

    void prepareReinit() override {
        m_state = 0;
        m_entered = false;
    }

    // Presentation (src/course_object_kinds.cpp).
    [[nodiscard]] s32 state() const {
        return m_state;
    }
    [[nodiscard]] bool modelVisible() const {
        return m_visible;
    }

private:
    [[nodiscard]] bool open(KCLTypeMask mask) const {
        return m_state == 2 && (mask & 0x0D070000) != 0;
    }

    u16 m_index;     ///< +0x10c: build order among the gates
    u16 m_order;     ///< +0x10e: setting 0
    u16 m_appearAt;  ///< +0x110: setting 1
    s32 m_state;     ///< +0x114
    bool m_entered;  ///< +0x118: the state's first frame ran
    bool m_visible;

    static u16 s_count;   ///< USA bss 0x805131b0: gates built
    static u16 s_reached; ///< USA bss 0x805131b2: gates passed
    static u16 s_target;  ///< USA 0x808d7ff8: the gate to pass next
};

} // namespace Kinoko::Field

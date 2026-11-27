#pragma once

#include "game/field/obj/ObjectKCL.hh"

namespace Kinoko::Field {

/// @brief RM_ring1 (object 0x211): retail's unused "ring mission" ring, a KCL object no
/// retail course places. Custom tracks use it as timed platforms that rest, shake, wait
/// and fall (Magmatic Sanctuary, Superstar Dystopia) or as static pieces (Icecream
/// Sweetland, 3DS Wario's Shipyard). Ported from the USA retail class: ctor 0x808492d8,
/// vtable 0x808d5c80, calc 0x8084a2d8.
/// Settings: 0 ring number N (model and KCL "RM_ringN", next ring N+1), 1 rest seconds
/// (0: never moves), 2 shake seconds, 3 wait frames before the fall.
/// Collision state (+0x104): 0 RM_ringN.kcl; 1 also RM_ringNb.kcl; 2 also RM_ringNc.kcl
/// (ring 3: ring_mission_b.kcl). The first ring starts at 1; a ring that falls sets
/// itself to 2 and the next ring to 1.
class ObjectRMRing final : public ObjectKCL {
public:
    ObjectRMRing(const System::MapdataGeoObj &params);
    ~ObjectRMRing() override;

    void init() override;
    void calc() override;

    /// @addr{0x8084b01c}
    [[nodiscard]] u32 loadFlags() const override {
        return 1;
    }

    /// @addr{0x8084b010}
    [[nodiscard]] const char *getResources() const override {
        return "RM_ring1";
    }

    /// @addr{0x80849610}
    [[nodiscard]] const char *getKclName() const override {
        return m_name;
    }

    void createCollision() override;
    void calcCollisionTransform() override;
    void narrScLocal(f32 radius, const EGG::Vector3f &pos, KCLTypeMask mask,
            u32 timeOffset) override;
    void update(u32 timeOffset) override;

    /// @addr{0x8084af74}
    [[nodiscard]] f32 colRadiusAdditionalLength() const override {
        return 200.0f;
    }

    [[nodiscard]] bool checkCollision(f32 radius, const EGG::Vector3f &pos,
            const EGG::Vector3f &prevPos, KCLTypeMask mask, CollisionInfo *info,
            KCLTypeMask *maskOut, u32 timeOffset) override;
    [[nodiscard]] bool checkCollisionCached(f32 radius, const EGG::Vector3f &pos,
            const EGG::Vector3f &prevPos, KCLTypeMask mask, CollisionInfo *info,
            KCLTypeMask *maskOut, u32 timeOffset) override;

    void prepareReinit() override;

    // Presentation (src/course_object_kinds.cpp).
    [[nodiscard]] s32 state() const {
        return m_state;
    }
    [[nodiscard]] s32 stateFrames() const {
        return m_frame;
    }
    [[nodiscard]] bool modelVisible() const {
        return m_visible;
    }
    [[nodiscard]] s16 ringNumber() const {
        return m_number;
    }

private:
    void setCollisionState(s32 state) {
        m_colState = state;
    }
    void setMatrices(const EGG::Matrix34f &mtx, const EGG::Matrix34f &inv, bool c);

    s32 m_colState;    ///< +0x104
    f32 m_fallRate;    ///< +0x108
    EGG::Vector3f m_initialPos; ///< +0x10c
    EGG::Vector3f m_initialRot; ///< +0x118
    s32 m_restFrames;  ///< +0x124, -1: the ring never moves
    s32 m_waitEnd;     ///< +0x128
    s32 m_waitFrames;  ///< +0x12c
    char m_name[16];   ///< +0x130
    s32 m_state;       ///< +0x140
    s32 m_frame;       ///< +0x144
    ObjectRMRing *m_next; ///< +0x14c
    ObjColMgr *m_colMgrB; ///< +0x150
    ObjColMgr *m_colMgrC; ///< +0x154
    s16 m_number;
    bool m_visible;
};

} // namespace Kinoko::Field

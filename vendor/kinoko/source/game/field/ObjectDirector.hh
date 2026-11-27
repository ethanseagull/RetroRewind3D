#pragma once

#include "game/field/ObjectCollisionConvexHull.hh"
#include "game/field/ObjectFlowTable.hh"
#include "game/field/ObjectHitTable.hh"
#include "game/field/obj/ObjectCollidable.hh"
#include "game/field/obj/ObjectNoImpl.hh"

#include <egg/core/Allocator.hh>

#include <vector>

namespace Kinoko {

namespace Host {

class Context;

} // namespace Host

namespace Field {

class ObjectPsea;

class ObjectDirector : EGG::Disposer {
    friend class Host::Context;

public:
    void init();
    /// Port: retail rebuilds the race scene when the course preview ends, so
    /// every object starts the race freshly built. Objects keep running during
    /// our preview; this puts them back (rail as constructed, then init()).
    void reinitForRace();
    static bool ReinitSkipped(ObjectId id);
    static bool (*s_reinitExtraSkip)(u16 id); ///< host test hook
    static bool s_reinitAll; ///< host test hook: re-init every type
    void calc();
    void addObject(ObjectCollidable *obj);
    void addObjectNoImpl(ObjectBase *obj);
    void addManagedObject(ObjectCollidable *obj);

    size_t checkKartObjectCollision(Kart::KartObject *kartObj,
            ObjectCollisionConvexHull *convexHull);
    size_t checkItemObjectCollision(s16 type, u8 owner, const EGG::Vector3f &position,
            const EGG::Vector3f &velocity, f32 radius, bool held);
    void broadcastItemCollision(s16 type);
    [[nodiscard]] u8 itemOwner() const { return m_itemOwner; }

    /// Retro Rewind conditional objects (Race/ConditionalObjects.cpp), on a
    /// course archive with enable.cobj: a GOBJ entry's presence bits 3-5 pick
    /// a mode (1/3 lap range, 2/4 checkpoint eighths, 5/6 lap progress; 3, 4
    /// and 6 inverted), bits 6-8 and 9-11 the range, its +0x02 halfword the
    /// progress percentages. Outside its range an object stops (no calc, no
    /// collision, hidden) unless another relevant racer is inside it.
    struct ConditionalState {
        bool conditional = false;
        bool active = true;
        bool collisionActive = true;
    };
    [[nodiscard]] bool conditionalObjects() const {
        return m_conditionalObjects;
    }
    [[nodiscard]] ConditionalState conditionalState(const System::MapdataGeoObj *mapObj) const;
    [[nodiscard]] bool conditionalActiveFor(const System::MapdataGeoObj *mapObj, u8 playerId) const;
    void applyConditional(ObjectBase *obj, const ConditionalState &state, bool kcl) const;
    /// The racer whose collision is being checked (0xff: none): drivable
    /// objects inactive for it are left out of BoxColManager's results.
    static void PushConditionalPlayer(u8 playerId);
    static void PopConditionalPlayer();
    [[nodiscard]] static bool ConditionalDrivableHidden(const void *userData);

    [[nodiscard]] const ObjectFlowTable &flowTable() const {
        return m_flowTable;
    }

    [[nodiscard]] const fixed_vector<ObjectBase *> &objects() const {
        return m_objects;
    }

    /// mkw-3ds DIAG (track-cost.txt): the objects whose calc() runs each frame.
    [[nodiscard]] size_t calcObjectCount() const {
        return m_calcObjects.size();
    }

    [[nodiscard]] const ObjectHitTable &hitTableKart() const {
        return m_hitTableKart;
    }

    [[nodiscard]] const ObjectHitTable &hitTableKartObject() const {
        return m_hitTableKartObject;
    }

    [[nodiscard]] const ObjectCollidable *collidingObject(size_t idx) const {
        ASSERT(idx < m_collidingObjects.size());
        return m_collidingObjects[idx];
    }

    [[nodiscard]] Kart::Reaction reaction(size_t idx) const {
        ASSERT(idx < m_reactions.size());
        return m_reactions[idx];
    }

    [[nodiscard]] const EGG::Vector3f &hitDepth(size_t idx) const {
        ASSERT(idx < m_hitDepths.size());
        return m_hitDepths[idx];
    }

    [[nodiscard]] fixed_vector<ObjectCollidable *> &managedObjects() {
        return m_managedObjects;
    }

    [[nodiscard]] const fixed_vector<ObjectCollidable *> &managedObjects() const {
        return m_managedObjects;
    }

    void setPsea(ObjectCollidable *psea) {
        m_psea = psea;
    }

    [[nodiscard]] ObjectCollidable *psea() const {
        return m_psea;
    }

    [[nodiscard]] f32 distAboveRisingWater(f32 offset) const;
    [[nodiscard]] f32 risingWaterKillPlaneHeight() const;

    ///< @addr{0x808C70E8}
    [[nodiscard]] static f32 WanwanMaxPitch() {
        return s_wanwanMaxPitch;
    }

    static ObjectDirector *CreateInstance();
    static void DestroyInstance();

    [[nodiscard]] static ObjectDirector *Instance() {
        return s_instance;
    }

private:
    EGG_NEW_DELETE_FRIEND

    ObjectDirector();
    ~ObjectDirector() override;

    void createObjects();
    [[nodiscard]] ObjectBase *createObject(const System::MapdataGeoObj &params);

    ObjectFlowTable m_flowTable;
    ObjectHitTable m_hitTableKart;
    ObjectHitTable m_hitTableKartObject;
    ObjectHitTable m_hitTableItem;
    ObjectHitTable m_hitTableItemObject;
    u8 m_itemOwner = 12; ///< Owner of the current source item callback,12=none.
    bool m_conditionalObjects = false; ///< The course archive has enable.cobj.
    static u8 s_conditionalPlayer;
    static std::array<u8, 8> s_conditionalStack;
    static u32 s_conditionalDepth;
    u64 m_initRandom = 0; ///< Port: race RNG state at the first init (see reinitForRace).
    u64 m_initRandom2 = 0;

    fixed_vector<ObjectBase *> m_objects;          ///< All objects live here
    fixed_vector<ObjectBase *> m_calcObjects;      ///< Objects needing calc() live here too.
    fixed_vector<ObjectBase *> m_collisionObjects; ///< Objects having collision live here too

    static constexpr size_t MAX_UNIT_COUNT = 0x100;

    std::array<ObjectCollidable *, MAX_UNIT_COUNT>
            m_collidingObjects; ///< Objects we are currently colliding with
    std::array<EGG::Vector3f, MAX_UNIT_COUNT> m_hitDepths;
    std::array<Kart::Reaction, MAX_UNIT_COUNT> m_reactions;
    ObjectCollidable *m_psea;
    fixed_vector<ObjectCollidable *> m_managedObjects;

    static f32 s_wanwanMaxPitch; ///< @addr{0x808C70E8}

    static constexpr size_t MAX_MANAGED_OBJECTS = 400; ///< Maximum number of managed objects

    static ObjectDirector *s_instance;
};

} // namespace Field

} // namespace Kinoko

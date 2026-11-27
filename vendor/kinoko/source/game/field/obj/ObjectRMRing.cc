#include "game/field/obj/ObjectRMRing.hh"

#include "game/field/ObjectDrivableDirector.hh"

#include "game/system/ResourceManager.hh"

#include <cstdio>

namespace Kinoko::Field {

/// @addr{0x808492d8} (USA)
ObjectRMRing::ObjectRMRing(const System::MapdataGeoObj &params)
    : ObjectKCL(params), m_colState(0), m_fallRate(0.1f), m_initialPos(pos()),
      m_initialRot(rot()), m_state(0), m_frame(0), m_next(nullptr), m_colMgrB(nullptr),
      m_colMgrC(nullptr), m_number(static_cast<s16>(params.setting(0))), m_visible(true) {
    // Retail: when the rotation is not locked it is read back from the matrix
    // first; Kinoko's objects start locked (ObjectBase ctor), as retail's do here.
    snprintf(m_name, sizeof(m_name), "RM_ring%d", static_cast<s32>(m_number));
    const s32 rest = static_cast<s16>(params.setting(1)) * 60;
    m_restFrames = rest == 0 ? -1 : rest;
    m_waitFrames = static_cast<s16>(params.setting(3));
    m_waitEnd = m_waitFrames + static_cast<s16>(params.setting(2)) * 60;
}

/// @addr{0x8084b024} (USA)
ObjectRMRing::~ObjectRMRing() {
    EGG::egg_delete(m_colMgrB);
    EGG::egg_delete(m_colMgrC);
}

/// @addr{0x80849814} (USA): the next ring is the last RM_ring1 numbered one higher; a ring
/// with no ring numbered one lower starts with collision state 1.
void ObjectRMRing::init() {
    // Port: the race's ObjectDrivableDirector::init after the course preview
    // (ObjectDirector::reinitForRace) runs this again; the first time these are
    // already the built values.
    prepareReinit();
    m_next = nullptr;
    bool first = true;
    for (auto *obj : ObjectDrivableDirector::Instance()->objects()) {
        if (static_cast<u16>(obj->id()) == 0x211) {
            auto *ring = static_cast<ObjectRMRing *>(obj);
            if (ring->m_number == m_number + 1) {
                m_next = ring;
            }
            if (ring->m_number == m_number - 1) {
                first = false;
            }
        }
    }
    if (first) {
        m_colState = 1;
    }
}

/// The built state (ctor), restored by init().
void ObjectRMRing::prepareReinit() {
    m_colState = 0;
    m_state = 0;
    m_frame = 0;
    m_visible = true;
    setPos(m_initialPos);
    setMovingObjVel(EGG::Vector3f::zero);
}

/// @addr{0x8084a2d8} (USA): rest, shake, wait, fall, gone.
void ObjectRMRing::calc() {
    if (m_restFrames == -1) {
        return;
    }

    const EGG::Vector3f prevPos = pos();
    const s32 frame = ++m_frame;

    switch (m_state) {
    case 0:
        if (frame > m_restFrames) {
            m_state = 1;
            m_frame = 0;
        }
        break;
    case 1:
        if (frame > m_waitEnd - m_waitFrames) {
            m_state = 2;
            m_frame = 0;
        } else {
            s32 step = frame % 8 + 1;
            if (step > 4) {
                step = 4 - step;
            }
            const EGG::Vector3f offset =
                    (EGG::Vector3f::ey * static_cast<f32>(step)) * 3.0f;
            setPos(pos() + offset);
        }
        cueSound(789, SoundCall::Hold);
        cueSound(790, SoundCall::StartNew);
        break;
    case 2:
        if (frame > m_waitFrames) {
            m_state = 3;
            m_frame = 0;
            m_colState = 2;
            if (m_next) {
                m_next->setCollisionState(1);
            }
            cueSound(791, SoundCall::StartNew);
            cueSound(792, SoundCall::StartNew);
        }
        break;
    case 3: {
        const EGG::Vector3f fall =
                (EGG::Vector3f::ey * static_cast<f32>(frame)) * m_fallRate;
        setPos(pos() - fall);
        if (pos().y < -10000.0f) {
            m_state = 4;
        }
    } break;
    case 4:
        m_visible = false;
        break;
    default:
        break;
    }

    setMovingObjVel(pos() - prevPos);
}

/// @addr{0x8084990c} (USA)
void ObjectRMRing::createCollision() {
    ObjectKCL::createCollision();

    auto *resMgr = System::ResourceManager::Instance();
    char filepath[128];
    snprintf(filepath, sizeof(filepath), "%sb.kcl", getKclName());
    if (const void *file = resMgr->getFile(filepath, nullptr, System::ArchiveId::Course)) {
        m_colMgrB = EGG::egg_new<ObjColMgr>(file);
    }
    snprintf(filepath, sizeof(filepath), "%sc.kcl", getKclName());
    if (m_number == 3) {
        snprintf(filepath, sizeof(filepath), "ring_mission_b.kcl");
    }
    if (const void *file = resMgr->getFile(filepath, nullptr, System::ArchiveId::Course)) {
        m_colMgrC = EGG::egg_new<ObjColMgr>(file);
    }

    EGG::Matrix34f mat;
    mat.makeRT(m_initialRot, m_initialPos);
    EGG::Matrix34f inv;
    mat.ps_inverse(inv);
    m_objColMgr->setMtx(mat);
    m_objColMgr->setInvMtx(inv);
    if (m_colMgrB) {
        m_colMgrB->setMtx(mat);
        m_colMgrB->setInvMtx(inv);
    }
    if (m_colMgrC) {
        m_colMgrC->setMtx(mat);
        m_colMgrC->setInvMtx(inv);
    }
}

void ObjectRMRing::setMatrices(const EGG::Matrix34f &mtx, const EGG::Matrix34f &inv, bool c) {
    m_objColMgr->setMtx(mtx);
    m_objColMgr->setInvMtx(inv);
    if (m_colMgrB) {
        m_colMgrB->setMtx(mtx);
        m_colMgrB->setInvMtx(inv);
    }
    // Ring 3's third KCL (ring_mission_b.kcl) keeps the matrix it was loaded with.
    if (c && m_colMgrC && m_number != 3) {
        m_colMgrC->setMtx(mtx);
        m_colMgrC->setInvMtx(inv);
    }
}

/// @addr{0x8084a010} (USA)
void ObjectRMRing::calcCollisionTransform() {
    calcTransform();
    EGG::Matrix34f inv;
    transform().ps_inverse(inv);
    calcTransform();
    setMatrices(transform(), inv, true);
}

/// @addr{0x80849ce0} (USA): no once-per-frame guard, unlike ObjectKCL::update.
void ObjectRMRing::update(u32 timeOffset) {
    if (timeOffset == 0) {
        calcCollisionTransform();
        return;
    }
    const EGG::Matrix34f mat = getUpdatedMatrix(timeOffset);
    EGG::Matrix34f inv;
    mat.ps_inverse(inv);
    setMatrices(mat, inv, true);
}

/// @addr{0x8084aa84} (USA)
void ObjectRMRing::narrScLocal(f32 radius, const EGG::Vector3f &pos, KCLTypeMask mask,
        u32 /*timeOffset*/) {
    m_objColMgr->narrScLocal(radius, pos, mask);
    if (m_colState >= 1 && m_colState <= 2 && m_colMgrB) {
        m_colMgrB->narrScLocal(radius, pos, mask);
    }
    if (m_colState == 2 && m_colMgrC) {
        m_colMgrC->narrScLocal(radius, pos, mask);
    }
}

/// @addr{0x8084ab7c} (USA): the KCLs of the collision state, the first that hits wins.
/// Retail's object-floor record (CollisionInfo +0x58) is never set for Kinoko's checks.
bool ObjectRMRing::checkCollision(f32 radius, const EGG::Vector3f &pos,
        const EGG::Vector3f &prevPos, KCLTypeMask mask, CollisionInfo *info,
        KCLTypeMask *maskOut, u32 timeOffset) {
    update(timeOffset);
    if (m_colState < 0 || m_colState > 2) {
        return false;
    }
    if (m_objColMgr->checkSphereFullPush(radius, pos, prevPos, mask, info, maskOut)) {
        return true;
    }
    if (m_colState >= 1 && m_colMgrB &&
            m_colMgrB->checkSphereFullPush(radius, pos, prevPos, mask, info, maskOut)) {
        return true;
    }
    return m_colState == 2 && m_colMgrC &&
            m_colMgrC->checkSphereFullPush(radius, pos, prevPos, mask, info, maskOut);
}

/// @addr{0x8084a688} (USA)
bool ObjectRMRing::checkCollisionCached(f32 radius, const EGG::Vector3f &pos,
        const EGG::Vector3f &prevPos, KCLTypeMask mask, CollisionInfo *info,
        KCLTypeMask *maskOut, u32 timeOffset) {
    update(timeOffset);
    if (m_colState < 0 || m_colState > 2) {
        return false;
    }
    if (m_objColMgr->checkSphereCachedFullPush(radius, pos, prevPos, mask, info, maskOut)) {
        return true;
    }
    if (m_colState >= 1 && m_colMgrB &&
            m_colMgrB->checkSphereCachedFullPush(radius, pos, prevPos, mask, info, maskOut)) {
        return true;
    }
    return m_colState == 2 && m_colMgrC &&
            m_colMgrC->checkSphereCachedFullPush(radius, pos, prevPos, mask, info, maskOut);
}

} // namespace Kinoko::Field

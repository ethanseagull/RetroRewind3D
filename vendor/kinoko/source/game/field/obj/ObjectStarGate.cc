#include "game/field/obj/ObjectStarGate.hh"

#include "game/field/ObjectDirector.hh"

namespace Kinoko::Field {

u16 ObjectStarGate::s_count = 0;
u16 ObjectStarGate::s_reached = 0;
u16 ObjectStarGate::s_target = 1;

namespace {
const ObjectDirector *s_countDirector = nullptr;
}

/// @addr{0x80878abc} (USA)
ObjectStarGate::ObjectStarGate(const System::MapdataGeoObj &params)
    : ObjectKCL(params), m_order(params.setting(0)), m_appearAt(params.setting(1)), m_state(0),
      m_entered(false), m_visible(true) {
    // Retail counts gates in a global that a new race's objects start again from
    // (each race builds its scene from nothing); Kinoko's scenes share the process.
    if (s_countDirector != ObjectDirector::Instance()) {
        s_countDirector = ObjectDirector::Instance();
        s_count = 0;
    }
    m_index = s_count++;
}

ObjectStarGate::~ObjectStarGate() = default;

/// @addr{0x80878e44} (USA)
void ObjectStarGate::init() {
    if (m_index == 0) {
        s_reached = 0;
        s_target = 1;
    }
    m_state = 0;
    m_entered = false;
}

/// @addr{0x80878f14} (USA): the state machine's collision-relevant part. The rest is
/// presentation (the rk_starGateIn / rk_starGate effects and their number textures, sound
/// 794 held while open).
void ObjectStarGate::calc() {
    while (true) {
        if (m_state == 0) {
            if (!m_entered) {
                m_visible = false;
                m_entered = true;
                continue;
            }
            if (m_appearAt > s_reached) {
                return;
            }
            m_state = 1;
            m_entered = false;
            return;
        }
        if (m_state == 1) {
            m_visible = true;
            m_state = 2;
            m_entered = false;
            continue;
        }
        if (m_state == 2) {
            if (!m_entered) {
                m_visible = true;
                m_entered = true;
                continue;
            }
            cueSound(794, SoundCall::Hold);
            return;
        }
        return;
    }
}

} // namespace Kinoko::Field

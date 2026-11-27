#include "KReplaySystem.hh"

#include "host/Option.hh"
#include "host/SceneCreatorDynamic.hh"

#include <abstract/File.hh>
#include <egg/core/Heap.hh>

#include <game/field/ObjectDirector.hh>
#include <game/field/ObjectDrivableDirector.hh>
#include <game/kart/KartMove.hh>
#include <game/kart/KartObject.hh>
#include <game/kart/KartObjectManager.hh>
#include <game/system/RaceManager.hh>
#include <game/system/RetroRewind.hh>

// The game's skin table (tools/cook_rr_skins.py SkinCustomClips): the PC harness builds with the
// tree's include/ and the work dir's compile/generated (rr-physics/gen_ninja.py).
#include <mkw/skin_anims.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <vector>

#include <iomanip>

namespace Kinoko {

/// @brief Initializes the system.
void KReplaySystem::init() {
    ASSERT(m_currentGhostFileName);
    ASSERT(m_currentRawGhost);
    ASSERT(m_currentGhost);

    auto *sceneCreator = EGG::egg_new<Host::SceneCreatorDynamic>();
    m_sceneMgr = EGG::egg_new<EGG::SceneManager>(sceneCreator);

    System::RaceConfig::RegisterInitCallback(OnInit, nullptr);
    Abstract::File::Remove("results.txt");

    m_sceneMgr->changeScene(0);
}

/// @brief Executes a frame.
void KReplaySystem::calc() {
    // PC test of Retro Rewind's HideShockSpin (KartAction::calcAction1): KINOKO_TEST_SHOCK=<frame>
    // strikes the ghost's kart with a Lightning (action 10) before that frame and prints its pose
    // and position for 120 frames ("SHOCK" lines); KINOKO_HIDE_SHOCK_SPIN=0|1 sets the flag.
    static const long shockFrame = [] {
        const char *v = std::getenv("KINOKO_TEST_SHOCK");
        return v ? std::strtol(v, nullptr, 0) : -1L;
    }();
    static long shockClock = 0;
    ++shockClock;
    if (shockFrame >= 0 && shockClock == shockFrame) {
        if (auto *kom = Kart::KartObjectManager::Instance(); kom && kom->count()) {
            const bool struck = kom->object(0)->move()->applyLightningEffect(300, false, false);
            std::printf("SHOCK strike frame %ld struck %d action %d hide %d\n", shockClock, struck,
                    static_cast<int>(kom->object(0)->action()->currentAction()),
                    System::RetroRewindRules::Get().hidesShockSpin(0));
        }
    }
    m_sceneMgr->calc();
    if (shockFrame >= 0 && shockClock >= shockFrame - 2 && shockClock < shockFrame + 120) {
        if (auto *kom = Kart::KartObjectManager::Instance(); kom && kom->count()) {
            const auto *kart = kom->object(0);
            const auto &m = kart->pose();
            const auto &q = kart->fullRot();
            std::printf("SHOCK %ld pos %.6f %.6f %.6f rot %.7f %.7f %.7f %.7f pose %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f action %d\n",
                    shockClock, kart->pos().x, kart->pos().y, kart->pos().z, q.w, q.v.x, q.v.y, q.v.z,
                    m[0, 0], m[0, 1], m[0, 2], m[1, 0], m[1, 1], m[1, 2], m[2, 0], m[2, 1], m[2, 2],
                    static_cast<int>(kart->action()->currentAction()));
        }
    }
    // Retro Rewind ghost checks (KINOKO_TRACE_EVENTS): respawns, MT boosts and
    // lap changes with their frame, to find where a replay leaves its run.
    static const bool traceEvents = std::getenv("KINOKO_TRACE_EVENTS") != nullptr;
    if (traceEvents) {
        static u32 frame = 0;
        static f32 lastCompletion = 0.0f;
        static bool lastRespawn = false;
        static s32 lastDrift = 0;
        ++frame;
        if (auto *kom = Kart::KartObjectManager::Instance(); kom && kom->count()) {
            auto *kart = kom->object(0);
            const auto &p = System::RaceManager::Instance()->player();
            const bool respawn = kart->status().onBit(Kart::eStatus::InRespawn);
            const s32 drift = static_cast<s32>(kart->move()->driftState());
            if (respawn && !lastRespawn) {
                std::printf("EV %u respawn pos %.1f %.1f %.1f cp %u\n", frame, kart->pos().x,
                        kart->pos().y, kart->pos().z, p.checkpointId());
            }
            static bool lastBd = false;
            const bool bd = kart->move()->brakeDrifting();
            const u16 buttons = kart->inputs()->currentState().buttons;
            if (std::getenv("KINOKO_TRACE_DRIFT") && (bd != lastBd || ((buttons & 0x10) && !bd))) {
                std::printf("EV %u brakedrift %d buttons 0x%x speed %.3f st0 0x%08x\n", frame, bd, buttons,
                        kart->move()->speed(), static_cast<unsigned>([&]{using E=Kart::eStatus;const auto&t=kart->status();unsigned m=0;E e[]={E::Accelerate,E::Brake,E::DriftInput,E::DriftManual,E::BeforeRespawn,E::TouchingGround,E::Boost,E::RampBoost};for(unsigned i=0;i<8;++i)if(t.onBit(e[i]))m|=1u<<i;return m;}()));
            }
            lastBd = bd;
            if (drift != lastDrift && std::getenv("KINOKO_TRACE_DRIFT")) {
                std::printf("EV %u drift %d\n", frame, drift);
            }
            if (static_cast<s32>(p.raceCompletion()) != static_cast<s32>(lastCompletion)) {
                std::printf("EV %u lap %d\n", frame, static_cast<s32>(p.raceCompletion()));
            }
            if (const char *every = std::getenv("KINOKO_TRACE_POS"); every && frame % std::atoi(every) == 0) {
                std::printf("EV %u pos %.1f %.1f %.1f speed %.2f cp %u comp %.4f\n", frame, kart->pos().x,
                        kart->pos().y, kart->pos().z, kart->move()->speed(), p.checkpointId(), p.raceCompletion());
                // KINOKO_TRACE_OBJ=<hex id>: those objects' positions on the same frames.
                if (const char *ids = std::getenv("KINOKO_TRACE_OBJ")) {
                    const unsigned want = static_cast<unsigned>(std::strtoul(ids, nullptr, 16));
                    auto list = [&](const auto &objects) {
                        for (const auto *obj : objects) {
                            if (static_cast<unsigned>(obj->id()) == want) {
                                std::printf("EV %u obj 0x%x %.1f %.1f %.1f\n", frame, want,
                                        obj->pos().x, obj->pos().y, obj->pos().z);
                            }
                        }
                    };
                    list(Field::ObjectDirector::Instance()->objects());
                    list(Field::ObjectDrivableDirector::Instance()->objects());
                }
            }
            static bool lastJp = false, lastAir = false, lastRamp = false;
            const bool jp = kart->status().onBit(Kart::eStatus::JumpPad);
            const bool air = kart->status().offBit(Kart::eStatus::TouchingGround);
            const bool ramp = kart->status().onBit(Kart::eStatus::RampBoost);
            if (std::getenv("KINOKO_TRACE_AIR") && (jp != lastJp || air != lastAir || ramp != lastRamp)) {
                std::printf("EV %u air %d jumppad %d variant %d ramp %d trickable %d speed %.2f y %.1f\n", frame, air, jp,
                        static_cast<int>(kart->state()->jumpPadVariant()), ramp,
                        kart->status().onBit(Kart::eStatus::Trickable), kart->move()->speed(), kart->pos().y);
            }
            lastJp = jp;
            lastAir = air;
            lastRamp = ramp;
            lastRespawn = respawn;
            lastDrift = drift;
            lastCompletion = p.raceCompletion();
            // KINOKO_TRACE_CSV=file: one row per frame (position, speed, inputs,
            // drift/MT, status bits) to find where a replay leaves its ghost.
            static FILE *csv = [] {
                const char *path = std::getenv("KINOKO_TRACE_CSV");
                FILE *f = path ? std::fopen(path, "w") : nullptr;
                if (f) {
                    std::fprintf(f, "frame,x,y,z,speed,cp,comp,buttons,sx,sy,trick,drift,mt,smt,"
                                    "st0,st1,airtime\n");
                }
                return f;
            }();
            if (csv) {
                const auto &in = kart->inputs()->currentState();
                const auto &st = kart->status();
                using E = Kart::eStatus;
                auto bits = [&](std::initializer_list<E> list) {
                    unsigned m = 0, i = 0;
                    for (E e : list) {
                        m |= st.onBit(e) ? 1u << i : 0u;
                        ++i;
                    }
                    return m;
                };
                const unsigned s0 = bits({E::Accelerate, E::Brake, E::DriftInput, E::DriftManual,
                        E::BeforeRespawn, E::Wall3Collision, E::WallCollision, E::HopStart,
                        E::TouchingGround, E::Hop, E::Boost, E::MushroomBoost, E::JumpPad,
                        E::RampBoost, E::InAction, E::InCannon, E::TrickStart, E::InATrick,
                        E::Trickable, E::HalfPipeRamp, E::OverZipper, E::StickyRoad,
                        E::InRespawn, E::AfterCannon, E::Wheelie, E::CollidingOffroad,
                        E::SoftWallPush, E::HWG, E::RejectRoad, E::Star, E::Bullet,
                        E::AirtimeOver20});
                const unsigned s1 = bits({E::MovingWaterStickyRoad, E::MovingWaterDecaySpeed,
                        E::MovingWaterVertical, E::JumpPadFixedSpeed, E::ZipperBoost,
                        E::ZipperStick, E::ZipperTrick, E::HalfpipeMidair, E::EndHalfPipe,
                        E::DisableAcceleration, E::SoftWallSuspension, E::SoftWallUnlockRotation,
                        E::AutoDrift, E::DriftAuto, E::SlipdriftCharge, E::VehicleBodyFloorCollision,
                        E::AnyWheelCollision, E::AllWheelsCollision, E::GroundStart, E::AirStart});
                std::fprintf(csv, "%u,%.3f,%.3f,%.3f,%.4f,%u,%.5f,%u,%.3f,%.3f,%d,%d,%u,%u,%u,%u,%u\n",
                        frame, kart->pos().x, kart->pos().y, kart->pos().z, kart->move()->speed(),
                        p.checkpointId(), p.raceCompletion(), static_cast<unsigned>(in.buttons),
                        in.stick.x, in.stick.y, static_cast<int>(in.trick),
                        static_cast<int>(kart->move()->driftState()),
                        static_cast<unsigned>(kart->move()->mtCharge()), 0u, s0, s1,
                        static_cast<unsigned>(kart->state()->airtime()));
            }
        }
    }
    // mkw-3ds track sweeps (KINOKO_NAN_CHECK): the first object whose position
    // is not finite, once.
    static const bool nanCheck = std::getenv("KINOKO_NAN_CHECK") != nullptr;
    static bool nanReported = false;
    if (nanCheck && !nanReported) {
        static u32 frame = 0;
        ++frame;
        // getPosition() is what the game's sound actors read; drivable
        // objects live in their own director.
        auto check = [&](const auto &objects, const char *kind) {
            for (auto *obj : objects) {
                if (nanReported) {
                    return;
                }
                const auto &p = obj->getPosition();
                if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
                    std::printf("NAN %s object 0x%x at frame %u\n", kind,
                            static_cast<unsigned>(obj->id()), frame);
                    nanReported = true;
                }
            }
        };
        if (std::getenv("KINOKO_POS_TRACE") && frame % 30 == 0 && frame <= 900) {
            const auto &p = Kart::KartObjectManager::Instance()->object(0)->pos();
            std::printf("POS frame %u %.1f %.1f %.1f\n", frame, p.x, p.y, p.z);
        }
        if (auto *dir = Field::ObjectDirector::Instance()) {
            check(dir->objects(), "field");
        }
        if (auto *dir = Field::ObjectDrivableDirector::Instance()) {
            check(dir->objects(), "drivable");
        }
    }
}

/// @brief Executes a run.
/// @details A run consists of replaying a ghost.
/// @return Whether the run was successful or not.
bool KReplaySystem::run() {
    // Port check (KINOKO_REINIT_TEST=N): a course preview of N held frames,
    // then ObjectDirector::init() at the cut, must leave every object exactly
    // where a freshly built scene puts it (retail rebuilds the scene there).
    if (const char *env = std::getenv("KINOKO_REINIT_TEST")) {
        return runReinitTest(std::atoi(env));
    }

    while (!calcEnd()) {
        calc();
    }

    return success();
}

// KINOKO_REINIT_SKIP="0x191,0xe3": extra object types left out of the re-init.
static std::vector<u16> s_extraSkip;
static bool ExtraSkip(u16 id) {
    for (u16 s : s_extraSkip) {
        if (s == id) {
            return true;
        }
    }
    return false;
}

bool KReplaySystem::runReinitTest(int previewFrames) {
    if (const char *skip = std::getenv("KINOKO_REINIT_SKIP")) {
        for (const char *p = skip; *p;) {
            char *end = nullptr;
            s_extraSkip.push_back(static_cast<u16>(std::strtoul(p, &end, 0)));
            p = *end ? end + 1 : end;
        }
        Field::ObjectDirector::s_reinitExtraSkip = ExtraSkip;
    }
    if (std::getenv("KINOKO_REINIT_ALL")) {
        Field::ObjectDirector::s_reinitAll = true;
    }
    constexpr int FRAMES = 420; // the 172 intro frames, the 240 countdown, a few more
    auto snapshot = [](std::vector<f32> &out) {
        out.clear();
        for (const auto *obj : Field::ObjectDirector::Instance()->objects()) {
            const auto &p = obj->pos();
            const auto &s = obj->scale();
            const auto &m = obj->transform();
            out.insert(out.end(), {p.x, p.y, p.z, s.x, s.y, s.z});
            for (int r = 0; r < 3; ++r) {
                for (int c = 0; c < 4; ++c) {
                    out.push_back(m[r, c]);
                }
            }
        }
        // The race RNG last (as raw bits): it must follow the fresh scene's too.
        const u64 rng = System::RaceManager::Instance()->random().state();
        f32 words[2];
        std::memcpy(words, &rng, sizeof rng);
        out.insert(out.end(), {words[0], words[1]});
    };
    constexpr size_t PER_OBJECT = 18;
    std::vector<std::vector<f32>> fresh(FRAMES), rerun(FRAMES);
    std::vector<u32> ids;
    std::vector<const char *> names;
    for (const auto *obj : Field::ObjectDirector::Instance()->objects()) {
        ids.push_back(static_cast<u32>(obj->id()));
        const auto &flowTable = Field::ObjectDirector::Instance()->flowTable();
        const auto *set = flowTable.set(flowTable.slot(obj->id()));
        names.push_back(set ? set->name : nullptr);
    }
    if (std::getenv("KINOKO_REINIT_IDS")) {
        for (u32 id : ids) {
            std::printf("0x%x ", id);
        }
        std::printf("\n");
    }
    // Two processes, no in-process scene restart: KINOKO_REINIT_FRESH names a
    // file; the first run (file absent) records the fresh scene into it, the
    // second runs the preview + re-init and compares against it.
    const char *freshPath = std::getenv("KINOKO_REINIT_FRESH");
    if (!freshPath) {
        std::printf("set KINOKO_REINIT_FRESH\n");
        return false;
    }
    if (FILE *in = std::fopen(freshPath, "rb")) {
        for (auto &frame : fresh) {
            u32 n = 0;
            if (std::fread(&n, sizeof n, 1, in) != 1) {
                std::fclose(in);
                std::printf("fresh file short\n");
                return false;
            }
            frame.resize(n);
            if (n && std::fread(frame.data(), sizeof(f32), n, in) != n) {
                std::fclose(in);
                std::printf("fresh file short\n");
                return false;
            }
        }
        std::fclose(in);
    } else {
        FILE *out = std::fopen(freshPath, "wb");
        for (int f = 0; f < FRAMES; ++f) {
            calc();
            snapshot(fresh[f]);
            const u32 n = static_cast<u32>(fresh[f].size());
            std::fwrite(&n, sizeof n, 1, out);
            std::fwrite(fresh[f].data(), sizeof(f32), n, out);
        }
        std::fclose(out);
        std::printf("fresh recorded\n");
        return true;
    }

    System::RaceManager::Instance()->setIntroHeld(true);
    for (int f = 0; f < previewFrames; ++f) {
        calc();
    }
    Field::ObjectDirector::Instance()->reinitForRace();
    System::RaceManager::Instance()->setIntroHeld(false);
    for (int f = 0; f < FRAMES; ++f) {
        calc();
        snapshot(rerun[f]);
    }

    std::vector<int> firstBad(ids.size(), -1);
    size_t bad = 0;
    for (int f = 0; f < FRAMES; ++f) {
        if (fresh[f].size() == rerun[f].size() &&
                std::memcmp(&fresh[f][fresh[f].size() - 2], &rerun[f][rerun[f].size() - 2],
                        2 * sizeof(f32)) != 0) {
            std::printf("race RNG differs from frame %d\n", f);
            ++bad;
            break;
        }
    }
    for (int f = 0; f < FRAMES; ++f) {
        if (fresh[f].size() != rerun[f].size()) {
            std::printf("object count differs at frame %d\n", f);
            return false;
        }
        for (size_t o = 0; o < ids.size(); ++o) {
            if (firstBad[o] >= 0 ||
                    Field::ObjectDirector::ReinitSkipped(static_cast<Field::ObjectId>(ids[o]))) {
                continue;
            }
            if (std::memcmp(&fresh[f][o * PER_OBJECT], &rerun[f][o * PER_OBJECT],
                        PER_OBJECT * sizeof(f32)) != 0) {
                firstBad[o] = f;
                ++bad;
            }
        }
    }
    for (size_t o = 0; o < ids.size(); ++o) {
        if (firstBad[o] >= 0) {
            const f32 *a = &fresh[firstBad[o]][o * PER_OBJECT];
            const f32 *b = &rerun[firstBad[o]][o * PER_OBJECT];
            std::printf("object %zu id 0x%x (%s) differs from frame %d: pos %.3f %.3f %.3f vs %.3f %.3f "
                        "%.3f, scale %.3f vs %.3f, rot00 %.4f vs %.4f\n",
                    o, ids[o], names[o] ? names[o] : "?", firstBad[o], a[0], a[1], a[2], b[0], b[1], b[2], a[3], b[3], a[6],
                    b[6]);
        }
    }
    std::printf("reinit test: %zu objects, %zu differ (preview %d frames)\n", ids.size(), bad,
            previewFrames);
    return bad == 0;
}

/// @brief Parses non-generic command line options.
/// @details The only currently accepted option is the ghost flag.
/// @param argc The number of arguments.
/// @param argv The arguments.
void KReplaySystem::parseOptions(int argc, char **argv) {
    if (argc < 2) {
        PANIC("Expected ghost argument!");
    }

    for (int i = 0; i < argc; ++i) {
        std::optional<Host::EOption> flag = Host::Option::CheckFlag(argv[i]);
        if (!flag || *flag == Host::EOption::Invalid) {
            WARN("Expected a flag! Got: %s", argv[i]);
            continue;
        }

        switch (*flag) {
        case Host::EOption::Ghost: {
            ASSERT(i + 1 < argc);

            m_currentGhostFileName = argv[++i];
            m_currentRawGhost =
                    Abstract::File::LoadHost(m_currentGhostFileName, m_currentRawGhostSize);

            if (m_currentRawGhostSize < System::RKG_HEADER_SIZE ||
                    m_currentRawGhostSize > sizeof(System::RawGhostFile)) {
                PANIC("File cannot be a ghost! Check the file size.");
            }

            // Creating the raw ghost file validates it
            System::RawGhostFile file = System::RawGhostFile(m_currentRawGhost);

            m_currentGhost = EGG::egg_new<System::GhostFile>(file);
            ASSERT(m_currentGhost);
        } break;
        case Host::EOption::Invalid:
        default:
            PANIC("Invalid flag!");
            break;
        }
    }
}

KReplaySystem *KReplaySystem::CreateInstance() {
    ASSERT(!s_instance);
    s_instance = EGG::egg_new<KReplaySystem>();
    return static_cast<KReplaySystem *>(s_instance);
}

void KReplaySystem::DestroyInstance() {
    ASSERT(s_instance);
    auto *instance = s_instance;
    s_instance = nullptr;
    EGG::egg_delete(instance);
}

KReplaySystem::KReplaySystem()
    : m_currentGhostFileName(nullptr), m_currentGhost(nullptr), m_currentRawGhost(nullptr),
      m_currentRawGhostSize(0) {}

KReplaySystem::~KReplaySystem() {
    if (s_instance) {
        s_instance = nullptr;
        WARN("KReplaySystem instance not explicitly handled!");
    }

    EGG::egg_delete(m_sceneMgr);
    EGG::egg_delete(m_currentGhost);
    delete[] m_currentRawGhost;
}

/// @brief Determines whether or not the ghost simulation should end.
/// @return Whether the ghost should end or not.
bool KReplaySystem::calcEnd() const {
    constexpr u16 MAX_MINUTE_COUNT = 10;

    const auto *raceManager = System::RaceManager::Instance();
    if (raceManager->stage() == System::RaceManager::Stage::FinishGlobal) {
        return true;
    }

    if (raceManager->timerManager().currentTimer().min >= MAX_MINUTE_COUNT) {
        return true;
    }

    return false;
}

/// @brief Reports failure to file.
/// @param msg The message to report.
void KReplaySystem::reportFail(const std::string &msg) const {
    std::string report(m_currentGhostFileName);
    report += "\n" + std::string(msg);
    std::printf("RESULT %s\n", msg.c_str());
    Abstract::File::Append("results.txt", report.c_str(), report.size());
}

/// @brief Determines whether the simulation was a success or not.
/// @return Whether the simulation was a success or not.
bool KReplaySystem::success() const {
    auto format = [](const System::Timer &timer) {
        std::ostringstream oss;
        oss << std::setw(2) << std::setfill('0') << timer.min << ":" << std::setw(2)
            << std::setfill('0') << timer.sec << "." << std::setw(3) << std::setfill('0')
            << timer.mil;
        return oss.str();
    };

    const auto *raceManager = System::RaceManager::Instance();
    if (raceManager->stage() != System::RaceManager::Stage::FinishGlobal) {
        m_sceneMgr->currentScene()->heap()->enableAllocation();
        reportFail("Race didn't finish");
        return false;
    }

    if (std::getenv("KINOKO_TRACE_EVENTS")) {
        const auto &pl = System::RaceManager::Instance()->player();
        for (size_t i = 0; i < std::min<size_t>(m_currentGhost->lapCount(), 5); ++i) {
            const System::Timer a = m_currentGhost->lapTimer(i), b = pl.getLapSplit(i + 1);
            std::printf("SPLIT %zu ghost %u:%02u.%03u ours %u:%02u.%03u\n", i + 1, a.min, a.sec, a.mil,
                    b.min, b.sec, b.mil);
        }
        const System::Timer a = m_currentGhost->raceTimer(), b = pl.raceTimer();
        std::printf("FINAL ghost %u:%02u.%03u ours %u:%02u.%03u\n", a.min, a.sec, a.mil, b.min, b.sec,
                b.mil);
    }
    s32 desyncingTimerIdx = getDesyncingTimerIdx();
    if (desyncingTimerIdx != -1) {
        m_sceneMgr->currentScene()->heap()->enableAllocation();
        std::string msg;

        const auto [correct, incorrect] = getDesyncingTimer(desyncingTimerIdx);
        if (desyncingTimerIdx == 0) {
            msg = "Final timer desync!";
        } else {
            msg = "Lap " + std::to_string(desyncingTimerIdx) + " timer desync!";
        }

        msg += " Expected " + format(correct) + ", got " + format(incorrect);
        reportFail(msg);
        return false;
    }

    return true;
}

/// @brief Finds the desyncing timer index, if one exists.
/// @return -1 if there's no desync, 0 if the final timer desyncs, and 1+ if a lap timer desyncs.
s32 KReplaySystem::getDesyncingTimerIdx() const {
    const auto &player = System::RaceManager::Instance()->player();
    if (m_currentGhost->raceTimer() != player.raceTimer()) {
        return 0;
    }

    // Retro Rewind tracks run 1-12 laps; the RKG holds the first five splits.
    const size_t laps = std::min<size_t>(m_currentGhost->lapCount() ? m_currentGhost->lapCount() : 3, 5);
    for (size_t i = 0; i < laps; ++i) {
        if (m_currentGhost->lapTimer(i) != player.getLapSplit(i + 1)) {
            return i + 1;
        }
    }

    return -1;
}

/// @brief Gets the desyncing timer according to the index.
/// @param i Index to the desyncing timer. Cannot be -1.
/// @return The pair of timers. The first is the correct one, and the second is the incorrect one.
KReplaySystem::DesyncingTimerPair KReplaySystem::getDesyncingTimer(s32 i) const {
    auto cond = i <=> 0;
    ASSERT(cond != std::strong_ordering::less);

    if (cond == std::strong_ordering::equal) {
        const auto &correct = m_currentGhost->raceTimer();
        const auto &incorrect = System::RaceManager::Instance()->player().raceTimer();
        ASSERT(correct != incorrect);
        return DesyncingTimerPair(correct, incorrect);
    } else if (cond == std::strong_ordering::greater) {
        const auto &correct = m_currentGhost->lapTimer(i - 1);
        const auto &incorrect = System::RaceManager::Instance()->player().lapTimer(i - 1);
        ASSERT(correct != incorrect);
        return DesyncingTimerPair(correct, incorrect);
    }

    // This is unreachable
    return DesyncingTimerPair(System::Timer(), System::Timer());
}

/// @brief Initializes the race configuration as needed for replays.
/// @param config The race configuration instance.
/// @param arg Unused optional argument.
void KReplaySystem::OnInit(System::RaceConfig *config, void * /* arg */) {
    config->setGhost(Instance()->m_currentRawGhost);
    config->raceScenario().players[0].type = System::RaceConfig::Player::Type::Ghost;

    // Retro Rewind expert ghosts (KINOKO_RR=1): RR's Time Trial rules; the TT
    // mode (KINOKO_RR_TT = 150, 200, 150F or 200F) picks the engine class as
    // ExpSinglePlayer.cpp SetCC does (200 modes race in the 100cc slot).
    auto &rr = System::RetroRewindRules::Get();
    rr = System::RetroRewindRules();
    // Retro Rewind HideShockSpin: the ghost's racer and skin slot (RKG 0x38) against the game's
    // table of skins with a shockHit clip, as the game decides it (mkw/skin_anims.hpp).
    rr.hideShockSpin = mkw::skinanims::ghostHidesShockSpin(Instance()->m_currentRawGhost,
                               Instance()->m_currentRawGhostSize) ?
            1 :
            0;
    if (const char *hide = std::getenv("KINOKO_HIDE_SHOCK_SPIN")) {
        rr.hideShockSpin = hide[0] == '1' ? 1 : 0;
    }
    rr.hideShockSpinKnown = true;
    if (rr.hideShockSpin) {
        std::printf("RR hideShockSpin on (ghost skin has shockHit)\n");
    }
    if (const char *on = std::getenv("KINOKO_RR"); on && on[0] == '1') {
        rr.enabled = true;
        const char *tt = std::getenv("KINOKO_RR_TT");
        const bool tt200 = tt && tt[0] == '2';
        const bool feather = tt && std::strchr(tt, 'F');
        config->raceScenario().engineClass = tt200 ? 1 : 2;
        rr.feather = feather;
        if (const char *umt = std::getenv("KINOKO_RR_UMT")) {
            rr.umts = umt[0] == '1';
        }
        if (const char *hy = std::getenv("KINOKO_RR_HYBRID")) {
            rr.hybridDrift = hy[0] == '1';
        }
        if (const char *off = std::getenv("KINOKO_RR_OFF")) {
            rr.testOff = static_cast<u8>(std::strtoul(off, nullptr, 0));
        }
    }
}

} // namespace Kinoko

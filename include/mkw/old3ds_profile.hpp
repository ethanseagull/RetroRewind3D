#pragma once
// The Old 3DS profile (user, Nov 23): a lighter Retro Rewind 3D for consoles that
// are not a New 3DS, on top of what Old 3DS already locks (the Performance
// settings preset, 30 fps races, RenderQuality::setReduced). New 3DS keeps
// every value below at its default, so nothing changes there.
//   1 skins off: every racer races and shows with its retail look; the
//     character page answers L/R with "Not available" (MenuState::skinsLocked)
//   3 race sound: wave cache at most 384 KB (640), the player's voice group
//     plays through the cache instead of staying resident
//   5 the 3D slider is ignored (no right eye)
//   6 course objects: hidden at 0.7x retail's clip distance, their -low
//     models from 0.7x the distance
//   7 at most 64 live effect particles (pool 1024; New 3DS races peak at
//     about 110-140 in Azahar); kart effect LOD as retail's 3-4 screen rule
//     (full effects for the nearest other kart only)
//   8 16 sound voices (24)
//   9 no shadow volumes (karts, items, objects, Lakitu)
//  10 course meshes in LINEAR (Model::packCourse, after the course weld):
//     a) parts no draw reads a normal of store vertices without it (44 -> 32
//        bytes); b) vertices no index list uses (the weld's merged-away ones)
//        are freed; c) such parts store s16 positions on one grid per course
//        (track, sky), 28 bytes, near: within half a grid step. a, b exact.
//        a per submesh: a part with some lit submeshes keeps the full record
//        only for the vertices those draw (a vertex shared with a normal-free
//        submesh is stored twice) and the rest without the normal; such
//        parts never take c. Exact.
//     DIAG off-files: o3ds-keep-normals.txt (a), o3ds-no-mesh-compact.txt (b),
//     o3ds-float-positions.txt (c), o3ds-part-normals.txt (a per part only).
// DIAG: o3ds-profile-off.txt turns it off on an Old 3DS (A/B), and
// o3ds-profile-on.txt turns it on on a New 3DS (picture comparison).
#include <mkw/console_model.hpp>
#include <cstdio>

namespace mkw {
struct Old3dsProfile {
    bool active=false;
    bool switched=false;          // a DIAG file changed the console's default
    bool noSkins=false;           // 1
    unsigned raceSoundCache=0;    // 3: race wave cache cap in bytes (0: the default)
    bool voicesThroughCache=false;// 3: local voice group not resident
    bool noStereo=false;          // 5
    float drawDistance=1.f;       // 6: retail clip distance and -low switch scale
    unsigned particleLimit=0;     // 7: live particles (0: the pool's capacity)
    unsigned kartEffectScreens=0; // 7: KartEffectLod screens (0: unchanged)
    int voices=0;                 // 8: hardware voices (0: VoiceMax)
    bool noShadowVolumes=false;   // 9
    bool meshNoNormals=false;     // 10a
    bool meshCompact=false;       // 10b
    bool meshShortPositions=false;// 10c
    bool meshSubmeshNormals=false;// 10a per submesh
};
inline const Old3dsProfile& old3dsProfile(){
    static const Old3dsProfile profile=[]{
        Old3dsProfile p;
        bool on=!isNew3ds();
#ifndef MKW_RELEASE
        auto exists=[](const char* path){FILE* f=std::fopen(path,"rb");if(f)std::fclose(f);return f!=nullptr;};
        if(on&&exists("sdmc:/3ds/RetroRewind3D/o3ds-profile-off.txt")){on=false;p.switched=true;}
        else if(!on&&exists("sdmc:/3ds/RetroRewind3D/o3ds-profile-on.txt")){on=true;p.switched=true;}
#endif
        if(!on)return p;
        p.active=true;p.noSkins=true;p.raceSoundCache=384u*1024;p.voicesThroughCache=true;p.noStereo=true;
        p.drawDistance=.7f;p.particleLimit=64;p.kartEffectScreens=3;p.voices=16;p.noShadowVolumes=true;
        p.meshNoNormals=p.meshCompact=p.meshShortPositions=p.meshSubmeshNormals=true;
#ifndef MKW_RELEASE
        if(exists("sdmc:/3ds/RetroRewind3D/o3ds-keep-normals.txt"))p.meshNoNormals=false;
        if(exists("sdmc:/3ds/RetroRewind3D/o3ds-no-mesh-compact.txt"))p.meshCompact=false;
        if(exists("sdmc:/3ds/RetroRewind3D/o3ds-float-positions.txt"))p.meshShortPositions=false;
        if(exists("sdmc:/3ds/RetroRewind3D/o3ds-part-normals.txt"))p.meshSubmeshNormals=false;
#endif
        return p;
    }();
    return profile;
}
}

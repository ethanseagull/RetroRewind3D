#pragma once
#include <functional>
#include "mkw/renderer.hpp"
#include <memory>
#include <vector>
namespace mkw {
// Course objects whose archives were cooked with the same texture (Daisy
// Circuit's three MiiObjD signs, Coconut Mall's cara1-3) share one copy of
// it, so LINEAR and VRAM hold it once. A/B: no-texture-share.txt.
inline bool shareObjectTextures=true;
// The last course load's shared copies and their bytes (runtime.log).
inline unsigned sharedObjectTextures=0;inline std::size_t sharedObjectTextureBytes=0;
// Course-object meshes are cooked with identical corners welded for the
// post-vertex cache (tools/object_weld.py). DIAG A/B: true loads the unwelded copies the
// cook keeps beside them (<name>_pv.gmdl/.dobj) where they exist
// (no-object-weld.txt, object-weld-alternate.txt). Set before a course load.
inline bool objectWeldOff=false;
// The last course load's meshes and banks loaded from those copies (runtime.log).
inline unsigned unweldedObjectMeshes=0,unweldedObjectBanks=0;
// The last course load's whole-model billboards ("@bb" list lines) and the placements
// drawn with them (runtime.log; one view-space basis per placement per frame).
inline unsigned billboardObjectModels=0,billboardObjectPlacements=0;
// Off (no-billboard.txt): "@bb" models draw fixed at their placement, as before Phase 2.
inline bool objectBillboards=true;
// Off (no-pukupuku.txt): cheep cheeps stand at their placement playing the swim clip, as before.
inline bool pukupukuMotion=true;
// Off (no-statue-slot.txt): Block Plaza statue hiding on catalog course 33 only, as before.
inline bool statueSlotGate=true;
// Live stadium screens. Retail ties the picture to the object class, not the course: the
// one screen class (ctor USA 0x8084bdcc, vtable 0x808d5e3c) behind WLscreenGC, dkmonitor and
// fks_screen_wii loads "<resource>.brres" and, in single view (RaceConfig +37 == 1), binds
// the shared EFB copy to the model's texture named "wl_screen1" (loader 0x8084bf34..c084).
// The texture's index in a placement's cooked model (-1: none), and whether a course
// (visuals-list number) places one.
// Off (no-screen-class.txt): only the retail courses 6/18/35, the course-id gate before Phase 2.
inline bool stadiumScreenClass=true;
int stadiumScreenTexture(int course,const char* resource);
bool stadiumScreenCourse(int course);
// Course-object presentation. Original per-MDL0 models and animation banks
// (tools/cook_course_objects.py) are drawn from Kinoko's live object state, or
// for placements Kinoko does not simulate, from their retail presentation
// rules. Owns shared meshes only, never physics. Call reset after a GPU wait.
class CourseObjects {
public:
    CourseObjects();
    ~CourseObjects();
    bool loadCoconut();
    bool loadCourse(int courseId);
    // Old 3DS: open the fire bar phase stream once the opponents are loaded, so its
    // heap budget sees what they took (a first race has no kept banks yet).
    bool loadFirePhases();
    // The race scene was (re)created: re-link placements to new objects.
    void invalidate();
    // Simulation event, before prepare: restart this racer's authored lava splash.
    void triggerLavaSplash(unsigned racer,Vec3 position,float scale,unsigned tick);
    // Future race overlays share LINEAR with optional per-instance skin copies.
    void setAllocationReserve(std::size_t bytes);
    // Records this frame's sky and object draws (poses, skinning, materials) on
    // the job worker; call after Renderer::begin with the same tick and camera
    // as drawSky/draw, which then replay them in order. Without it they record
    // inline. The race must not step in between.
    void prepare(const Renderer& renderer,unsigned tick,Vec3 camera);
    // Before Renderer::begin: supply the placed stadium display faces for
    // conservative capture visibility, independently of their frame/stands.
    void requestStadiumScreen(Renderer& renderer);
    // tick: simulation frames since the race scene began.
    void draw(Renderer& renderer,unsigned tick,Vec3 camera);
    // Transparent tide layers, after opaque scenery and racers, before effects.
    void drawWater(Renderer& renderer);
    // Dynamic Shadows: only bobbing/deforming bridge supports hide a wheel's contact
    // shade; never all moving platforms.
    bool suppressWheelContact(Vec3 center,float radius) const;
    // Dynamic Shadows' object receivers from this frame's recorded draws.
    const std::vector<Renderer::ShadowReceiver>& shadowReceivers(Vec3 origin,float radius);
    // Only bobbing/deforming bridge supports; never all moving platforms.
    // Sky-pass objects (suns, Rainbow Road's Earth glow): drawn after the sky,
    // before the course, so walls and scenery cover them.
    void drawSky(Renderer& renderer,unsigned tick,Vec3 camera);
    void reset();
    void suspendGraphics();
    bool resumeGraphics();
    // Renderer::moveToVram for every object model's textures; returns the
    // number moved. GPU idle (Renderer::waitForGpu).
    unsigned moveTexturesToVram(Renderer& renderer,std::size_t reserve,Renderer::VramLeft* left=nullptr);
    // Custom tracks' scenery models under sun-class names (ObjModel::worldModel): the
    // course texture placement ranks their textures with the track's.
    void forEachWorldModel(const std::function<void(Model&)>& each) const;
    // DIAG texture watch: every object model texture as (object model index, texture index, texture).
    template<class F> void forEachTexture(F&& f) const {forEachTextureImpl([&](unsigned m,unsigned i,const Texture* t){f(m,i,t);});}
    void forEachTextureImpl(const std::function<void(unsigned,unsigned,const Texture*)>& f) const;
    // DIAG: the object model's name (resource/name, or palm) for the model index forEachTexture passes.
    std::string modelName(unsigned m) const;
    unsigned palmCount() const;
    unsigned modelCount() const;
    // QA review: one placement per object type, with its live world bounds.
    struct ReviewTarget {char name[32];unsigned visual;Vec3 center;float radius;};
    std::vector<ReviewTarget> reviewTargets();
    bool reviewBounds(unsigned visual,Vec3& center,float& radius);
    // DIAG static precull counts (totals; eligible: this course's visuals):
    // tested, culled, and culled presenters that would have drawn (precull-check.txt).
    struct PrecullStats {unsigned long eligible=0,tested=0,culled=0,violations=0;};
    static PrecullStats precullTotals();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}

#include <mkw/race_flow_ui.hpp>
#include <mkw/race_flow_draw.hpp>
#include <mkw/race_flow_layout.hpp>
#include <mkw/race_intro_layout.hpp>
#include <mkw/race_results.hpp>
#include <mkw/battle_result_assets.hpp>
#include <mkw/battle_result_panel.hpp>
#include <mkw/rr_hud_assets.hpp>
#include <mkw/skins.hpp>
#include <cstdio>
#include <mkw/renderer.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <type_traits>

namespace mkw {
namespace {
GPU_TEXTURE_WRAP_PARAM wrapMode(uint8_t gx){return gx==1?GPU_REPEAT:gx==2?GPU_MIRRORED_REPEAT:GPU_CLAMP_TO_EDGE;}
static_assert(sizeof(FlowQuad)==sizeof(Renderer::MaterialQuad)&&std::is_standard_layout_v<FlowQuad>&&std::is_standard_layout_v<Renderer::MaterialQuad>,
              "FlowQuad mirrors Renderer::MaterialQuad");
}

struct RaceFlowUi::Impl {
 Texture wipe;
 std::array<Texture,2> intro;unsigned introIcon=~0u;bool introLoaded=false;
 std::array<Texture,FlowResultTextures.size()> results;unsigned loaded=0;bool failed=false;
 FlowDrawer drawer;
 std::array<Texture,5> battleFont;unsigned battleLoaded=0;bool battle=false;BattleResultPanel battlePanel;
 Renderer* renderer=nullptr;
 const Texture* miiPortrait=nullptr; // borrowed from RaceBottomScreen; no allocation
 std::array<Texture,std::size(RrHudTextures)> rrHud;bool rrHudLoaded=false;
 // Retro Rewind skin portraits by racer (setSkinPortraits), loaded with the results.
 std::array<std::array<char,48>,12> skinPaths{};std::array<Texture,12> skins;unsigned skinsLoaded=0;
 // Their skin names (CharaRR.bmg), shown while the info font is loaded.
 std::array<const char*,12> skinNames{};
 // Mii racers' names (setMiiNames); a skin name wins (a Mii has no skins).
 std::array<std::array<char,32>,12> miiNames{};
 static void submitRrHud(const FlowBatch& batch,void* context){
  auto& m=*static_cast<Impl*>(context);
  if(batch.texture<0||unsigned(batch.texture)>=m.rrHud.size()||!m.rrHud[batch.texture].ready)return;
  m.renderer->drawScreenMaterialQuads(&m.rrHud[batch.texture],reinterpret_cast<const Renderer::MaterialQuad*>(batch.quads),batch.count,batch.color0,batch.color1,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
 }
 static void submit(const FlowBatch& batch,void* context){
  auto& m=*static_cast<Impl*>(context);
  // Skin names in the result rows: the Retro Rewind info font.
  if(batch.texture==FlowRrInfoFontTexture){FlowBatch font=batch;font.texture=RrInfoFont.texture;submitRrHud(font,context);return;}
  const int skin=FlowSkinPortraitTexture-batch.texture;
  const Texture* t=batch.texture==FlowMiiPortraitTexture?m.miiPortrait:skin>=0&&skin<12?&m.skins[skin]:batch.texture>=0&&unsigned(batch.texture)<m.results.size()?&m.results[batch.texture]:nullptr;
  if(batch.texture!=-1&&(!t||!t->ready))return;
  // The sampler wrap is set where the quads are drawn (the render thread in races).
  m.renderer->drawScreenMaterialQuads(t,reinterpret_cast<const Renderer::MaterialQuad*>(batch.quads),batch.count,batch.color0,batch.color1,
                                     wrapMode(batch.wrapS),wrapMode(batch.wrapT));
 }
 static void submitIntro(const FlowBatch& batch,void* context){
  auto& m=*static_cast<Impl*>(context);
  // Texture 2: the Retro Rewind info font (the author line).
  if(batch.texture==2){FlowBatch font=batch;font.texture=RrInfoFont.texture;submitRrHud(font,context);return;}
  if(batch.texture<0||unsigned(batch.texture)>=m.intro.size())return;
  auto& t=m.intro[batch.texture];if(!t.ready)return;
  m.renderer->drawScreenMaterialQuads(&t,reinterpret_cast<const Renderer::MaterialQuad*>(batch.quads),batch.count,batch.color0,batch.color1,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
 }
 static void submitBattle(const FlowBatch& batch,void* context){
  auto& m=*static_cast<Impl*>(context);if(batch.texture<0||unsigned(batch.texture)>=m.battleFont.size()||!m.battleFont[batch.texture].ready)return;
  m.renderer->drawScreenMaterialQuads(&m.battleFont[batch.texture],reinterpret_cast<const Renderer::MaterialQuad*>(batch.quads),batch.count,batch.color0,batch.color1,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
 }

};

RaceFlowUi::RaceFlowUi():impl_(std::make_unique<Impl>()){}
RaceFlowUi::~RaceFlowUi()=default;

bool RaceFlowUi::load(){
 auto& m=*impl_;
 if(!m.wipe.ready){
  if(!m.wipe.load("textures/flow_wipe.t3x"))return false;
  C3D_TexSetWrap(&m.wipe.gpu,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE); // sampler 0x1c04: clamp, clamp
 }
 return true;
}

void RaceFlowUi::unload(){impl_->wipe.reset();unloadResults();unloadIntro();unloadRrHud();}

bool RaceFlowUi::loadIntro(const RaceIntroInfo& info){
 auto& m=*impl_;const unsigned icon=mkw::introIcon(info);
 // Only the current mode/cup texture is loaded; no full menu cache or all-cup atlas.
 if(!m.intro[0].ready&&!m.intro[0].load(IntroTextures[0]))return false;
 if(info.mode!=2&&(!m.intro[1].ready||m.introIcon!=icon)){
  m.intro[1].reset();if(!m.intro[1].load(IntroTextures[icon+1]))return false;
 }
 m.introIcon=icon;m.introLoaded=true;return true;
}
void RaceFlowUi::unloadIntro(){for(auto& t:impl_->intro)t.reset();impl_->introLoaded=false;impl_->introIcon=~0u;}
void RaceFlowUi::retireIntro(Renderer& renderer){
 // Ownership moves field by field: Texture has no move, and reset() frees.
 auto held=std::make_unique<std::array<Texture,2>>();
 for(unsigned i=0;i<2;++i){auto& from=impl_->intro[i];auto& to=(*held)[i];
  to.gpu=from.gpu;to.ready=from.ready;to.noMipSampler=from.noMipSampler;to.materialSamplers=from.materialSamplers;
  from.gpu={};from.noMipSampler={};from.materialSamplers={};from.ready=false;}
 renderer.retire(std::move(held));
 impl_->introLoaded=false;impl_->introIcon=~0u;
}
bool RaceFlowUi::loadRrHud(bool controls){
 auto& m=*impl_;if(!RrHudAvailable)return false;
 for(unsigned i=0;i<m.rrHud.size();++i){
  if(!controls&&int(i)!=RrInfoFont.texture&&int(i)!=RrDiffFont.texture)continue;
  if(!m.rrHud[i].ready&&!m.rrHud[i].load(RrHudTextures[i]))return false;
 }
 m.rrHudLoaded=true;return true;
}
void RaceFlowUi::unloadRrHud(){for(auto& t:impl_->rrHud)t.reset();impl_->rrHudLoaded=false;}
void RaceFlowUi::drawRrHud(Renderer& renderer,const RrHudState& state){
 auto& m=*impl_;if(!m.rrHudLoaded)return;
 m.renderer=&renderer;m.drawer.drawRrHud(state,&Impl::submitRrHud,&m);
}
void RaceFlowUi::drawRrGhostDiff(Renderer& renderer,unsigned diffMs,bool faster,float frame,unsigned slot,unsigned toPosition){
 auto& m=*impl_;if(!m.rrHudLoaded)return;
 m.renderer=&renderer;m.drawer.drawRrGhostDiff(diffMs,faster,frame,&Impl::submitRrHud,&m,slot,toPosition);
}
void RaceFlowUi::drawRrInfo(Renderer& renderer,unsigned course,bool music){
 auto& m=*impl_;if(!m.rrHudLoaded)return;
 m.renderer=&renderer;m.drawer.drawRrInfo(course,music,&Impl::submitRrHud,&m);
}
void RaceFlowUi::drawRrMessage(Renderer& renderer,const char* first,const char* second,float alpha,bool equal){
 auto& m=*impl_;if(!m.rrHudLoaded)return;
 m.renderer=&renderer;m.drawer.drawRrMessage(first,second,&Impl::submitRrHud,&m,alpha,equal);
}
void RaceFlowUi::drawNameText(Renderer& renderer,const char* text,float right,float cy,float height,float alpha,uint32_t rgba,uint32_t bottom){
 auto& m=*impl_;if(!m.rrHudLoaded)return;
 m.renderer=&renderer;m.drawer.drawNameText(text,right,cy,height,alpha,rgba,bottom,&Impl::submitRrHud,&m);
}
void RaceFlowUi::drawIntro(Renderer& renderer,const RaceIntroInfo& info,unsigned frame){
 auto& m=*impl_;if(!m.introLoaded)return;
 RaceIntroInfo shown=info;shown.author=m.rrHudLoaded;
 m.renderer=&renderer;m.drawer.drawIntro(shown,frame,&Impl::submitIntro,&m);
}

bool RaceFlowUi::loadResultsStep(bool battle){
 auto& m=*impl_;m.battle=battle;
 if(m.failed)return false;
 if(m.loaded<m.results.size()){
  if(!m.results[m.loaded].load(FlowResultTextures[m.loaded])){m.failed=true;return false;}
  ++m.loaded;
 }
 // The skin portraits, one a step, after the results' own textures (a missing one keeps the retail icon).
 if(m.loaded==m.results.size()&&m.skinsLoaded<12){
  const unsigned i=m.skinsLoaded++;
  if(m.skinPaths[i][0]&&m.skins[i].load(m.skinPaths[i].data()))m.drawer.setSkinPortraits(m.drawer.skinPortraitMask()|1u<<i);
  return false;
 }
 if(m.loaded==m.results.size()&&battle&&m.battleLoaded<m.battleFont.size()){if(!m.battleFont[m.battleLoaded].load(BattleResultTextures[m.battleLoaded])){m.failed=true;return false;}++m.battleLoaded;}
 return m.loaded==m.results.size()&&m.skinsLoaded==12&&(!battle||m.battleLoaded==m.battleFont.size());
}
void RaceFlowUi::setSkinPortraits(const std::array<unsigned char,12>& characters,const std::array<unsigned char,12>& slots){
 auto& m=*impl_;
 for(unsigned i=0;i<12;++i)if(!skinPortraitPath(characters[i],slots[i],m.skinPaths[i].data(),unsigned(m.skinPaths[i].size())))m.skinPaths[i][0]=0;
 for(unsigned i=0;i<12;++i)m.skinNames[i]=skinName(characters[i],slots[i]);
}
void RaceFlowUi::setMiiNames(const std::array<std::array<char,32>,12>& names){impl_->miiNames=names;}
void RaceFlowUi::unloadResults(){
 auto& m=*impl_;for(auto& t:m.results)t.reset();
 m.loaded=0;m.failed=false;m.miiPortrait=nullptr;m.drawer.setMiiPortrait(false);
 for(auto& t:m.skins)t.reset();m.skinsLoaded=0;m.drawer.setSkinPortraits(0);m.drawer.reset();for(auto& t:m.battleFont)t.reset();m.battleLoaded=0;m.battle=false;m.battlePanel.reset();
}
bool RaceFlowUi::resultsLoaded()const{return impl_->loaded==impl_->results.size()&&impl_->skinsLoaded==12&&(!impl_->battle||impl_->battleLoaded==impl_->battleFont.size());}
bool RaceFlowUi::resultsFailed()const{return impl_->failed;}
unsigned RaceFlowUi::resultsBytes()const{unsigned n=0;for(const auto& t:impl_->battleFont)n+=t.bytes();for(const auto& t:impl_->results)n+=t.bytes();return n;}

void RaceFlowUi::drawBatch(Renderer& renderer,const FlowBatch& batch){
 auto& m=*impl_;if(!resultsLoaded())return;
 m.renderer=&renderer;Impl::submit(batch,&m);
}
bool RaceFlowUi::skinPortraitReady(unsigned racer)const{return racer<12&&impl_->skins[racer].ready;}
bool RaceFlowUi::infoFontReady()const{
 auto& m=*impl_;return RrHudAvailable&&m.rrHudLoaded&&unsigned(RrInfoFont.texture)<m.rrHud.size()&&m.rrHud[RrInfoFont.texture].ready;
}

void RaceFlowUi::drawWipe(Renderer& renderer,float progress){
 auto& m=*impl_;
 if(progress<0||!m.wipe.ready)return;
 // AnimationGroup::PlayAnimationAtPercent: the frame is percent x the last frame.
 const float frame=std::clamp(progress,0.f,1.f)*float(FlowWipeTranslateT.size()-1);
 const unsigned i=std::min(unsigned(frame),unsigned(FlowWipeTranslateT.size()-2));
 const float t=FlowWipeTranslateT[i]+(FlowWipeTranslateT[i+1]-FlowWipeTranslateT[i])*(frame-float(i));
 // NW4R texture SRT about the centre: v' = scale (v - 0.5) + translate + 0.5.
 const float v0=(FlowWipeScaleT*-.5f+t+.5f)*FlowWipeTextureV,v1=(FlowWipeScaleT*.5f+t+.5f)*FlowWipeTextureV;
 // The pane spans the whole 832x456 screen; colour register 0 is black.
 renderer.drawScreenSpriteRegion(m.wipe,0,0,400,240,0,v0,1,v1,1.f,0x000000ffu);
}

void RaceFlowUi::step(const RaceResultsFlow& flow){auto& m=*impl_;m.drawer.step(flow);m.battlePanel.step(flow);}

void RaceFlowUi::drawResults(Renderer& renderer,const RaceResultsFlow& flow,const Texture* miiPortrait){
 auto& m=*impl_;
 if(!resultsLoaded())return;
 m.renderer=&renderer;
 m.miiPortrait=miiPortrait&&miiPortrait->ready?miiPortrait:nullptr;
 m.drawer.setMiiPortrait(m.miiPortrait!=nullptr);
 const bool font=RrHudAvailable&&m.rrHudLoaded&&unsigned(RrInfoFont.texture)<m.rrHud.size()&&m.rrHud[RrInfoFont.texture].ready;
 std::array<const char*,12> names{};
 if(font)for(unsigned i=0;i<12;++i)names[i]=m.skinNames[i]?m.skinNames[i]:m.miiNames[i][0]?m.miiNames[i].data():nullptr;
 m.drawer.setSkinNames(names);
 m.drawer.draw(flow,&Impl::submit,&m);
 if(flow.showTimes()&&m.rrHudLoaded)m.drawer.drawBoardTimes(flow,&Impl::submitRrHud,&m);
 if(flow.battle()&&m.battleLoaded==m.battleFont.size())m.battlePanel.draw(flow,m.drawer,&Impl::submitBattle,&m);
}
}

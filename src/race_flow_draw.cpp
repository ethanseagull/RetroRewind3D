#include <mkw/flow_text.hpp>
#include <mkw/race_flow_draw.hpp>
#include <mkw/race_flow_layout.hpp>
#include <mkw/race_intro_layout.hpp>
#include <mkw/rr_hud_assets.hpp>
#include <mkw/retro_rewind_courses.hpp>
#include <mkw/hud_slot_color.hpp>
#include <mkw/text_colour.hpp>
#include <mkw/race_flow_pose.hpp>
#include <mkw/race_results.hpp>
#include <mkw/battle_result_assets.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mkw/rr_teams.hpp>
#include <mkw/rr_settings.hpp>

namespace mkw {
namespace {
// Race overlays share the HUD's mapping: 456 layout units span the 240-pixel
// screen height, uniformly, about the screen centre (y up in the layout).
constexpr float Unit=240.f/456.f;

uint32_t pack(const std::array<float,4>& c){
 auto b=[](float v){return uint32_t(std::clamp(std::lround(v),0l,255l));};
 return (b(c[0])<<24)|(b(c[1])<<16)|(b(c[2])<<8)|b(c[3]);
}
uint32_t withAlpha(uint32_t rgba,float alpha){
 return (rgba&0xffffff00u)|uint32_t(std::lround(std::clamp(alpha,0.f,1.f)*float(rgba&0xff)));
}
const FlowGlyph* glyph(const FlowFont& font,char16_t c){
 for(unsigned i=0;i<font.glyphCount;++i)if(font.glyphs[i].code==c)return &font.glyphs[i];
 return nullptr;
}

// A control instance on screen: layout position (x, y) and scale.
struct Placement {float x,y,sx,sy;};


void place(const FlowPanePose& pane,const Placement& at,float lx,float ly,float& sx,float& sy){
 const float x=pane.m[0]*lx+pane.m[1]*ly+pane.m[2],y=pane.m[3]*lx+pane.m[4]*ly+pane.m[5];
 sx=200.f+(at.x+x*at.sx)*Unit;sy=120.f-(at.y+y*at.sy)*Unit;
}

// NW4R picture pane: origin-relative rectangle, texcoords through the
// material's texture SRT (about the texture centre).
template<class Batch>
void pictureQuad(Batch& batch,const FlowPane& def,const FlowPanePose& pane,const FlowMaterialPose& material,const Placement& at,
                 const float* uvRect=nullptr){
 auto* q=batch.add();if(!q)return;
 const float left=-float(def.origin%3)*pane.w*.5f,top=float(def.origin/3)*pane.h*.5f;
 const float lx[4]={left,left+pane.w,left,left+pane.w},ly[4]={top,top,top-pane.h,top-pane.h};
 const auto& srt=material.srt;
 const float r=srt[2]*3.14159265358979323846f/180.f,c=std::cos(r),s=std::sin(r);
 for(unsigned k=0;k<4;++k){
  place(pane,at,lx[k],ly[k],q->x[k],q->y[k]);
  float u=def.uv[k*2],v=def.uv[k*2+1];
  if(uvRect){u=uvRect[0]+u*(uvRect[2]-uvRect[0]);v=uvRect[1]+v*(uvRect[3]-uvRect[1]);}
  else{
   const float du=u-.5f,dv=v-.5f;
   u=srt[3]*c*du-srt[4]*s*dv+srt[0]+.5f;v=srt[3]*s*du+srt[4]*c*dv+srt[1]+.5f;
  }
  q->u[k]=u;q->v[k]=v;q->color[k]=withAlpha(pane.vertex[k],pane.alpha);
 }
}

// Section::Draw keeps LEQUAL depth with writes: an earlier pane with a larger
// z hides this one inside its rectangle. For axis-aligned picture panes the
// visible part is the pane's rectangle minus those occluders, drawn as
// sub-rectangles whose texcoords and colours interpolate the pane's corners.
template<class Batch>
void occludedPicture(Batch& batch,const FlowPane& def,const FlowPanePose& pane,const FlowMaterialPose& material,const Placement& at,
                     const FlowOccluder* occluders,unsigned count,float z,FlowOccluder& self){
 struct Whole {FlowQuad quad;unsigned count=0;FlowQuad* add(){return count?nullptr:(++count,&quad);}} whole;
 pictureQuad(whole,def,pane,material,at);
 const auto& q=whole.quad;
 const float x0=std::min(q.x[0],q.x[1]),x1=std::max(q.x[0],q.x[1]),y0=std::min(q.y[0],q.y[2]),y1=std::max(q.y[0],q.y[2]);
 self={x0,y0,x1,y1,z};
 const bool axisAligned=std::fabs(q.x[0]-q.x[2])<.01f&&std::fabs(q.y[0]-q.y[1])<.01f;
 struct Box {float x0,y0,x1,y1;};
 std::array<Box,16> parts{};unsigned n=0;parts[n++]={x0,y0,x1,y1};
 for(unsigned o=0;o<count&&axisAligned;++o){
  const auto& c=occluders[o];if(c.z<=z)continue; // LEQUAL: equal depths still pass
  std::array<Box,16> next{};unsigned m=0;
  for(unsigned i=0;i<n;++i){
   const Box b=parts[i];
   if(c.x1<=b.x0||c.x0>=b.x1||c.y1<=b.y0||c.y0>=b.y1){if(m<next.size())next[m++]=b;continue;}
   const float ix0=std::max(b.x0,c.x0),ix1=std::min(b.x1,c.x1),iy0=std::max(b.y0,c.y0),iy1=std::min(b.y1,c.y1);
   const Box pieces[4]={{b.x0,b.y0,b.x1,iy0},{b.x0,iy1,b.x1,b.y1},{b.x0,iy0,ix0,iy1},{ix1,iy0,b.x1,iy1}};
   for(const auto& piece:pieces)if(piece.x1-piece.x0>.01f&&piece.y1-piece.y0>.01f&&m<next.size())next[m++]=piece;
  }
  parts=next;n=m;
 }
 // Corner values of the pane (TL, TR, BL, BR) at normalized (s, t).
 const bool flipX=q.x[1]<q.x[0],flipY=q.y[2]<q.y[0];
 auto lerp4=[&](const float* v,float s,float t){return v[0]*(1-s)*(1-t)+v[1]*s*(1-t)+v[2]*(1-s)*t+v[3]*s*t;};
 for(unsigned i=0;i<n;++i){
  auto* out=batch.add();if(!out)return;
  const Box& b=parts[i];
  const float xs[4]={b.x0,b.x1,b.x0,b.x1},ys[4]={b.y0,b.y0,b.y1,b.y1};
  for(unsigned k=0;k<4;++k){
   float s=x1>x0?(xs[k]-x0)/(x1-x0):0,t=y1>y0?(ys[k]-y0)/(y1-y0):0;
   if(flipX)s=1-s;if(flipY)t=1-t;
   out->x[k]=xs[k];out->y[k]=ys[k];out->u[k]=lerp4(q.u,s,t);out->v[k]=lerp4(q.v,s,t);
   uint32_t colour=0;
   for(unsigned shift:{24u,16u,8u,0u}){
    const float c[4]={float((q.color[0]>>shift)&255),float((q.color[1]>>shift)&255),float((q.color[2]>>shift)&255),float((q.color[3]>>shift)&255)};
    colour|=uint32_t(std::clamp(std::lround(lerp4(c,s,t)),0l,255l))<<shift;
   }
   out->color[k]=colour;
  }
 }
}

// NW4R TextBox, one line: fontSize / BRFNT width,height scales each glyph;
// the text position places the line in the box; glyphs carry the top and
// bottom vertex colours (per-glyph vertical gradient).
template<class Batch>
void textQuads(Batch& batch,const FlowPane& def,const FlowPanePose& pane,const Placement& at,const char* text,const FlowFont& font=FlowKanjiFont,bool fit=false,bool uniformFit=false){
 if(!text||!*text)return;
 float scaleX=def.fontW/float(font.width),scaleY=def.fontH/float(font.height);
 float width=0,lineWidth=0;unsigned n=0,lines=1;
 for(const char* p=text;*p;){const auto code=nextFlowGlyph(p);
  if(code==u'\n'){if(n>1)lineWidth+=def.charSpace*float(n-1);width=std::max(width,lineWidth);lineWidth=0;n=0;++lines;continue;}
  if(const auto* g=glyph(font,code)){lineWidth+=float(g->advance)*scaleX;++n;}
 }
 if(n>1)lineWidth+=def.charSpace*float(n-1);width=std::max(width,lineWidth);
 if(fit&&width>pane.w&&width>0){const float ratio=pane.w/width;scaleX*=ratio;if(uniformFit)scaleY*=ratio;width=pane.w;}
 const float lineH=float(font.linefeed)*scaleY,cellH=float(font.cellH)*scaleY;
 const float left=-float(def.origin%3)*pane.w*.5f,top=float(def.origin/3)*pane.h*.5f;
 static constexpr float Align[3]={0,.5f,1};
 auto lineStart=[&](const char* start){float w=0;unsigned count=0;
  for(const char* p=start;*p;){auto c=nextFlowGlyph(p);if(c==u'\n')break;if(auto* g=glyph(font,c)){w+=g->advance*scaleX;++count;}}
  if(count>1)w+=def.charSpace*(count-1);return left+(pane.w-w)*Align[def.textPosition%3];
 };
 float x=lineStart(text),y=top-(pane.h-lineH*lines)*Align[std::min(def.textPosition/3,2)];
 const uint32_t topColor=withAlpha(pane.vertex[0],pane.alpha),bottomColor=withAlpha(pane.vertex[2],pane.alpha);
 for(const char* p=text;*p;){
  const auto code=nextFlowGlyph(p);if(code==u'\n'){x=lineStart(p);y-=lineH;continue;}
  const auto* g=glyph(font,code);if(!g)continue;
  if(g->w>0){
   auto* q=batch.add();if(!q)return;
   const float gx=x+float(g->left)*scaleX,gw=float(g->w)*scaleX;
   const float lx[4]={gx,gx+gw,gx,gx+gw},ly[4]={y,y,y-cellH,y-cellH};
   const float u0=float(g->x)/float(font.atlasW),u1=float(g->x+g->w)/float(font.atlasW);
   const float v0=float(g->y)/float(font.atlasH),v1=float(g->y+font.cellH)/float(font.atlasH);
   const float us[4]={u0,u1,u0,u1},vs[4]={v0,v0,v1,v1};
   for(unsigned k=0;k<4;++k){place(pane,at,lx[k],ly[k],q->x[k],q->y[k]);q->u[k]=us[k];q->v[k]=vs[k];q->color[k]=k<2?topColor:bottomColor;}
  }
  x+=float(g->advance)*scaleX+def.charSpace;
 }
}
}

// Two text lines in one NW4R text box, each with its own font and scale
// (Retro Rewind's name, newline, author at 80% size: ExpansionUIMisc.cpp
// BuildTrackNameAndAuthor): the block is placed as one, the second line one
// first-line linefeed lower. Emits line `which` only (each line's font is
// its own texture).
template<class Batch>
void twoLineText(Batch& batch,const FlowPane& def,const FlowPanePose& pane,const Placement& at,const char* const (&text)[2],
                 const FlowFont* const (&font)[2],const float (&scale)[2],unsigned which,unsigned from=0,unsigned to=~0u){
 float sx[2],sy[2],w[2],lineH[2];
 for(unsigned l=0;l<2;++l){
  sx[l]=def.fontW/float(font[l]->width)*scale[l];sy[l]=def.fontH/float(font[l]->height)*scale[l];
  float width=0;unsigned n=0;
  for(const char* p=text[l];*p;){const auto c=nextFlowGlyph(p);if(const auto* g=glyph(*font[l],c)){width+=float(g->advance)*sx[l];++n;}}
  if(n>1)width+=def.charSpace*float(n-1);
  w[l]=width;lineH[l]=float(font[l]->linefeed)*sy[l];
 }
 static constexpr float Align[3]={0,.5f,1};
 const float left=-float(def.origin%3)*pane.w*.5f,top=float(def.origin/3)*pane.h*.5f;
 float y=top-(pane.h-lineH[0]-lineH[1])*Align[std::min(def.textPosition/3,2)];
 if(which)y-=lineH[0];
 const FlowFont& f=*font[which];
 float x=left+(pane.w-w[which])*Align[def.textPosition%3];
 const float cellH=float(f.cellH)*sy[which];
 const uint32_t topColor=withAlpha(pane.vertex[0],pane.alpha),bottomColor=withAlpha(pane.vertex[2],pane.alpha);
 unsigned position=0;
 for(const char* p=text[which];*p;){
  const unsigned index=position++;
  const auto* g=glyph(f,nextFlowGlyph(p));if(!g)continue;
  if(g->w>0&&index>=from&&index<to){
   auto* q=batch.add();if(!q)return;
   const float gx=x+float(g->left)*sx[which],gw=float(g->w)*sx[which];
   const float lx[4]={gx,gx+gw,gx,gx+gw},ly[4]={y,y,y-cellH,y-cellH};
   const float u0=float(g->x)/float(f.atlasW),u1=float(g->x+g->w)/float(f.atlasW);
   const float v0=float(g->y)/float(f.atlasH),v1=float(g->y+f.cellH)/float(f.atlasH);
   const float us[4]={u0,u1,u0,u1},vs[4]={v0,v0,v1,v1};
   for(unsigned k=0;k<4;++k){place(pane,at,lx[k],ly[k],q->x[k],q->y[k]);q->u[k]=us[k];q->v[k]=vs[k];q->color[k]=k<2?topColor:bottomColor;}
  }
  x+=float(g->advance)*sx[which]+def.charSpace;
 }
}

// A Retro Rewind track name's colour escapes (rr_hud_assets.hpp): calls
// emit(first, end, colour) for each run of characters, colour 0 for the
// text's own (bmgTextColour).
template<class Emit>
void nameColourRuns(unsigned course,Emit&& emit){
 unsigned first=0,end=0,count=0;
 if(course<std::size(RrCourseNameColours)){const unsigned packed=RrCourseNameColours[course];first=packed>>4;count=packed&15;}
 unsigned from=0;uint32_t colour=0;
 for(unsigned i=first;i<first+count&&i<std::size(RrNameColourRuns);++i){
  end=RrNameColourRuns[i].at;if(end>from)emit(from,end,colour);
  from=end;colour=bmgTextColour(RrNameColourRuns[i].colour);
 }
 emit(from,~0u,colour);
}
uint32_t withColour(uint32_t c1,uint32_t colour){return colour?colour|(c1&0xffu):c1;}

unsigned introIcon(const RaceIntroInfo& in){return in.mode==0?std::min(in.cup,7u):in.mode==3?9:in.mode==4?10:8;}

void FlowDrawer::drawIntro(const RaceIntroInfo& in,unsigned frame,FlowSink sink,void* context){
 if(in.course>=std::size(IntroCourseNames))return;
 char label[160];const char* engine=IntroEngineNames[std::min(in.engine,3u)];
 char custom[12];
 if(in.mode==1&&in.customClass>=100){std::snprintf(custom,sizeof custom,"%ucc",in.customClass);engine=custom;}
 // Retro Rewind (ExpansionUIMisc.cpp SetGPIntroInfo): a Retro Rewind cup hides the cup icon and
 // names the cup by its config BMG, which the pack leaves blank (" ").
 const bool rrCup=in.mode==0&&in.cup>=8&&RetroMainCount;
 switch(in.mode){
 case 0:std::snprintf(label,sizeof label,IntroGPTemplates[std::min(in.race,3u)],engine,rrCup?" ":IntroCupNames[in.cup<std::size(IntroCupNames)?in.cup:0]);break;
 case 1:std::snprintf(label,sizeof label,in.teams?IntroTeamVSTemplate:IntroVSTemplate,engine,in.race+1,in.total);break;
 case 3:std::snprintf(label,sizeof label,"%s",IntroBalloonTemplate);break;
 case 4:std::snprintf(label,sizeof label,"%s",IntroCoinTemplate);break;
 default:label[0]=0;break; // Time Trials hides the cup control (RMCU 80833a58).
 }
 for(unsigned control=0;control<2;++control){
  if(control==1&&in.mode==2)continue;
  if(control==0&&!in.courseName)continue; // the bottom screen's info box shows the name and author
  const auto& def=control?IntroCupLayout:IntroCourseLayout;
  const auto& c=control?IntroCupControl:IntroCourseControl;
  // ControlAnimator uses the controller delay then ten linear slide ticks.
  const float slide=std::clamp((float(frame)-c.delay)/10.f,0.f,1.f);
  float x=c.x;
  if(control==0){
   // Wii course_name is right-aligned in a 200-unit pane beneath the
   // authored 608/832 horizontal compensation. Preserve its 16:9 right
   // margin, while retaining the port's normal-width glyphs (HW11).
   constexpr float wiiAspect=608.f/832.f;
   const float originalRight=c.x+100.f*c.sx*wiiAspect;
   x=originalRight*(400.f/832.f)/Unit-100.f*c.sx+10.f/Unit;
  }
  const Placement at{x+832.f*(1.f-slide),c.y,c.sx,c.sy};
  auto& pose=buttonPose;pose.evaluate(def,nullptr,0);
  for(unsigned p=0;p<def.paneCount;++p){
   const auto& pane=def.panes[p];if(!pane.kind)continue;
   const auto& pp=pose.panes[p];const auto& mat=pose.materials[pane.material];
   // Retro Rewind (SetVSIntroBmgId): a custom track's name with its author
   // under it, smaller (texture 2: the RR HUD's info font).
   const char* author=in.author&&control==0&&pane.kind==2&&RrHudAvailable&&in.course<std::size(RrCourseAuthors)?RrCourseAuthors[in.course]:"";
   if(pane.kind==2&&*author){
    const char* const text[2]={IntroCourseNames[in.course],author};const FlowFont* const fonts[2]={&IntroFont,&RrInfoFont};const float scales[2]={1.f,.8f};
    nameColourRuns(in.course,[&](unsigned from,unsigned to,uint32_t colour){
     twoLineText(batch,pane,pp,at,text,fonts,scales,0,from,to);flush(sink,context,0,0,0,pack(mat.c0),withColour(pack(mat.c1),colour));});
    twoLineText(batch,pane,pp,at,text,fonts,scales,1);flush(sink,context,2,0,0,pack(mat.c0),pack(mat.c1));
    continue;
   }
   if(pane.kind==1&&control==1&&rrCup)continue;
   if(pane.kind==1)pictureQuad(batch,pane,pp,mat,at);
   else textQuads(batch,pane,pp,at,control?label:IntroCourseNames[in.course],IntroFont,false,false);
   flush(sink,context,pane.kind==1?1:0,0,0,pack(mat.c0),pack(mat.c1));
  }
 }
}


void FlowDrawer::drawRrHud(const RrHudState& state,FlowSink sink,void* context){
 if constexpr(RrHudAvailable){
  auto draw=[&](const FlowLayoutDef& def,const RrHudPlace& place,auto&& adjust){
   auto& pose=buttonPose;pose.evaluate(def,nullptr,0);
   const Placement at{place.x,place.y,place.sx,place.sy};
   for(unsigned p=0;p<def.paneCount&&p<FlowPose::MaxPanes;++p){
    const auto& pane=def.panes[p];if(pane.kind!=1||pane.material<0)continue;
    auto pp=pose.panes[p];int texture=def.materials[pane.material].texture;
    if(!adjust(pane.name,pp,texture)||!pp.visible||pp.alpha<=0)continue;
    const auto& mat=pose.materials[pane.material];
    pictureQuad(batch,pane,pp,mat,at);
    flush(sink,context,texture,0,0,pack(mat.c0),pack(mat.c1));
   }
  };
  if(state.speedo){
   // CtrlRaceSpeedo::OnUpdate: the speed to three decimals, 10 a blank digit
   // and 11 the point, moved left past leading zeros (its thousandths repeat
   // the hundredths, as in Retro Rewind).
   const unsigned value=unsigned(state.speed*1000.f),digits=state.speedoDigits>0?state.speedoDigits-1:0;
   unsigned d[7]={value%1000000/100000,value%100000/10000,value%10000/1000,digits>=1?11u:10u,
                  digits>=1?value%1000/100:10u,digits>=2?value%100/10:10u,digits==3?value%100/10:10u};
   if(value<10000){d[0]=d[2];d[1]=d[3];d[2]=d[4];d[3]=d[5];d[4]=d[6];d[5]=10;d[6]=10;}
   else if(value<100000){d[0]=d[1];d[1]=d[2];d[2]=d[3];d[3]=d[4];d[4]=d[5];d[5]=d[6];d[6]=10;}
   draw(RrSpeedoLayout,RrSpeedoPlace,[&](const char* name,FlowPanePose&,int& texture){
    if(!std::strncmp(name,"speed",5)&&name[5]>='0'&&name[5]<='6'&&!name[6])texture=RrSpeedoDigits[std::min(d[name[5]-'0'],11u)];
    return true;
   });
  }
  if(state.input){
   // CtrlRaceInputViewer: each control shows its Off or its pressed picture,
   // the stick moves 5/19 of its pane per unit, the brake-drift trigger only
   // with brake drifting on (which moves the accelerator button; on the
   // Nunchuk layout, SETTING_INPUTDISPLAY 2, down, with its B button). Every
   // pane takes the HUD slot gradient (HudSlotColorEnable).
   static constexpr const char* Dpad[5]={"Off","Up","Down","Left","Right"};
   const bool chuk=state.inputMode==2;
   const uint32_t top=hudSlotShade(0),bottom=hudSlotShade(1);
   draw(chuk?RrChukLayout:RrInputLayout,chuk?RrChukPlace:RrInputPlace,[&](const char* name,FlowPanePose& pp,int&){
    for(unsigned k=0;k<4;++k)pp.vertex[k]=k<2?top:bottom;
    if(chuk&&state.brakeDriftShown&&!std::strncmp(name,"TriggerR",8))pp.m[5]-=.7f*6.f;
    auto pressed=[&](const char* control,bool on){
     const size_t n=std::strlen(control);if(std::strncmp(name,control,n))return -1;
     if(!std::strcmp(name+n,"Off"))return on?0:1;if(!std::strcmp(name+n,"Pressed"))return on?1:0;return -1;
    };
    if(!std::strncmp(name,"Dpad",4))return !std::strcmp(name+4,Dpad[std::min(state.dpad,4u)]);
    if(!std::strncmp(name,"Accel",5)){
     if(state.brakeDriftShown){if(chuk)pp.m[5]-=.7f*10.f;else{pp.m[2]+=.7f*15.f;pp.m[5]+=.7f*15.f;}}
     return pressed("Accel",state.accel)==1;
    }
    if(!std::strncmp(name,"TriggerBD",9))return state.brakeDriftShown&&pressed("TriggerBD",state.brakeDrift)==1;
    if(!std::strncmp(name,"TriggerL",8))return pressed("TriggerL",state.item)==1;
    if(!std::strncmp(name,"TriggerR",8))return pressed("TriggerR",state.drift)==1;
    if(!std::strcmp(name,"Stick")){const float scale=5.f/19.f*.7f*95.f;pp.m[2]+=scale*state.stickX;pp.m[5]+=scale*state.stickY;}
    return true;
   });
  }
 }else{(void)state;(void)sink;(void)context;}
}

void FlowDrawer::drawBoardTimes(const RaceResultsFlow& flow,FlowSink sink,void* context){
 if constexpr(RrHudAvailable){
  // Team VS: its race board's rows too (fillLeaderboardResult has no team case); not the team
  // totals or battle boards, which have no player_name rows.
  if(!flow.boardVisible()||!flow.showTimes()||(flow.teams()&&(!RaceResultsFlow::p4Boards||flow.battle()||flow.totals()))||flow.xtBoard())return;
  // The result rows' player_name panes as draw() placed them (poses of its
  // last call), each racer's finish time in the Retro Rewind info font.
  const auto& def=FlowResultLayout;static const int namePane=flowPaneIndex(def,"player_name");
  if(namePane<0)return;const auto& pane=def.panes[namePane];
  for(unsigned i=0;i<flow.rowCount();++i){
   const auto& row=flow.row(i);const unsigned style=flow.teams()?(row.human?2:unsigned(row.team)):unsigned(row.human);
   const auto& pose=poses[style].panes[namePane];if(!pose.visible||pose.alpha<=0)continue;
   const auto& c=FlowResultRows[i];const Placement at{c.x+flow.slideOffset(c.delay),c.y,c.sx,c.sy};
   if(std::fabs(at.x)>680.f)continue;
   char t[24];const uint32_t ms=row.finishMs;
   // Minutes stop at 99: a Retro Rewind Lap KO / Battle Royale knockout reads 99:99.9xx.
   const uint32_t mins=std::min<uint32_t>(ms/60000,99),rest=ms-mins*60000;
   if(ms)std::snprintf(t,sizeof t,"%u:%02u.%03u",unsigned(mins),unsigned(rest/1000),unsigned(rest%1000));else std::strcpy(t,"-:--.---");
   textQuads(batch,pane,pose,at,t,RrInfoFont);
   const auto& mat=poses[style].materials[pane.material];flush(sink,context,RrInfoFont.texture,0,0,pack(mat.c0),pack(mat.c1));
  }
 }else{(void)flow;(void)sink;(void)context;}
}

void FlowDrawer::drawRrMessage(const char* first,const char* second,FlowSink sink,void* context,float alpha,bool equal){
 if constexpr(RrHudAvailable){
  const char* const text[2]={first,second};
  const FlowFont* const fonts[2]={&RrInfoFont,&RrInfoFont};float scales[2]={1.f,equal?1.f:.8f};
  if(equal)for(unsigned i=0;i<2;++i)if(const size_t n=text[i]?std::strlen(text[i]):0;n>RrMessageLineChars)scales[i]=float(RrMessageLineChars)/float(n);
  auto& pose=buttonPose;pose.evaluate(RrInfoLayout,nullptr,0);
  constexpr float Lift=90.f;
  const Placement at{RrInfoPlace.x,RrInfoPlace.y+Lift,RrInfoPlace.sx,RrInfoPlace.sy};
  if(alpha<=0.f)return;
  for(unsigned p=0;p<RrInfoLayout.paneCount&&p<FlowPose::MaxPanes;++p){
   const auto& pane=RrInfoLayout.panes[p];if(pane.kind!=2||pane.material<0)continue;
   const auto& pp=pose.panes[p];if(!pp.visible||pp.alpha<=0)continue;
   const auto& mat=pose.materials[pane.material];
   const uint32_t c0=alpha<1.f?withAlpha(pack(mat.c0),alpha):pack(mat.c0),c1=alpha<1.f?withAlpha(pack(mat.c1),alpha):pack(mat.c1);
   twoLineText(batch,pane,pp,at,text,fonts,scales,0);flush(sink,context,RrInfoFont.texture,0,0,c0,c1);
   twoLineText(batch,pane,pp,at,text,fonts,scales,1);flush(sink,context,RrInfoFont.texture,0,0,c0,c1);
  }
 }else{(void)first;(void)second;(void)sink;(void)context;(void)alpha;(void)equal;}
}

void FlowDrawer::drawNameText(const char* text,float right,float cy,float height,float alpha,uint32_t rgba,uint32_t bottom,FlowSink sink,void* context){
 if constexpr(RrHudAvailable){
  if(!text||!*text||alpha<=0.f||height<=0.f)return;
  const FlowFont& font=RrInfoFont;const float s=height/float(font.cellH);
  float width=0;for(const char* p=text;*p;){const auto c=nextFlowGlyph(p);if(const auto* g=glyph(font,c))width+=float(g->advance)*s;}
  float x=right-width;const float top=cy-height*.5f;
  const uint32_t color=withAlpha(rgba,alpha),under=withAlpha(bottom,alpha);
  for(const char* p=text;*p;){
   const auto* g=glyph(font,nextFlowGlyph(p));if(!g)continue;
   if(g->w>0){auto* q=batch.add();if(!q)break;
    const float gx=x+float(g->left)*s,gw=float(g->w)*s;
    const float u0=float(g->x)/float(font.atlasW),u1=float(g->x+g->w)/float(font.atlasW);
    const float v0=float(g->y)/float(font.atlasH),v1=float(g->y+font.cellH)/float(font.atlasH);
    const float xs[4]={gx,gx+gw,gx,gx+gw},ys[4]={top,top,top+height,top+height},us[4]={u0,u1,u0,u1},vs[4]={v0,v0,v1,v1};
    for(unsigned k=0;k<4;++k){q->x[k]=xs[k];q->y[k]=ys[k];q->u[k]=us[k];q->v[k]=vs[k];q->color[k]=k<2?color:under;}}
   x+=float(g->advance)*s;
  }
  flush(sink,context,RrInfoFont.texture,0,0,0x00000000u,0xffffffffu);
 }else{(void)text;(void)right;(void)cy;(void)height;(void)alpha;(void)rgba;(void)bottom;(void)sink;(void)context;}
}
void FlowDrawer::drawRrInfo(unsigned course,bool music,FlowSink sink,void* context){
 if constexpr(RrHudAvailable){
  if(course>=std::size(RrCourseAuthors))return;
  // InfoDisplay.cpp: CtrlRaceTrackInfoDisplay name, newline, small author;
  // CtrlRaceMusicInfoDisplay newline, "Music: <credit>" (full size).
  char credit[96];std::snprintf(credit,sizeof credit,"Music: %s",RrCourseMusic[course]);
  const char* const text[2]={music?"":IntroCourseNames[course],music?credit:RrCourseAuthors[course]};
  const FlowFont* const fonts[2]={&RrInfoFont,&RrInfoFont};const float scales[2]={1.f,music?1.f:.8f};
  auto& pose=buttonPose;pose.evaluate(RrInfoLayout,nullptr,0);
  // CTInfo.brctr puts the box at (-120,-220), where our lower-left position
  // number (the 3DS HUD's own layout) stands: 90 layout units (47 px) higher,
  // its two lines end just above that number.
  constexpr float Lift=90.f;
  const Placement at{RrInfoPlace.x,RrInfoPlace.y+Lift,RrInfoPlace.sx,RrInfoPlace.sy};
  for(unsigned p=0;p<RrInfoLayout.paneCount&&p<FlowPose::MaxPanes;++p){
   const auto& pane=RrInfoLayout.panes[p];if(pane.kind!=2||pane.material<0)continue;
   const auto& pp=pose.panes[p];if(!pp.visible||pp.alpha<=0)continue;
   const auto& mat=pose.materials[pane.material];
   // The name keeps its colour escapes (AppendTrackTextPreservingColor).
   if(!music)nameColourRuns(course,[&](unsigned from,unsigned to,uint32_t colour){
    twoLineText(batch,pane,pp,at,text,fonts,scales,0,from,to);flush(sink,context,RrInfoFont.texture,0,0,pack(mat.c0),withColour(pack(mat.c1),colour));});
   twoLineText(batch,pane,pp,at,text,fonts,scales,1);flush(sink,context,RrInfoFont.texture,0,0,pack(mat.c0),pack(mat.c1));
  }
 }else{(void)course;(void)music;(void)sink;(void)context;}
}

void FlowDrawer::drawRrGhostDiff(unsigned ms,bool faster,float frame,FlowSink sink,void* context,unsigned slot,unsigned toPosition){
 if constexpr(RrHudAvailable){
#ifdef MKW_RR_DIFF_PLACES
  const RrHudPlace& place=RrDiffPlaces[slot<3?slot:0];
#else
  if(slot)return;
  const RrHudPlace& place=RrDiffPlace;
#endif
  // OnUpdate USA 0x808420e4: faster plays good_score with message 9651 (the
  // minus glyph), else bad_score with 9652 (plus); TimerToTextInfo
  // (0x8083bc98): MM:SS,mmm, at most 99:59,999, as glyphs U+2460-246B.
  if(ms>99*60000u+59999u)ms=99*60000u+59999u;
  const unsigned digit[7]={ms/60000/10,ms/60000%10,ms/1000%60/10,ms/1000%60%10,ms%1000/100,ms%100/10,ms%10};
  char text[56];unsigned n=0;
  auto put=[&](unsigned code){text[n++]=char(0xe0|code>>12);text[n++]=char(0x80|(code>>6&63));text[n++]=char(0x80|(code&63));};
  // OTTGhostDiff::OnUpdate, slower: BMG_OTT_TIME_DIFF 0x2854 "To <position> <plus><time>"
  // (RaceAssets Common.bmg, font 1 = kart_kanji_font like the time).
  if(!faster&&toPosition){const int k=std::snprintf(text,sizeof text,"To %u ",std::min(toPosition,12u));n=k>0?unsigned(k):0;}
  put(faster?0x246d:0x246e);put(0x2460+digit[0]);put(0x2460+digit[1]);put(0x246a);put(0x2460+digit[2]);put(0x2460+digit[3]);put(0x246b);
  put(0x2460+digit[4]);put(0x2460+digit[5]);put(0x2460+digit[6]);text[n]=0;
  FlowPlay play=flowPlay(RrDiffLayout,"flash_c_change",faster?"good_score":"bad_score");
  flowAdvance(RrDiffLayout,play,frame);
  auto& pose=buttonPose;pose.evaluate(RrDiffLayout,&play,1);
  const Placement at{place.x,place.y,place.sx,place.sy};
  for(unsigned p=0;p<RrDiffLayout.paneCount&&p<FlowPose::MaxPanes;++p){
   const auto& pane=RrDiffLayout.panes[p];if(pane.kind!=2||pane.material<0)continue;
   const auto& pp=pose.panes[p];if(!pp.visible||pp.alpha<=0)continue;
   const auto& mat=pose.materials[pane.material];
   textQuads(batch,pane,pp,at,text,RrDiffFont);
   // RR centres the text in the pane; the longer "To <pos> +time" then runs
   // past the 400-pixel top screen's right edge (the Wii's is wider). Keep
   // RR's placement while it fits, else slide the line left so it ends
   // RightEdge px in, which also leaves room for the HUD layer's 3D shift
   // (about 2 px per eye at full depth). 800px Mode uses the same units.
   constexpr float RightEdge=400.f-6.f;
   float right=0;for(unsigned i=0;i<batch.count;++i)for(float x:batch.quads[i].x)right=std::max(right,x);
   if(right>RightEdge)for(unsigned i=0;i<batch.count;++i)for(float& x:batch.quads[i].x)x-=right-RightEdge;
   flush(sink,context,RrDiffFont.texture,0,0,pack(mat.c0),pack(mat.c1));
  }
 }else{(void)ms;(void)faster;(void)frame;(void)sink;(void)context;(void)slot;(void)toPosition;}
}

void FlowDrawer::reset(){boardFrame=0;battleTotalPage=false;menuStarted=false;lastCursor=0;chosen=-1;batch.count=0;}

void FlowDrawer::drawAward(const FlowLayoutDef& def,const FlowControl& control,const FlowPlay* plays,unsigned count,
                          const FlowAwardBinding* bindings,unsigned bindingCount,FlowSink sink,void* context){
 buttonPose.evaluate(def,plays,count);
 const Placement at{control.x,control.y,control.sx,control.sy};
 for(unsigned i=0;i<def.paneCount;++i){
  const auto& pane=def.panes[i];const auto& pose=buttonPose.panes[i];
  if(!pane.kind||!pose.visible||pose.alpha<=0||pane.material<0)continue;
  const auto& material=buttonPose.materials[pane.material];
  const auto& source=def.materials[pane.material];
  const FlowAwardBinding* binding=nullptr;
  for(unsigned b=0;b<bindingCount;++b)if(!std::strcmp(bindings[b].pane,pane.name)){binding=&bindings[b];break;}
  if(binding&&binding->texture==FlowHiddenPane)continue;
  if(pane.kind==1){
   pictureQuad(batch,pane,pose,material,at);
   flush(sink,context,binding&&binding->texture!=-2?binding->texture:source.texture,source.wrapS,source.wrapT,pack(material.c0),pack(material.c1));
  }else if(binding&&binding->text){
   const auto& font=binding->font?*binding->font:FlowAwardFont;
   textQuads(batch,pane,pose,at,binding->text,font,true);
   flush(sink,context,font.texture,0,0,binding->nativeColor?0u:pack(material.c0),binding->nativeColor?0xffffffffu:pack(material.c1));
  }
 }
}

void FlowDrawer::flush(FlowSink sink,void* context,int texture,uint8_t wrapS,uint8_t wrapT,uint32_t c0,uint32_t c1){
 if(!batch.count)return;
 sink({texture,wrapS,wrapT,c0,c1,batch.quads.data(),batch.count},context);
 batch.count=0;
}

void FlowDrawer::step(const RaceResultsFlow& flow){
 auto& m=*this;
 const auto& def=FlowButtonLayout;
 // Native33 and34 own separate controls. Restart their Loop at the page
 // switch, while retaining it across that same page's entry/active/exit.
 if(flow.battle()&&flow.boardVisible()&&m.battleTotalPage!=flow.totals())m.boardFrame=0;
 m.battleTotalPage=flow.battle()&&flow.boardVisible()&&flow.totals();
 m.boardFrame=flow.boardVisible()?m.boardFrame+1:0;
 if(!flow.menuVisible()){m.menuStarted=false;m.chosen=-1;return;}
 const unsigned count=flow.buttonCount(),cursor=flow.cursor();
 if(!m.menuStarted){
  // RaceMenu::OnInit: PushButton::SelectInitial(0); the others stay free.
  for(unsigned b=0;b<count;++b){
   auto& p=m.buttons[b].plays;const bool selected=b==cursor;
   p[0]=flowPlay(def,"Loop","Loop");
   p[1]=flowPlay(def,"Select",selected?"FreeToSelect":"Free");
   p[2]=flowPlay(def,"SelectIn",selected?"SelectIn":"SelectStop");
   p[3]=flowPlay(def,"OK","OKStop");
  }
  m.menuStarted=true;m.lastCursor=cursor;m.chosen=-1;
 }else if(cursor!=m.lastCursor&&cursor<count){
  auto& old=m.buttons[m.lastCursor].plays;auto& now=m.buttons[cursor].plays;
  old[1]=flowPlay(def,"Select","SelectToFree");old[2]=flowPlay(def,"SelectIn","SelectStop");
  now[1]=flowPlay(def,"Select","FreeToSelect");now[2]=flowPlay(def,"SelectIn","SelectIn");
  m.lastCursor=cursor;
 }
 if(flow.chosen()>=0&&m.chosen<0&&unsigned(flow.chosen())<count){
  m.chosen=flow.chosen();m.buttons[m.chosen].plays[3]=flowPlay(def,"OK","OK");
 }
 for(unsigned b=0;b<count;++b)for(auto& p:m.buttons[b].plays)flowAdvance(def,p,1);
}

void FlowDrawer::drawTeamTotals(const RaceResultsFlow& flow,FlowSink sink,void* context){
 // ResultVSTeamNULL contains six ResultVSTeam rows and ResultTeamPoint.
 // Reuse scratch per row so the two-column page needs no resident pose array.
 for(unsigned team=0;team<2;++team){
  const auto& column=flow.battle()&&!flow.totals()?FlowBattleColumns[team]:FlowTeamColumns[team];unsigned slot=0;
  for(unsigned i=0;i<flow.rowCount();++i){
   const auto& row=flow.row(i);if(unsigned(row.team)!=team||slot>=6)continue;
   const auto& placement=FlowTeamRows[slot++];const auto& def=FlowTeamRowLayout;
   FlowPlay plays[]={flowPlay(def,"Loop","Loop"),flowPlay(def,"Select",row.human?"SelectOn":"SelectOff"),flowPlay(def,"Select2",row.human?"Select2On":"Select2Off")};
   for(auto& play:plays)flowAdvance(def,play,float(boardFrame));
   auto& pose=buttonPose;pose.evaluate(def,plays,3);
   // CtrlRaceResultTeam hides the unused team's pane subtree.
   const int hidden=flowPaneIndex(def,team==0?"blue_null":"red_null");
   const Placement at{column.x+placement.x+flow.slideOffset(column.delay+placement.delay),column.y+placement.y,column.sx*placement.sx,column.sy*placement.sy};
   char score[12];std::snprintf(score,sizeof score,"%u",flow.teamRowShown(i));
   for(unsigned p=0;p<def.paneCount;++p){
    const auto& pane=def.panes[p];const auto& state=pose.panes[p];if(!pane.kind||!state.visible||state.alpha<=0)continue;
    bool skip=false;for(int parent=int(p);parent>=0;parent=def.panes[parent].parent)if(parent==hidden){skip=true;break;}if(skip)continue;
    const auto& mat=pose.materials[pane.material];
    const bool iconPane=pane.kind==1&&(!std::strcmp(pane.name,"chara_icon")||!std::strcmp(pane.name,"chara_icon_sha"));
    const bool nativeMii=miiPortrait&&row.human&&row.character>=24&&iconPane;
    const bool skin=!nativeMii&&iconPane&&row.racer<12&&(skinPortraits>>row.racer&1);
    const char* skinName=pane.kind==2&&!std::strcmp(pane.name,"mii_name")&&row.racer<12?skinNames[row.racer]:nullptr;
    if(nativeMii||skin){const float rect[]={0,0,1,1};pictureQuad(batch,pane,state,mat,at,rect);}
    else if(pane.kind==1){
     if(!std::strcmp(pane.name,"chara_icon")||!std::strcmp(pane.name,"chara_icon_sha")){
      const auto& r=FlowIconRects[row.character<24?row.character:24];const float rect[]={float(r[0])/FlowIconAtlas[0],float(r[1])/FlowIconAtlas[1],float(r[0]+r[2])/FlowIconAtlas[0],float(r[1]+r[3])/FlowIconAtlas[1]};
      pictureQuad(batch,pane,state,mat,at,rect);
     }else pictureQuad(batch,pane,state,mat,at);
    }else{
     // A skinned racer's name (GetTeamResultCharacterNameBMGId) in the Retro Rewind info font.
     const char* text=!std::strcmp(pane.name,"mii_name")?(skinName?skinName:row.character<24?FlowCharacterNames[row.character]:"Mii"):!std::strcmp(pane.name,"point")?score:!std::strcmp(pane.name,"pts")?FlowPointText[flow.teamRowShown(i)==1?0:1]:nullptr;
     textQuads(batch,pane,state,at,text,skinName?RrInfoFont:FlowKanjiFont);
    }
    const auto& material=def.materials[pane.material];flush(sink,context,nativeMii?FlowMiiPortraitTexture:skin?FlowSkinPortraitTexture-int(row.racer):pane.kind==2?(skinName?FlowRrInfoFontTexture:FlowKanjiFont.texture):material.texture,material.wrapS,material.wrapT,pack(mat.c0),pack(mat.c1));
   }
  }
  if(flow.battle())continue; // Native Battle point/round-mark bindings are drawn by BattleResultPanel.
  const auto& def=FlowTeamPointLayout;auto play=flowPlay(def,"team",team==0?"red":"blue");buttonPose.evaluate(def,&play,1);
  const auto& point=FlowTeamPoints[team];const Placement at{column.x+point.x+flow.slideOffset(column.delay),column.y+point.y,column.sx*point.sx,column.sy*point.sy};
  const unsigned total=flow.teamShown(RaceTeam(team));char score[12];std::snprintf(score,sizeof score,"%u",total);
  for(unsigned p=0;p<def.paneCount;++p){const auto& pane=def.panes[p];const auto& state=buttonPose.panes[p];if(pane.kind!=2||!state.visible||state.alpha<=0)continue;
   const char* text=!std::strncmp(pane.name,"pts",3)?FlowPointText[total==1?0:1]:score;
   textQuads(batch,pane,state,at,text);const auto& mat=buttonPose.materials[pane.material];flush(sink,context,FlowKanjiFont.texture,0,0,pack(mat.c0),pack(mat.c1));
  }
 }
}

void FlowDrawer::drawExtendedTeams(const RaceResultsFlow& flow,FlowSink sink,void* context){
 // ExtendedTeamResultTotal: a CtrlRaceResultExtendedTeams per team present, in team order, at
 // ExpandedTeamResult's ResultVSTeamNULL<teams>_<index>. Its six ResultVSTeam rows (BlueRed0-5,
 // blue_null hidden; black_parts_r_l/_r and their pane alpha in the team colour) and a
 // ResultTeamPoint 'red' with its animation group inactive (point / pts text C1 = team colour).
 const auto& xt=rr::extendedTeams();const unsigned teams=std::min(flow.xtTeamCount(),6u);
 static const int hidden=flowPaneIndex(FlowTeamRowLayout,"blue_null");
 for(unsigned k=0;k<teams;++k){
  const unsigned team=flow.xtTeamId(k);
  const auto& column=FlowXtColumns[teams*(teams-1)/2+k];unsigned slot=0;
  uint32_t colour=0xffffffffu;for(unsigned i=0;i<flow.rowCount();++i)if(flow.row(i).xtTeam==team){colour=xt.rgba(flow.row(i).racer)|0xffu;break;}
  for(unsigned i=0;i<flow.rowCount();++i){
   const auto& row=flow.row(i);if(row.xtTeam!=team||slot>=6)continue;
   const auto& placement=FlowTeamRows[slot++];const auto& def=FlowTeamRowLayout;
   FlowPlay plays[]={flowPlay(def,"Loop","Loop"),flowPlay(def,"Select",row.human?"SelectOn":"SelectOff"),flowPlay(def,"Select2",row.human?"Select2On":"Select2Off")};
   for(auto& play:plays)flowAdvance(def,play,float(boardFrame));
   auto& pose=buttonPose;pose.evaluate(def,plays,3);
   const Placement at{column.x+placement.x*column.sx+flow.slideOffset(column.delay+placement.delay),column.y+placement.y*column.sy,column.sx*placement.sx,column.sy*placement.sy};
   const unsigned shown=flow.xtRowShown(i);char score[12];std::snprintf(score,sizeof score,"%u",shown);
   for(unsigned p=0;p<def.paneCount;++p){
    const auto& pane=def.panes[p];auto state=pose.panes[p];if(!pane.kind)continue;
    bool skip=false;for(int parent=int(p);parent>=0;parent=def.panes[parent].parent)if(parent==hidden){skip=true;break;}if(skip)continue;
    const bool teamPane=pane.kind==1&&(!std::strcmp(pane.name,"black_parts_r_l")||!std::strcmp(pane.name,"black_parts_r_r"));
    if(teamPane)state.alpha=1.f;
    if(!state.visible||state.alpha<=0)continue;
    const auto& mat=pose.materials[pane.material];
    const bool iconPane=pane.kind==1&&(!std::strcmp(pane.name,"chara_icon")||!std::strcmp(pane.name,"chara_icon_sha"));
    const bool nativeMii=miiPortrait&&row.human&&row.character>=24&&iconPane;
    const bool skin=!nativeMii&&iconPane&&row.racer<12&&(skinPortraits>>row.racer&1);
    const char* skinName=pane.kind==2&&!std::strcmp(pane.name,"mii_name")&&row.racer<12?skinNames[row.racer]:nullptr;
    if(nativeMii||skin){const float rect[]={0,0,1,1};pictureQuad(batch,pane,state,mat,at,rect);}
    else if(iconPane){
     const auto& r=FlowIconRects[row.character<24?row.character:24];const float rect[]={float(r[0])/FlowIconAtlas[0],float(r[1])/FlowIconAtlas[1],float(r[0]+r[2])/FlowIconAtlas[0],float(r[1]+r[3])/FlowIconAtlas[1]};
     pictureQuad(batch,pane,state,mat,at,rect);
    }else if(pane.kind==1)pictureQuad(batch,pane,state,mat,at);
    else{
     // mii_name: GetCharacterNameBMGId (skin names in the info font); pts BMG_SCORE_PTS, point BMG_SCORE_POINTS.
     const char* text=!std::strcmp(pane.name,"mii_name")?(skinName?skinName:row.character<24?FlowCharacterNames[row.character]:"Mii"):!std::strcmp(pane.name,"point")?score:!std::strcmp(pane.name,"pts")?FlowPointText[shown==1?0:1]:nullptr;
     textQuads(batch,pane,state,at,text,skinName?RrInfoFont:FlowKanjiFont);
    }
    const auto& material=def.materials[pane.material];
    const uint32_t c0=teamPane?colour:pack(mat.c0),c1=teamPane?colour:pack(mat.c1);
    flush(sink,context,nativeMii?FlowMiiPortraitTexture:skin?FlowSkinPortraitTexture-int(row.racer):pane.kind==2?(skinName?FlowRrInfoFontTexture:FlowKanjiFont.texture):material.texture,material.wrapS,material.wrapT,c0,c1);
   }
  }
  const auto& def=FlowTeamPointLayout;buttonPose.evaluate(def,nullptr,0);
  const auto& point=FlowTeamPoints[0];
  const Placement at{column.x+point.x*column.sx+flow.slideOffset(column.delay),column.y+point.y*column.sy,column.sx*point.sx,column.sy*point.sy};
  const unsigned total=flow.xtTeamShown(k);char score[12];std::snprintf(score,sizeof score,"%u",total);
  for(unsigned p=0;p<def.paneCount;++p){const auto& pane=def.panes[p];const auto& state=buttonPose.panes[p];if(pane.kind!=2||!state.visible||state.alpha<=0)continue;
   // BMG_NUMBER_RACE in point; pts keeps its layout text ("pts").
   const char* text=!std::strncmp(pane.name,"pts",3)?"pts":score;
   textQuads(batch,pane,state,at,text);const auto& mat=buttonPose.materials[pane.material];
   const bool tinted=!std::strcmp(pane.name,"point")||!std::strcmp(pane.name,"pts");
   flush(sink,context,FlowKanjiFont.texture,0,0,pack(mat.c0),tinted?colour:pack(mat.c1));
  }
 }
}

void FlowDrawer::draw(const RaceResultsFlow& flow,FlowSink sink,void* context){
 auto& m=*this;
 char numbers[12][2][8];
 const bool teamBoard=flow.teams()&&(flow.battle()||flow.totals());
 if(flow.boardVisible()&&flow.xtBoard())drawExtendedTeams(flow,sink,context);
 else if(flow.boardVisible()&&teamBoard)drawTeamTotals(flow,sink,context);
 if(flow.boardVisible()&&!teamBoard&&!flow.xtBoard()){
  // CtrlRaceResult::Fill 0x807EB9C4: the local player's row plays selectOn and
  // its HUD slot colour (1P); CPU rows selectOff and Other. Fade stays on Main.
  const auto& def=FlowResultLayout;
  auto& poses=m.poses;
  const unsigned styles=flow.teams()?3:2;
  for(unsigned style=0;style<styles;++style){
   const bool human=flow.teams()?style==2:style==1;
   const auto team=human?flow.humanTeam():RaceTeam(style);
   const char* teamClip=!flow.teams()?"off":team==RaceTeam::Red?(human?"red":"red_other"):(human?"blue":"blue_other");
   const char* playerClip=flow.teams()&&human?(team==RaceTeam::Red?"TeamRed":"TeamBlue"):human?"1P":"Other";
   FlowPlay plays[5]={flowPlay(def,"Fade","Main"),flowPlay(def,"Loop","loop"),flowPlay(def,"Select",human?"selectOn":"selectOff"),
                      flowPlay(def,"Team",teamClip),flowPlay(def,"Player",playerClip)};
   for(auto& p:plays)flowAdvance(def,p,float(m.boardFrame));
   poses[style].evaluate(def,plays,5);
  }
  const unsigned rows=flow.rowCount();
  std::array<Placement,12> at{};
  for(unsigned i=0;i<rows;++i){
   const auto& c=FlowResultRows[i];
   at[i]={c.x+flow.slideOffset(c.delay),c.y,c.sx,c.sy};
   std::snprintf(numbers[i][0],sizeof numbers[i][0],"+%u",unsigned(flow.row(i).gain));
   std::snprintf(numbers[i][1],sizeof numbers[i][1],"%d",flow.count(i).shown);
  }
  static const int iconPane=flowPaneIndex(def,"chara_icon"),shadowPane=flowPaneIndex(def,"chara_icon_sha");
  // Extended Teams (GPVSLeaderboardUpdate_hookSetupEntries): the local row's
  // select_base and the other rows' team_color_c (alpha 200) in the team colour.
  static const int teamPane=flowPaneIndex(def,"team_color_c"),selectPane=flowPaneIndex(def,"select_base");
  const auto& xt=rr::extendedTeams();
  for(unsigned p=0;p<def.paneCount&&p<FlowPose::MaxPanes;++p){
   const auto& pane=def.panes[p];if(pane.kind==0)continue;
   for(unsigned style=0;style<styles;++style){
    const auto& shownPose=poses[style].panes[p];
    const bool xtTeamPane=xt.active&&int(p)==teamPane;
    if((!shownPose.visible||shownPose.alpha<=0)&&!xtTeamPane)continue;
    auto forcedPose=shownPose;if(xtTeamPane){forcedPose.visible=true;forcedPose.alpha=1;}
    const auto& pose=forcedPose;
    const auto& material=poses[style].materials[pane.material];
    for(unsigned i=0;i<rows;++i){
     if(std::fabs(at[i].x)>680.f)continue; // the whole row is off screen (300 + 380 units)
     const auto& row=flow.row(i);
     const unsigned rowStyle=flow.teams()?(row.human?2:unsigned(row.team)):unsigned(row.human);if(rowStyle!=style)continue;
     if(pane.kind==1&&xt.active&&(int(p)==teamPane||int(p)==selectPane)&&row.racer<12){
      if(int(p)==teamPane&&row.human)continue;
      if(int(p)==selectPane&&!row.human){pictureQuad(m.batch,pane,pose,material,at[i]);continue;}
      const auto& sampler=def.materials[pane.material];
      m.flush(sink,context,sampler.texture,sampler.wrapS,sampler.wrapT,pack(material.c0),pack(material.c1));
      pictureQuad(m.batch,pane,pose,material,at[i]);
      const uint32_t c=(xt.rgba(row.racer)&0xffffff00u)|(row.human?0xffu:200u);
      m.flush(sink,context,sampler.texture,sampler.wrapS,sampler.wrapT,c,c);continue;
     }
     // The irregular Extended Teams page hides a team row's icons (SetPaneVisibility chara_icon*).
     if(pane.kind==1&&row.teamRow!=0xff&&(int(p)==iconPane||int(p)==shadowPane))continue;
     if(pane.kind==1){
      if(m.miiPortrait&&row.human&&row.character>=24&&(int(p)==iconPane||int(p)==shadowPane)){
       const auto& sampler=def.materials[pane.material];
       m.flush(sink,context,sampler.texture,sampler.wrapS,sampler.wrapT,pack(material.c0),pack(material.c1));
       const float rect[]={0,0,1,1};pictureQuad(m.batch,pane,pose,material,at[i],rect);
       m.flush(sink,context,FlowMiiPortraitTexture,0,0,pack(material.c0),pack(material.c1));
      }else if((int(p)==iconPane||int(p)==shadowPane)&&row.racer<12&&(m.skinPortraits>>row.racer&1)){
       // A Retro Rewind skin's portrait (SetRaceResultCharacterIcon).
       const auto& sampler=def.materials[pane.material];
       m.flush(sink,context,sampler.texture,sampler.wrapS,sampler.wrapT,pack(material.c0),pack(material.c1));
       const float rect[]={0,0,1,1};pictureQuad(m.batch,pane,pose,material,at[i],rect);
       m.flush(sink,context,FlowSkinPortraitTexture-int(row.racer),0,0,pack(material.c0),pack(material.c1));
      }else if(int(p)==iconPane||int(p)==shadowPane){
       const auto& r=FlowIconRects[row.character<24?row.character:24];
       const float rect[4]={float(r[0])/FlowIconAtlas[0],float(r[1])/FlowIconAtlas[1],float(r[0]+r[2])/FlowIconAtlas[0],float(r[1]+r[3])/FlowIconAtlas[1]};
       pictureQuad(m.batch,pane,pose,material,at[i],rect);
      }else pictureQuad(m.batch,pane,pose,material,at[i]);
     }else{
      const char* text=nullptr;const char* name=pane.name;
      if(!std::strcmp(name,"position"))text=FlowPositionText[std::min(i,11u)];
      else if(!std::strcmp(name,"player_name")){
       // Retro Rewind's finish-time view (FillFinishTime): drawBoardTimes puts
       // the times in the names' place, in its own font's pass.
       if constexpr(RrHudAvailable)if(flow.showTimes())continue;
       // Retro Rewind KO (fillLeaderboardResult): BMG_KO_OUT / BMG_KO_TIE in the name's place.
       const char* koText=row.ko==2?"Knocked Out!":row.ko==1?"Disconnected!":nullptr;
       // Extended Teams' irregular page: the team's name (BMG_EXTENDEDTEAMS_TEAM_NAME + team).
       if(row.teamRow<6)koText=RrXtTeamNames[row.teamRow];
       if(const char* skinName=koText?koText:row.racer<12?m.skinNames[row.racer]:nullptr){
        // A skinned racer's name (GetRaceResultCharacterNameBMGId) in the Retro Rewind info font.
        m.flush(sink,context,FlowKanjiFont.texture,def.materials[pane.material].wrapS,def.materials[pane.material].wrapT,pack(material.c0),pack(material.c1));
        textQuads(m.batch,pane,pose,at[i],skinName,RrInfoFont);
        m.flush(sink,context,FlowRrInfoFontTexture,0,0,pack(material.c0),pack(material.c1));
        continue;
       }
       text=(row.character<24?FlowCharacterNames[row.character]:"Mii");
      }
      else if(!std::strcmp(name,"get_point"))text=flow.totals()||row.teamRow!=0xff?nullptr:numbers[i][0];
      else if(!std::strcmp(name,"total_score"))text=numbers[i][1];
      else if(!std::strcmp(name,"total_point"))text=FlowPointText[flow.count(i).shown==1?0:1];
      textQuads(m.batch,pane,pose,at[i],text);
     }
    }
    const int texture=pane.kind==2?FlowKanjiFont.texture:def.materials[pane.material].texture;
    m.flush(sink,context,texture,def.materials[pane.material].wrapS,def.materials[pane.material].wrapT,pack(material.c0),pack(material.c1));
   }
  }
 }
 if constexpr(RrHudAvailable)if(flow.boardVisible()&&flow.xtIrregular()&&flow.totals()){
  // ExtendedTeamResultIrregularTotal::OnInit: the ExpandedTeamMessage control (live_message)
  // with BMG_EXTENDEDTEAMS_IRREGULAR_WARNING, sliding with the page.
  auto& pose=m.buttonPose;pose.evaluate(RrInfoLayout,nullptr,0);
  const Placement at{RrXtMessagePlace.x+flow.slideOffset(0),RrXtMessagePlace.y,RrXtMessagePlace.sx,RrXtMessagePlace.sy};
  for(unsigned p=0;p<RrInfoLayout.paneCount&&p<FlowPose::MaxPanes;++p){
   const auto& pane=RrInfoLayout.panes[p];if(pane.kind!=2||pane.material<0)continue;
   const auto& pp=pose.panes[p];if(!pp.visible||pp.alpha<=0)continue;
   const auto& mat=pose.materials[pane.material];
   textQuads(m.batch,pane,pp,at,RrXtIrregularText,RrInfoFont);m.flush(sink,context,FlowRrInfoFontTexture,0,0,pack(mat.c0),pack(mat.c1));
  }
 }
 if(flow.menuVisible()&&m.menuStarted){
  // VSRaceEnd: AfterMenuVS (Next Race, Quit Game) or AfterMenuVSLast (Next).
  const auto& def=FlowButtonLayout;
  static const int fuchi=flowMaterialIndex(def,"fuchi_pattern"),base=flowMaterialIndex(def,"color_base");
  const unsigned count=flow.buttonCount();
  for(unsigned b=0;b<count;++b){
   const auto& c=FlowButtons[flow.finalRace()?2:b];
   const Placement at{c.x+flow.slideOffset(c.delay),c.y,c.sx,c.sy};
   auto& pose=m.buttonPose;pose.evaluate(def,m.buttons[b].plays.data(),4);
   // ControlManipulator palette: slot 1 when player 1 points at the button.
   const auto& palette=FlowButtonPalette[b==flow.cursor()?0:1];
   for(unsigned k=0;k<4;++k){
    if(fuchi>=0){pose.materials[fuchi].c0[k]=palette[0][k];pose.materials[fuchi].c1[k]=palette[1][k];}
    if(base>=0){pose.materials[base].c0[k]=palette[2][k];pose.materials[base].c1[k]=palette[2][k];}
   }
   const char* label=FlowButtonText[flow.finalRace()?2:b];
   auto& occluders=m.occluders;unsigned occluded=0;
   for(unsigned p=0;p<def.paneCount&&p<FlowPose::MaxPanes;++p){
    const auto& pane=def.panes[p];const auto& pp=pose.panes[p];
    if(pane.kind==0||!pp.visible||pp.alpha<=0)continue;
    const auto& material=pose.materials[pane.material];
    // Text glyphs write depth too, but no later pane of this layout lies
    // below a text box, so only picture panes occlude here.
    if(pane.kind==1)occludedPicture(m.batch,pane,pp,material,at,occluders.data(),occluded,pp.z,occluders[occluded]),++occluded;
    else textQuads(m.batch,pane,pp,at,label);
    const int texture=pane.kind==2?FlowKanjiFont.texture:def.materials[pane.material].texture;
    m.flush(sink,context,texture,def.materials[pane.material].wrapS,def.materials[pane.material].wrapT,pack(material.c0),pack(material.c1));
   }
  }
 }
}
}

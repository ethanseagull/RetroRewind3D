#include <mkw/race_results.hpp>
#include <mkw/race_flow_layout.hpp>
#include <mkw/battle_result_assets.hpp>
#include <mkw/sound_ids.hpp>
#include <algorithm>

namespace mkw {
void RaceResultCount::fill(unsigned previous,unsigned gain){
 // FillScore: shown x10, then fn_1_2E53E8: remaining = 10 x gain, the
 // target is their sum and offline rows always count by +/-2 per frame.
 score10=float(previous)*10.f;
 remaining=float(gain)*10.f;
 target10=int(remaining+score10);
 step=gain>0?2.f:-2.f;
 rising=gain>0;
 shown=int(previous);
}

void RaceResultCount::update(){
 // CtrlRaceResult::OnUpdate while the page is active. The shown number is
 // the truncated tenths plus one (retail rounds up the moment counting
 // starts), clamped to the target; reaching it ends the count.
 if(rising&&remaining>.05f){
  score10+=step;remaining-=step;
  int next=int(score10)/10+1;
  if(target10/10<next){remaining=0;next=target10/10;}
  shown=next;
 }else if(!rising&&remaining< -.05f){
  score10+=step;remaining-=step;
  int next=int(score10)/10-1;
  if(next<target10/10){remaining=0;next=target10/10;}
  shown=next;
 }
}

void RaceResultsFlow::reset(){*this=RaceResultsFlow{};}

void RaceResultsFlow::finish(bool timeTrial){
 if(phase_!=RaceFlowPhase::Racing)return;
 timeTrial_=timeTrial;
 enter(RaceFlowPhase::Finished);finishFrame_=0;
}

float RaceResultsFlow::hudSlide()const{
 if(phase_<RaceFlowPhase::HudExit)return -1.f;
 if(phase_>RaceFlowPhase::HudExit)return 1.f;
 return std::min(1.f,float(pageFrame_)*.05f);
}

bool RaceResultsFlow::teamCounting()const{
 if(!teams_)return false;
 for(unsigned i=0;i<count_;++i)if(teamRowDisplayed_[i]<teamRowTarget(i))return true;
 if(!battle_||!totals())for(unsigned i=0;i<2;++i)if(teamDisplayed_[i]<teamScores_[i].total())return true;
 return false;
}

bool RaceResultsFlow::counting()const{
 if(battle_)return teamCounting();
 for(unsigned i=0;i<count_;++i)if(counts_[i].busy())return true;
 return false;
}

float RaceResultsFlow::slideOffset(float delay)const{
 // Page::AnimateControls 0x805DDD7C: forward pages enter from +W and leave
 // toward -W; each control moves linearly over 10 frames after its delay.
 const float t=float(pageFrame_);
 const float p=std::clamp((t-delay)/float(SlideFrames),0.f,1.f);
 switch(phase_){
 case RaceFlowPhase::UpdateIn:case RaceFlowPhase::TotalIn:case RaceFlowPhase::MenuIn:case RaceFlowPhase::TtBoardIn:return SlideWidth*(1.f-p);
 case RaceFlowPhase::UpdateOut:case RaceFlowPhase::TotalOut:case RaceFlowPhase::TtBoardOut:return -SlideWidth*p;
 default:return 0;
 }
}

int RaceResultsFlow::slideSound()const{
 if(phase_==RaceFlowPhase::TtBoardIn||phase_==RaceFlowPhase::TtBoardOut){
  // The TT leaderboard's rows (CtrlRaceResult, ResultTA delays 0, 5 .. 50) as the VS board's.
  bool starts=false;for(unsigned i=0;i<ttRows_;++i)starts|=float(pageFrame_)==FlowTtBoardRows[i].delay;
  return !starts?-1:phase_==RaceFlowPhase::TtBoardOut?snd::id::SE_RSLT_OUT:snd::id::SE_RSLT_IN;
 }
 const bool entering=phase_==RaceFlowPhase::UpdateIn||phase_==RaceFlowPhase::TotalIn;
 const bool leaving=phase_==RaceFlowPhase::UpdateOut||phase_==RaceFlowPhase::TotalOut;
 if(!entering&&!leaving)return -1;
 const bool teamBoard=(teams_&&(battle_||totals()))||xtBoard();
 bool starts=false;
 if(teamBoard){
  for(unsigned team=0;team<2;++team)starts|=float(pageFrame_)==(battle_&&!totals()?FlowBattleColumns[team]:FlowTeamColumns[team]).delay;
 }else{
  for(unsigned i=0;i<count_;++i)starts|=float(pageFrame_)==FlowResultRows[i].delay;
 }
 if(!starts)return -1;
 return leaving?snd::id::SE_RSLT_OUT:teamBoard?snd::id::SE_RSLT_IN_TEAM:snd::id::SE_RSLT_IN;
}

void RaceResultsFlow::fill(const RaceResultEntry* byPosition,unsigned count,bool finalRace){
 count_=std::min(count,12u);final_=finalRace;filled_=true;showTimes_=false;xt_=xtIrregular_=false;xtTeams_=0;
 teamScores_={};teams_=false;battle_=false;humanTeam_=RaceTeam::None;
 for(unsigned i=0;i<count_;++i){const auto& row=byPosition[i];
  if(row.team==RaceTeam::None)continue;
  teams_=true;auto& score=teamScores_[unsigned(row.team)];score.previous+=row.previous;score.gain+=row.gain;
  if(row.human)humanTeam_=row.team;
 }
 for(unsigned i=0;i<count_;++i){rows_[i]=byPosition[i];counts_[i].fill(rows_[i].previous,rows_[i].gain);}
}

void RaceResultsFlow::setExtendedTeams(bool forceIrregular){
 // ExpGPVSLeaderboardUpdate::GetNextPage: the teams present, and the irregular page when
 // a team has more racers than ALLOWED_PLAYER_PER_TEAM_COUNT[team count] (0, 0, 6, 4, 3, 2, 2).
 static constexpr unsigned Allowed[7]={0,0,6,4,3,2,2};
 std::array<unsigned,6> members{};
 for(unsigned i=0;i<count_;++i)if(rows_[i].xtTeam<6)++members[rows_[i].xtTeam];
 xt_=true;xtTeams_=0;xtIrregular_=forceIrregular;
 for(unsigned t=0;t<6;++t)if(members[t])xtTeamIds_[xtTeams_++]=uint8_t(t);
 for(unsigned t=0;t<6;++t)if(members[t]>Allowed[xtTeams_])xtIrregular_=true;
}

bool RaceResultsFlow::xtCounting()const{
 // ExtendedTeamResultTotal::CanEnd / CtrlRaceResultExtendedTeams::IsResultAnimDone.
 if(!xt_||xtIrregular_)return false;
 for(unsigned i=0;i<count_;++i)if(xtRowDisplayed_[i]<float(rows_[i].previous+rows_[i].gain))return true;
 for(unsigned k=0;k<xtTeams_;++k)if(xtTeamDisplayed_[k]<float(xtTeamTotal_[k]))return true;
 return false;
}

void RaceResultsFlow::stepXtCounts(){
 // CtrlRaceResultExtendedTeams::OnUpdate (page active): per team the first of its six rows
 // still counting rises by 0.5 a frame (the later rows wait), and the team score by 1 with
 // sound 0xde (SE_RSLT_POINT_UP) each frame it rises.
 for(unsigned k=0;k<xtTeams_;++k){
  unsigned slot=0;
  for(unsigned i=0;i<count_&&slot<6;++i){if(rows_[i].xtTeam!=xtTeamIds_[k])continue;++slot;
   const float target=float(rows_[i].previous+rows_[i].gain);
   if(xtRowDisplayed_[i]<target){xtRowDisplayed_[i]=std::min(target,xtRowDisplayed_[i]+.5f);break;}
  }
  if(xtTeamDisplayed_[k]<float(xtTeamTotal_[k])){xtTeamDisplayed_[k]=std::min(float(xtTeamTotal_[k]),xtTeamDisplayed_[k]+1.f);pointsChanged_=true;}
 }
}

void RaceResultsFlow::setBattle(unsigned redWins,unsigned blueWins,unsigned target){
 battle_=true;battleWins_={redWins,blueWins};battleTarget_=target;
 // ResultBattleUpdate33 uses two BT team controls, current scores from0.
 // Cumulative previous/total scores belong to the later34 page only.
 teamScores_={};teamDisplayed_={};teamRowDisplayed_={};
 for(unsigned i=0;i<count_;++i)if(unsigned(rows_[i].team)<2)teamScores_[unsigned(rows_[i].team)].gain+=rows_[i].gain;
 sortBattleRows(false);
}

unsigned RaceResultsFlow::teamRowTarget(unsigned row)const{
 const auto& r=rows_[row];
 if(!battle_)return unsigned(r.previous)+r.gain;
 return totals()?unsigned(uint16_t(unsigned(r.previous)+r.gain)):unsigned(r.gain);
}

void RaceResultsFlow::sortBattleRows(bool totals){
 // CtrlRaceResultTeam comparator807ecd98: target score, local player,
 // target+previous score, then racer id. Apply independently of GP/VS.
 std::sort(rows_.begin(),rows_.begin()+count_,[totals](const RaceResultEntry& a,const RaceResultEntry& b){
  const unsigned ta=totals?uint16_t(unsigned(a.previous)+a.gain):a.gain;
  const unsigned tb=totals?uint16_t(unsigned(b.previous)+b.gain):b.gain;
  if(ta!=tb)return ta>tb;
  if(a.human!=b.human)return a.human;
  if(a.previous!=b.previous)return a.previous>b.previous;
  return a.racer<b.racer;
 });
}

void RaceResultsFlow::stepTeamCounts(){
 // 807ec990 accepts counts only while the parent page is active4.
 // Individual scores advance.5, team scores1, both from this page's
 // own initial value. Battle34 has set-win headers, no round-sum count.
 for(unsigned i=0;i<count_;++i){const unsigned before=teamRowShown(i);
  teamRowDisplayed_[i]=std::min(float(teamRowTarget(i)),teamRowDisplayed_[i]+.5f);
  pointsChanged_|=before!=teamRowShown(i);
 }
 if(!battle_||!totals())for(unsigned i=0;i<2;++i){const unsigned before=unsigned(teamDisplayed_[i]);
  teamDisplayed_[i]=std::min(float(teamScores_[i].total()),teamDisplayed_[i]+1.f);
  pointsChanged_|=before!=unsigned(teamDisplayed_[i]);
 }
}

void RaceResultsFlow::sortTotals(){
 if(battle_){
  sortBattleRows(true);
  for(unsigned i=0;i<count_;++i){counts_[i].fill(uint16_t(unsigned(rows_[i].previous)+rows_[i].gain),0);teamRowDisplayed_[i]=float(rows_[i].previous);}
  for(unsigned i=0;i<2;++i)teamDisplayed_[i]=float(battleWins_[i]);
  return;
 }
 if(xt_&&!xtIrregular_){
  // CtrlRaceResultExtendedTeams::InitSelf: rows sorted by CtrlRaceResultTeam::ComparePlayers
  // (total, local player, previous, racer); each shows its previous total, the team the sum.
  sortBattleRows(true);
  for(unsigned k=0;k<xtTeams_;++k){xtTeamDisplayed_[k]=0;xtTeamTotal_[k]=0;}
  for(unsigned i=0;i<count_;++i){counts_[i].fill(rows_[i].previous+rows_[i].gain,0);xtRowDisplayed_[i]=float(rows_[i].previous);
   for(unsigned k=0;k<xtTeams_;++k)if(rows_[i].xtTeam==xtTeamIds_[k]){xtTeamDisplayed_[k]+=float(rows_[i].previous);xtTeamTotal_[k]+=rows_[i].previous+rows_[i].gain;}}
  return;
 }
 if(xt_){
  // ExtendedTeamResultIrregularTotal::FillRows: a row per team, by team total (qsort of the
  // six teams; equal totals keep the team order here), the local player's team as 1P.
  std::array<RaceResultEntry,6> teams{};std::array<unsigned,6> score{};
  uint8_t local=0xff;for(unsigned i=0;i<count_;++i)if(rows_[i].human)local=rows_[i].xtTeam;
  for(unsigned k=0;k<xtTeams_;++k){auto& t=teams[k];t.teamRow=xtTeamIds_[k];t.xtTeam=xtTeamIds_[k];t.human=xtTeamIds_[k]==local;
   bool first=true;for(unsigned i=0;i<count_;++i)if(rows_[i].xtTeam==xtTeamIds_[k]){score[k]+=rows_[i].previous+rows_[i].gain;if(first){t.racer=rows_[i].racer;t.character=rows_[i].character;first=false;}}
   t.previous=uint16_t(std::min(score[k],65535u));}
  std::stable_sort(teams.begin(),teams.begin()+xtTeams_,[](const RaceResultEntry& a,const RaceResultEntry& b){return a.previous>b.previous;});
  count_=xtTeams_;
  for(unsigned i=0;i<count_;++i){rows_[i]=teams[i];counts_[i].fill(rows_[i].previous,0);}
  return;
 }
 // GPVSLeaderboardTotal::FillRows / ComparePlayers 0x8085A5F4: descending
 // total; on a tie a human ranks first, then this race's points decide.
 std::stable_sort(rows_.begin(),rows_.begin()+count_,[](const RaceResultEntry& a,const RaceResultEntry& b){
  const int ta=a.previous+a.gain,tb=b.previous+b.gain;
  if(ta!=tb)return ta>tb;
  if(a.human!=b.human)return a.human;
  return a.gain>b.gain;
 });
 for(unsigned i=0;i<count_;++i){counts_[i].fill(rows_[i].previous+rows_[i].gain,0);teamRowDisplayed_[i]=float(rows_[i].previous);}
 for(unsigned i=0;i<2;++i)teamDisplayed_[i]=float(teamScores_[i].previous);
}

uint32_t RaceResultsFlow::step(const RaceFlowInput& in){
 uint32_t events=EventNone;
 pointsChanged_=false;
 if(phase_==RaceFlowPhase::Racing||phase_==RaceFlowPhase::Done)return events;
 if(finishFrame_>=0)++finishFrame_;
 ++pageFrame_;
 // Battle BT parent delays45/50 plus the sixth row's14, then10 slide.
 const unsigned slideDone=battle_?unsigned((totals()?FlowTeamColumns[1]:FlowBattleColumns[1]).delay+FlowTeamRows[5].delay)+SlideFrames:55+SlideFrames;
 switch(phase_){
 case RaceFlowPhase::Finished:
  if(pageFrame_>=FinishCountFrames+FinishHoldFrames){enter(RaceFlowPhase::HudExit);events|=EventHudExit;}
  break;
 case RaceFlowPhase::HudExit:
  if(pageFrame_>=HudExitFrames){
   if(timeTrial_&&ttEnd_)enter(RaceFlowPhase::TtSplits);
   else if(timeTrial_){enter(RaceFlowPhase::MenuIn);cursor_=0;events|=EventMenuShown;}
   else {enter(RaceFlowPhase::UpdateIn);timeout_=BoardTimeout;events|=EventFill|EventResultsShown;}
  }
  break;
 case RaceFlowPhase::TtSplits:
  // TTSplits::HandleClick: A leaves; Retro Rewind sets maxActiveFrames to 0xFFFFFFFF in TT.
  if(in.accept){
   if(ttBoard_){enter(RaceFlowPhase::TtBoardIn);timeout_=BoardTimeout;}
   else{enter(RaceFlowPhase::MenuIn);cursor_=0;events|=EventMenuShown;}
  }
  break;
 case RaceFlowPhase::TtBoardIn:
  // ResultTA rank1..rank11: the last row's delay 50, then the 10-frame slide.
  if(pageFrame_>=50+SlideFrames)phase_=RaceFlowPhase::TtBoard;
  break;
 case RaceFlowPhase::TtBoard:
  // Leaderboard::OnActivate 600 frames; A/B/START leave (nothing counts here).
  if(in.advance||pageFrame_>=timeout_)enter(RaceFlowPhase::TtBoardOut);
  break;
 case RaceFlowPhase::TtBoardOut:
  if(pageFrame_>=50+SlideFrames){enter(RaceFlowPhase::MenuIn);cursor_=0;events|=EventMenuShown;}
  break;
 case RaceFlowPhase::UpdateIn:
  if(pageFrame_>=slideDone)phase_=RaceFlowPhase::Update; // frame counter continues
  break;
 case RaceFlowPhase::Update:{
  // Leaderboard::AfterControlUpdate 0x8083A634: counting delays the timeout;
  // A/B/START (0x8083A5E0) leave only once every row has finished counting.
  // Retro Rewind (BattleTeamResults.cpp UpdatePage): a battle round's board leaves on its
  // first active frame (STATE_ACTIVE, duration >= 1), counting or not.
  if(battleQuickEnd_&&p4Boards){enter(RaceFlowPhase::UpdateOut);break;}
  if(battle_)stepTeamCounts();
  else for(unsigned i=0;i<count_;++i){const int before=counts_[i].shown;counts_[i].update();pointsChanged_|=before!=counts_[i].shown;}
  const bool busy=counting();
  if(busy)++timeout_;
  else if(in.advance||pageFrame_>=timeout_)enter(RaceFlowPhase::UpdateOut);
  break;
 }
 case RaceFlowPhase::UpdateOut:
  if(pageFrame_>=slideDone){sortTotals();enter(RaceFlowPhase::TotalIn);timeout_=BoardTimeout;if(!p4Boards||xt_)showTimes_=false;events|=EventTotalsShown;}
  break;
 case RaceFlowPhase::TotalIn:
  if(pageFrame_>=slideDone)phase_=RaceFlowPhase::Total;
  break;
 case RaceFlowPhase::Total:
  if(xt_&&!xtIrregular_){stepXtCounts();if(xtCounting()){++timeout_;break;}}
  if(teams_){
   stepTeamCounts();
   if(teamCounting()){++timeout_;break;}
  }
  if(in.advance||pageFrame_>=timeout_)enter(RaceFlowPhase::TotalOut);
  break;
 case RaceFlowPhase::TotalOut:
  if(pageFrame_>=slideDone){enter(RaceFlowPhase::MenuIn);cursor_=0;events|=EventMenuShown;}
  break;
 case RaceFlowPhase::MenuIn:
  // TTEnd's last button (Quit Game) slides after a delay of 7.
  if(pageFrame_>=(ttEnd_?7u:MenuSlideMaxDelay)+SlideFrames)phase_=RaceFlowPhase::Menu;
  break;
 case RaceFlowPhase::Menu:
  if(in.accept){chosen_=int(cursor_);enter(RaceFlowPhase::Chosen);events|=EventOptionChosen;}
  break;
 case RaceFlowPhase::Chosen:
  if(pageFrame_>=ChooseFrames){enter(RaceFlowPhase::Leaving);events|=EventLeaving;}
  break;
 case RaceFlowPhase::Leaving:
  if(pageFrame_>=LeaveFrames){enter(RaceFlowPhase::Done);events|=EventLeave;}
  break;
 default:break;
 }
 return events;
}
}

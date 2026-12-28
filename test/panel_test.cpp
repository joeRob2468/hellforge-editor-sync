/* Two players through the real F7 panel and F8 requests, with a stand-in for the editor's API and preset files. */
#include <stdio.h>
#include <string.h>
#include <functional>
#include <vector>
#include "panel.h"
#include "files.h"
#include "editor_link.h"
static bool L=true, refuse=false; static std::string stuck; static std::vector<std::string> G; static preset::Fields E; static files::Mine M; static int over,instead,written; static std::vector<std::function<void()>> Q; static std::vector<std::string> T;
namespace files{void Start(const std::string&){} Mine ReadMine(){return M;} std::string WriteForImport(const std::string&t,const preset::Fields&,std::string*){written++;return "P "+t;}}
namespace editor_link{bool Found(){return L;} void GiveUp(){L=false;} bool Busy(){return !Q.empty();} static Bar B;static int P;static bool F8; bool ShowBar(const Bar&b,int*p){B=b;*p=P;P=0;return F8;} void Poll(uint64_t){auto q=std::move(Q);Q.clear();for(auto&f:q)f();}
void Ask(What w,const std::string&t,Then then){Q.push_back([=]{ if(w==CHANGES){then(true,preset::Write("x",E));return;} if(refuse){then(false,"nope");return;}
 preset::Preset p;std::string e;preset::Read(t,&p,&e); if(w==APPLY_INSTEAD){instead++;E.clear();}else over++; for(auto&f:p.fields)E[f.first]=f.first==stuck?preset::Field{"1","Q"}:f.second; then(true,"ok");});}}
static void rect(float,float,float,float,HfColour,HfColour,float){} static float text(float,float,const char*s,float z,uint32_t,uint32_t,HfColour){T.push_back(s);return strlen(s)*z*.5f;} static float tw(const char*s,float z,uint32_t){return strlen(s)*z*.5f;} static void cp(float,float,float,float){} static void pop(){}
static HfDraw D; static uint64_t now=1000; static int bad; static void Ck(bool o,const char*w){printf("%s %s\n",o?"  ok  ":"  FAIL",w);if(!o){bad++;for(auto&t:T)printf("      | %s\n",t.c_str());}}
static bool Log(const std::string&s){for(auto&l:G)if(l.find(s)!=std::string::npos)return true;return false;}
static bool Saw(const char*s){for(auto&t:T)if(t.find(s)!=std::string::npos)return true;return false;}
int main(){D.size=sizeof D;D.width=1920;D.height=1080;D.pixels=1;D.rect=rect;D.text=text;D.text_width=tw;D.clip_push=cp;D.clip_pop=pop;
 lobby::Lobby a,b;a.name="Kay-Steam";b.name="Jay-Steam";auto keep=[](const std::string&l){G.push_back(l);};b.log=keep;panel::LogTo(keep);
 a.send=[&](uint64_t,const std::string&d){b.Message(1,d.data(),d.size(),now);return true;};b.send=[&](uint64_t,const std::string&d){a.Message(2,d.data(),d.size(),now);return true;};
 auto run=[&](int n){for(int i=0;i<n*50;i++){now+=20;a.Tick(now,true);b.Tick(now,true);panel::Tick(b,now);}};
 auto fr=[&](float x=-1,float y=-1){T.clear();HfInput in={};in.size=sizeof in;in.x=x;in.y=y;in.pressed=x>=0;panel::Status st;st.inLobby=true;panel::Draw(b,st,D,in,0.1f);now+=20;panel::Tick(b,now);};
 float X=340,Y=140; preset::Fields t;t["1"]={"90","A"};t["2"]={"1200","B"};E["1"]={"75","A"};E["9"]={"3","Z"};
 run(1);panel::Opened(true);fr();fr();fr();Ck(Saw("2 changes in F8"),"my changes come from the editor");
 a.SendChanges(t);run(2);fr();fr(X+940,Y+402);fr();fr();Ck(Saw("CONFLICT"),"review is open");
 fr(X+1040,Y+700);run(1);Ck(over==0,"no merge while a conflict is open");
 fr(X+1150,Y+260);E["9"]={"4","Z"};fr(X+1040,Y+700);run(1);fr();Ck(over==0,"my change moved on after the review: asked to look again");
 fr();fr(X+1040,Y+700);run(1);fr();Ck(over==1&&E["2"].value=="1200"&&E["9"].value=="4","merged, my other change kept");Ck(Saw("merged and saved"),"says so");Ck(b.Offers().empty(),"the offer is done");Ck(written==0,"no preset file needed");
 preset::Fields f;f["5"]={"1","Q"};a.AskForce(f);run(2);Ck(instead==0,"force waits for my answer");b.Answer(true);run(8);Ck(instead==1&&E.size()==1&&E.count("5"),"agreed: applied over everything, panel untouched");Ck(b.Current().phase!=lobby::Phase::Apply,"and over");
 run(20);a.StopForce();refuse=true;a.AskForce(f);run(2);b.Answer(true);run(8);fr();Ck(written==1&&Saw("IMPORT"),"the editor refuses: the steps are shown");
 using namespace editor_link; refuse=false; b.ForceApplied(); run(20); a.StopForce(); panel::Opened(false); fr(); run(9); F8=true;
 E.clear();E["1"]={"7","A"};a.SendChanges(t);run(2);Ck(B.yes=="REVIEW"&&B.yesClosesEditor&&!panel::WantsNotice(b),"F8 open: asked there, no second notice");
 uint32_t id=B.id;P=2;run(1);Ck(B.text.empty()&&b.Offers().size()==1&&!panel::TakeOpen(),"LATER: quiet, still in the list");
 a.SendChanges(t);run(2);Ck(B.yes=="REVIEW"&&B.id!=id,"a newer one asks again");P=1;run(1);Ck(panel::TakeOpen()&&!panel::TakeOpen(),"REVIEW opens the panel once");
 F8=false;panel::Opened(true);fr();fr();Ck(Saw("CONFLICT"),"on the review");panel::Opened(false);F8=true;
 int was=instead;a.AskForce(f);run(2);Ck(B.yes=="AGREE"&&!B.yesClosesEditor,"a vote comes before an offer");Ck(B.text.find("You would lose 1 change")!=std::string::npos,"says what a yes costs");P=1;run(8);Ck(instead==was+1&&E.count("5"),"AGREE in F8 is a vote, and it is applied");Ck(B.text.find("applied and saved")!=std::string::npos&&B.yes.empty(),"and says so there");
 a.StopForce();run(10);a.AskForce(f);run(2);P=2;run(8);Ck(instead==was+1,"REFUSE in F8 stops it");
 Ck(Log("panel: MERGE pressed")&&Log("panel: AGREE pressed in F8")&&Log("panel: REFUSE pressed in F8")&&Log("panel: REVIEW pressed in F8"),"the presses are logged");
 Ck(Log("panel: merging send 1 from player 1: 1 new, 0 updated, 1 in conflict, 0 kept, 0 reset by them, 0 the same; 2 taken"),"the merge's counts are logged");
 Ck(Log("panel: player 1's changes are merged and saved")&&Log("panel: nope"),"what the panel says is logged");
 F8=false;stuck="5";a.StopForce();run(10);E.clear();preset::Fields g;g["5"]={"2","Q"};a.AskForce(g);run(2);b.Answer(true);run(8);
 Ck(Log("panel: did not take: 5 (is 1, not 2)"),"a field that did not take is named");
 bool named=false;for(auto&l:G)named|=l.find("Steam")!=std::string::npos;Ck(!named,"no name reaches the log");
 if(bad)for(auto&l:G)printf("      > %s\n",l.c_str());
 printf("%d bad\n",bad);return bad;}

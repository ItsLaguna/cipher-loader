// The Tweaks tab's camera, time, weather and weapons. None of it needs Infinite Heaven.
// The camera: its focal length is changed right before the game reads it, and put back right after.
// The rest goes through the game's own script functions, the same that its missions use. A small script
// is run for that, on the thread that runs the game's scripts and between two of them (see live.cpp).
#include "common.h"
#include "scan.h"
#include <math.h>
volatile bool g_fov_ok, g_world_ok, g_hide_ok, g_far_ok;
static std::mutex s_mtx; static WorldState s_state; static DWORD s_looked; static int s_play = -1; static std::string s_radio; static DWORD s_play_at; static bool s_stop; static volatile DWORD s_wheel; // s_looked: when the window last asked
static struct { int time = -1, weather = -2; float speed = -1, fog = .1f; int fog_kind = 0; bool new_weather = false, new_speed = false; } s_want; // weather: -2 left to the game. speed: below 0 the game's own

// ---- camera ----
// The game's camera is a 36 mm wide picture behind a lens. It says which view it wants by its focal length:
typedef void (*ViewFn)(uint8_t *); static ViewFn o_view; enum { TARGET = 0x2fc };
float fov_default(int which) { return 2 * atanf(18 / (which ? 22.f : 21.f)) * 57.29578f; } // 0 walking around, 1 aiming over the shoulder
static int mode(float f) { return f == 22 ? 1 : f == 21 || f == 26 || f == 32 ? 0 : -1; } // from its focal length: 26 is behind cover, 32 in CQC. -1: scopes and the rest
static float focal(float f) // what to use instead of the focal length f
{
    int which = mode(f); float want = which < 0 ? 0 : g_set.fov[which]; if (!(want > 0)) return f;
    return f / (which ? 22.f : 21.f) * 18 / tanf(want / 57.29578f / 2);
}
static void h_view(uint8_t *cam)
{
    float *t = (float *)(cam + TARGET), was = *t, now = cam_lens(focal(was));
    if (now == was) { cam_view(cam, o_view); return; }
    *t = now; cam_view(cam, o_view); if (*t == now) *t = was;
}
// How far away it is. The game sets a distance for what the character is doing and goes there little by little, and
// then moves the camera closer if a wall is in the way. Here only the distance it goes to is changed, while it reads it.
typedef uint64_t (*FarFn)(uint8_t *, uint64_t, uint64_t, uint64_t); static FarFn o_far; enum { FAR_LENS = 0x2dc, FAR_TARGET = 0x234 };
static uint64_t h_far(uint8_t *cam, uint64_t a, uint64_t b, uint64_t c)
{
    float *t = (float *)(cam + FAR_TARGET), was = *t, now; int which = mode(*(float *)(cam + FAR_LENS)); float k = which < 0 ? 1 : g_set.cam_far[which];
    if (k == 1 || !(was > 0 && was < 100)) return o_far(cam, a, b, c);
    now = was * k; *t = now; uint64_t r = o_far(cam, a, b, c); if (*t == now) *t = was; return r;
}
static void far_start(uint8_t *base) // through the camera's table of functions, so the function itself stays as it is
{
    static const uint8_t HEAD[] = { 0x4c,0x8b,0xdc,0x55,0x53,0x57,0x41,0x55,0x49,0x8d,0x6b,0xa1 }, SET[] = { 0xf6,0x02,0x02,0x74,0x15,0xf3,0x0f,0x10,0x42,0x20,0xf3,0x0f,0x11,0x81,0x30,0x02,0,0,0xf3,0x0f,0x11,0x81,0x34,0x02,0,0 };
    uint8_t *f = base + 0x1120b00, *g = base + 0x111a790; void **table[2] = { (void **)(base + 0x23b7f50), (void **)(base + 0x23b8250) }; DWORD old, tmp; // the camera, and another kind of it
    bool ok = !IsBadReadPtr(f, sizeof HEAD) && !memcmp(f, HEAD, sizeof HEAD) && !IsBadReadPtr(g, sizeof SET) && !memcmp(g, SET, sizeof SET); for (auto t : table) ok = ok && !IsBadReadPtr(t, 0x300) && t[17] == f && t[84] == g;
    if (!ok) { put("! the camera's distance can't be changed in this version"); return; }
    o_far = (FarFn)(void *)f; for (auto t : table) if (VirtualProtect(t + 17, 8, PAGE_READWRITE, &old)) { InterlockedExchangePointer(t + 17, (void *)h_far); VirtualProtect(t + 17, 8, old, &tmp); g_far_ok = true; }
    put("camera distance ready");
}
static void fov_start(uint8_t *base)
{
    static const uint8_t SIG[] = { 0x48,0x8b,0x8f,0,0x0f,0,0,0x48,0x8b,0x01,0xff,0x50,0x18,0x48,0x8d,0x4f,0xe0,0xe8 }; uint8_t *p = nullptr, *t = nullptr; int32_t d; DWORD old, tmp;
    if (scan_one(base, SIG, sizeof SIG, &p) != 1) { put("! the field of view can't be changed in this version"); return; }
    p += sizeof SIG - 1; memcpy(&d, p + 1, 4); o_view = (ViewFn)(p + 5 + d); // only this call is changed, so other mods can still hook the function
    for (uint64_t at = ((uint64_t)base + 0x10000000) & ~0xffffull; !t && at < (uint64_t)base + 0x70000000; at += 0x100000) t = (uint8_t *)VirtualAlloc((void *)at, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t || !VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { put("! the field of view can't be changed: no memory near the game"); return; }
    static const uint8_t j[6] = { 0xff, 0x25, 0, 0, 0, 0 }; void *f = (void *)h_view; memcpy(t, j, 6); memcpy(t + 6, &f, 8);
    d = (int32_t)(t - (p + 5)); memcpy(p + 1, &d, 4); VirtualProtect(p, 5, old, &tmp); FlushInstructionCache(GetCurrentProcess(), p, 5); g_fov_ok = true; put("field of view ready");
}

// ---- the script ----
// W has what to do. It answers with how things are: a word, the clock in seconds, the weather, the weapon slot in hand and the mission.
static const char PACKS[] = R"LUA(
-- Gestures: their animations are in a pack of Cipher's, that has to be in the list a mission is loaded with.
local loaded,pl=0 do local ok,x=pcall(function() return TppPackList end) if ok then pl=x end end
if W.pack and pl and pl.MakeMissionPackList then
  if pl.MakeMissionPackList~=pl.cipherMake then
    local old=pl.MakeMissionPackList
    pl.cipherMake=function(m,...)
      local r=old(m,...) pl.cipherHas=nil
      if pl.cipherPack and type(r)=="table" and type(m)=="number" and m>10010 and m<50000 then r[#r+1]=pl.cipherPack pl.cipherHas=m end
      return r
    end
    pl.MakeMissionPackList=pl.cipherMake
  end
  pl.cipherPack=W.pack~="" and W.pack or nil
end
-- At the start of each mission outside of FOBs, a function of the game turns Ocelot and Quiet back into who was selected. That is the
-- moment to say who it should be instead, before the character is loaded. Not where the story decides who you are.
local pp do local ok,x=pcall(function() return TppPlayer end) if ok then pp=x end end
if W.who and pp and pp.ForceChangePlayerFromOcelot then
  if not pp.cipherPut then
    pp.cipherFree=function(acc)
      local m=vars.missionCode
      if type(m)~="number" or m<=10010 or m==10280 or TppMission.IsFOBMission(m) or not acc and TppMission.IsHelicopterSpace(m) then return false end
      return not (gvars and gvars.ply_isUsingTempPlayerType) and not (mvars and mvars.ply_isExistTempPlayerType)
    end
    -- Who was selected, kept for as long as somebody else is there. The game has sortiePrepPlayer... for this, but often doesn't update it,
    -- so it can be about a soldier of long ago. cipherIs: the type that was put there. Anything else means that the game changed it since.
    local function suit(l) if l and l>=0 then pcall(function() Player.SetItemLevel(TppEquip.EQP_SUIT,l) end) end end
    local function snap() local l=-1 pcall(function() l=Player.GetItemLevel(TppEquip.EQP_SUIT) end) return {vars.playerType,vars.playerPartsType,vars.playerCamoType,vars.playerFaceId,vars.playerFaceEquipId,tonumber(l) or -1} end
    local function wear(o) vars.playerPartsType=o[2] vars.playerCamoType=o[3] vars.playerFaceEquipId=o[5] suit(o[6]) end
    local function text(o) return o and string.format("%d,%d,%d,%d,%d,%d",o[1],o[2],o[3],o[4],o[5],o[6]) or "" end
    local function list(t) local o={} for x in string.gmatch(t or "","-?%d+") do o[#o+1]=tonumber(x) end return #o==6 and o or nil end
    if W.sel then
      local i,s,k=string.match(W.sel,"^(-?%d*);([^;]*);([^;]*)$") pp.cipherIs,pp.cipherSel,pp.cipherSnake=tonumber(i),list(s),list(k)
      if not pp.cipherSel then pp.cipherIs=nil end
    end
    pp.cipherText=function() return (pp.cipherSel and pp.cipherIs or "")..";"..text(pp.cipherSel)..";"..text(pp.cipherSnake) end
    pp.cipherMine=function() return pp.cipherSel and pp.cipherIs==vars.playerType end
    pp.cipherSee=function() local t=vars.playerType if t==0 or t==3 then pp.cipherSnake=snap() end end -- Snake's own outfit, for coming from a soldier
    pp.cipherPut=function(who)
      local was=vars.playerType
      if not pp.cipherMine() then pp.cipherSel=nil if was<5 then pp.cipherSel=snap() pp.cipherSee() end end
      if who==2 then vars.playerType=5 elseif who==3 then vars.playerType=6
      elseif who==4 or vars.avatarSaveIsValid~=0 then
        if was~=0 and was~=3 then
          if pp.cipherSnake then wear(pp.cipherSnake)
          else wear{0,vars.sortiePrepPlayerSnakePartsType,vars.sortiePrepPlayerSnakeCamoType,0,vars.sortiePrepPlayerSnakeFaceEquipId,vars.sortiePrepPlayerSnakeSuitLevel} end
        end
        local to=who==1 and 3 or 0 if was~=to then vars.playerType=to end
      end
      pp.cipherIs=vars.playerType
    end
    pp.cipherOld=pp.ForceChangePlayerFromOcelot
    pp.cipherBack=function() -- to who was selected
      local was,o=vars.playerType,pp.cipherSel
      if pp.cipherMine() then
        if (was==0 or was==3) and (o[1]==0 or o[1]==3) then if was~=o[1] then vars.playerType=o[1] end -- the outfit may have been changed since
        else wear(o) vars.playerFaceId=o[4] vars.playerType=o[1] pcall(function() Player.ResetDirtyEffect() end) end
      elseif was==5 or was==6 then -- nothing is known. A soldier that the game remembers may be out of date, without a face even, so rather Snake
        local t=vars.sortiePrepPlayerType if t==1 or t==2 then pp.cipherPut(4) else pp.cipherOld() end
      end
      pp.cipherSel,pp.cipherIs=nil,nil
    end
    pp.ForceChangePlayerFromOcelot=function(...)
      local ok,put=pcall(function() local w=pp.cipherWho or 0 return w>0 and pp.cipherFree(w==1 or w==4 or pp.cipherDirect) end) put=ok and put
      if not pp.cipherMine() then pp.cipherOld(...) elseif not put then pcall(pp.cipherBack) end
      if put then pcall(pp.cipherPut,pp.cipherWho) end
    end
  end
  pp.cipherWho=W.who pp.cipherDirect=W.direct
end
)LUA";
static const char SCRIPT[] = R"LUA(
local function get(k) local ok,x=pcall(function() return _G[k] end) if ok then return x end end
local vars,mvars,tw,wm,tm,tc,cmd=get"vars",get"mvars",get"TppWeather",get"WeatherManager",get"TppMission",get"TppClock",get"TppCommand"
if not(vars and tw and wm and tm and tc and cmd and get"Player") then return "?" end
local mission=vars.missionCode
if type(mission)~="number" then return "wait" end
local on,acc=false,false
pcall(function() on=tm.IsFOBMission(mission) end) pcall(function() acc=tm.IsHelicopterSpace(mission) end)
-- The editor for the avatar's face: its mission is loaded once Cipher has taken off what it does to him (gear.cpp)
if not tm.cipherReload and type(tm.Reload)=="function" then
  tm.cipherReload=tm.Reload
  tm.Reload=function(t)
    if type(t)=="table" and t.missionPackLabelName=="avatarEdit" then tm.cipherEdit=true tm.cipherHold=t return end
    if tm.cipherAgain and type(t)=="table" and t.missionPackLabelName=="default" then -- its editor is done, but only to open again with the other body. The game reads all files again then
      tm.cipherAgain=nil tm.cipherSwap=true tm.cipherEdit=true TppSequence.ReserveNextSequence("Seq_Demo_LoadAvatarEdit") pcall(function() TppUI.ShowAccessIconContinue() end)
      tm.cipherHold={isNoFade=true,missionPackLabelName="avatarEdit",showLoadingTips=false} return
    end
    tm.cipherAgain=nil tm.cipherEdit=nil tm.cipherHold=nil tm.cipherOut=true
    return tm.cipherReload(t)
  end
end
if W.again then tm.cipherAgain=true end
if W.edit and tm.cipherHold then local t=tm.cipherHold tm.cipherHold=nil tm.cipherSwap=nil pcall(function() TppUI.HideAccessIcon() end) tm.cipherReload(t) end
-- The other side of the editor, for clothes: the same mission, but with the avatar as he or she is dressed, and without the face editor at work
tm.cipherDress=W.dress tm.cipherStill=W.still
local lib=get"TppPlayer"
if lib and type(lib.RegisterTemporaryPlayerType)=="function" and lib.RegisterTemporaryPlayerType~=lib.cipherTemp then
  local was=lib.RegisterTemporaryPlayerType
  lib.cipherTemp=function(t)
    if tm.cipherDress and not tm.cipherStill and type(t)=="table" and t.partsType==PlayerPartsType.AVATAR_EDIT_MAN then t={playerType=PlayerType.AVATAR,partsType=PlayerPartsType.NORMAL,camoType=PlayerCamoType.OLIVEDRAB,faceEquipId=0} end
    return was(t)
  end
  lib.RegisterTemporaryPlayerType=lib.cipherTemp
end
-- The floor of the stage is 13 cm above the place where the editor puts its own character, which doesn't mind. The avatar would fall
if lib and type(lib.SetInitialPosition)=="function" and lib.SetInitialPosition~=lib.cipherPlace then
  local was=lib.SetInitialPosition
  lib.cipherPlace=function(p,r) if tm.cipherDress and type(p)=="table" and p[1]==0 and p[2]==1000 and p[3]==0 then p={0,1000.2,0} end return was(p,r) end
  lib.SetInitialPosition=lib.cipherPlace
end
local edit=tm.cipherEdit and 1 or 0
pcall(function() if TppPackList.IsMissionPackLabel("avatarEdit") then if not tm.cipherOut then edit=1 end else tm.cipherOut=nil end end)
if mission==10010 or mission==10280 then edit=3 end -- the prologue, and the same hospital at the end of the story. He makes his face there, so all of it is his own
local demo=false pcall(function() demo=DemoDaemon.IsDemoPlaying() end)
local how=on and "online" or (not mvars or mvars.mis_missionStateIsNotInGame==nil or demo) and "wait" or acc and "acc" or mvars.mis_missionStateIsNotInGame and "wait" or "ok" -- the game sets it to false when the player gets control, and it is nil while a mission loads
if how=="ok" or how=="acc" then
  if W.time then vars.clock=W.time end
  if how=="ok" then
    if W.speed then cmd.Weather.SetClockTimeScale(W.speed) elseif W.normal then tc.Start() end
    if W.show and W.player then for i,s in ipairs(W.show) do Player.SetVisibilityToEquip{slotType=s[1],isVisible=s[2]} end end
  end
  if W.free then tw.CancelForceRequestWeather() end
  if W.weather then
    local fog if W.weather==4 then fog={fogDensity=W.fog,fogType=W.kind==1 and wm.FOG_TYPE_PARASITE or W.kind==2 and wm.FOG_TYPE_EERIE or wm.FOG_TYPE_NORMAL} end
    tw.ForceRequestWeather(W.weather,W.soon,fog)
  end
end
-- Who is played: the avatar, Ocelot and Quiet are types of character of their own, that the game loads by itself once it is asked for them.
local new,has=0,vars.avatarSaveIsValid
local seq if acc then pcall(function() seq=TppSequence.GetCurrentSequenceName() end) end
if how=="acc" and W.who and W.who>0 and pp and pp.cipherPut and seq=="Seq_Game_MainGameToMissionPreparationTop" then -- preparing a mission is about who was selected. Only on the way there: for a FOB, Ocelot can be selected in it
  local was=vars.playerType pp.cipherBack() if vars.playerType~=was then new=3 end
end
if W.avatar and pp and pp.cipherPut and (how=="ok" and W.state==1 or how=="acc" and W.calm and type(seq)=="string" and not string.find(seq,"MissionPrep") and not string.find(seq,"Customize") and not string.find(seq,"AvatarEdit") or how=="wait" and W.state==0 and W.avatar>0) and not demo then
  local ok,free=pcall(pp.cipherFree,how=="acc") local was=vars.playerType
  if ok and free then
    if W.avatar>0 then pp.cipherPut(W.avatar) if vars.playerType~=was then new=1 end
    else pp.cipherBack() new=2 end
  end
end
if pp and pp.cipherSee and how=="ok" and not demo then pcall(function() if pp.cipherFree() then pp.cipherSee() end end) end
if pl and pl.cipherHas==mission then loaded=1 end
-- Without the HUD, as the game does it for its cutscenes. Only what is not off already, so that nothing comes back that a mission turned off.
local ui,td,hid=get"TppUiStatusManager",get"TppDefine",tm.cipherHud
if ui and W.hud and (how=="ok" or how=="acc") and td and type(td.UI_STATUS_TYPE_ALL)=="table" then
  if not hid then hid={} tm.cipherHud=hid end
  local function off(n,s) local ok,x=pcall(ui.CheckStatus,n,s) if ok and not x then pcall(ui.SetStatus,n,s) hid[n]=s end end
  for n,s in pairs(td.UI_STATUS_TYPE_ALL) do if n~="PauseMenu" and n~="CallMenu" then off(n,s) end end
  off("QuestAreaAnnounce","INVALID") off("SideFobInfo","INVALID")
elseif ui and hid and not W.hud then
  for n,s in pairs(hid) do pcall(ui.UnsetStatus,n,s) end tm.cipherHud=nil
end
if W.alone and tm.cipherDress and edit==1 then pcall(function() Player.SetPadMask{settingName="avatarEdit",except=true} end) end -- as the game does it for its own editor, before this avatar is there. Nothing takes it back but the end of the mission
if W.up and tm.cipherDress and edit==1 then pcall(function() Player.RequestToSetTargetStance(PlayerStance.STAND) end) end
if W.stand and tm.cipherDress and edit==1 then pcall(function() if W.stand=="stop" then Player.RequestToStopDirectMotion() elseif W.stand=="play" then
  local t={"cipherStand",{W.base,true,"","","",true}} for i,p in ipairs(W.idles or {}) do t[#t+1]={p,false,"","","",true} end
  if W.rise then t[#t+1]={W.rise,false,"","","",true} end
  Player.RequestToPlayDirectMotion(t) end end) end
if W.box~=nil then pcall(function() local u=get"TppUiCommand" -- the name of a preset. The popup takes over another text as long as it shows
  if W.box then if not tm.cipherBox then u.SetPopupType("POPUP_TYPE_NO_BUTTON") u.SetPopupText(W.box) u.ShowPopup("cipher_name") tm.cipherBox=true end u.SetPopupText(W.box)
  elseif tm.cipherBox then tm.cipherBox=nil u.ErasePopup() end end) end
local answer="" if W.ask then pcall(function() local u,p=get"TppUiCommand",get"Popup" -- yes or no
  if not tm.cipherAsk then u.SetPopupSelectNegative() u.SetPopupText(W.ask) u.ShowPopup("cipher_ask",p.TYPE_TWO_BUTTON) tm.cipherAsk=0
  elseif u.IsShowPopup() then if tm.cipherAsk<20 then u.SetPopupText(W.ask) end tm.cipherAsk=tm.cipherAsk+1
  elseif tm.cipherAsk>0 then answer=u.GetPopupSelect()==p.SELECT_OK and ",ask_yes" or ",ask_no" tm.cipherAsk=nil
  else tm.cipherAsk=tm.cipherAsk-1 if tm.cipherAsk<-60 then answer=",ask_no" tm.cipherAsk=nil end end end) elseif tm.cipherAsk then tm.cipherAsk=nil pcall(function() get"TppUiCommand".ErasePopup() end) end
if W.bare and tm.cipherDress and edit==1 then pcall(function() Player.SetVisibilityToEquip{slotType=PlayerSlotType.SECONDARY,isVisible=false} end) end -- the handgun, which would be in the hand
local can,PI,PS=0,get"PlayerInfo",get"PlayerStatus"
if W.look and edit==1 and tm.cipherDress then can=1 end
if W.look and how=="ok" and W.state==1 and PI and PS then
  local function any(l) local t={} for _,n in ipairs(l) do local ok,x=pcall(function() return PS[n] end) if ok and x then t[#t+1]=x end end if #t==0 then return false end local ok,x=pcall(PI.OrCheckStatus,t) return ok and x end
  if any{"STAND","SQUAT"} and not any{"CRAWL","PARALLEL_MOVE","ON_HORSE","ON_VEHICLE","ON_HELICOPTER","BINOCLE","SUBJECT","CBOX","CBOX_EVADE","TRASH_BOX","CARRY","CURTAIN","CQC_CONTINUOUS","FALL","DEAD","NEAR_DEATH","CURE","UNCONSCIOUS"} then can=1 end
end
if W.play and can==1 then local t={"cipherGesture"} for i,p in ipairs(W.play) do local h=W.hold==true and i==2 t[i+1]={p,h,"","","",h} end Player.RequestToPlayDirectMotion(t) can=2 end
if W.radio and (how=="ok" or edit==1) then local s=get"TppSoundDaemon" if s then pcall(s.PostEvent,W.radio) end end
if W.stop and how=="ok" and W.state==1 then Player.RequestToStopDirectMotion() end
-- The selected weapon can still be on the back. These say that it is in use: aiming, shooting, reloading, or the button to aim.
if tm.cipherHold then edit=2 end
local use=0
if W.hands then
  local function is(n) local ok,x=pcall(function() return PlayerInfo.OrCheckStatus{n} end) return ok and x end
  for i,n in ipairs{8,11,12,13,14} do if is(n) then use=use+2^(i-1) end end
  local ok,x=pcall(function() return bit.band(PlayerVars.scannedButtonsDirect,PlayerPad.HOLD)~=0 end) if ok and x then use=use+32 end
  if is(10) then use=use+64 end -- only for the log
end
if W.scope and PI and PS then local ok,x=pcall(function() return PI.OrCheckStatus{PS.BINOCLE} end) if ok and x then use=use+128 end end
local where="-" if edit==1 or edit==2 then pcall(function() where=TppSequence.GetCurrentSequenceName() or "-" end) where=string.gsub(tostring(where),"[^%w_]","") if where=="" then where="-" end local ok,x=pcall(function() return avatar_presets.presets.base[1] end) where=where..(ok and x and "" or ",no_presets")..(tm.cipherAgain and ",again" or tm.cipherSwap and ",swap" or "")..answer end
if tm.cipherDress and string.find(where,"^Seq_Demo_WaitReadyAvatarEdit") then -- should the game wait for the face editor, which is not there
  tm.cipherWait=(tm.cipherWait or 0)+1
  if tm.cipherWait==60 then where=where..",late" pcall(function() if not mvars.avatarEditStart then mvars.avatarEditStart=true TppUiCommand.StartAvatarEdit() Player.SetAroundCameraManualMode(true) vars.playerDisableActionFlag=PlayerDisableAction.LOOK_CAMERA_DIR TppUI.FadeIn(TppUI.FADE_SPEED.FADE_HIGHSPEED,"FadeInAvatarEditStart",{exceptGameStatus=Tpp.GetAllDisableGameStatusTable()}) TppSequence.SetNextSequence("Seq_Game_AvatarEdit") end end) end
else tm.cipherWait=nil end
if tm.cipherDress and edit==1 and not tm.cipherStill and string.find(where,"^Seq_Game_AvatarEdit$") then -- and should it fall all the same, it is put back
  local y=tonumber(vars.playerPosY) tm.cipherAir=(tm.cipherAir or 0)-1
  if y and y~=0 and y<999.9 and tm.cipherAir<=0 and lib then tm.cipherAir=8 pcall(lib.Warp,{pos={0,1000.2,0},rotY=0}) where=where..",fell" end
end
if tm.cipherDress and edit==1 then local ok,x=pcall(function() return string.format(" %.3f %.3f %.3f %.2f %d %d",vars.playerPosX,vars.playerPosY,vars.playerPosZ,vars.playerRotY,vars.playerType,vars.playerPartsType) end) if ok and x then where=where..x end end
return string.format("%s %d %d %d %d %d %d %d %d %d %d %s %d %s",how,tonumber(vars.clock) or -1,tonumber(vars.weather) or -1,tonumber(vars.currentInventorySlot) or -1,mission,use,tonumber(vars.playerType) or -1,tonumber(has) or 1,new,can,loaded,pp and pp.cipherText and pp.cipherText() or "-",edit,where)
)LUA";
typedef const char *(*Reader)(void *, void *, size_t *);
static int (*s_load)(void *, Reader, void *, const char *); static const char *(*s_text)(void *, int, size_t *); static void (*s_top)(void *, int); static int (*s_room)(void *, int);
struct Text { const char *p; size_t n; };
// The game's own function for hiding a weapon doesn't check whether there is a character yet, and crashes while a mission loads.
static uint8_t **s_people; // -> what the game keeps about the characters, at +8
static bool character_there()
{
    uint8_t *all = nullptr, *equip = nullptr, *type = nullptr; auto get = [](const void *p, uint8_t **to) { return !IsBadReadPtr(p, 8) && (*to = *(uint8_t **)p); };
    return s_people && player_updated() && get(s_people + 1, &all) && get(all + 0xc8, &equip) && get(equip, &type);
}
static const char *read_text(void *, void *u, size_t *n) { Text *t = (Text *)u; *n = t->n; t->n = 0; return *n ? t->p : nullptr; }
static bool run(void *L, int (*call)(void *, int, int, int), const std::string &src, std::string *out) // leaves L as it was
{
    if (!s_room(L, 40)) { *out = "no room"; return false; }
    int top = (int)((*(uint8_t **)((uint8_t *)L + 0x10) - *(uint8_t **)((uint8_t *)L + 0x18)) / 16); Text t = { src.data(), src.size() };
    int r = s_load(L, read_text, &t, "=Cipher"); if (!r) r = call(L, 0, 1, 0);
    size_t n = 0; const char *s = s_text(L, -1, &n); out->assign(s ? s : "nothing", s ? n : 7); s_top(L, top); return !r;
}
static std::string sel_text() { return g_set.selected.empty() ? "" : ",sel=\"" + g_set.selected + "\""; }
// Before it is known which thread runs the game's scripts, which takes 10 seconds. A mission can be loaded sooner than
// that, and the gestures and who to play as have to be known by then. This only touches the scripts that are about to run here anyway.
void world_early(void *L, int (*call)(void *, int, int, int))
{
    static volatile LONG busy; static DWORD last; static bool done; const bool pack = gesture_state() == GESTURES_MGO; if (done || !g_world_ok || (!pack && g_set.avatar <= 0) || InterlockedExchange(&busy, 1)) return;
    DWORD now = GetTickCount(); if (now - last >= 50) {
        last = now; std::string say; bool ok = run(L, call, "local W={" + (pack ? "pack=\"" + std::string(gesture_pack_path()) + "\"," : "") + (g_set.avatar > 0 ? "who=" + std::to_string(g_set.avatar) + (g_set.acc_direct ? ",direct=true" : "") + sel_text() : "") + "} " + PACKS + " return (not W.pack or pl and pl.cipherMake) and (not W.who or pp and pp.cipherPut) and 'yes' or 'no'", &say);
        if (ok && say == "yes" && gesture_state() != GESTURES_READING) { done = true; put("world: ready before the first mission%s%s", pack ? ", with the gestures" : "", g_set.avatar > 0 ? ", with who to play as" : ""); }
    }
    InterlockedExchange(&busy, 0);
}
static int (*s_call)(void *, int, int, int); static bool run_more(void *L, const std::string &src, std::string *out) { return run(L, s_call, src, out); }
void world_script(void *L, int (*call)(void *, int, int, int)) // before one of the game's scripts, on their thread
{
    static DWORD last, held[2], shown[2]; static void *game; static int seen[2] = { -1, -1 }, bad, mission, tries; static bool was_ready, soon; static DWORD avatar_at; static int avatar_n; static DWORD speed_at, ready_at;
    if (!g_world_ok) return;
    DWORD now = GetTickCount(); bool hide[2] = { g_set.hide_hip, g_set.hide_back }; void *G = *(void **)((uint8_t *)L + 0x20); if ((!soon && now - last < (g_set.avatar > 0 && s_state.how == WORLD_WAIT ? 10 : hide[0] || hide[1] || g_dress ? 30 : 100)) || (game && G != game)) return;
    static int s_packs; const int from = gesture_state(), want_pack = from == GESTURES_MGO; // in every mission, so they are there when the wheel is turned on. // Infinite Heaven's are loaded by itself
    if (game && G == game) { s_call = call; bool play; { std::lock_guard<std::mutex> lk(s_mtx); play = s_state.how == WORLD_OK && now - s_state.at < 3000; } gadget_script(run_more, L, play); }
    static bool hud_was; const bool hud = g_cam_on && g_set.cam_clean; std::string w; char b[160]; WorldState st; bool asked_play = false; bool asked_time = false, asked_weather = false, asked_speed = false;
    {
        std::lock_guard<std::mutex> lk(s_mtx); st = s_state; bool looked = now - s_looked < 1000;
        if (!looked && hud == hud_was && s_want.time < 0 && s_want.weather < 0 && !s_want.new_weather && s_want.speed < 0 && !s_want.new_speed && !g_set.avatar && s_play < 0 && !s_stop && s_radio.empty() && now - s_wheel >= 1000 && s_packs == want_pack && !hide[0] && !hide[1] && seen[0] != 0 && seen[1] != 0 && !gear_used() && !gadget_ok() && !(gear_can_edit() && mgo_there())) return; // nothing to do
        last = now; soon = false; if (now - st.at > 1000) st.how = WORLD_WAIT; bool ready = st.how == WORLD_OK || st.how == WORLD_ACC, back = ready && !was_ready; if (st.mission != mission) { back = ready; mission = st.mission; avatar_n = 0; } was_ready = ready; if (back || !ready) ready_at = now; // back: just loaded, so everything has to be said again
        if (ready) {
            if (s_want.time >= 0) { snprintf(b, sizeof b, "time=%d,", s_want.time); w += b; s_want.time = -1; asked_time = true; }
            if (st.how == WORLD_OK) {
                if (s_want.speed >= 0 && (s_want.new_speed || back || now - speed_at > 2000)) { snprintf(b, sizeof b, "speed=%g,", s_want.speed * 20); w += b; speed_at = now; asked_speed = s_want.new_speed; s_want.new_speed = false; } // the game sets its own after some events
                else if (s_want.speed < 0 && s_want.new_speed) { w += "normal=true,"; asked_speed = true; s_want.new_speed = false; }
            }
            if (s_want.weather >= 0 && (s_want.new_weather || back)) { snprintf(b, sizeof b, "weather=%d,fog=%g,kind=%d,soon=%d,", s_want.weather, s_want.fog, s_want.fog_kind, s_want.weather == 4 && st.weather == 4 ? 1 : 3); w += b; asked_weather = true; s_want.new_weather = false; }
            else if (s_want.weather < 0 && s_want.new_weather) { w += "free=true,"; asked_weather = true; s_want.new_weather = false; }
        }
        bool person = st.how == WORLD_OK && character_there(), fresh = now - ready_at < 3000; if (person) w += "player=true,"; // fresh: just loaded, a weapon may still come in
        if (person) { // a weapon that is hidden shows while it is used, and a moment longer, until it is put away
            std::string l; for (int i = 0; i < 2; i++) {
                if (st.slot == i && (st.use & (pose_on() ? 31 : 63))) held[i] = now; // not for the button alone while a gesture is held
                int show = !hide[i] || (held[i] && now - held[i] < (g_set.hide_quick ? 1 : 330)); // that long it takes to get it on the back // seen: what it was told last, -1 for nothing yet
                if (show == 1 && seen[i] == -1 && !hide[i]) seen[i] = 1;
                if (show != seen[i] || (hide[i] && now - shown[i] > (fresh ? 100 : 1000))) { snprintf(b, sizeof b, "{%d,%s},", i, show ? "true" : "false"); l += b; seen[i] = show; shown[i] = now; } // again now and then: another weapon may be there
            }
            if (!l.empty()) w += "show={" + l + "},";
        }
    }
    static DWORD held_at; static bool other; if (g_dress) w += g_dress_still ? "dress=true,still=true," : "dress=true,"; if (gear_edit_other() == 1) w += "again=true,"; // the other body, from the page that the editor starts with (gear.cpp)
    if (held_at) {
        bool failed = false; const bool ready = g_dress ? gear_dress_ready() : g_edit_her ? gear_edit_ready(&failed) : gear_plain(), late = now - held_at > (g_edit_her ? 20000 : 8000);
        if (g_edit_her && (failed || (late && !ready))) { put("! gear: her files for the editor are not ready, so it opens for his own face"); gear_edit_her(false); g_edit = true; held_at = now; }
        else if ((ready && now - held_at > 100 && (other || player_settled())) || late) { w += "edit=true,"; put("gear: the avatar editor opens for %s, after %lu ms%s", g_dress ? "clothes" : g_edit_her ? "her" : "him", now - held_at, ready ? "" : ", but the avatar was not ready"); held_at = 0; other = false; }
    }
    if (hud) w += "hud=true,";
    if (hide[0] || hide[1] || g_set.woman) w += "hands=true,"; if (g_set.radio && g_set.ping) w += "scope=true,";
    if (want_pack || s_packs) { w += "pack=\"" + std::string(want_pack ? gesture_pack_path() : "") + "\","; }
    {
        std::lock_guard<std::mutex> lk(s_mtx); if (s_play >= 0 && now - s_play_at > 500) s_play = -1;
        if (s_play >= 0 || s_stop || now - s_wheel < 1000) { snprintf(b, sizeof b, "look=true,state=%d,", player_state()); w += b; }
        if (s_play >= 0) { w += "play={"; for (int i = 0; i < 3; i++) w += "\"" + gesture_clip(s_play, i) + "\","; const bool hold = g_pose_ok && !g_dress; w += hold ? "},hold=true," : "},"; asked_play = true; if (hold) pose_ask(s_play); }
        if (s_stop) { w += "stop=true,"; s_stop = false; }
        if (!s_radio.empty()) { w += "radio=\"" + s_radio + "\","; put("radio: %s", s_radio.c_str()); lips_line(s_radio); s_radio.clear(); }
    }
    static int avatar_was; if (g_set.avatar != avatar_was) { avatar_was = g_set.avatar; avatar_n = 0; }
    static bool who; look_unlock(g_set.avatar != 0); if (g_set.avatar || who) { who = true; w += "who=" + std::to_string(g_set.avatar) + (g_set.acc_direct ? ",direct=true" : "") + sel_text() + ","; }
    if (int a = g_set.avatar) if (a < 0 || !avatar_n || (avatar_n < 5 && now - avatar_at > 5000)) { snprintf(b, sizeof b, "avatar=%d,state=%d,%s", a, player_state(), player_settled() ? "calm=true," : ""); w += b; } // not over and over, should the game keep changing it back
    static const char *stand; static DWORD bare; if (stand && g_dress) { w += "stand=\"" + std::string(stand) + "\","; if (player_move() == 0x44) w += "up=true,"; const char *base = gesture_base(); w += "base=\"" + std::string(base ? base : "/Assets/tpp/motion/SI_game/fani/bodies/snap/snapnon/snapnon_s_edit_idl.gani") + "\",idles={"; const auto &v = gesture_idles(); for (size_t i = 0; i < v.size() && i < 5; i++) w += "\"" + v[i].path + "\","; w += "},"; if (gear_rise_clip()) w += "rise=\"" + std::string(gear_rise_clip()) + "\","; }
    { static std::string box; static DWORD box_at; const std::string t = name_popup(); if (!t.empty() && (t != box || now - box_at > 200)) { w += "box=\""; for (uint8_t c : t) { char d[8]; snprintf(d, sizeof d, "\\%03u", c); w += d; } w += "\","; box_at = now; } else if (t.empty() && !box.empty()) w += "box=false,"; box = t;
      if (const std::string a = ask_popup(); !a.empty()) { w += "ask=\""; for (uint8_t c : a) { char d[8]; snprintf(d, sizeof d, "\\%03u", c); w += d; } w += "\","; } }
    if (g_dress && now - bare > 500 && player_state() == 1 && character_there()) { bare = now; w += "bare=true,alone=true,"; }
    std::string say; bool ok = run(L, call, "local W={" + w + "}" + PACKS + SCRIPT, &say);
    if (asked_play && (!ok || say == "?")) pose_ask(-1);
    if (!ok) { if (bad++ < 5) put("! world: %s", say.c_str()); if (bad == 50) { put("! world: turned off"); g_world_ok = false; } return; }
    char how[16] = ""; int clock = -1, weather = -1, slot = -1, code = 0, use = 0, type = -1, has = 1, now_is = 0, can = 0, loaded = 0, edit = 0; char sel[160] = "-", where[80] = "-"; float place[4] = {}; int who_is[2] = {}; if (say == "?") { if (game && ++tries > 50) { game = nullptr; tries = 0; } return; } // not the game's main scripts
    if (hud != hud_was) { hud_was = hud; put("world: the HUD is %s", hud ? "off" : "back"); }
    bad = tries = 0; if (!game) { game = G; put("world: found the game's scripts"); }
    int n = sscanf(say.c_str(), "%15s %d %d %d %d %d %d %d %d %d %d %159s %d %79s %f %f %f %f %d %d", how, &clock, &weather, &slot, &code, &use, &type, &has, &now_is, &can, &loaded, sel, &edit, where, place, place + 1, place + 2, place + 3, who_is, who_is + 1); if (n >= 18 && strstr(where, "Seq_Game_AvatarEdit")) { cam_person(place[0], place[1], place[2], place[3]); static int was = -1; if (n >= 20 && was != who_is[0] * 256 + who_is[1]) { was = who_is[0] * 256 + who_is[1]; put("editor: for clothes, with character %d in %d", who_is[0], who_is[1]); } } if (n >= 13) { static char at[80] = "-"; if (strcmp(at, where)) { strcpy(at, where); put("editor: the game is at %s", at); } stand = gear_stand(g_dress && !g_dress_still && edit == 1 && !strncmp(where, "Seq_Game_AvatarEdit", 19) && where[19] != 'E'); if (stand) last = now - 65; /* without waiting for the next look around */ if (strstr(where, ",again")) gear_edit_go(); if (strstr(where, ",fell")) gear_fell(); if (const char *a = strstr(where, ",ask_")) ask_answer(a[5] == 'y');
        if (edit == 2 && !held_at && !other && strstr(where, ",swap")) { other = true; gear_edit_swap(); }
        if (edit == 2 && !held_at && (!other || gear_edit_swapped())) { if (other && g_dress) { gear_edit_her(false); g_edit = false; gear_edit_his(false); put("editor: it opens again, for clothes"); } else if (other) { const bool her = g_set.woman && gear_can_edit() && gear_can_woman(); gear_edit_her(her); g_edit = !her; gear_edit_his(!her); put("editor: it opens again, for %s", her ? "her" : "him"); } held_at = now; }
        if (!edit) other = false;
        if ((edit != 0) != (g_edit || g_edit_her || g_dress)) { g_dress = false; if (edit && edit != 3 && gear_dress_can()) { g_dress = g_edit_here = true; g_edit = false; gear_edit_her(false); gear_edit_his(false); gear_edit_shut(true); swatch_tiles(); put("gear: the avatar editor is asked for, it starts with the avatar as it is"); } else {
            const bool her = edit && edit != 3 && g_set.customize && g_set.woman && gear_can_edit() && gear_can_woman(); gear_edit_her(her); g_edit = edit && !her; gear_edit_his(edit && edit != 3 && !her && g_set.customize);
            g_edit_here = edit && edit != 3; gear_edit_shut(edit != 0); put("gear: %s", edit == 3 ? "the hospital, the avatar has his own face and clothes there" : her ? "the avatar editor is asked for, for her" : edit ? "the avatar editor is asked for, his own face and clothes come back" : "the avatar is as chosen again"); } } } s_packs = want_pack;
    if (now_is == 1) { avatar_at = now; avatar_n++; put("world: the player is %s now (mission %d, %s, %d)", type == 0 ? "Snake" : type == 3 ? "the avatar" : type == 5 ? "Ocelot" : type == 6 ? "Quiet" : "somebody else", code, how, avatar_n); }
    if (now_is == 3) { avatar_n = 0; put("world: the player is the selected one while a mission is prepared (type %d)", type); }
    if (now_is == 2 && g_set.avatar < 0) { put("world: the player is the selected one again (type %d)", type); g_set.avatar = 0; settings_save(); }
    if (sel[0] != '-' && g_set.selected != sel) { const std::string old = g_set.selected; g_set.selected = sel; settings_save(); if (old.substr(0, old.rfind(';')) != g_set.selected.substr(0, g_set.selected.rfind(';'))) put("world: who was selected: %s", sel); } // also for after the game is closed
    g_armed = (use & 63) != 0;
    { static int was = -1, lines; int k = slot * 256 + (use & 127); if ((hide[0] || hide[1]) && k != was) { soon = n >= 11; was = k; if (lines++ < 400) put("world: weapon slot %d, in use %02x", slot, use); } }
    static DWORD noted; if ((asked_time || asked_speed || asked_weather) && now - noted > 1000) noted = now, put("world: asked for %s now %s", w.c_str(), say.c_str());
    std::lock_guard<std::mutex> lk(s_mtx); s_state.how = !strcmp(how, "ok") ? WORLD_OK : !strcmp(how, "acc") ? WORLD_ACC : !strcmp(how, "online") ? WORLD_ONLINE : WORLD_WAIT; s_state.at = now;
    if (s_state.how != WORLD_OK) { s_want.new_speed |= asked_speed; if (s_state.how != WORLD_ACC) s_want.new_weather |= asked_weather; } // it was not the moment for it
    if (asked_play && can == 2) { put("world: gesture %s", gesture_id(s_play)); s_play = -1; } else if (asked_play) pose_ask(-1);
    if (n >= 11) { s_state.can = can != 0; s_state.gestures = from == GESTURES_IH || loaded; s_state.type = type; s_state.has_avatar = has; s_state.clock = clock; s_state.weather = weather; s_state.slot = slot; s_state.mission = code; s_state.use = use; }
}
WorldState world_state()
{
    std::lock_guard<std::mutex> lk(s_mtx); s_looked = GetTickCount(); WorldState s = s_state; if (GetTickCount() - s.at > 3000) s.how = WORLD_WAIT; if (s_want.time >= 0) s.clock = s_want.time;
    s.want_weather = s_want.weather; s.fog = s_want.fog; s.fog_kind = s_want.fog_kind; s.speed = s_want.speed; return s;
}
void world_wheel() { if (!s_wheel || GetTickCount() - s_wheel > 200) s_wheel = GetTickCount(); }
void world_gesture(int i) { std::lock_guard<std::mutex> lk(s_mtx); s_play = gesture_there(i) ? i : -1; s_play_at = GetTickCount(); }
void world_radio(const std::string &event) { std::lock_guard<std::mutex> lk(s_mtx); s_radio = event; }
void world_gesture_stop() { std::lock_guard<std::mutex> lk(s_mtx); s_stop = true; }
void world_time(int seconds) { std::lock_guard<std::mutex> lk(s_mtx); s_want.time = std::max(0, std::min(86399, seconds)); }
void world_speed(float times) { std::lock_guard<std::mutex> lk(s_mtx); s_want.speed = times; s_want.new_speed = true; }
void world_weather(int which, float fog, int kind) { std::lock_guard<std::mutex> lk(s_mtx); s_want.weather = which; s_want.fog = fog; s_want.fog_kind = kind; s_want.new_weather = true; }
// IHHook hooks some of these before Cipher looks for them. Their first 5 bytes are then a jump, and calling them still works.
static int look_for(uint8_t *base, const uint8_t *sig, size_t n, const uint8_t *tail, size_t tn, uint8_t **out)
{
    int k = scan_two(base, sig, n, tail, tn, out); if (k) return k;
    k = scan_two(base, sig + 5, n - 5, tail, tn, out); if (k != 1) return k ? k : 0;
    *out -= 5; return **out == 0xe9 ? 1 : 0;
}
void world_start(uint8_t *base)
{
    fov_start(base); far_start(base);
    static const uint8_t LOAD[] = { 0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x50,0x4d,0x85,0xc9,0x48,0x8d,0x1d }, TOP[] = { 0x85,0xd2,0x78,0x42,0x4c,0x63,0xc2,0x48,0x8b,0x51,0x18,0x49,0xc1,0xe0,0x04,0x49,0x03,0xd0,0x48,0x39,0x51,0x10 },
        TEXT[] = { 0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x49,0x8b,0xd8,0x8b,0xf2,0x48,0x8b,0xf9,0xe8 }, TEXT2[] = { 0x4c,0x8b,0xd0,0x83,0x78,0x08,0x04,0x74,0x53 },
        ROOM[] = { 0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x81,0xfa,0x40,0x1f,0,0 };
    uint8_t *l = nullptr, *t = nullptr, *x = nullptr, *r = nullptr; int a = look_for(base, LOAD, sizeof LOAD, nullptr, 0, &l), b = look_for(base, TOP, sizeof TOP, nullptr, 0, &t), c = look_for(base, TEXT, sizeof TEXT, TEXT2, sizeof TEXT2, &x), d = look_for(base, ROOM, sizeof ROOM, nullptr, 0, &r);
    if (!g_live_ok || a != 1 || b != 1 || c != 1 || d != 1) { put("! time, weather and weapons can't be changed in this version (%d %d %d %d %d)", g_live_ok, a, b, c, d); return; }
    { uint8_t *f = base + 0x9dff50, *g; int32_t d; static const uint8_t HEAD[] = { 0x40,0x57,0x48,0x83,0xec,0x40 }, ARGS[] = { 0x48,0x8b,0x78,0x08 }; // Player.SetVisibilityToEquip
      if (!IsBadReadPtr(f, 0x30) && !memcmp(f, HEAD, sizeof HEAD) && f[0x17] == 0xe8 && !memcmp(f + 0x1c, ARGS, sizeof ARGS)) { memcpy(&d, f + 0x18, 4); g = f + 0x1c + d; if (!IsBadReadPtr(g, 8) && !memcmp(g, "\x48\x8d\x05", 3) && g[7] == 0xc3) { memcpy(&d, g + 3, 4); s_people = (uint8_t **)(g + 7 + d); } }
      g_hide_ok = s_people != nullptr; if (!s_people) put("! weapons can't be hidden in this version"); }
    s_load = (decltype(s_load))(void *)l; s_top = (decltype(s_top))(void *)t; s_text = (decltype(s_text))(void *)x; s_room = (decltype(s_room))(void *)r; g_world_ok = true; put("time, weather and weapons ready");
}

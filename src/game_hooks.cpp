#include "game_hooks.h"
#include "openxr_manager.h"
#include "vr_config.h"
#include "log.h"
#include "MinHook.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <type_traits>
#include <vector>

namespace {

// Verified RVAs for TrackmaniaTurbo.exe (32-bit x86, ImageBase = 0x00400000, Version = 70987)
constexpr uintptr_t RVA_NativeVrDetect             = 0x397560;
constexpr uintptr_t RVA_OculusDetect               = 0x3A64B0;
constexpr uintptr_t RVA_OculusAvail                = 0x3A65F0;
constexpr uintptr_t RVA_HeavyUpdate                = 0x4A4440;
constexpr uintptr_t RVA_BeginCamRender             = 0x3CC780;
constexpr uintptr_t RVA_EndCamRender               = 0x3CD090;
constexpr uintptr_t RVA_RenderOverlaysInner        = 0x3C3810;
constexpr uintptr_t RVA_CamGetLoc                  = 0x090EA0;
constexpr uintptr_t RVA_CamSetLoc                  = 0x08F260;
constexpr uintptr_t RVA_CamGetFrustum              = 0x08FF60;
constexpr uintptr_t RVA_CamSetFrustum              = 0x090A10;
constexpr uintptr_t RVA_GetSwapChainTargetSize     = 0x3A88D0;
constexpr uintptr_t RVA_VehicleInternal_Update     = 0x98AE60;
constexpr uintptr_t RVA_TrackManiaRace_Update      = 0xA9F610;
constexpr uintptr_t RVA_TrackManiaRace2_Update     = 0x98CBE0;
constexpr uintptr_t RVA_TrackManiaRace3_Update     = 0x98F890;
constexpr uintptr_t RVA_SetupPickRay               = 0x3922B0;
constexpr uintptr_t RVA_GetCameraResult            = 0x4C7B60;
constexpr uintptr_t RVA_EditorOrbital_Update       = 0x50B9C0;
constexpr uintptr_t RVA_EditorOrbital_ComputeLoc   = 0x50BE10;
constexpr uintptr_t RVA_Orbital3d_Update           = 0x4CBB00;
constexpr uintptr_t RVA_MwIdToCStr                 = 0x103780;
constexpr uintptr_t RVA_FindSceneEntity            = 0x636F90;
constexpr uintptr_t RVA_SceneFindMgrForEntity      = 0x259370;
constexpr uintptr_t RVA_TlsIndex                   = 0x1827B94;
constexpr uintptr_t RVA_ArenaNow                   = 0x17F1D34;
constexpr uintptr_t RVA_RenderPssmCascades         = 0x40A480;
constexpr uintptr_t RVA_ComputePssmSplits          = 0x0AB8A0;
constexpr uintptr_t RVA_RenderFrame                = 0x3BF6B0;
constexpr uintptr_t RVA_EndStereoEye               = 0x3C5820;
constexpr uintptr_t RVA_CollectionNameTable        = 0x1756070; // 27 const char* ptrs (0x01B56070)
constexpr uintptr_t RVA_CollectionIdTable          = 0x1814888; // 27 uint32_t IDs (0x01C14888)
constexpr size_t    COLLECTION_TABLE_COUNT         = 27;

constexpr uint32_t INVALID_ENTITY_ID = 0xFFFFFFFFu;

constexpr uint32_t CLSID_CGameScene               = 0x03018000u;
constexpr uint32_t CLSID_CGameCtnEditorCommon     = 0x0310E000u;
constexpr uint32_t CLSID_CGamePlaygroundResources = 0x0318C000u;
constexpr uint32_t CLSID_CGameEditorItem          = 0x0319B000u;
constexpr uint32_t CLSID_CGameEditorVehicle       = 0x0322F000u;
constexpr uint32_t CLSID_CGameCtnMediaTracker     = 0x030B1000u;
constexpr uint32_t CLSID_CSceneVehicleVis         = 0x0A018000u;
constexpr uint32_t CLSID_CSceneMgrVehicleVis      = 0x0A037000u;
constexpr uint32_t CLSID_CSystemFidFile           = 0x0B00A000u;
constexpr uint32_t CLSID_CTrackManiaRaceNew       = 0x24016000u;
constexpr uint32_t CLSID_CTrackManiaPlayer        = 0x24031000u;

constexpr size_t OFF_TARGET_MGR               = 0x00;
constexpr size_t OFF_MGR_SCENE3D              = 0x10;
constexpr size_t OFF_ENTITY_CHECK_PTR         = 0x0C;
constexpr size_t OFF_VIS_MODEL                = 0x04;
constexpr size_t OFF_VIS_ASYNC_STATE          = 0x858;
constexpr size_t OFF_NOD_FID                  = 0x04;
constexpr size_t OFF_FID_SHORT_FILENAME       = 0x88;
constexpr size_t OFF_FID_SHORT_LEN            = 0x8C;

// Verified 32-bit TrackmaniaTurbo.exe struct offsets
constexpr size_t OFF_APP_ACTIVE_MENUS_COUNT   = 0xD4;
constexpr size_t OFF_APP_BASIC_DIALOGS        = 0x128;
constexpr size_t OFF_APP_ARENA_MGR            = 0x14C;
constexpr size_t OFF_APP_MENUS                = 0x1E8;
constexpr size_t OFF_APP_ROOT_MAP             = 0x1F0;
constexpr size_t OFF_APP_GAME_SCENE           = 0x198;
constexpr size_t OFF_APP_CURRENT_PLAYGROUND   = 0x22C;
constexpr size_t OFF_APP_EDITOR               = 0x570;
constexpr size_t OFF_APP_LOADED_TITLE         = 0x62C;
constexpr size_t OFF_GAMESCENE_RESOURCES      = 0x0C;
constexpr size_t OFF_PGRES_ROOT_MAP           = 0x0C;
constexpr size_t OFF_PGRES_LANDMARKS_PTR      = 0x18;
constexpr size_t OFF_PGRES_LANDMARKS_CNT      = 0x1C;
constexpr size_t SIZEOF_LANDMARK              = 0x5C;
constexpr size_t OFF_LM_ORDER                 = 0x08;
constexpr size_t OFF_LM_POS                   = 0x34;
constexpr size_t OFF_LM_FLAGS                 = 0x40;

constexpr size_t OFF_MENUS_ACTIVE_CTX         = 0x38;
constexpr size_t OFF_MENUS_CTX_INGAME_DISP    = 0xB24;
constexpr size_t OFF_MENUS_DIALOG_FRAME_0     = 0xB08;  // CControlFrame*[3]
constexpr size_t OFF_MENUS_INGAME_LAYER       = 0xF18;  // CUILayer*
constexpr size_t OFF_MENUS_DIALOG_LAYER_0     = 0xF1C;  // CUILayer*[3]
constexpr size_t OFF_MENUS_DIALOG_LAYER_FB    = 0xF20;  // CUILayer* fallback
constexpr size_t OFF_MENUS_CLASSIC_DIALOG     = 0xF28;  // CGameDialogs*
constexpr size_t OFF_UILAYER_VISIBLE          = 0xA4;
constexpr size_t OFF_CLASSIC_DLG_ACTIVE       = 0x18;
constexpr size_t OFF_CLASSIC_DLG_LAYER        = 0xB4;

constexpr size_t OFF_MAP_COLLECTION_ID         = 0x2C;   // CollectionId (CGameCtnChallenge::MwGetParam 0x03043005)
constexpr size_t OFF_MAP_VEHICLE_NAME          = 0x34;   // MwId (0x0304301E)
constexpr size_t OFF_MAP_VEHICLE_COLLECTION_ID = 0x38;   // CollectionId (0x03043020)
constexpr size_t OFF_MAP_TITLE_ID              = 0x4C;   // MwId (0x0304300C)
constexpr size_t OFF_COLL_COLLECTION_ID        = 0x3C;   // CGameCtnCollection CollectionId (0x008C66B7)
constexpr size_t OFF_CAM_IS_OVERLAY_3D        = 0x214;
constexpr size_t OFF_CAM_PICKER               = 0x26C;
constexpr size_t OFF_CAM_SHADOW_GROUP         = 0x294;
constexpr size_t OFF_CAM_FOV_RECT             = 0x2AC;
constexpr size_t OFF_CAM_FOV_RECT_ENABLE      = 0x2C8;

// In Trackmania Turbo, cubemap face and pick ray fields live directly on CHmsViewport
constexpr size_t OFF_VP_PICKER                = 0x384;
constexpr size_t OFF_VP_CUBEMAP_FACE          = 0x664;
constexpr size_t OFF_VP_OFFSCREEN_CAM         = 0x6E0;
constexpr size_t OFF_VP_PICK_NDC              = 0xEB0;
constexpr size_t OFF_VP_PICK_VALID            = 0xEC8;
constexpr size_t OFF_VP_PICK_ORIGIN           = 0xECC;
constexpr size_t OFF_VP_PICK_DIR              = 0xED8;
constexpr size_t OFF_VP_PICK_FRUSTUM          = 0xEE4;
constexpr size_t OFF_VP_RENDER_STATE          = 0xF68;

constexpr size_t OFF_PICKER_HAS_HIT           = 0x0C;
constexpr size_t OFF_PICKER_MODE              = 0x10;
constexpr size_t OFF_PICKER_MOUSE_NDC         = 0x14;
constexpr size_t OFF_PICKER_NDC               = 0x34;
constexpr size_t OFF_PICKER_DIR               = 0x3C;
constexpr size_t OFF_PICKER_ORIGIN            = 0x48;
constexpr size_t OFF_PICKER_HIT_WORLD         = 0x60;
constexpr size_t OFF_PICKER_HIT_MOBIL         = 0xD0;

constexpr size_t OFF_CAMCTRL_HIDE_DIST        = 0x48;
constexpr size_t OFF_CAMCTRL_HIDE_FLAG        = 0x68;
constexpr size_t OFF_CAMCTRL_TARGET_ENT       = 0x80;
constexpr size_t OFF_CAMCTRL_TARGET_INFO      = 0xA0;
constexpr size_t OFF_CAMRES_HIDE_DIST         = 0x3C;
constexpr size_t OFF_CAMRES_HIDE_ENT          = 0x58;
constexpr size_t OFF_CAMRES_HIDE_ENT_BYTE     = 0x5C;

constexpr size_t OFF_EDORB_VANGLE             = 0xA4;
constexpr size_t OFF_EDORB_HANGLE             = 0xA8;
constexpr size_t OFF_EDORB_DIST               = 0xAC;
constexpr size_t OFF_EDORB_TARGET_X           = 0xB0;
constexpr size_t OFF_ORB3D_RADIUS             = 0xB0;
constexpr size_t OFF_ORB3D_LATITUDE           = 0xB4;
constexpr size_t OFF_ORB3D_LONGITUDE          = 0xB8;
constexpr size_t OFF_ORB3D_RAD_MIN            = 0xC0;
constexpr size_t OFF_ORB3D_RAD_MAX            = 0xC4;
constexpr size_t OFF_ORB3D_LAT_MIN            = 0xC8;
constexpr size_t OFF_ORB3D_LAT_MAX            = 0xCC;
constexpr size_t OFF_ORB3D_PAN_X              = 0x118;

// Verified Race HUD & map/waypoint offsets (TrackmaniaTurbo.exe)
constexpr size_t OFF_MAP_IS_LAP               = 0x5C;
constexpr size_t OFF_MAP_NB_LAPS              = 0x60;
constexpr size_t OFF_MAP_BLOCKS_PTR           = 0x178;
constexpr size_t OFF_MAP_BLOCKS_CNT           = 0x17C;
constexpr size_t OFF_MAP_ANCHORED_PTR         = 0x19C;
constexpr size_t OFF_MAP_ANCHORED_CNT         = 0x1A0;
constexpr size_t OFF_MAP_CHALLENGE_PARAMS     = 0x1BC;
constexpr size_t OFF_MAP_COLLECTION           = 0x28C;
constexpr size_t OFF_MAP_NB_CP                = 0x3F0;
constexpr size_t OFF_COLL_SQ_SIZE             = 0x68;
constexpr size_t OFF_COLL_SQ_HEIGHT           = 0x6C;
constexpr size_t OFF_CPARAMS_BRONZE           = 0x0C;
constexpr size_t OFF_CPARAMS_SILVER           = 0x10;
constexpr size_t OFF_CPARAMS_GOLD             = 0x14;
constexpr size_t OFF_CPARAMS_AUTHOR           = 0x18;
constexpr size_t OFF_BLOCK_INFO               = 0x1C;
constexpr size_t OFF_BLOCK_WP_SPEC            = 0x24;
constexpr size_t OFF_BLOCKINFO_WAYPOINT_TYPE  = 0x104;
constexpr size_t OFF_BLOCKINFO_HAS_WP_SPEC    = 0x108;
constexpr size_t OFF_BLOCK_COORD_X            = 0xA4;
constexpr size_t OFF_ANCHORED_POS             = 0x34;
constexpr size_t OFF_ANCHORED_WP_SPEC         = 0x7C;
constexpr size_t OFF_ANCHORED_ITEMMODEL       = 0xF4;
constexpr size_t OFF_ITEMMODEL_WAYPOINT       = 0x104;
constexpr size_t OFF_WPSPEC_ORDER             = 0x14;

constexpr size_t OFF_PG_UICONFIGS_PTR         = 0xA8;
constexpr size_t OFF_PG_UICONFIGS_CNT         = 0xAC;
constexpr size_t OFF_PG_UICONFIG_DEF          = 0xB4;
constexpr size_t OFF_PG_PLAYERS_CNT           = 0xBC;
constexpr size_t OFF_PG_TERMINALS_PTR         = 0xE4;
constexpr size_t OFF_PG_TERMINALS_CNT         = 0xE8;
constexpr size_t OFF_PG_TRIGGERS_PER_LAP      = 0x280;
constexpr size_t OFF_UICFG_SEQUENCE           = 0x28;
constexpr size_t OFF_UICFG_SCORETABLE_VIS     = 0x90;
constexpr size_t OFF_TERM_CTRL_PLAYER         = 0x0C;
constexpr size_t OFF_TERM_GUI_PLAYER          = 0x10;
constexpr size_t OFF_PL_INNER_A               = 0x28;
constexpr size_t OFF_PL_RESPAWNS              = 0x1D8;
constexpr size_t OFF_PL_CUR_NB_LAPS           = 0x200;
constexpr size_t OFF_PL_RACE_STATE            = 0x2D4;
constexpr size_t OFF_PL_RACE_START            = 0x3A0;
constexpr size_t OFF_PL_LAP_START             = 0x3A4;
constexpr size_t OFF_PL_RANK                  = 0x3AC;
constexpr size_t OFF_PL_CP_RACE_OBJ           = 0x3BC; // pointer to CP container (+0x0C ptr, +0x10 cnt)
constexpr size_t OFF_PL_CP_LAP_OBJ            = 0x3C0; // pointer to CP container (+0x0C ptr, +0x10 cnt)
constexpr size_t OFF_CPCONT_PTR               = 0x0C;
constexpr size_t OFF_CPCONT_CNT               = 0x10;
constexpr size_t OFF_PL_INNER_SCORE           = 0x4B8;
constexpr size_t OFF_SCORE_BEST_TIME          = 0x34;
constexpr size_t OFF_SCORE_LAPS_NB_CP         = 0x44;
constexpr size_t OFF_SCORE_LAST_RACE_TIME     = 0x68;
constexpr size_t OFF_SCORE_BEST_RACE          = 0xD4;
constexpr size_t OFF_SCORE_PREV_RACE          = 0xDC;
constexpr size_t OFF_SCORE_VALID              = 0x160;
constexpr size_t OFF_RR_INNER                 = 0x0C;
constexpr size_t OFF_RR_TIME                  = 0x00;
constexpr size_t OFF_RR_CP_PTR                = 0x0C;
constexpr size_t OFF_RR_CP_CNT                = 0x10;

struct CMwClassInfoRaw {
    void* vtbl;
    uint32_t classId;
    CMwClassInfoRaw* parent;
    uint8_t pad0C[8];
    const char* className;
};

struct GmNat2 {
    uint32_t x;
    uint32_t y;
};
static_assert(sizeof(GmNat2) == 8, "GmNat2 size mismatch");

struct RawVehicleVisData {
    float speedMs;
    float inputSteer;
    float inputGas;
    bool  isBraking;
    float engineRpm;
    int32_t engineGear;
    bool  isTurbo;
    float turboRatio;
    bool  isSliding;
    int   wheelsContact;
    int   wheelsSkidding;
    float maxWheelSlip;
    bool  offRoadSurface;
    uint32_t primarySurfaceMat;
    WheelTelemetry wheels[4];
    char  carModelRaw[96];
};

using PFN_NativeVrDetect          = void(__cdecl*)(void** outHmd, void* config, void* outErrStr);
using PFN_OculusDetect            = void(__cdecl*)();
using PFN_OculusAvail             = int(__cdecl*)();
using PFN_OpenVrBool              = bool(__cdecl*)();

using PFN_HeavyUpdate             = void(__thiscall*)(void* app);
using PFN_BeginCamRender          = void(__thiscall*)(void* vp, void* cam, void* backup);
using PFN_EndCamRender            = void(__thiscall*)(void* vp, void* cam, void* backup);
using PFN_RenderOverlaysInner     = void(__thiscall*)(void* vp, void* overlays, uint32_t count, uint32_t layerAfter3D, void* a4);
using PFN_CamGetLoc               = GmIso4*(__thiscall*)(void* cam);
using PFN_CamSetLoc               = void(__thiscall*)(void* cam, const GmIso4* loc, uint16_t flag);
using PFN_CamGetFrustum           = GmFrustum*(__thiscall*)(void* cam, GmFrustum* outFrustum);
using PFN_CamSetFrustum           = void(__thiscall*)(void* cam, const GmFrustum* frustum);
using PFN_GetSwapChainTargetSize  = GmNat2*(__thiscall*)(void* vp, GmNat2* outSize);
using PFN_CamCtrlUpdate           = void(__thiscall*)(void* camCtrl, void* timeCtx);
using PFN_SetupPickRay            = void(__thiscall*)(void* vp, void* cam, void* rect, void* a4);
using PFN_GetCameraResult         = int(__thiscall*)(void* camCtrl, void* outResult);
using PFN_EditorOrbitalComputeLoc = void(__thiscall*)(void* camCtrl);
using PFN_MwIdToCStr              = const char*(__thiscall*)(const uint32_t* pMwId);
using PFN_FindSceneEntity         = void*(__thiscall*)(void* targetMgr, uint32_t entityId);
using PFN_SceneFindMgrForEntity   = void(__thiscall*)(void* scene3d, void* entity, void** outMgr, void** outVisObj);
using PFN_RenderPssmCascades      = void(__thiscall*)(void* vp, void* lightList, void* cam);
using PFN_ComputePssmSplits       = void(__thiscall*)(void* pssmCfg);
using PFN_RenderFrame             = void(__thiscall*)(void* vp);
using PFN_EndStereoEye            = int(__thiscall*)(void* vp);

float WrapAnglePi(float a) {
    if (!std::isfinite(a)) return 0.0f;
    constexpr float kTwoPi = 6.2831853071795864769f;
    constexpr float kPi    = 3.1415926535897932385f;
    a = std::fmod(a + kPi, kTwoPi);
    if (a < 0.0f) a += kTwoPi;
    return a - kPi;
}

PFN_NativeVrDetect          g_origNativeVrDetect          = nullptr;
PFN_OculusDetect            g_origOculusDetect            = nullptr;
PFN_OculusAvail             g_origOculusAvail             = nullptr;
PFN_OpenVrBool              g_origOpenVrHmdPresent        = nullptr;
PFN_OpenVrBool              g_origOpenVrRuntimeInstalled  = nullptr;

PFN_HeavyUpdate             g_origHeavyUpdate             = nullptr;
PFN_BeginCamRender          g_origBeginCamRender          = nullptr;
PFN_EndCamRender            g_origEndCamRender            = nullptr;
PFN_RenderOverlaysInner     g_origRenderOverlaysInner     = nullptr;
PFN_GetSwapChainTargetSize  g_origGetSwapChainTargetSize  = nullptr;
PFN_CamCtrlUpdate           g_origVehicleInternalUpdate   = nullptr;
PFN_CamCtrlUpdate           g_origTrackManiaRaceUpdate    = nullptr;
PFN_CamCtrlUpdate           g_origTrackManiaRace2Update   = nullptr;
PFN_CamCtrlUpdate           g_origTrackManiaRace3Update   = nullptr;
PFN_CamCtrlUpdate           g_origEditorOrbitalUpdate     = nullptr;
PFN_CamCtrlUpdate           g_origOrbital3dUpdate         = nullptr;
PFN_SetupPickRay            g_origSetupPickRay            = nullptr;
PFN_GetCameraResult         g_origGetCameraResult         = nullptr;

PFN_CamGetLoc               g_fnCamGetLoc                 = nullptr;
PFN_CamSetLoc               g_fnCamSetLoc                 = nullptr;
PFN_CamGetFrustum           g_fnCamGetFrustum             = nullptr;
PFN_CamSetFrustum             g_fnCamSetFrustum             = nullptr;
PFN_EditorOrbitalComputeLoc g_fnEditorOrbitalComputeLoc   = nullptr;
PFN_MwIdToCStr              g_fnMwIdToCStr                = nullptr;
PFN_FindSceneEntity         g_fnFindSceneEntity           = nullptr;
PFN_SceneFindMgrForEntity   g_fnSceneFindMgrForEntity     = nullptr;
PFN_RenderPssmCascades      g_origRenderPssmCascades      = nullptr;
PFN_ComputePssmSplits       g_origComputePssmSplits       = nullptr;
PFN_RenderFrame             g_origRenderFrame             = nullptr;
PFN_EndStereoEye            g_origEndStereoEye            = nullptr;

std::atomic<bool> g_mhInitialized{ false };
std::atomic<bool> g_nativeVrSuppressed{ false };

thread_local int  t_renderFrameDepth = 0;
thread_local bool t_dualEyeActive    = false;
thread_local int  t_dualEyePass      = 0;
thread_local bool t_rearMirrorPass   = false;

std::atomic<bool>     g_rearMirrorPassActive{ false };
std::atomic<bool>     g_cachedIsSpectatorOrReplay{ false };
std::atomic<bool>     g_cachedTabletopActive{ false };
std::atomic<bool>     g_loggedFirstRearMirror{ false };
std::atomic<bool>     g_loggedFirstTabletop{ false };

std::mutex g_tabletopMutex;
float      g_tabletopPan[3] = { 0.0f, 0.0f, 0.0f };
float      g_tabletopYaw = 0.0f;
float      g_tabletopPitch = -0.48f; // ~ -27.5 deg tabletop look-down angle
bool       g_tabletopCockpitOverride = false;
float      g_tabletopSmoothTarget[3] = { 0.0f, 0.0f, 0.0f };
bool       g_tabletopHasSmoothTarget = false;
ULONGLONG  g_tabletopLastFrameMs = 0;

std::atomic<float>    g_lastSceneNearZ{ 0.03f };
std::atomic<float>    g_lastSceneFarZ{ 50000.0f };
std::atomic<uint32_t> g_lastSceneZMode{ 2u };
std::atomic<float>    g_lastWorldCamX{ 0.0f };
std::atomic<float>    g_lastWorldCamY{ 0.0f };
std::atomic<float>    g_lastWorldCamZ{ 0.0f };
std::atomic<bool>     g_lastWorldCamValid{ false };
std::atomic<bool>     g_loggedPssmNative{ false };

std::atomic<bool>  g_installed{ false };
std::atomic<bool>  g_loggedFirstOverrideMenu{ false };
std::atomic<bool>  g_loggedFirstOverrideRace{ false };
std::atomic<bool>  g_loggedFirstOverrideEditor{ false };
std::atomic<bool>  g_loggedFirstEditorWorldPick{ false };
std::atomic<bool>  g_loggedFirstOrbital3d{ false };
std::atomic<bool>  g_loggedFirstEditorOrbital{ false };
std::atomic<bool>  g_loggedFirstChassis{ false };
std::atomic<bool>  g_loggedFirstTelemetry{ false };
std::atomic<bool>  g_loggedCarModel{ false };
std::atomic<bool>  g_loggedResOverride{ false };
std::atomic<bool>  g_loggedSecondaryMenuCam{ false };
std::atomic<bool>  g_loggedOverlay3dMenuCam{ false };
std::atomic<bool>  g_loggedEditorOverlay3dCam{ false };
std::atomic<bool>  g_loggedMenuPickDecouple{ false };
std::atomic<bool>  g_loggedPreventCarHide{ false };
std::atomic<bool>  g_loggedCamPickerRestore{ false };
std::atomic<uint32_t> g_leakedStackLogCount{ 0 };
std::atomic<void*> g_app{ nullptr };
std::atomic<uintptr_t> g_exeBase{ 0 };
std::atomic<uintptr_t> g_exeSize{ 0 };
std::atomic<uint64_t> g_camTickSeq{ 0 };
std::atomic<uint64_t> g_lastEditorCamSeq{ 0 };
std::atomic<uint64_t> g_lastRaceCamSeq{ 0 };
std::atomic<bool>  g_cachedInEditor{ false };
std::atomic<int>   g_cachedEditorKind{ EDITOR_NONE };
std::atomic<bool>  g_cachedHasActiveMenus{ false };

std::mutex g_editorStateMutex;
char       g_cachedEditorClassName[96] = {};
bool       g_prevLoggedInEditor = false;
int        g_prevLoggedEditorKind = -1;
char       g_prevLoggedEditorClass[96] = {};
bool       g_prevLoggedEditorHasMenu = false;
void*      g_editorBaselinePtr = nullptr;
uint32_t   g_editorBaselineMenus = 0;

std::mutex g_editorCtrlMutex;
bool       g_hasEditorCtrlLoc = false;
GmIso4     g_editorCtrlLoc{};
float      g_editorCtrlPosW[3] = {};
ULONGLONG  g_editorCtrlLocMs = 0;

void*     g_lastMenuPickCam = nullptr;
ULONGLONG g_lastMenuPickCamMs = 0;
bool      g_hasLastMenuOrigPick = false;
float     g_lastMenuOrigPickNdcX = 0.0f;
float     g_lastMenuOrigPickNdcY = 0.0f;
float     g_lastMenuOrigPickTanX = 0.0f;
float     g_lastMenuOrigPickTanY = 0.0f;
ULONGLONG g_lastMenuOrigPickMs = 0;

std::mutex g_diagMutex;
bool       g_hasMenuDiag = false;
float      g_prevRawL = 0.0f, g_prevRawR = 0.0f, g_prevRawB = 0.0f, g_prevRawT = 0.0f;
float      g_prevEffL = 0.0f, g_prevEffR = 0.0f, g_prevEffB = 0.0f, g_prevEffT = 0.0f;
uint32_t   g_prevFovRectEn = 0;
float      g_prevMenuFarZ = 0.0f;

std::mutex g_chassisMutex;
GmIso4     g_carChassis{};
ULONGLONG  g_carChassisMs = 0;

struct Vec3 {
    float x, y, z;
    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator*(float s) const { return { x * s, y * s, z * s }; }
};

std::mutex g_telemetryMutex;
VehicleTelemetry g_vehicleTelemetry{};
uint64_t   g_vehicleTelemetryMs = 0;
bool       g_hasPrevDerivChassis = false;
GmIso4     g_prevDerivChassis{};
float      g_prevDerivSpeedMs = 0.0f;
LARGE_INTEGER g_prevDerivQpc{};
bool       g_hasPrevVelWorld = false;
Vec3       g_prevVelWorld{};
float      g_smoothGForceLatM = 0.0f;
float      g_smoothGForceVertM = 0.0f;
float      g_smoothGForceLonM = 0.0f;
float      g_smoothLookToApexYaw = 0.0f;
int        g_prevWheelsContact = -1;
int        g_prevEngineGear = -99;
char       g_lastLoggedCarModel[64] = {};
std::atomic<uint32_t> g_carModelVersion{ 0 };

struct MapWaypoint {
    float   x;
    float   y;
    float   z;
    int32_t order;
    uint8_t isFinish;
    uint8_t isCp;
};
constexpr int kMaxCachedWaypoints = 256;

std::mutex g_raceHudMutex;
void*      g_cachedCpMap = nullptr;
uint32_t   g_cachedCpBlockCnt = 0;
int32_t    g_cachedCpCount = 0;
void*      g_cachedWpMap = nullptr;
uint32_t   g_cachedWpBlockCnt = 0;
bool       g_cachedWpFromLandmarks = false;
uint64_t   g_lastWpUpgradeCheckMs = 0;
MapWaypoint g_cachedWaypoints[kMaxCachedWaypoints] = {};
int        g_cachedWaypointCount = 0;
bool       g_visitedCp[kMaxCachedWaypoints] = {};
void*      g_lastNavMap = nullptr;
int32_t    g_lastNavLap = -1;
int32_t    g_lastNavRaceStart = -1;
int32_t    g_lastNavCpIndex = -1;
int32_t    g_prevCpProgress = 0;
uint64_t   g_lastCpCrossMs = 0;

struct ScopedIntGuard {
    int& val;
    explicit ScopedIntGuard(int& v) : val(v) { ++val; }
    ~ScopedIntGuard() { --val; }
    ScopedIntGuard(const ScopedIntGuard&) = delete;
    ScopedIntGuard& operator=(const ScopedIntGuard&) = delete;
};

// Isolated SEH memory helpers (no C++ objects on stack)
bool SafeReadPtr(const void* addr, void** outVal) {
    if (!addr || !outVal) return false;
    __try {
        *outVal = *reinterpret_cast<void* const*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWritePtr(void* addr, void* val) {
    if (!addr) return false;
    __try {
        *reinterpret_cast<void**>(addr) = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadU32(const void* addr, uint32_t* outVal) {
    if (!addr || !outVal) return false;
    __try {
        *outVal = *reinterpret_cast<const uint32_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWriteU32(void* addr, uint32_t val) {
    if (!addr) return false;
    __try {
        *reinterpret_cast<uint32_t*>(addr) = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadFloat4(const void* addr, float out[4]) {
    if (!addr || !out) return false;
    __try {
        const float* p = static_cast<const float*>(addr);
        out[0] = p[0];
        out[1] = p[1];
        out[2] = p[2];
        out[3] = p[3];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadFloat2(const void* addr, float out[2]) {
    if (!addr || !out) return false;
    __try {
        const float* p = static_cast<const float*>(addr);
        out[0] = p[0];
        out[1] = p[1];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadFloat(const void* addr, float* outVal) {
    if (!addr || !outVal) return false;
    __try {
        *outVal = *reinterpret_cast<const float*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadFloat3(const void* addr, float out[3]) {
    if (!addr || !out) return false;
    __try {
        const float* p = static_cast<const float*>(addr);
        out[0] = p[0];
        out[1] = p[1];
        out[2] = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWriteFloat(void* addr, float val) {
    if (!addr) return false;
    __try {
        *reinterpret_cast<float*>(addr) = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWriteFloat2(void* addr, float a, float b) {
    if (!addr) return false;
    __try {
        float* p = static_cast<float*>(addr);
        p[0] = a;
        p[1] = b;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWriteFloat3(void* addr, float a, float b, float c) {
    if (!addr) return false;
    __try {
        float* p = static_cast<float*>(addr);
        p[0] = a;
        p[1] = b;
        p[2] = c;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadFrustum(const void* addr, GmFrustum* out) {
    if (!addr || !out) return false;
    __try {
        *out = *reinterpret_cast<const GmFrustum*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWriteFrustum(void* addr, const GmFrustum& f) {
    if (!addr) return false;
    __try {
        *reinterpret_cast<GmFrustum*>(addr) = f;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct PssmRestoreEntry {
    void* pssmCfg = nullptr;
    float origNF[5] = {};
    float origDistScale = 1.0f;
    float origSkipStaticScale = 0.0f;
};
static thread_local bool t_inPssmRender = false;
static thread_local PssmRestoreEntry t_pssmRestores[4] = {};
static thread_local int t_pssmRestoreCount = 0;

bool SafeReadPssmParams(const void* pssmCfg, uint32_t& activeCount, float nf[5], float& distScale, float& skipScale) {
    activeCount = 0;
    distScale = 1.0f;
    skipScale = 0.0f;
    for (int i = 0; i < 5; ++i) nf[i] = 0.0f;
    if (reinterpret_cast<uintptr_t>(pssmCfg) <= 0x10000u) return false;
    __try {
        const char* p = static_cast<const char*>(pssmCfg);
        activeCount = *reinterpret_cast<const uint32_t*>(p + 0x7C);
        const float* pNF = reinterpret_cast<const float*>(p + 0x5C);
        for (int i = 0; i < 5; ++i) nf[i] = pNF[i];
        distScale = *reinterpret_cast<const float*>(p + 0x70);
        skipScale = *reinterpret_cast<const float*>(p + 0x74);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeWritePssmParams(void* pssmCfg, const float nf[5], float distScale, float skipScale) {
    if (reinterpret_cast<uintptr_t>(pssmCfg) <= 0x10000u) return false;
    __try {
        char* p = static_cast<char*>(pssmCfg);
        float* pNF = reinterpret_cast<float*>(p + 0x5C);
        for (int i = 0; i < 5; ++i) pNF[i] = nf[i];
        *reinterpret_cast<float*>(p + 0x70) = distScale;
        *reinterpret_cast<float*>(p + 0x74) = skipScale;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadCamViewportRect(const void* cam, float outRect[4]) {
    if (!cam || !outRect) return false;
    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    if (!exeBase) return false;
    __try {
        const uint32_t tlsIdx = *reinterpret_cast<const uint32_t*>(exeBase + RVA_TlsIndex);
        const uintptr_t* tlsArray = reinterpret_cast<const uintptr_t*>(__readfsdword(0x2C));
        if (!tlsArray) return false;
        const char* tlsBlock = reinterpret_cast<const char*>(tlsArray[tlsIdx]);
        if (!tlsBlock) return false;
        const uint32_t tlsSlot = *reinterpret_cast<const uint32_t*>(tlsBlock + 0x1018);
        if (tlsSlot >= 8) return false;
        const float* p = reinterpret_cast<const float*>(
            static_cast<const char*>(cam) + static_cast<size_t>(tlsSlot) * 40u + 0x17Cu);
        outRect[0] = p[0];
        outRect[1] = p[1];
        outRect[2] = p[2];
        outRect[3] = p[3];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeCheckIsInRace(void* app) {
    if (!app) return false;
    __try {
        const char* base = static_cast<const char*>(app);
        void* playground = *reinterpret_cast<void* const*>(base + OFF_APP_CURRENT_PLAYGROUND);
        uint32_t activeMenus = *reinterpret_cast<const uint32_t*>(base + OFF_APP_ACTIVE_MENUS_COUNT);
        return (playground != nullptr && activeMenus == 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadEditorHeader(void* app, void** outPlayground, void** outEditor,
                          uint32_t* outActiveMenus, void** outMenuPainter = nullptr) {
    if (outPlayground) *outPlayground = nullptr;
    if (outEditor) *outEditor = nullptr;
    if (outActiveMenus) *outActiveMenus = 0;
    if (outMenuPainter) *outMenuPainter = nullptr;
    if (reinterpret_cast<uintptr_t>(app) <= 0x10000u) return false;
    __try {
        const char* base = static_cast<const char*>(app);
        void* pg = *reinterpret_cast<void* const*>(base + OFF_APP_CURRENT_PLAYGROUND);
        void* ed = *reinterpret_cast<void* const*>(base + OFF_APP_EDITOR);
        uint32_t menus = *reinterpret_cast<const uint32_t*>(base + OFF_APP_ACTIVE_MENUS_COUNT);
        if (outPlayground) *outPlayground = pg;
        if (outEditor) *outEditor = ed;
        if (outActiveMenus) *outActiveMenus = menus;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ExtractClassInfoFromVtable(const void* obj, uintptr_t exeBase, uintptr_t exeSize, const CMwClassInfoRaw** outCi) {
    if (outCi) *outCi = nullptr;
    if (reinterpret_cast<uintptr_t>(obj) <= 0x10000u || exeBase == 0 || exeSize == 0) {
        return false;
    }
    const uintptr_t exeEnd = exeBase + exeSize;
    void* const* vt = *reinterpret_cast<void* const* const*>(obj);
    uintptr_t vtAddr = reinterpret_cast<uintptr_t>(vt);
    if (vtAddr < exeBase || vtAddr + 12 > exeEnd) {
        return false;
    }
    uintptr_t fnAddr = reinterpret_cast<uintptr_t>(vt[2]);
    if (fnAddr < exeBase || fnAddr + 6 > exeEnd) {
        return false;
    }
    const uint8_t* code = reinterpret_cast<const uint8_t*>(fnAddr);
    if (code[0] == 0xE9) {
        int32_t jdisp = 0;
        std::memcpy(&jdisp, code + 1, sizeof(jdisp));
        fnAddr = static_cast<uintptr_t>(static_cast<int32_t>(fnAddr + 5) + jdisp);
        if (fnAddr < exeBase || fnAddr + 6 > exeEnd) {
            return false;
        }
        code = reinterpret_cast<const uint8_t*>(fnAddr);
    }
    if (code[0] != 0xB8 || code[5] != 0xC3) {
        return false;
    }
    uint32_t ciAddr = 0;
    std::memcpy(&ciAddr, code + 1, sizeof(ciAddr));
    if (ciAddr < exeBase || static_cast<uintptr_t>(ciAddr) + sizeof(CMwClassInfoRaw) > exeEnd) {
        return false;
    }
    if (outCi) *outCi = reinterpret_cast<const CMwClassInfoRaw*>(static_cast<uintptr_t>(ciAddr));
    return true;
}

bool SafeClassifyEditor(void* editor, uintptr_t exeBase, uintptr_t exeSize,
                        int* outKind, char* outClassName, size_t cap) {
    if (outKind) *outKind = EDITOR_NONE;
    if (outClassName && cap > 0) outClassName[0] = '\0';
    if (reinterpret_cast<uintptr_t>(editor) <= 0x10000u || exeBase == 0 || exeSize == 0) {
        return false;
    }
    const uintptr_t exeEnd = exeBase + exeSize;
    __try {
        const CMwClassInfoRaw* ci = nullptr;
        if (!ExtractClassInfoFromVtable(editor, exeBase, exeSize, &ci) || !ci) {
            return false;
        }

        const char* leafName = ci->className;
        if (leafName && outClassName && cap > 1 &&
            reinterpret_cast<uintptr_t>(leafName) >= exeBase &&
            reinterpret_cast<uintptr_t>(leafName) < exeEnd) {
            size_t i = 0;
            for (; i + 1 < cap; ++i) {
                unsigned char ch = static_cast<unsigned char>(leafName[i]);
                if (ch == '\0') break;
                if (ch < 0x20 || ch > 0x7E) {
                    i = 0;
                    break;
                }
                outClassName[i] = static_cast<char>(ch);
            }
            outClassName[i] = '\0';
        }

        int kind = EDITOR_OTHER;
        const CMwClassInfoRaw* cur = ci;
        for (int hop = 0; hop < 16 && cur != nullptr; ++hop) {
            uintptr_t curAddr = reinterpret_cast<uintptr_t>(cur);
            if (curAddr < exeBase || curAddr + sizeof(CMwClassInfoRaw) > exeEnd) {
                break;
            }
            const uint32_t cid = cur->classId;
            if (cid == CLSID_CGameCtnEditorCommon) {
                kind = EDITOR_MAP;
                break;
            }
            if (cid == CLSID_CGameEditorItem || cid == CLSID_CGameEditorVehicle) {
                kind = EDITOR_ITEM_VEHICLE;
                break;
            }
            if (cid == CLSID_CGameCtnMediaTracker) {
                kind = EDITOR_MEDIATRACKER;
                break;
            }
            cur = cur->parent;
        }
        if (outKind) *outKind = kind;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadPickerHit(void* picker, uint32_t* outHasHit, float outHitW[3]) {
    if (outHasHit) *outHasHit = 0;
    if (reinterpret_cast<uintptr_t>(picker) <= 0x10000u) return false;
    __try {
        const char* base = static_cast<const char*>(picker);
        uint32_t h = *reinterpret_cast<const uint32_t*>(base + OFF_PICKER_HAS_HIT);
        const float* p = reinterpret_cast<const float*>(base + OFF_PICKER_HIT_WORLD);
        if (outHasHit) *outHasHit = h;
        if (outHitW) {
            outHitW[0] = p[0];
            outHitW[1] = p[1];
            outHitW[2] = p[2];
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeObjectHasClassId(const void* obj, uint32_t targetClsid, uintptr_t exeBase, uintptr_t exeSize) {
    if (reinterpret_cast<uintptr_t>(obj) <= 0x10000u || exeBase == 0 || exeSize == 0) {
        return false;
    }
    const uintptr_t exeEnd = exeBase + exeSize;
    __try {
        const CMwClassInfoRaw* cur = nullptr;
        if (!ExtractClassInfoFromVtable(obj, exeBase, exeSize, &cur)) {
            return false;
        }
        for (int hop = 0; hop < 16 && cur != nullptr; ++hop) {
            uintptr_t curAddr = reinterpret_cast<uintptr_t>(cur);
            if (curAddr < exeBase || curAddr + sizeof(CMwClassInfoRaw) > exeEnd) {
                break;
            }
            if (cur->classId == targetClsid) {
                return true;
            }
            cur = cur->parent;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool IsCanonAddr(const void* p) {
    const uintptr_t a = reinterpret_cast<uintptr_t>(p);
    return (a >= 0x10000u && a < 0xFFF00000u);
}

inline bool HasExeVtable(const void* obj, uintptr_t exeBase, uintptr_t exeEnd) {
    if (!IsCanonAddr(obj) || exeBase == 0 || exeEnd <= exeBase) return false;
    const uintptr_t vt = reinterpret_cast<uintptr_t>(*reinterpret_cast<void* const*>(obj));
    return (vt >= exeBase && vt < exeEnd);
}

const char* SafeResolveVehicleVis(void* camCtrl, uintptr_t exeBase, uintptr_t exeSize) {
    if (!IsCanonAddr(camCtrl) || !g_fnFindSceneEntity || !g_fnSceneFindMgrForEntity ||
        exeBase == 0 || exeSize == 0) {
        return nullptr;
    }
    void* targetInfo = *reinterpret_cast<void* const*>(
        static_cast<const char*>(camCtrl) + OFF_CAMCTRL_TARGET_INFO);
    uint32_t entityId = *reinterpret_cast<const uint32_t*>(
        static_cast<const char*>(camCtrl) + OFF_CAMCTRL_TARGET_ENT);
    if (!IsCanonAddr(targetInfo) || entityId == INVALID_ENTITY_ID) {
        return nullptr;
    }
    void* targetMgr = *reinterpret_cast<void* const*>(
        static_cast<const char*>(targetInfo) + OFF_TARGET_MGR);
    if (!IsCanonAddr(targetMgr)) {
        return nullptr;
    }
    void* entity = g_fnFindSceneEntity(targetMgr, entityId);
    if (!IsCanonAddr(entity)) {
        return nullptr;
    }
    if (*reinterpret_cast<void* const*>(static_cast<const char*>(entity) + OFF_ENTITY_CHECK_PTR) == nullptr) {
        return nullptr;
    }
    void* scene3d = *reinterpret_cast<void* const*>(
        static_cast<const char*>(targetMgr) + OFF_MGR_SCENE3D);
    if (!IsCanonAddr(scene3d)) {
        return nullptr;
    }
    void* outMgr = nullptr;
    void* outVisObj = nullptr;
    g_fnSceneFindMgrForEntity(scene3d, entity, &outMgr, &outVisObj);
    if (!IsCanonAddr(outMgr) || !IsCanonAddr(outVisObj)) {
        return nullptr;
    }
    if (!SafeObjectHasClassId(outMgr, CLSID_CSceneMgrVehicleVis, exeBase, exeSize)) {
        return nullptr;
    }
    return static_cast<const char*>(outVisObj);
}

bool SafeReadTargetChassis(void* camCtrl, GmIso4* outLoc) {
    if (!camCtrl || !outLoc) return false;
    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);
    __try {
        const char* vis = SafeResolveVehicleVis(camCtrl, exeBase, exeSize);
        if (!vis) return false;
        const char* st = vis + OFF_VIS_ASYNC_STATE;
        *outLoc = *reinterpret_cast<const GmIso4*>(st + 0x14);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadNodFidRawPtr(const void* nod, void** outFid) {
    if (outFid) *outFid = nullptr;
    if (reinterpret_cast<uintptr_t>(nod) <= 0x10000u || !outFid) return false;
    __try {
        *outFid = *reinterpret_cast<void* const*>(static_cast<const char*>(nod) + OFF_NOD_FID);
        return reinterpret_cast<uintptr_t>(*outFid) > 0x10000u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *outFid = nullptr;
        return false;
    }
}

bool SafeReadFidWStr(const void* fid, wchar_t* outW, size_t capW) {
    if (!outW || capW == 0) return false;
    outW[0] = L'\0';
    if (reinterpret_cast<uintptr_t>(fid) <= 0x10000u) return false;
    __try {
        const char* base = static_cast<const char*>(fid);
        const wchar_t* wName = *reinterpret_cast<const wchar_t* const*>(base + OFF_FID_SHORT_FILENAME);
        uint32_t wLen = *reinterpret_cast<const uint32_t*>(base + OFF_FID_SHORT_LEN);
        if (reinterpret_cast<uintptr_t>(wName) <= 0x10000u || wLen == 0 || wLen > 256) {
            return false;
        }
        size_t n = (std::min)(static_cast<size_t>(wLen), capW - 1);
        for (size_t i = 0; i < n; ++i) {
            wchar_t ch = wName[i];
            if (ch == L'\0') {
                n = i;
                break;
            }
            outW[i] = ch;
        }
        outW[n] = L'\0';
        return n > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outW[0] = L'\0';
        return false;
    }
}

bool ExtractCleanCarStem(const wchar_t* rawW, char* outBuf, size_t cap) {
    if (!rawW || !outBuf || cap < 2) return false;
    outBuf[0] = '\0';

    const wchar_t* stemStart = rawW;
    for (const wchar_t* p = rawW; *p != L'\0'; ++p) {
        if (*p == L'\\' || *p == L'/') {
            stemStart = p + 1;
        }
    }

    char ascii[128] = {};
    size_t n = 0;
    for (const wchar_t* p = stemStart; *p != L'\0' && n + 1 < sizeof(ascii); ++p) {
        unsigned int uc = static_cast<unsigned int>(*p);
        if (uc >= 0x20 && uc <= 0x7E) {
            ascii[n++] = static_cast<char>(uc);
        } else {
            ascii[n++] = '_';
        }
    }
    ascii[n] = '\0';
    if (n == 0 || ascii[0] == '<') return false;

    auto stripSuffix = [&](const char* suffix) {
        const size_t sLen = std::strlen(suffix);
        if (n > sLen && _stricmp(ascii + (n - sLen), suffix) == 0) {
            n -= sLen;
            ascii[n] = '\0';
            return true;
        }
        return false;
    };
    if (!stripSuffix(".Skin.Pack.Gbx")) {
        if (!stripSuffix(".Pack.Gbx")) {
            if (!stripSuffix(".Vehicle.Gbx")) {
                if (!stripSuffix(".Item.Gbx")) {
                    if (!stripSuffix(".Solid2.Gbx")) {
                        if (!stripSuffix(".Mesh.Gbx")) {
                            if (!stripSuffix(".Gbx")) {
                                stripSuffix(".zip");
                            }
                        }
                    }
                }
            }
        }
    }

    char sanitized[64] = {};
    size_t si = 0;
    bool prevUnd = true;
    for (size_t i = 0; i < n && si + 1 < sizeof(sanitized); ++i) {
        unsigned char c = static_cast<unsigned char>(ascii[i]);
        bool ok = (std::isalnum(c) != 0) || c == '-' || c == '.';
        if (ok) {
            sanitized[si++] = static_cast<char>(c);
            prevUnd = false;
        } else if (!prevUnd) {
            sanitized[si++] = '_';
            prevUnd = true;
        }
    }
    while (si > 0 && sanitized[si - 1] == '_') --si;
    sanitized[si] = '\0';
    if (si == 0) return false;

    if (_stricmp(sanitized, "MainBody") == 0 ||
        _stricmp(sanitized, "Body") == 0 ||
        _stricmp(sanitized, "Car") == 0 ||
        _stricmp(sanitized, "Skin") == 0 ||
        _stricmp(sanitized, "Default") == 0 ||
        _stricmp(sanitized, "Unassigned") == 0 ||
        _stricmp(sanitized, "None") == 0 ||
        _stricmp(sanitized, "CarCommon") == 0 ||
        _stricmp(sanitized, "Vehicle") == 0 ||
        _stricmp(sanitized, "Standard") == 0 ||
        _stricmp(sanitized, "Base") == 0 ||
        _stricmp(sanitized, "Stock") == 0 ||
        _stricmp(sanitized, "Original") == 0) {
        return false;
    }

    snprintf(outBuf, cap, "%s", sanitized);
    return outBuf[0] != '\0';
}

bool TryReadFidStemAscii(const void* nod, uintptr_t exeBase, uintptr_t exeSize, char* outBuf, size_t cap) {
    if (!outBuf || cap == 0) return false;
    outBuf[0] = '\0';
    void* fid = nullptr;
    if (!SafeReadNodFidRawPtr(nod, &fid)) return false;
    if (!SafeObjectHasClassId(fid, CLSID_CSystemFidFile, exeBase, exeSize)) return false;
    wchar_t wName[160] = {};
    if (!SafeReadFidWStr(fid, wName, sizeof(wName) / sizeof(wName[0]))) return false;
    return ExtractCleanCarStem(wName, outBuf, cap);
}

bool IsOffRoadMaterialId(uint32_t mat) {
    switch (mat) {
        case 2:  // Grass
        case 5:  // Sand
        case 6:  // Dirt
        case 8:  // DirtRoad
        case 12: // Rock
        case 13: // Water
        case 14: // Wood
        case 17: // WetDirtRoad
        case 20: // WetGrass
        case 21: // Snow
        case 33: // Stone
        case 37: // SlidingWood
        case 49: // Forest
        case 50: // Wheat
            return true;
        default:
            return false;
    }
}

bool SafeReadVehicleVisSnapshot(void* camCtrl, RawVehicleVisData* outRaw, void** outVisModel, void** outSolidModel) {
    if (outVisModel) *outVisModel = nullptr;
    if (outSolidModel) *outSolidModel = nullptr;
    if (!camCtrl || !outRaw) return false;
    std::memset(outRaw, 0, sizeof(*outRaw));

    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);

    __try {
        const char* vis = SafeResolveVehicleVis(camCtrl, exeBase, exeSize);
        if (!vis) return false;

        const char* st = vis + OFF_VIS_ASYNC_STATE;
        outRaw->inputSteer = *reinterpret_cast<const float*>(st + 0x00);
        outRaw->inputGas   = *reinterpret_cast<const float*>(st + 0x04);
        outRaw->isBraking  = (*reinterpret_cast<const uint32_t*>(st + 0x0C)) != 0;
        outRaw->speedMs    = *reinterpret_cast<const float*>(st + 0x5C);
        outRaw->engineRpm  = *reinterpret_cast<const float*>(st + 0x100);
        outRaw->engineGear = *reinterpret_cast<const int32_t*>(st + 0x10C);
        uint32_t turboFlag = *reinterpret_cast<const uint32_t*>(st + 0x114);
        float    turboProg = *reinterpret_cast<const float*>(st + 0x118);
        outRaw->isTurbo    = (turboFlag != 0);
        outRaw->turboRatio = outRaw->isTurbo ? std::clamp(1.0f - turboProg, 0.0f, 1.0f) : 0.0f;
        outRaw->isSliding  = (*reinterpret_cast<const uint32_t*>(st + 0x11C)) != 0;

        int contact = 0;
        int skidding = 0;
        float maxSlip = 0.0f;
        bool offRoad = false;
        for (int wi = 0; wi < 4; ++wi) {
            const size_t wBase = 0x84 + static_cast<size_t>(wi) * 0x24;
            uint32_t matId   = *reinterpret_cast<const uint32_t*>(st + wBase + 0x00);
            float    slipVal = *reinterpret_cast<const float*>(st + wBase + 0x04);

            const bool onGround = (matId != 0u);
            const float cleanSlip = (onGround && std::isfinite(slipVal) && slipVal > 0.0f) ? slipVal : 0.0f;
            const bool wheelSkid = onGround && (cleanSlip > 0.0f || outRaw->isSliding);
            const bool wheelOffRoad = onGround && IsOffRoadMaterialId(matId);

            outRaw->wheels[wi].contact    = onGround;
            outRaw->wheels[wi].skidding   = wheelSkid;
            outRaw->wheels[wi].offRoad    = wheelOffRoad;
            outRaw->wheels[wi].materialId = onGround ? matId : 0xFFFFu;
            outRaw->wheels[wi].slipCoef   = cleanSlip;

            if (onGround) {
                ++contact;
                if (wheelOffRoad) {
                    offRoad = true;
                }
                if (wheelSkid) {
                    ++skidding;
                }
                if (cleanSlip > maxSlip) {
                    maxSlip = cleanSlip;
                }
            }
        }
        uint32_t chosenMat = 0xFFFFu;
        for (int wi = 0; wi < 4; ++wi) {
            if (!outRaw->wheels[wi].contact) continue;
            const uint32_t m = outRaw->wheels[wi].materialId;
            if (chosenMat == 0xFFFFu) chosenMat = m;
            if (IsOffRoadMaterialId(m) || m == 3u || m == 7u || m == 26u || m == 30u) {
                chosenMat = m;
                break;
            }
        }
        outRaw->wheelsContact     = contact;
        outRaw->wheelsSkidding    = skidding;
        outRaw->maxWheelSlip      = maxSlip;
        outRaw->offRoadSurface    = offRoad;
        outRaw->primarySurfaceMat = chosenMat;

        void* visModel = *reinterpret_cast<void* const*>(vis + OFF_VIS_MODEL);
        if (outVisModel) *outVisModel = visModel;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeCopyCStr(const char* src, char* dst, size_t dstCap) {
    if (!dst || dstCap == 0) return false;
    dst[0] = '\0';
    if (reinterpret_cast<uintptr_t>(src) <= 0x10000u) return false;
    __try {
        size_t i = 0;
        for (; i + 1 < dstCap; ++i) {
            unsigned char ch = static_cast<unsigned char>(src[i]);
            if (ch == '\0') break;
            if (ch < 0x20 || ch > 0x7E) {
                dst[0] = '\0';
                return false;
            }
            dst[i] = static_cast<char>(ch);
        }
        dst[i] = '\0';
        return (i > 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        dst[0] = '\0';
        return false;
    }
}

bool SafeResolveMwId(uint32_t mwId, char* dst, size_t dstCap) {
    if (!dst || dstCap == 0) return false;
    dst[0] = '\0';
    const uint32_t tag = mwId & 0xC0000000u;
    if (!g_fnMwIdToCStr || (tag != 0x40000000u && tag != 0x80000000u)) return false;
    const char* resolved = nullptr;
    __try {
        resolved = g_fnMwIdToCStr(&mwId);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return SafeCopyCStr(resolved, dst, dstCap);
}

bool SafeResolveCollectionId(uint32_t collId, uintptr_t exeBase, uintptr_t exeSize, char* dst, size_t dstCap) {
    if (!dst || dstCap == 0) return false;
    dst[0] = '\0';
    if (collId == 0u || collId == 0xFFFFFFFFu) return false;

    const char* matchedName = nullptr;
    if (exeBase != 0 &&
        exeSize > RVA_CollectionIdTable + COLLECTION_TABLE_COUNT * sizeof(uint32_t) &&
        exeSize > RVA_CollectionNameTable + COLLECTION_TABLE_COUNT * sizeof(const char*)) {
        __try {
            const uint32_t* idTable = reinterpret_cast<const uint32_t*>(exeBase + RVA_CollectionIdTable);
            const char* const* nameTable = reinterpret_cast<const char* const*>(exeBase + RVA_CollectionNameTable);
            for (size_t i = 0; i < COLLECTION_TABLE_COUNT; ++i) {
                if (idTable[i] == collId) {
                    matchedName = nameTable[i];
                    break;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            matchedName = nullptr;
        }
    }

    if (matchedName && SafeCopyCStr(matchedName, dst, dstCap)) {
        if (_stricmp(dst, "_Unassigned") == 0 ||
            _stricmp(dst, "Unassigned") == 0 ||
            _stricmp(dst, "Unknown Collection") == 0) {
            dst[0] = '\0';
            return false;
        }
        return true;
    }

    if (SafeResolveMwId(collId, dst, dstCap)) {
        if (_stricmp(dst, "_Unassigned") == 0 ||
            _stricmp(dst, "Unassigned") == 0 ||
            _stricmp(dst, "Unknown Collection") == 0) {
            dst[0] = '\0';
            return false;
        }
        return true;
    }
    return false;
}

bool SafeReadModeComponents(void* app,
                            char* outLoadedTitle, size_t capLT,
                            char* outMapTitle, size_t capMT,
                            char* outVehicle, size_t capV,
                            char* outColl, size_t capC,
                            bool* outHasMap,
                            char* outVehColl = nullptr, size_t capVC = 0) {
    if (outLoadedTitle && capLT > 0) outLoadedTitle[0] = '\0';
    if (outMapTitle && capMT > 0) outMapTitle[0] = '\0';
    if (outVehicle && capV > 0) outVehicle[0] = '\0';
    if (outColl && capC > 0) outColl[0] = '\0';
    if (outVehColl && capVC > 0) outVehColl[0] = '\0';
    if (outHasMap) *outHasMap = false;
    if (!IsCanonAddr(app)) return false;

    bool hasMap = false;
    uint32_t mapTitleId = 0;
    uint32_t vehMwId = 0;
    uint32_t mapCollId = 0;
    uint32_t vehCollId = 0;
    uint32_t collObjCollId = 0;

    __try {
        const char* base = static_cast<const char*>(app);
        void* rootMap = *reinterpret_cast<void* const*>(base + OFF_APP_ROOT_MAP);
        if (!IsCanonAddr(rootMap)) {
            void* gameScene = *reinterpret_cast<void* const*>(base + OFF_APP_GAME_SCENE);
            if (IsCanonAddr(gameScene)) {
                void* pgRes = *reinterpret_cast<void* const*>(static_cast<const char*>(gameScene) + OFF_GAMESCENE_RESOURCES);
                if (IsCanonAddr(pgRes)) {
                    rootMap = *reinterpret_cast<void* const*>(static_cast<const char*>(pgRes) + OFF_PGRES_ROOT_MAP);
                }
            }
        }
        if (IsCanonAddr(rootMap)) {
            const char* mapBase = static_cast<const char*>(rootMap);
            hasMap = true;
            mapTitleId = *reinterpret_cast<const uint32_t*>(mapBase + OFF_MAP_TITLE_ID);
            vehMwId    = *reinterpret_cast<const uint32_t*>(mapBase + OFF_MAP_VEHICLE_NAME);
            mapCollId  = *reinterpret_cast<const uint32_t*>(mapBase + OFF_MAP_COLLECTION_ID);
            vehCollId  = *reinterpret_cast<const uint32_t*>(mapBase + OFF_MAP_VEHICLE_COLLECTION_ID);
            void* collObj = *reinterpret_cast<void* const*>(mapBase + OFF_MAP_COLLECTION);
            if (IsCanonAddr(collObj)) {
                collObjCollId = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(collObj) + OFF_COLL_COLLECTION_ID);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    if (outHasMap) *outHasMap = hasMap;
    if (hasMap) {
        const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
        const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);
        if (outMapTitle) SafeResolveMwId(mapTitleId, outMapTitle, capMT);
        if (outVehicle)  SafeResolveMwId(vehMwId, outVehicle, capV);
        if (outVehColl)  SafeResolveCollectionId(vehCollId, exeBase, exeSize, outVehColl, capVC);
        if (outColl) {
            if (!SafeResolveCollectionId(mapCollId, exeBase, exeSize, outColl, capC)) {
                SafeResolveCollectionId(collObjCollId, exeBase, exeSize, outColl, capC);
            }
        }
    }
    return true;
}

bool ResolveLiveCarModelName(void* /*app*/, const void* visModel, const void* solidModel,
                             uintptr_t exeBase, uintptr_t exeSize,
                             char* outStem, size_t cap, const char** outSource) {
    if (outStem && cap > 0) outStem[0] = '\0';
    if (outSource) *outSource = "none";
    if (!outStem || cap < 2) return false;

    if (visModel && TryReadFidStemAscii(visModel, exeBase, exeSize, outStem, cap)) {
        if (outSource) *outSource = "vis_fid";
        return true;
    }
    if (solidModel && TryReadFidStemAscii(solidModel, exeBase, exeSize, outStem, cap)) {
        if (outSource) *outSource = "solid_fid";
        return true;
    }
    return false;
}

uint32_t SafeReadInGameMenuFlags(void* app, uintptr_t exeBase, uintptr_t exeSize) {
    if (!IsCanonAddr(app) || exeBase == 0 || exeSize == 0) return 0;
    const uintptr_t exeEnd = exeBase + exeSize;
    __try {
        const char* appB = static_cast<const char*>(app);
        uint32_t menuFlags = 0;
        void* menuMgr = *reinterpret_cast<void* const*>(appB + OFF_APP_MENUS);
        if (HasExeVtable(menuMgr, exeBase, exeEnd)) {
            const char* mB = static_cast<const char*>(menuMgr);
            void* ctx = *reinterpret_cast<void* const*>(mB + OFF_MENUS_ACTIVE_CTX);
            if (IsCanonAddr(ctx) &&
                *reinterpret_cast<const uint32_t*>(static_cast<const char*>(ctx) + OFF_MENUS_CTX_INGAME_DISP) != 0u) {
                menuFlags |= 1u;
            }
            void* ingameLayer = *reinterpret_cast<void* const*>(mB + OFF_MENUS_INGAME_LAYER);
            if (IsCanonAddr(ingameLayer) &&
                *reinterpret_cast<const uint32_t*>(static_cast<const char*>(ingameLayer) + OFF_UILAYER_VISIBLE) != 0u) {
                menuFlags |= 1u;
            }
            void* layerFb = *reinterpret_cast<void* const*>(mB + OFF_MENUS_DIALOG_LAYER_FB);
            for (size_t slot = 0; slot < 3; ++slot) {
                void* frame = *reinterpret_cast<void* const*>(mB + OFF_MENUS_DIALOG_FRAME_0 + slot * sizeof(void*));
                if (!IsCanonAddr(frame)) continue;
                void* layer = *reinterpret_cast<void* const*>(mB + OFF_MENUS_DIALOG_LAYER_0 + slot * sizeof(void*));
                if (!IsCanonAddr(layer)) layer = layerFb;
                if (IsCanonAddr(layer) &&
                    *reinterpret_cast<const uint32_t*>(static_cast<const char*>(layer) + OFF_UILAYER_VISIBLE) != 0u) {
                    menuFlags |= 2u;
                    break;
                }
            }
            void* dlgs[2] = {
                *reinterpret_cast<void* const*>(mB + OFF_MENUS_CLASSIC_DIALOG),
                *reinterpret_cast<void* const*>(appB + OFF_APP_BASIC_DIALOGS)
            };
            for (int di = 0; di < 2; ++di) {
                void* dlg = dlgs[di];
                if (!IsCanonAddr(dlg)) continue;
                const char* dB = static_cast<const char*>(dlg);
                void* dLayer = *reinterpret_cast<void* const*>(dB + OFF_CLASSIC_DLG_LAYER);
                const bool layerVis = IsCanonAddr(dLayer) &&
                    (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(dLayer) + OFF_UILAYER_VISIBLE) != 0u);
                const bool dlgActive = (*reinterpret_cast<const uint32_t*>(dB + OFF_CLASSIC_DLG_ACTIVE) != 0u);
                if (layerVis || dlgActive) {
                    menuFlags |= 4u;
                    break;
                }
            }
        }
        return menuFlags;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool SafeReadRaceHudPtrs(void* app, uintptr_t exeBase, uintptr_t exeSize,
                         void** outPg, void** outRootMap, void** outPlayer,
                         uint32_t* outActiveMenus, uint32_t* outInGameMenuFlags) {
    if (outPg) *outPg = nullptr;
    if (outRootMap) *outRootMap = nullptr;
    if (outPlayer) *outPlayer = nullptr;
    if (outActiveMenus) *outActiveMenus = 0;
    if (outInGameMenuFlags) *outInGameMenuFlags = 0;
    if (!IsCanonAddr(app) || exeBase == 0 || exeSize == 0) return false;
    const uintptr_t exeEnd = exeBase + exeSize;

    const uint32_t menuFlags = SafeReadInGameMenuFlags(app, exeBase, exeSize);

    __try {
        const char* appB = static_cast<const char*>(app);
        uint32_t activeMenus = *reinterpret_cast<const uint32_t*>(appB + OFF_APP_ACTIVE_MENUS_COUNT);
        void* rootMap = *reinterpret_cast<void* const*>(appB + OFF_APP_ROOT_MAP);
        void* pg = *reinterpret_cast<void* const*>(appB + OFF_APP_CURRENT_PLAYGROUND);
        if (!HasExeVtable(pg, exeBase, exeEnd)) return false;

        void* player = nullptr;
        const char* pgB = static_cast<const char*>(pg);
        void* const* termsPtr = *reinterpret_cast<void* const* const*>(pgB + OFF_PG_TERMINALS_PTR);
        uint32_t termsCnt = *reinterpret_cast<const uint32_t*>(pgB + OFF_PG_TERMINALS_CNT);
        if (IsCanonAddr(termsPtr) && termsCnt >= 1 && termsCnt < 64) {
            void* term = termsPtr[0];
            if (HasExeVtable(term, exeBase, exeEnd)) {
                const char* termB = static_cast<const char*>(term);
                void* ctrlP = *reinterpret_cast<void* const*>(termB + OFF_TERM_CTRL_PLAYER);
                void* guiP  = *reinterpret_cast<void* const*>(termB + OFF_TERM_GUI_PLAYER);
                if (IsCanonAddr(ctrlP)) player = ctrlP;
                else if (IsCanonAddr(guiP)) player = guiP;
            }
        }

        if (outActiveMenus) *outActiveMenus = activeMenus;
        if (outInGameMenuFlags) *outInGameMenuFlags = menuFlags;
        if (outRootMap) *outRootMap = rootMap;
        if (outPg) *outPg = pg;
        if (outPlayer) *outPlayer = player;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReadRaceResultCp(void* rrObj, uintptr_t exeBase, uintptr_t exeEnd,
                          uint32_t cpIndex, int32_t* outTotalTime, int32_t* outCpTime) {
    if (outTotalTime) *outTotalTime = -1;
    if (outCpTime) *outCpTime = -1;
    if (!HasExeVtable(rrObj, exeBase, exeEnd)) return false;
    void* inner = *reinterpret_cast<void* const*>(static_cast<const char*>(rrObj) + OFF_RR_INNER);
    if (!IsCanonAddr(inner)) return false;
    const char* rB = static_cast<const char*>(inner);
    int32_t t = *reinterpret_cast<const int32_t*>(rB + OFF_RR_TIME);
    if (t > 0 && t < 86400000 && outTotalTime) {
        *outTotalTime = t;
    }
    const int32_t* cpArr = *reinterpret_cast<const int32_t* const*>(rB + OFF_RR_CP_PTR);
    uint32_t cpCnt = *reinterpret_cast<const uint32_t*>(rB + OFF_RR_CP_CNT);
    if (cpIndex < cpCnt && cpCnt < 1024u && IsCanonAddr(cpArr)) {
        int32_t v = cpArr[cpIndex];
        if (v > 0 && v < 86400000 && outCpTime) {
            *outCpTime = v;
        }
    }
    return true;
}

bool SafeReadRaceHudSnapshot(void* pg, void* rootMap, void* tmPlayer,
                             uint32_t activeMenus, uint32_t inGameMenuFlags,
                             uintptr_t exeBase, uintptr_t exeSize,
                             void*& ioCachedCpMap, uint32_t& ioCachedCpBlocksCnt, int32_t& ioCachedCpCount,
                             RaceHudData* out) {
    if (!out) return false;
    std::memset(out, 0, sizeof(*out));
    out->curLap = 1;
    out->totalLaps = 1;
    out->lastCpTimeMs = -1;
    out->bestRaceTimeMs = -1;
    out->prevRaceTimeMs = -1;
    out->authorTimeMs = -1;
    out->goldTimeMs = -1;
    out->silverTimeMs = -1;
    out->bronzeTimeMs = -1;

    if (!IsCanonAddr(pg) || exeBase == 0 || exeSize == 0) return false;
    const uintptr_t exeEnd = exeBase + exeSize;

    __try {
        const char* pgB = static_cast<const char*>(pg);
        out->arenaNowMs = *reinterpret_cast<const int32_t*>(exeBase + RVA_ArenaNow);

        uint32_t playersCnt = *reinterpret_cast<const uint32_t*>(pgB + OFF_PG_PLAYERS_CNT);
        out->playerCount = (playersCnt <= 256u) ? static_cast<int32_t>(playersCnt) : 0;
        out->inGameMenuFlags = inGameMenuFlags;
        int32_t pgTrigPerLap = *reinterpret_cast<const int32_t*>(pgB + OFF_PG_TRIGGERS_PER_LAP);

        // 1) Active local UIConfig (matches CGamePlayground::GetActiveUIConfig at 0x140A47370)
        bool hasUiConfig = false;
        uint32_t uiCnt = *reinterpret_cast<const uint32_t*>(pgB + OFF_PG_UICONFIGS_CNT);
        void* const* uiArr = *reinterpret_cast<void* const* const*>(pgB + OFF_PG_UICONFIGS_PTR);
        void* uiDef = *reinterpret_cast<void* const*>(pgB + OFF_PG_UICONFIG_DEF);
        void* uiCfg = nullptr;
        if (uiCnt >= 1u && IsCanonAddr(uiArr) && HasExeVtable(uiArr[0], exeBase, exeEnd)) {
            uiCfg = uiArr[0];
        } else if (HasExeVtable(uiDef, exeBase, exeEnd)) {
            uiCfg = uiDef;
        }
        if (HasExeVtable(uiCfg, exeBase, exeEnd)) {
            const char* uiB = static_cast<const char*>(uiCfg);
            out->uiSequence = *reinterpret_cast<const int32_t*>(uiB + OFF_UICFG_SEQUENCE);
            out->scoreTableVis = *reinterpret_cast<const int32_t*>(uiB + OFF_UICFG_SCORETABLE_VIS);
            hasUiConfig = true;
        }

        // 2) RootMap metadata, medals, and cached checkpoint block count
        if (HasExeVtable(rootMap, exeBase, exeEnd)) {
            const char* mapB = static_cast<const char*>(rootMap);
            out->isLapRace = (*reinterpret_cast<const uint32_t*>(mapB + OFF_MAP_IS_LAP)) != 0;
            int32_t nbLaps = *reinterpret_cast<const int32_t*>(mapB + OFF_MAP_NB_LAPS);
            out->totalLaps = out->isLapRace ? ((nbLaps >= 1 && nbLaps <= 999) ? nbLaps : 1) : 1;

            void* cparams = *reinterpret_cast<void* const*>(mapB + OFF_MAP_CHALLENGE_PARAMS);
            if (HasExeVtable(cparams, exeBase, exeEnd)) {
                const char* cpB = static_cast<const char*>(cparams);
                out->bronzeTimeMs = *reinterpret_cast<const int32_t*>(cpB + OFF_CPARAMS_BRONZE);
                out->silverTimeMs = *reinterpret_cast<const int32_t*>(cpB + OFF_CPARAMS_SILVER);
                out->goldTimeMs   = *reinterpret_cast<const int32_t*>(cpB + OFF_CPARAMS_GOLD);
                out->authorTimeMs = *reinterpret_cast<const int32_t*>(cpB + OFF_CPARAMS_AUTHOR);
            }

            void* const* blocksPtr = *reinterpret_cast<void* const* const*>(mapB + OFF_MAP_BLOCKS_PTR);
            uint32_t blocksCnt = *reinterpret_cast<const uint32_t*>(mapB + OFF_MAP_BLOCKS_CNT);
            void* const* aoPtr = *reinterpret_cast<void* const* const*>(mapB + OFF_MAP_ANCHORED_PTR);
            uint32_t aoCnt = *reinterpret_cast<const uint32_t*>(mapB + OFF_MAP_ANCHORED_CNT);
            const uint32_t wpKeyCnt = blocksCnt + aoCnt;
            if (rootMap != ioCachedCpMap || wpKeyCnt != ioCachedCpBlocksCnt) {
                int32_t cpCount = 0;
                if (IsCanonAddr(blocksPtr) && blocksCnt > 0u) {
                    const uint32_t safeCnt = (blocksCnt < 20000u) ? blocksCnt : 20000u;
                    for (uint32_t i = 0; i < safeCnt; ++i) {
                        void* blk = blocksPtr[i];
                        if (!IsCanonAddr(blk)) continue;
                        void* bInfo = *reinterpret_cast<void* const*>(static_cast<const char*>(blk) + OFF_BLOCK_INFO);
                        if (!IsCanonAddr(bInfo)) continue;
                        if (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(bInfo) + OFF_BLOCKINFO_WAYPOINT_TYPE) == 2u) {
                            ++cpCount;
                        }
                    }
                }
                if (IsCanonAddr(aoPtr) && aoCnt > 0u) {
                    const uint32_t safeAo = (aoCnt < 20000u) ? aoCnt : 20000u;
                    for (uint32_t i = 0; i < safeAo; ++i) {
                        void* ao = aoPtr[i];
                        if (!IsCanonAddr(ao)) continue;
                        void* im = *reinterpret_cast<void* const*>(static_cast<const char*>(ao) + OFF_ANCHORED_ITEMMODEL);
                        if (!IsCanonAddr(im)) continue;
                        if (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(im) + OFF_ITEMMODEL_WAYPOINT) == 2u) {
                            ++cpCount;
                        }
                    }
                }
                ioCachedCpMap = rootMap;
                ioCachedCpBlocksCnt = wpKeyCnt;
                ioCachedCpCount = cpCount;
            }
            int32_t mapNbCp = *reinterpret_cast<const int32_t*>(mapB + OFF_MAP_NB_CP);
            if (pgTrigPerLap >= 1 && pgTrigPerLap <= 513 && mapNbCp >= 0 && mapNbCp < 512 &&
                pgTrigPerLap == mapNbCp + 1) {
                out->totalCheckpoints = mapNbCp;
            } else if (pgTrigPerLap >= 1 && pgTrigPerLap <= 513) {
                out->totalCheckpoints = pgTrigPerLap - 1;
            } else {
                out->totalCheckpoints = ioCachedCpCount;
            }
        }

        // 4) Live CTrackManiaPlayer race state, timers, checkpoints & splits
        if (IsCanonAddr(tmPlayer)) {
            const char* plB = static_cast<const char*>(tmPlayer);
            out->raceState = *reinterpret_cast<const int32_t*>(plB + OFF_PL_RACE_STATE);
            out->raceStartTimeMs = *reinterpret_cast<const int32_t*>(plB + OFF_PL_RACE_START);
            out->lapStartTimeMs = *reinterpret_cast<const int32_t*>(plB + OFF_PL_LAP_START);
            int32_t rk = *reinterpret_cast<const int32_t*>(plB + OFF_PL_RANK);
            out->rank = (rk >= 1 && rk <= 256) ? rk : 0;
            int32_t resp = *reinterpret_cast<const int32_t*>(plB + OFF_PL_RESPAWNS);
            out->nbRespawns = (resp >= 0 && resp < 10000) ? resp : 0;
            uint32_t nbLapsDone = *reinterpret_cast<const uint32_t*>(plB + OFF_PL_CUR_NB_LAPS);
            if (nbLapsDone > 999u) nbLapsDone = 0u;
            out->curLap = out->isLapRace ? (static_cast<int32_t>(nbLapsDone) + 1) : 1;

            if (out->raceStartTimeMs >= 0 && out->arenaNowMs > 0) {
                int32_t dtRace = out->arenaNowMs - out->raceStartTimeMs;
                if (dtRace >= -60000 && dtRace < 86400000) {
                    out->curRaceTimeMs = dtRace;
                }
            }
            if (out->lapStartTimeMs >= 0 && out->arenaNowMs > 0) {
                int32_t dtLap = out->arenaNowMs - out->lapStartTimeMs;
                if (dtLap >= -60000 && dtLap < 86400000) {
                    out->curLapTimeMs = dtLap;
                }
            } else {
                out->curLapTimeMs = out->curRaceTimeMs;
            }

            const int32_t* cpRacePtr = nullptr;
            uint32_t cpRaceCnt = 0;
            void* cpRaceObj = *reinterpret_cast<void* const*>(plB + OFF_PL_CP_RACE_OBJ);
            if (IsCanonAddr(cpRaceObj)) {
                const char* crB = static_cast<const char*>(cpRaceObj);
                cpRacePtr = *reinterpret_cast<const int32_t* const*>(crB + OFF_CPCONT_PTR);
                cpRaceCnt = *reinterpret_cast<const uint32_t*>(crB + OFF_CPCONT_CNT);
                if (cpRaceCnt > 1024u) cpRaceCnt = 0;
            }

            uint32_t cpLapCnt = 0;
            void* cpLapObj = *reinterpret_cast<void* const*>(plB + OFF_PL_CP_LAP_OBJ);
            if (IsCanonAddr(cpLapObj)) {
                const char* clB = static_cast<const char*>(cpLapObj);
                cpLapCnt = *reinterpret_cast<const uint32_t*>(clB + OFF_CPCONT_CNT);
                if (cpLapCnt > 1024u) cpLapCnt = 0;
            }

            out->curCpIndex = (out->isLapRace && cpLapCnt <= cpRaceCnt)
                ? static_cast<int32_t>(cpLapCnt)
                : static_cast<int32_t>(cpRaceCnt);

            if (cpRaceCnt > 0u && IsCanonAddr(cpRacePtr)) {
                int32_t lastCp = cpRacePtr[cpRaceCnt - 1u];
                if (lastCp >= 0 && lastCp < 86400000) {
                    out->lastCpTimeMs = lastCp;
                }
            }

            // Score / PB / Split Reference
            void* innerA = *reinterpret_cast<void* const*>(plB + OFF_PL_INNER_A);
            if (IsCanonAddr(innerA)) {
                void* score = *reinterpret_cast<void* const*>(static_cast<const char*>(innerA) + OFF_PL_INNER_SCORE);
                if (IsCanonAddr(score) && *reinterpret_cast<const uint32_t*>(static_cast<const char*>(score) + OFF_SCORE_VALID) != 0) {
                    const char* scB = static_cast<const char*>(score);
                    int32_t bestT = *reinterpret_cast<const int32_t*>(scB + OFF_SCORE_BEST_TIME);
                    int32_t lastT = *reinterpret_cast<const int32_t*>(scB + OFF_SCORE_LAST_RACE_TIME);
                    int32_t lapsNbCp = *reinterpret_cast<const int32_t*>(scB + OFF_SCORE_LAPS_NB_CP);
                    if (out->totalCheckpoints <= 0 && lapsNbCp > 0 && lapsNbCp < 512) {
                        out->totalCheckpoints = lapsNbCp;
                    }

                    void* bestRaceObj = *reinterpret_cast<void* const*>(scB + OFF_SCORE_BEST_RACE);
                    void* prevRaceObj = *reinterpret_cast<void* const*>(scB + OFF_SCORE_PREV_RACE);

                    int32_t bestRefTime = -1;
                    int32_t bestCpRef = -1;
                    if (cpRaceCnt > 0u) {
                        SafeReadRaceResultCp(bestRaceObj, exeBase, exeEnd, cpRaceCnt - 1u, &bestRefTime, &bestCpRef);
                    } else {
                        SafeReadRaceResultCp(bestRaceObj, exeBase, exeEnd, 0u, &bestRefTime, nullptr);
                    }
                    out->bestRaceTimeMs = (bestRefTime > 0) ? bestRefTime : ((bestT > 0 && bestT < 86400000) ? bestT : -1);

                    int32_t prevRefTime = -1;
                    int32_t prevCpRef = -1;
                    if (cpRaceCnt > 0u) {
                        SafeReadRaceResultCp(prevRaceObj, exeBase, exeEnd, cpRaceCnt - 1u, &prevRefTime, &prevCpRef);
                    } else {
                        SafeReadRaceResultCp(prevRaceObj, exeBase, exeEnd, 0u, &prevRefTime, nullptr);
                    }
                    out->prevRaceTimeMs = (prevRefTime > 0) ? prevRefTime : ((lastT > 0 && lastT < 86400000) ? lastT : -1);

                    if (out->lastCpTimeMs >= 0) {
                        int32_t refCp = (bestCpRef > 0) ? bestCpRef : prevCpRef;
                        if (refCp > 0) {
                            out->hasSplitDelta = true;
                            out->lastCpDeltaMs = out->lastCpTimeMs - refCp;
                        }
                    }
                }
            }
        }

        const bool hasPlayer = IsCanonAddr(tmPlayer);
        out->valid = hasUiConfig || hasPlayer;
        const bool uiSeqPlaying = !hasUiConfig || (out->uiSequence == 0 || out->uiSequence == 1);
        const bool scoreNotForced = !hasUiConfig || (out->scoreTableVis != 4);
        const bool raceActive = !hasPlayer || (out->raceState == 0 || out->raceState == 1);
        out->isCleanRacing = out->valid &&
            (activeMenus == 0u) &&
            (inGameMenuFlags == 0u) &&
            uiSeqPlaying &&
            scoreNotForced &&
            raceActive;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::memset(out, 0, sizeof(*out));
        out->curLap = 1;
        out->totalLaps = 1;
        out->lastCpTimeMs = -1;
        out->bestRaceTimeMs = -1;
        out->prevRaceTimeMs = -1;
        out->authorTimeMs = -1;
        out->goldTimeMs = -1;
        out->silverTimeMs = -1;
        out->bronzeTimeMs = -1;
        return false;
    }
}

bool CheckPrologue(const char* name, uintptr_t addr, const uint8_t* expected, size_t len) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) == 0 ||
        mbi.State != MEM_COMMIT) {
        LOG("Prologue check failed for %s: unreadable address 0x%llX", name, static_cast<unsigned long long>(addr));
        return false;
    }
    if (memcmp(reinterpret_cast<const void*>(addr), expected, len) != 0) {
        const uint8_t* actual = reinterpret_cast<const uint8_t*>(addr);
        LOG("Prologue mismatch for %s at 0x%llX: got %02X %02X %02X %02X %02X %02X %02X %02X",
            name, static_cast<unsigned long long>(addr),
            actual[0], actual[1], actual[2], actual[3], actual[4], actual[5], actual[6], actual[7]);
        return false;
    }
    return true;
}

float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

float LenSq(const Vec3& v) {
    return v.x * v.x + v.y * v.y + v.z * v.z;
}

Vec3 Normalize(const Vec3& v, const Vec3& fallback = { 0.0f, 0.0f, 1.0f }) {
    float l2 = LenSq(v);
    if (l2 < 1e-8f) return fallback;
    float inv = 1.0f / std::sqrt(l2);
    return { v.x * inv, v.y * inv, v.z * inv };
}

Vec3 LerpVec(const Vec3& a, const Vec3& b, float t) {
    return {
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t
    };
}

struct Quat {
    float x, y, z, w;
};

Quat NormalizeQuat(const Quat& q) {
    float n2 = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    if (n2 < 1e-8f) return { 0.0f, 0.0f, 0.0f, 1.0f };
    float inv = 1.0f / std::sqrt(n2);
    return { q.x * inv, q.y * inv, q.z * inv, q.w * inv };
}

Quat MulQuat(const Quat& a, const Quat& b) {
    return {
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
    };
}

Vec3 RotateVec(const Quat& q, const Vec3& v) {
    Vec3 u{ q.x, q.y, q.z };
    Vec3 t = Cross(u, v) * 2.0f;
    return v + (t * q.w) + Cross(u, t);
}

std::mutex g_editorCamMutex;
bool       g_hasEditorCamFrame = false;
Vec3       g_lastEdCamLeft{ 1.0f, 0.0f, 0.0f };
Vec3       g_lastEdCamFwd{ 0.0f, 0.0f, 1.0f };

struct CamOverrideEntry {
    void* vp;
    void* cam;
    void* backup;
    GmIso4 origLoc;
    GmFrustum rawFrustum;
    uint32_t origFovRectEnable;
    GmFrustum effFrustum;
    GmFrustum vrFrustum;
    Vec3 anchorLeft;
    Vec3 anchorUp;
    Vec3 anchorDir;
    Vec3 anchorPos;
    Vec3 vrLeft;
    Vec3 vrUp;
    Vec3 vrDir;
    Vec3 vrPos;
    bool isMenuOverride;
    bool isEditorOverride;
    float editorScale;
    Vec3 recenterPos;
    float recenterYaw;
    bool hasSavedOrigPickRay;
    float origPickNdcX;
    float origPickNdcY;
    float origPickTanX;
    float origPickTanY;
    bool hasEditorWorldPick;
    Vec3 edOrigInOrig;
    Vec3 edDirInOrig;
    Vec3 edCtrlPosW;
    Vec3 edCtrlDirW;
};

constexpr int kMaxOverrideDepth = 32;
thread_local CamOverrideEntry t_stack[kMaxOverrideDepth];
thread_local int t_depth = 0;
thread_local int t_overlayDepth = 0;

void RestoreCamPickerOrigRay(void* cam, float ndcX, float ndcY, float tanX, float tanY) {
    if (!cam) return;
    void* camPicker = nullptr;
    if (SafeReadPtr(static_cast<const char*>(cam) + OFF_CAM_PICKER, &camPicker) && camPicker) {
        char* camPickerBase = static_cast<char*>(camPicker);
        SafeWriteFloat2(camPickerBase + OFF_PICKER_NDC,    ndcX, ndcY);
        SafeWriteFloat3(camPickerBase + OFF_PICKER_DIR,    tanX, tanY, 1.0f);
        SafeWriteFloat3(camPickerBase + OFF_PICKER_ORIGIN, 0.0f, 0.0f, 0.0f);
    }
}

void RestoreCameraEntryState(const CamOverrideEntry& e) {
    g_fnCamSetLoc(e.cam, &e.origLoc, 0);
    g_fnCamSetFrustum(e.cam, &e.rawFrustum);
    SafeWriteU32(static_cast<char*>(e.cam) + OFF_CAM_FOV_RECT_ENABLE, e.origFovRectEnable);
    if (e.hasSavedOrigPickRay) {
        RestoreCamPickerOrigRay(e.cam, e.origPickNdcX, e.origPickNdcY, e.origPickTanX, e.origPickTanY);
        if (e.isMenuOverride && !g_loggedCamPickerRestore.exchange(true, std::memory_order_relaxed)) {
            LOG("Restoring menu camPicker to origLoc ray on EndCamRender/Overlay boundaries");
        }
    } else if (e.isEditorOverride && e.hasEditorWorldPick) {
        void* camPicker = nullptr;
        if (SafeReadPtr(static_cast<const char*>(e.cam) + OFF_CAM_PICKER, &camPicker) && camPicker) {
            char* camPickerBase = static_cast<char*>(camPicker);
            SafeWriteFloat2(camPickerBase + OFF_PICKER_NDC,    0.0f, 0.0f);
            SafeWriteFloat3(camPickerBase + OFF_PICKER_ORIGIN, e.edOrigInOrig.x, e.edOrigInOrig.y, e.edOrigInOrig.z);
            SafeWriteFloat3(camPickerBase + OFF_PICKER_DIR,    e.edDirInOrig.x,  e.edDirInOrig.y,  e.edDirInOrig.z);
        }
    }
}

bool ComputeEditorCtrlWorldFrame(const CamOverrideEntry& entry,
                                 Vec3& outCtrlPosW, Vec3& outCtrlDirW, GmIso4& outCtrlLoc) {
    XrPosef aimPoseXR{};
    if (!OpenXRManager::Get().GetEditorWorldPickRay(aimPoseXR)) {
        return false;
    }

    Quat unyaw{ 0.0f, std::sin(-0.5f * entry.recenterYaw), 0.0f, std::cos(-0.5f * entry.recenterYaw) };
    Quat aimQ = NormalizeQuat({
        aimPoseXR.orientation.x, aimPoseXR.orientation.y,
        aimPoseXR.orientation.z, aimPoseXR.orientation.w
    });

    Vec3 relOrigXR = RotateVec(unyaw, {
        aimPoseXR.position.x - entry.recenterPos.x,
        aimPoseXR.position.y - entry.recenterPos.y,
        aimPoseXR.position.z - entry.recenterPos.z
    });
    Vec3 aimFwdXR  = RotateVec(aimQ, { 0.0f,  0.0f, -1.0f });
    Vec3 aimLeftXR = RotateVec(aimQ, { -1.0f, 0.0f,  0.0f });
    Vec3 aimUpXR   = RotateVec(aimQ, { 0.0f,  1.0f,  0.0f });

    Vec3 relFwdXR  = RotateVec(unyaw, aimFwdXR);
    Vec3 relLeftXR = RotateVec(unyaw, aimLeftXR);
    Vec3 relUpXR   = RotateVec(unyaw, aimUpXR);

    // OpenXR (+X Right, +Y Up, -Z Fwd) -> GameBox (+X Left, +Y Up, +Z Fwd)
    Vec3 pTM    = Vec3{ -relOrigXR.x, relOrigXR.y, -relOrigXR.z } * entry.editorScale;
    Vec3 fwdTM  = { -relFwdXR.x,  relFwdXR.y,  -relFwdXR.z };
    Vec3 leftTM = { -relLeftXR.x, relLeftXR.y, -relLeftXR.z };
    Vec3 upTM   = { -relUpXR.x,   relUpXR.y,   -relUpXR.z };

    auto toWorld = [&](const Vec3& vTM) -> Vec3 {
        return (entry.anchorLeft * vTM.x) + (entry.anchorUp * vTM.y) + (entry.anchorDir * vTM.z);
    };

    outCtrlPosW    = entry.anchorPos + toWorld(pTM);
    outCtrlDirW    = Normalize(toWorld(fwdTM),  entry.vrDir);
    Vec3 ctrlLeftW = Normalize(toWorld(leftTM), entry.vrLeft);
    Vec3 ctrlUpW   = Normalize(Cross(outCtrlDirW, ctrlLeftW), entry.vrUp);
    ctrlLeftW      = Normalize(Cross(ctrlUpW, outCtrlDirW), ctrlLeftW);

    // Store backed-up controller camera pose for Car Painter (0xA201B0) and direct tip/dir for Mesh Modeler (0xB502C0)
    Vec3 camPosW = outCtrlPosW - (outCtrlDirW * (0.05f * std::max(entry.editorScale, 0.05f)));
    outCtrlLoc.xx = ctrlLeftW.x; outCtrlLoc.xy = ctrlUpW.x; outCtrlLoc.xz = outCtrlDirW.x;
    outCtrlLoc.yx = ctrlLeftW.y; outCtrlLoc.yy = ctrlUpW.y; outCtrlLoc.yz = outCtrlDirW.y;
    outCtrlLoc.zx = ctrlLeftW.z; outCtrlLoc.zy = ctrlUpW.z; outCtrlLoc.zz = outCtrlDirW.z;
    outCtrlLoc.tx = camPosW.x;   outCtrlLoc.ty = camPosW.y;   outCtrlLoc.tz = camPosW.z;

    {
        std::lock_guard<std::mutex> lock(g_editorCtrlMutex);
        g_editorCtrlLoc = outCtrlLoc;
        g_editorCtrlPosW[0] = outCtrlPosW.x;
        g_editorCtrlPosW[1] = outCtrlPosW.y;
        g_editorCtrlPosW[2] = outCtrlPosW.z;
        g_hasEditorCtrlLoc = true;
        g_editorCtrlLocMs = GetTickCount64();
    }
    return true;
}

void SuppressVehicleHideInVR(void* camCtrl, void* outResult) {
    if (!OpenXRManager::Get().IsStereoOverrideActive() || !GameHooks::IsInRace()) {
        return;
    }

    // IMPORTANT: Never overwrite camCtrl + 0x80 (OFF_CAMCTRL_TARGET_ENT) — telemetry/cockpit anchoring need it!
    // Clearing hideFlag (+0x68) = 0 prevents car hiding cleanly on Trackmania Turbo.
    if (camCtrl) {
        uint32_t hideFlag = 0;
        void* pFlag = static_cast<char*>(camCtrl) + OFF_CAMCTRL_HIDE_FLAG;
        if (SafeReadU32(pFlag, &hideFlag) && hideFlag != 0u) {
            SafeWriteU32(pFlag, 0u);
            SafeWriteFloat(static_cast<char*>(camCtrl) + OFF_CAMCTRL_HIDE_DIST, -1.0f);
            if (!g_loggedPreventCarHide.exchange(true, std::memory_order_relaxed)) {
                LOG("Prevented VR car hiding on stunt/internal camera (camCtrl cleared hideFlag=%u)", hideFlag);
            }
        }
    }

    if (outResult) {
        uint32_t hideEnt = INVALID_ENTITY_ID;
        void* pEnt = static_cast<char*>(outResult) + OFF_CAMRES_HIDE_ENT;
        if (SafeReadU32(pEnt, &hideEnt) && hideEnt != INVALID_ENTITY_ID) {
            SafeWriteU32(pEnt, INVALID_ENTITY_ID);
            __try {
                *(static_cast<uint8_t*>(outResult) + OFF_CAMRES_HIDE_ENT_BYTE) = 0xFFu;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
            SafeWriteFloat(static_cast<char*>(outResult) + OFF_CAMRES_HIDE_DIST, -1.0f);
            if (!g_loggedPreventCarHide.exchange(true, std::memory_order_relaxed)) {
                LOG("Prevented VR car hiding on stunt/internal camera (camResult cleared entity 0x%08X)", hideEnt);
            }
        }
    }
}

void CaptureVehicleTelemetryFromCamCtrl(void* camCtrl, const GmIso4& loc) {
    RawVehicleVisData raw{};
    void* visModel = nullptr;
    void* solidModel = nullptr;
    if (!SafeReadVehicleVisSnapshot(camCtrl, &raw, &visModel, &solidModel)) {
        return;
    }

    char modelStem[64] = {};
    const char* modelSource = "none";
    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);
    ResolveLiveCarModelName(g_app.load(std::memory_order_relaxed),
                            visModel, solidModel, exeBase, exeSize,
                            modelStem, sizeof(modelStem), &modelSource);

    const ULONGLONG nowMs = GetTickCount64();
    LARGE_INTEGER nowQpc{}, freqQpc{};
    QueryPerformanceCounter(&nowQpc);
    QueryPerformanceFrequency(&freqQpc);

    float spd = std::isfinite(raw.speedMs) ? raw.speedMs : 0.0f;
    if (std::fabs(spd) < 0.01f) spd = 0.0f;
    const int dispKmh = static_cast<int>(std::lround(std::fabs(spd) * 3.6f));
    const int gear = std::clamp(static_cast<int>(raw.engineGear), 0, 8);
    const float rpm = std::isfinite(raw.engineRpm) ? std::clamp(raw.engineRpm, 0.0f, 25000.0f) : 0.0f;
    const float steer = std::isfinite(raw.inputSteer) ? std::clamp(raw.inputSteer, -1.0f, 1.0f) : 0.0f;
    const float gas = std::isfinite(raw.inputGas) ? std::clamp(raw.inputGas, 0.0f, 1.0f) : 0.0f;
    const float turboRatio = std::isfinite(raw.turboRatio) ? std::clamp(raw.turboRatio, 0.0f, 1.0f) : 0.0f;
    const float maxSlip = std::isfinite(raw.maxWheelSlip) ? std::clamp(raw.maxWheelSlip, 0.0f, 5.0f) : 0.0f;

    float cfgGForceStr = 0.0f;
    float cfgLookApexStr = 0.0f;
    {
        std::lock_guard<std::mutex> cfgLock(GetVRConfigMutex());
        const VRConfig& expCfg = GetVRConfig();
        cfgGForceStr = expCfg.gForceHeadStrength;
        cfgLookApexStr = expCfg.lookToApexStrength;
    }

    bool logNewModel = false;
    {
        std::lock_guard<std::mutex> lock(g_telemetryMutex);

        const Vec3 carLeftW = Normalize({ loc.xx, loc.yx, loc.zx }, { 1.0f, 0.0f, 0.0f });
        const Vec3 carUpW   = Normalize({ loc.xy, loc.yy, loc.zy }, { 0.0f, 1.0f, 0.0f });
        const Vec3 carDirW  = Normalize({ loc.xz, loc.yz, loc.zz }, { 0.0f, 0.0f, 1.0f });

        float angVel = g_vehicleTelemetry.carAngVelMag;
        float impactG = 0.0f;
        if (g_hasPrevDerivChassis && freqQpc.QuadPart > 0) {
            double dt = static_cast<double>(nowQpc.QuadPart - g_prevDerivQpc.QuadPart) / static_cast<double>(freqQpc.QuadPart);
            if (dt >= 0.005) {
                double effDt = (std::min)(dt, 0.10);
                // trace(R_prev^T * R_cur)
                float dotX = g_prevDerivChassis.xx * loc.xx + g_prevDerivChassis.yx * loc.yx + g_prevDerivChassis.zx * loc.zx;
                float dotY = g_prevDerivChassis.xy * loc.xy + g_prevDerivChassis.yy * loc.yy + g_prevDerivChassis.zy * loc.zy;
                float dotZ = g_prevDerivChassis.xz * loc.xz + g_prevDerivChassis.yz * loc.yz + g_prevDerivChassis.zz * loc.zz;
                float cosAngle = std::clamp(0.5f * (dotX + dotY + dotZ - 1.0f), -1.0f, 1.0f);
                float dAngle = std::acos(cosAngle);
                angVel = static_cast<float>(dAngle / effDt);
                if (!std::isfinite(angVel)) angVel = 0.0f;

                float decel = static_cast<float>((std::fabs(g_prevDerivSpeedMs) - std::fabs(spd)) / effDt);
                if (decel > 22.0f && std::fabs(g_prevDerivSpeedMs) > 6.0f) {
                    impactG = std::clamp((decel - 22.0f) / 60.0f, 0.0f, 1.0f);
                }

                // [EXP] Stereo-locked G-Force head motion & Look-to-Apex (computed once per telemetry update)
                const float invDt = static_cast<float>(1.0 / effDt);
                const Vec3 posVel{
                    (loc.tx - g_prevDerivChassis.tx) * invDt,
                    (loc.ty - g_prevDerivChassis.ty) * invDt,
                    (loc.tz - g_prevDerivChassis.tz) * invDt
                };
                const float velSq = LenSq(posVel);
                const bool velSane = std::isfinite(velSq) && velSq < (420.0f * 420.0f);

                float gLatTarget = 0.0f, gVertTarget = 0.0f, gLonTarget = 0.0f;
                if (velSane && g_hasPrevVelWorld && cfgGForceStr > 0.001f) {
                    const Vec3 dv{
                        posVel.x - g_prevVelWorld.x,
                        posVel.y - g_prevVelWorld.y,
                        posVel.z - g_prevVelWorld.z
                    };
                    if (LenSq(dv) < (45.0f * 45.0f)) {
                        const Vec3 accW{ dv.x * invDt, dv.y * invDt, dv.z * invDt };
                        const float accLat  = std::clamp(Dot(accW, carLeftW), -60.0f, 60.0f);
                        const float accVert = std::clamp(Dot(accW, carUpW),   -60.0f, 60.0f);
                        const float accLon  = std::clamp(Dot(accW, carDirW),  -60.0f, 60.0f);
                        const float gStr = std::clamp(cfgGForceStr, 0.0f, 1.0f);
                        gLatTarget  = std::clamp(-accLat  * 0.0016f * gStr, -0.055f, 0.055f);
                        gVertTarget = std::clamp(-accVert * 0.0012f * gStr, -0.035f, 0.035f);
                        gLonTarget  = std::clamp(-accLon  * 0.0014f * gStr, -0.045f, 0.045f);
                    }
                }
                if (velSane) {
                    g_prevVelWorld = posVel;
                    g_hasPrevVelWorld = true;
                } else {
                    g_hasPrevVelWorld = false;
                }

                float apexTarget = 0.0f;
                if (cfgLookApexStr > 0.001f) {
                    const float dotLeftDir = g_prevDerivChassis.xx * loc.xz +
                                             g_prevDerivChassis.yx * loc.yz +
                                             g_prevDerivChassis.zx * loc.zz;
                    const float turnLeftRate = std::clamp(dotLeftDir * invDt, -5.0f, 5.0f);
                    const float steerLeft = -steer;
                    const float speedKmhAbs = std::fabs(spd) * 3.6f;
                    const float speedFactor = std::clamp((speedKmhAbs - 15.0f) / 110.0f, 0.0f, 1.0f);
                    const float aStr = std::clamp(cfgLookApexStr, 0.0f, 1.0f);
                    apexTarget = std::clamp(
                        (0.45f * turnLeftRate * 0.18f + 0.55f * steerLeft * 0.24f) * speedFactor * aStr,
                        -0.26f, 0.26f);
                }

                const float gAlpha = 1.0f - std::exp(-static_cast<float>(effDt) * 12.0f);
                const float aAlpha = 1.0f - std::exp(-static_cast<float>(effDt) * 9.0f);
                g_smoothGForceLatM  += (gLatTarget  - g_smoothGForceLatM)  * gAlpha;
                g_smoothGForceVertM += (gVertTarget - g_smoothGForceVertM) * gAlpha;
                g_smoothGForceLonM  += (gLonTarget  - g_smoothGForceLonM)  * gAlpha;
                g_smoothLookToApexYaw += (apexTarget - g_smoothLookToApexYaw) * aAlpha;

                g_prevDerivChassis = loc;
                g_prevDerivSpeedMs = spd;
                g_prevDerivQpc = nowQpc;
            }
        } else {
            g_prevDerivChassis = loc;
            g_prevDerivSpeedMs = spd;
            g_prevDerivQpc = nowQpc;
            g_hasPrevDerivChassis = true;
            g_hasPrevVelWorld = false;
        }

        bool landedEdge = (g_prevWheelsContact == 0 && raw.wheelsContact > 0 && std::fabs(spd) > 3.0f);
        bool shiftedEdge = (g_prevEngineGear >= 0 && gear != g_prevEngineGear && std::fabs(spd) > 5.0f &&
                            (raw.wheelsContact > 0 || g_prevWheelsContact > 0));
        g_prevWheelsContact = raw.wheelsContact;
        g_prevEngineGear = gear;

        g_vehicleTelemetry.valid = true;
        g_vehicleTelemetry.speedMs = spd;
        g_vehicleTelemetry.displaySpeedKmh = dispKmh;
        g_vehicleTelemetry.inputSteer = steer;
        g_vehicleTelemetry.inputGas = gas;
        g_vehicleTelemetry.isBraking = raw.isBraking;
        g_vehicleTelemetry.engineRpm = rpm;
        g_vehicleTelemetry.engineGear = gear;
        g_vehicleTelemetry.isTurbo = raw.isTurbo;
        g_vehicleTelemetry.turboRatio = turboRatio;
        g_vehicleTelemetry.isSliding = raw.isSliding;
        g_vehicleTelemetry.wheelsContact = raw.wheelsContact;
        g_vehicleTelemetry.wheelsSkidding = raw.wheelsSkidding;
        g_vehicleTelemetry.maxWheelSlip = maxSlip;
        g_vehicleTelemetry.offRoadSurface = raw.offRoadSurface;
        g_vehicleTelemetry.primarySurfaceMat = raw.primarySurfaceMat;
        for (int wi = 0; wi < 4; ++wi) {
            g_vehicleTelemetry.wheels[wi] = raw.wheels[wi];
        }
        g_vehicleTelemetry.carAngVelMag = angVel;
        g_vehicleTelemetry.carImpactG = impactG;
        g_vehicleTelemetry.gForceLatM = g_smoothGForceLatM;
        g_vehicleTelemetry.gForceVertM = g_smoothGForceVertM;
        g_vehicleTelemetry.gForceLonM = g_smoothGForceLonM;
        g_vehicleTelemetry.lookToApexYawRad = g_smoothLookToApexYaw;
        g_vehicleTelemetry.justLanded = landedEdge;
        g_vehicleTelemetry.justShiftedGear = shiftedEdge;
        if (landedEdge) {
            g_vehicleTelemetry.lastLandMs = nowMs;
        }
        if (shiftedEdge) {
            g_vehicleTelemetry.lastShiftMs = nowMs;
        }
        if (impactG > 0.05f) {
            g_vehicleTelemetry.lastImpactMs = nowMs;
            g_vehicleTelemetry.lastImpactStrength = impactG;
        }
        if (_stricmp(g_vehicleTelemetry.carModelName, modelStem) != 0) {
            g_carModelVersion.fetch_add(1, std::memory_order_release);
        }
        snprintf(g_vehicleTelemetry.carModelName, sizeof(g_vehicleTelemetry.carModelName), "%s", modelStem);
        if (modelStem[0] != '\0' && _stricmp(g_lastLoggedCarModel, modelStem) != 0) {
            snprintf(g_lastLoggedCarModel, sizeof(g_lastLoggedCarModel), "%s", modelStem);
            logNewModel = true;
        }
        g_vehicleTelemetryMs = nowMs;
    }

    if (!g_loggedFirstTelemetry.exchange(true, std::memory_order_relaxed)) {
        LOG("Vehicle telemetry active (speed=%d km/h, rpm=%.0f, gear=%d, wheels=%d, model=%s, src=%s)",
            dispKmh, rpm, gear, raw.wheelsContact, modelStem[0] ? modelStem : "(default)", modelSource);
    } else if (logNewModel) {
        LOG("Detected live 3D car model: %s (src=%s)", modelStem, modelSource);
    }
}

void CaptureCarChassisFromCamCtrl(void* camCtrl) {
    GmIso4 loc{};
    if (!SafeReadTargetChassis(camCtrl, &loc)) return;

    const float* f = &loc.xx;
    for (int i = 0; i < 12; ++i) {
        if (!std::isfinite(f[i])) return;
    }

    const float lenL2 = loc.xx * loc.xx + loc.yx * loc.yx + loc.zx * loc.zx;
    const float lenU2 = loc.xy * loc.xy + loc.yy * loc.yy + loc.zy * loc.zy;
    const float lenD2 = loc.xz * loc.xz + loc.yz * loc.yz + loc.zz * loc.zz;
    if (lenL2 < 0.25f || lenL2 > 4.0f ||
        lenU2 < 0.25f || lenU2 > 4.0f ||
        lenD2 < 0.25f || lenD2 > 4.0f) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_chassisMutex);
        g_carChassis = loc;
        g_carChassisMs = GetTickCount64();
    }

    if (GameHooks::IsInRace()) {
        CaptureVehicleTelemetryFromCamCtrl(camCtrl, loc);
    }

    if (!g_loggedFirstChassis.exchange(true, std::memory_order_relaxed)) {
        LOG("Captured car chassis transform (AsyncState+0x14): pos=(%.2f, %.2f, %.2f)",
            loc.tx, loc.ty, loc.tz);
    }
}

bool IsEditorTestDriveActive(void* pg, void* ed) {
    if (!pg || !ed) return false;
    return g_lastRaceCamSeq.load(std::memory_order_relaxed) > g_lastEditorCamSeq.load(std::memory_order_relaxed);
}

void __fastcall Hooked_VehicleInternalUpdate(void* camCtrl, void* /*edx*/, void* timeCtx) {
    g_lastRaceCamSeq.store(g_camTickSeq.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    g_origVehicleInternalUpdate(camCtrl, timeCtx);
    CaptureCarChassisFromCamCtrl(camCtrl);
    SuppressVehicleHideInVR(camCtrl, nullptr);
}

void __fastcall Hooked_TrackManiaRaceUpdate(void* camCtrl, void* /*edx*/, void* timeCtx) {
    g_lastRaceCamSeq.store(g_camTickSeq.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    g_origTrackManiaRaceUpdate(camCtrl, timeCtx);
    CaptureCarChassisFromCamCtrl(camCtrl);
    SuppressVehicleHideInVR(camCtrl, nullptr);
}

void __fastcall Hooked_TrackManiaRace2Update(void* camCtrl, void* /*edx*/, void* timeCtx) {
    g_lastRaceCamSeq.store(g_camTickSeq.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    g_origTrackManiaRace2Update(camCtrl, timeCtx);
    CaptureCarChassisFromCamCtrl(camCtrl);
    SuppressVehicleHideInVR(camCtrl, nullptr);
}

void __fastcall Hooked_TrackManiaRace3Update(void* camCtrl, void* /*edx*/, void* timeCtx) {
    g_lastRaceCamSeq.store(g_camTickSeq.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    g_origTrackManiaRace3Update(camCtrl, timeCtx);
    CaptureCarChassisFromCamCtrl(camCtrl);
    SuppressVehicleHideInVR(camCtrl, nullptr);
}

struct Mat3 {
    float m[3][3]; // Row-major acting on column vectors: col0=+X(Left), col1=+Y(Up), col2=+Z(Fwd)
};

Mat3 Mat3Identity() {
    return { { {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f} } };
}

Mat3 Mat3FromIso(const GmIso4& iso) {
    return { { {iso.xx, iso.xy, iso.xz}, {iso.yx, iso.yy, iso.yz}, {iso.zx, iso.zy, iso.zz} } };
}

Mat3 Mat3FromColumns(const Vec3& c0, const Vec3& c1, const Vec3& c2) {
    return { { {c0.x, c1.x, c2.x}, {c0.y, c1.y, c2.y}, {c0.z, c1.z, c2.z} } };
}

Mat3 Mat3FromQuat(const Quat& qIn) {
    const Quat q = NormalizeQuat(qIn);
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    return { {
        { 1.0f - 2.0f * (yy + zz), 2.0f * (xy - wz),        2.0f * (xz + wy) },
        { 2.0f * (xy + wz),        1.0f - 2.0f * (xx + zz), 2.0f * (yz - wx) },
        { 2.0f * (xz - wy),        2.0f * (yz + wx),        1.0f - 2.0f * (xx + yy) }
    } };
}

Mat3 Mat3Transpose(const Mat3& a) {
    return { {
        { a.m[0][0], a.m[1][0], a.m[2][0] },
        { a.m[0][1], a.m[1][1], a.m[2][1] },
        { a.m[0][2], a.m[1][2], a.m[2][2] }
    } };
}

Mat3 MulMat3(const Mat3& a, const Mat3& b) {
    Mat3 r{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        }
    }
    return r;
}

Vec3 MulMat3Vec(const Mat3& a, const Vec3& v) {
    return {
        a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z,
        a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z,
        a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z
    };
}

GmIso4 MakeIso(const Mat3& r, const Vec3& t) {
    return {
        r.m[0][0], r.m[0][1], r.m[0][2],
        r.m[1][0], r.m[1][1], r.m[1][2],
        r.m[2][0], r.m[2][1], r.m[2][2],
        t.x, t.y, t.z
    };
}

GmIso4 MulIso(const GmIso4& a, const GmIso4& b) {
    const Mat3 ra = Mat3FromIso(a);
    const Mat3 rb = Mat3FromIso(b);
    const Vec3 ta{ a.tx, a.ty, a.tz };
    const Vec3 tb{ b.tx, b.ty, b.tz };
    return MakeIso(MulMat3(ra, rb), MulMat3Vec(ra, tb) + ta);
}

GmIso4 InverseRigidIso(const GmIso4& a) {
    const Mat3 rt = Mat3Transpose(Mat3FromIso(a));
    const Vec3 t{ -a.tx, -a.ty, -a.tz };
    return MakeIso(rt, MulMat3Vec(rt, t));
}

bool IsIsoFinite(const GmIso4& a) {
    const float* p = &a.xx;
    for (int i = 0; i < 12; ++i) {
        if (!std::isfinite(p[i])) return false;
    }
    return true;
}

Quat ShortestArcQuat(const Vec3& fromIn, const Vec3& toIn) {
    const Vec3 f = Normalize(fromIn, { 0.0f, 0.0f, 1.0f });
    const Vec3 t = Normalize(toIn, { 0.0f, 0.0f, 1.0f });
    const float d = std::clamp(Dot(f, t), -1.0f, 1.0f);
    if (d > 0.99995f) return { 0.0f, 0.0f, 0.0f, 1.0f };
    if (d < -0.99995f) {
        Vec3 ortho = Cross({ 1.0f, 0.0f, 0.0f }, f);
        if (LenSq(ortho) < 1e-4f) ortho = Cross({ 0.0f, 1.0f, 0.0f }, f);
        ortho = Normalize(ortho, { 0.0f, 1.0f, 0.0f });
        return { ortho.x, ortho.y, ortho.z, 0.0f };
    }
    const Vec3 c = Cross(f, t);
    return NormalizeQuat({ c.x, c.y, c.z, 1.0f + d });
}

int __fastcall Hooked_GetCameraResult(void* camCtrl, void* /*edx*/, void* outResult) {
    int ret = g_origGetCameraResult(camCtrl, outResult);
    if (camCtrl && OpenXRManager::Get().IsStereoOverrideActive() && GameHooks::IsInRace()) {
        CaptureCarChassisFromCamCtrl(camCtrl);
        SuppressVehicleHideInVR(camCtrl, outResult);
    }
    return ret;
}

GmNat2* __fastcall Hooked_GetSwapChainTargetSize(void* vp, void* /*edx*/, GmNat2* outSize) {
    GmNat2* ret = g_origGetSwapChainTargetSize(vp, outSize);
    uint32_t vrW = 0, vrH = 0;
    if (ret && OpenXRManager::Get().GetDesiredRenderSize(vrW, vrH)) {
        if (!g_loggedResOverride.exchange(true, std::memory_order_relaxed)) {
            LOG("Overriding Trackmania Turbo SwapChainTargetSize %ux%u -> %ux%u (native VR resolution)",
                ret->x, ret->y, vrW, vrH);
        }
        ret->x = vrW;
        ret->y = vrH;
    }
    return ret;
}

bool SafeReadHasCtrlPlayer(void* app, uintptr_t exeBase, uintptr_t exeSize, bool* outHasCtrl, bool* outHasGui) {
    if (outHasCtrl) *outHasCtrl = false;
    if (outHasGui) *outHasGui = false;
    if (!IsCanonAddr(app) || exeBase == 0 || exeSize == 0) return false;
    const uintptr_t exeEnd = exeBase + exeSize;
    __try {
        const char* appB = static_cast<const char*>(app);
        void* pg = *reinterpret_cast<void* const*>(appB + OFF_APP_CURRENT_PLAYGROUND);
        if (!HasExeVtable(pg, exeBase, exeEnd)) return false;
        const char* pgB = static_cast<const char*>(pg);
        void* const* termsPtr = *reinterpret_cast<void* const* const*>(pgB + OFF_PG_TERMINALS_PTR);
        uint32_t termsCnt = *reinterpret_cast<const uint32_t*>(pgB + OFF_PG_TERMINALS_CNT);
        if (!IsCanonAddr(termsPtr) || termsCnt == 0 || termsCnt >= 64u) return false;
        void* term = termsPtr[0];
        if (!HasExeVtable(term, exeBase, exeEnd)) return false;
        const char* termB = static_cast<const char*>(term);
        void* ctrlP = *reinterpret_cast<void* const*>(termB + OFF_TERM_CTRL_PLAYER);
        void* guiP  = *reinterpret_cast<void* const*>(termB + OFF_TERM_GUI_PLAYER);
        if (outHasCtrl) *outHasCtrl = IsCanonAddr(ctrlP);
        if (outHasGui)  *outHasGui  = IsCanonAddr(guiP);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void UpdateTabletopReplayStateFromApp(void* app, bool inRace, bool hasActiveMenus, int edKind) {
    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);
    bool isSpecOrReplay = false;
    if (edKind == EDITOR_MEDIATRACKER && !hasActiveMenus) {
        isSpecOrReplay = true;
    } else if (inRace && !hasActiveMenus && app && exeBase != 0 && exeSize != 0) {
        bool hasCtrl = true;
        bool hasGui = false;
        if (SafeReadHasCtrlPlayer(app, exeBase, exeSize, &hasCtrl, &hasGui)) {
            if (!hasCtrl) {
                isSpecOrReplay = true;
            }
        }
    }

    bool enableTabletop = false;
    {
        std::lock_guard<std::mutex> lock(GetVRConfigMutex());
        enableTabletop = GetVRConfig().enableTabletopReplay;
    }

    bool cockpitOverride = false;
    {
        std::lock_guard<std::mutex> lock(g_tabletopMutex);
        if (!isSpecOrReplay || !enableTabletop) {
            g_tabletopCockpitOverride = false;
            g_tabletopHasSmoothTarget = false;
        }
        cockpitOverride = g_tabletopCockpitOverride;
    }

    g_cachedIsSpectatorOrReplay.store(isSpecOrReplay, std::memory_order_relaxed);
    g_cachedTabletopActive.store(enableTabletop && isSpecOrReplay && !cockpitOverride, std::memory_order_relaxed);
}

void UpdateEditorStateFromApp(void* app) {
    void* pg = nullptr;
    void* ed = nullptr;
    uint32_t menus = 0;
    if (!SafeReadEditorHeader(app, &pg, &ed, &menus)) {
        return;
    }

    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);

    int kind = EDITOR_NONE;
    char clsName[96] = {};
    if (ed != nullptr) {
        if (!SafeClassifyEditor(ed, exeBase, exeSize, &kind, clsName, sizeof(clsName))) {
            kind = EDITOR_OTHER;
        }
    }

    if (ed == nullptr) {
        g_lastEditorCamSeq.store(0, std::memory_order_relaxed);
        g_lastRaceCamSeq.store(0, std::memory_order_relaxed);
    }

    const bool testDrive = IsEditorTestDriveActive(pg, ed);
    const bool inEditor = (ed != nullptr && kind != EDITOR_NONE && !testDrive);

    bool hasMenus = false;
    {
        std::lock_guard<std::mutex> lock(g_editorStateMutex);
        uint32_t baselineMenus = 0;
        if (ed == nullptr || kind == EDITOR_NONE) {
            g_editorBaselinePtr = nullptr;
            g_editorBaselineMenus = 0;
            baselineMenus = 0;
        } else {
            if (ed != g_editorBaselinePtr) {
                g_editorBaselinePtr = ed;
                if (kind == EDITOR_MAP) {
                    g_editorBaselineMenus = 0;
                } else {
                    g_editorBaselineMenus = (std::min)(menus, 1u);
                }
            } else if (menus < g_editorBaselineMenus) {
                g_editorBaselineMenus = menus;
            }
            baselineMenus = g_editorBaselineMenus;
        }
        hasMenus = (ed != nullptr && kind != EDITOR_NONE) ? (menus > baselineMenus) : (menus != 0);

        g_cachedEditorKind.store(inEditor ? kind : EDITOR_NONE, std::memory_order_relaxed);
        g_cachedInEditor.store(inEditor, std::memory_order_relaxed);
        g_cachedHasActiveMenus.store(hasMenus, std::memory_order_relaxed);
        snprintf(g_cachedEditorClassName, sizeof(g_cachedEditorClassName), "%s", clsName);
        if (inEditor != g_prevLoggedInEditor ||
            kind != g_prevLoggedEditorKind ||
            std::strcmp(clsName, g_prevLoggedEditorClass) != 0 ||
            hasMenus != g_prevLoggedEditorHasMenu) {
            g_prevLoggedInEditor = inEditor;
            g_prevLoggedEditorKind = kind;
            snprintf(g_prevLoggedEditorClass, sizeof(g_prevLoggedEditorClass), "%s", clsName);
            g_prevLoggedEditorHasMenu = hasMenus;
            LOG("Editor state changed: inEditor=%d kind=%d class='%s' activeMenus=%u modal=%d testDrive=%d pg=%p",
                inEditor ? 1 : 0, kind, clsName[0] ? clsName : "(none)", menus, hasMenus ? 1 : 0, testDrive ? 1 : 0, pg);
        }
    }
    const bool inRaceNow = (pg != nullptr && menus == 0 && (ed == nullptr || testDrive));
    UpdateTabletopReplayStateFromApp(app, inRaceNow, hasMenus, inEditor ? kind : EDITOR_NONE);
}

void __fastcall Hooked_EditorOrbitalUpdate(void* camCtrl, void* /*edx*/, void* timeCtx) {
    g_lastEditorCamSeq.store(g_camTickSeq.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    g_origEditorOrbitalUpdate(camCtrl, timeCtx);
    if (!camCtrl || !OpenXRManager::Get().IsStereoOverrideActive() || !GameHooks::IsInEditor()) {
        return;
    }

    EditorCameraDelta delta{};
    if (!OpenXRManager::Get().ConsumeEditorCameraDelta(delta) || !delta.hasInput) {
        return;
    }

    char* base = static_cast<char*>(camCtrl);
    float vAngle = 0.0f, hAngle = 0.0f, dist = 0.0f;
    float target[3] = {};
    if (!SafeReadFloat(base + OFF_EDORB_VANGLE, &vAngle) ||
        !SafeReadFloat(base + OFF_EDORB_HANGLE, &hAngle) ||
        !SafeReadFloat(base + OFF_EDORB_DIST, &dist) ||
        !SafeReadFloat3(base + OFF_EDORB_TARGET_X, target)) {
        return;
    }
    if (!std::isfinite(vAngle) || !std::isfinite(hAngle) || !std::isfinite(dist) ||
        !std::isfinite(target[0]) || !std::isfinite(target[1]) || !std::isfinite(target[2])) {
        return;
    }

    const int edKind = GameHooks::GetEditorKind();
    const bool isFineEditor = (edKind == EDITOR_ITEM_VEHICLE);

    hAngle += delta.orbitYaw;
    vAngle = std::clamp(vAngle + delta.orbitPitch, -1.52f, 1.52f);
    if (std::isfinite(delta.zoomScale) && delta.zoomScale > 0.05f) {
        dist = std::clamp(dist * delta.zoomScale, isFineEditor ? 0.35f : 2.0f, isFineEditor ? 150.0f : 900.0f);
    }

    if (isFineEditor && delta.resetPan) {
        target[0] = 0.0f;
        target[1] = 0.0f;
        target[2] = 0.0f;
    } else if (std::fabs(delta.panRight) > 1e-5f || std::fabs(delta.panFwd) > 1e-5f || std::fabs(delta.panUp) > 1e-5f) {
        Vec3 camLeft{ 1.0f, 0.0f, 0.0f };
        Vec3 camFwd{ 0.0f, 0.0f, 1.0f };
        bool hasBasis = false;
        {
            std::lock_guard<std::mutex> lock(g_editorCamMutex);
            if (g_hasEditorCamFrame) {
                camLeft = g_lastEdCamLeft;
                camFwd  = g_lastEdCamFwd;
                hasBasis = true;
            }
        }
        Vec3 fwdXZ = Normalize({ camFwd.x, 0.0f, camFwd.z }, { 0.0f, 0.0f, 1.0f });
        Vec3 rightXZ = Normalize({ -camLeft.x, 0.0f, -camLeft.z }, { -1.0f, 0.0f, 0.0f });
        if (!hasBasis) {
            fwdXZ = { -std::sin(hAngle), 0.0f, std::cos(hAngle) };
            Vec3 worldUp{ 0.0f, 1.0f, 0.0f };
            rightXZ = Normalize(Cross(fwdXZ, worldUp), { 1.0f, 0.0f, 0.0f });
        }
        const float span = isFineEditor
            ? std::clamp(dist * 0.55f, 0.25f, 80.0f)
            : std::clamp(dist * 0.65f, 4.0f, 350.0f);
        target[0] += rightXZ.x * (delta.panRight * span) + fwdXZ.x * (delta.panFwd * span);
        target[1] += delta.panUp * span;
        target[2] += rightXZ.z * (delta.panRight * span) + fwdXZ.z * (delta.panFwd * span);
        target[1] = std::clamp(target[1], -50.0f, 600.0f);
    }

    SafeWriteFloat(base + OFF_EDORB_VANGLE, vAngle);
    SafeWriteFloat(base + OFF_EDORB_HANGLE, hAngle);
    SafeWriteFloat(base + OFF_EDORB_DIST, dist);
    SafeWriteFloat3(base + OFF_EDORB_TARGET_X, target[0], target[1], target[2]);
    if (!g_loggedFirstEditorOrbital.exchange(true, std::memory_order_relaxed)) {
        LOG("EditorOrbital VR camera control active (kind=%d, dist=%.2f, h=%.2f, v=%.2f)",
            edKind, dist, hAngle, vAngle);
    }

    if (g_fnEditorOrbitalComputeLoc) {
        g_fnEditorOrbitalComputeLoc(camCtrl);
    }
}

void __fastcall Hooked_Orbital3dUpdate(void* camCtrl, void* /*edx*/, void* timeCtx) {
    g_lastEditorCamSeq.store(g_camTickSeq.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    if (camCtrl && OpenXRManager::Get().IsStereoOverrideActive() && GameHooks::IsInEditor()) {
        EditorCameraDelta delta{};
        if (OpenXRManager::Get().ConsumeEditorCameraDelta(delta) && delta.hasInput) {
            constexpr float kPi = 3.1415926536f;
            constexpr float kHalfPi = 1.5707963268f;
            char* base = static_cast<char*>(camCtrl);
            float radius = 0.0f, lat = 0.0f, lon = 0.0f;
            if (SafeReadFloat(base + OFF_ORB3D_RADIUS, &radius) &&
                SafeReadFloat(base + OFF_ORB3D_LATITUDE, &lat) &&
                SafeReadFloat(base + OFF_ORB3D_LONGITUDE, &lon) &&
                std::isfinite(radius) && std::isfinite(lat) && std::isfinite(lon) &&
                radius > 0.05f) {
                float radMin = 0.7f, radMax = 40.0f;
                SafeReadFloat(base + OFF_ORB3D_RAD_MIN, &radMin);
                SafeReadFloat(base + OFF_ORB3D_RAD_MAX, &radMax);
                const float effRadMin = (std::isfinite(radMin) && radMin > 0.1f)
                    ? std::clamp(std::min(radMin, 0.70f), 0.45f, 2.0f) : 0.65f;
                const float effRadMax = (std::isfinite(radMax) && radMax > effRadMin && radMax < 500.0f)
                    ? radMax : 40.0f;

                float latMin = -0.15f, latMax = 0.95f;
                SafeReadFloat(base + OFF_ORB3D_LAT_MIN, &latMin);
                SafeReadFloat(base + OFF_ORB3D_LAT_MAX, &latMax);
                if (!std::isfinite(latMin) || !std::isfinite(latMax) || latMax <= latMin) {
                    latMin = -0.15f;
                    latMax = 0.95f;
                }

                // Orbital3d stores Longitude in PI half-turns [-1, 1] and Latitude in PI/2 units
                lon += delta.orbitYaw / kPi;
                lat  = std::clamp(lat + delta.orbitPitch / kHalfPi, latMin, latMax);
                if (std::isfinite(delta.zoomScale) && delta.zoomScale > 0.05f) {
                    radius = std::clamp(radius * delta.zoomScale, effRadMin, effRadMax);
                }
                SafeWriteFloat(base + OFF_ORB3D_RADIUS, radius);
                SafeWriteFloat(base + OFF_ORB3D_LATITUDE, lat);
                SafeWriteFloat(base + OFF_ORB3D_LONGITUDE, lon);
                if (!g_loggedFirstOrbital3d.exchange(true, std::memory_order_relaxed)) {
                    LOG("Orbital3d VR camera control active (r=%.2f, lat=%.2f, lon=%.2f)", radius, lat, lon);
                }

                float pan[3] = {};
                if (SafeReadFloat3(base + OFF_ORB3D_PAN_X, pan) &&
                    std::isfinite(pan[0]) && std::isfinite(pan[1]) && std::isfinite(pan[2])) {
                    if (delta.resetPan) {
                        SafeWriteFloat3(base + OFF_ORB3D_PAN_X, 0.0f, 0.0f, 0.0f);
                    } else if (std::fabs(delta.panRight) > 1e-5f ||
                               std::fabs(delta.panFwd) > 1e-5f ||
                               std::fabs(delta.panUp) > 1e-5f) {
                        Vec3 camLeft{ 1.0f, 0.0f, 0.0f };
                        Vec3 camFwd{ 0.0f, 0.0f, 1.0f };
                        bool hasBasis = false;
                        {
                            std::lock_guard<std::mutex> lock(g_editorCamMutex);
                            if (g_hasEditorCamFrame) {
                                camLeft = g_lastEdCamLeft;
                                camFwd  = g_lastEdCamFwd;
                                hasBasis = true;
                            }
                        }
                        Vec3 fwdXZ = Normalize({ camFwd.x, 0.0f, camFwd.z }, { 0.0f, 0.0f, 1.0f });
                        Vec3 rightXZ = Normalize({ -camLeft.x, 0.0f, -camLeft.z }, { -1.0f, 0.0f, 0.0f });
                        if (!hasBasis) {
                            const float lonRad = lon * kPi;
                            fwdXZ = { -std::sin(lonRad), 0.0f, std::cos(lonRad) };
                            rightXZ = Normalize(Cross(fwdXZ, { 0.0f, 1.0f, 0.0f }), { 1.0f, 0.0f, 0.0f });
                        }
                        const float span = std::clamp(radius * 0.50f, 0.8f, 6.0f);
                        pan[0] = std::clamp(pan[0] + rightXZ.x * (delta.panRight * span) + fwdXZ.x * (delta.panFwd * span), -4.5f, 4.5f);
                        pan[1] = std::clamp(pan[1] + delta.panUp * span, -1.2f, 2.5f);
                        pan[2] = std::clamp(pan[2] + rightXZ.z * (delta.panRight * span) + fwdXZ.z * (delta.panFwd * span), -4.5f, 4.5f);
                        SafeWriteFloat3(base + OFF_ORB3D_PAN_X, pan[0], pan[1], pan[2]);
                    }
                }
            }
        }
    }
    g_origOrbital3dUpdate(camCtrl, timeCtx);
}

void __fastcall Hooked_HeavyUpdate(void* app, void* /*edx*/) {
    g_app.store(app, std::memory_order_relaxed);
    UpdateEditorStateFromApp(app);

    g_origHeavyUpdate(app);
    UpdateEditorStateFromApp(app);
}

void __fastcall Hooked_RenderOverlaysInner(void* vp, void* /*edx*/, void* overlays, uint32_t count, uint32_t layerAfter3D, void* a4) {
    const int prevDepth = t_overlayDepth;
    ScopedIntGuard overlayGuard(t_overlayDepth);

    if (layerAfter3D == 1 && prevDepth == 0 && t_rearMirrorPass) {
        OpenXRManager::Get().CaptureRearMirrorFromBackBuffer();
        return;
    }

    if (layerAfter3D == 1 && prevDepth == 0 && t_dualEyeActive && t_dualEyePass == 0 &&
        OpenXRManager::Get().WasDualEyeLeftWorldRendered()) {
        if (!OpenXRManager::Get().IsDualEyeLeftCaptured()) {
            OpenXRManager::Get().CaptureDualEyeLeftFromBackBuffer();
        }
        return;
    }

    if (layerAfter3D == 1 && prevDepth == 0 && !GameHooks::IsInRace() &&
        !OpenXRManager::Get().IsEditorWorldPickActive()) {
        if (g_hasLastMenuOrigPick && g_lastMenuPickCam && (GetTickCount64() - g_lastMenuOrigPickMs) < 250) {
            RestoreCamPickerOrigRay(g_lastMenuPickCam,
                                    g_lastMenuOrigPickNdcX, g_lastMenuOrigPickNdcY,
                                    g_lastMenuOrigPickTanX, g_lastMenuOrigPickTanY);
        }
    }

    if (layerAfter3D == 1 && prevDepth == 0 && OpenXRManager::Get().ShouldSeparateUI()) {
        OpenXRManager::UIOverlayCaptureState cap{};
        bool active = OpenXRManager::Get().BeginUIOverlayCapture(cap);
        g_origRenderOverlaysInner(vp, overlays, count, layerAfter3D, a4);
        if (active) {
            OpenXRManager::Get().EndUIOverlayCapture(cap);
        }
        return;
    }
    g_origRenderOverlaysInner(vp, overlays, count, layerAfter3D, a4);
}

void LogMenuCamIfChanged(const GmFrustum& rawF, const GmFrustum& effF,
                         uint32_t fovRectEn, const float fovRect[4], const float vpRect[4],
                         float dirY, float leftY) {
    bool shouldLog = false;
    {
        std::lock_guard<std::mutex> lock(g_diagMutex);
        if (!g_hasMenuDiag ||
            fovRectEn != g_prevFovRectEn ||
            std::fabs(effF.farZ - g_prevMenuFarZ) > 1.0f ||
            std::fabs(rawF.tanLeft   - g_prevRawL) > 0.03f ||
            std::fabs(rawF.tanRight  - g_prevRawR) > 0.03f ||
            std::fabs(rawF.tanBottom - g_prevRawB) > 0.03f ||
            std::fabs(rawF.tanTop    - g_prevRawT) > 0.03f ||
            std::fabs(effF.tanLeft   - g_prevEffL) > 0.03f ||
            std::fabs(effF.tanRight  - g_prevEffR) > 0.03f ||
            std::fabs(effF.tanBottom - g_prevEffB) > 0.03f ||
            std::fabs(effF.tanTop    - g_prevEffT) > 0.03f) {
            g_hasMenuDiag = true;
            g_prevFovRectEn = fovRectEn;
            g_prevMenuFarZ = effF.farZ;
            g_prevRawL = rawF.tanLeft;   g_prevRawR = rawF.tanRight;
            g_prevRawB = rawF.tanBottom; g_prevRawT = rawF.tanTop;
            g_prevEffL = effF.tanLeft;   g_prevEffR = effF.tanRight;
            g_prevEffB = effF.tanBottom; g_prevEffT = effF.tanTop;
            shouldLog = true;
        }
    }
    if (shouldLog) {
        LOG("MenuCam: raw=(%.3f,%.3f,%.3f,%.3f) eff=(%.3f,%.3f,%.3f,%.3f) "
            "fovRectEn=%u fovRect=(%.2f,%.2f,%.2f,%.2f) vpRect=(%.2f,%.2f,%.2f,%.2f) "
            "near=%.3f far=%.1f dirY=%.3f leftY=%.3f",
            rawF.tanLeft, rawF.tanRight, rawF.tanBottom, rawF.tanTop,
            effF.tanLeft, effF.tanRight, effF.tanBottom, effF.tanTop,
            fovRectEn,
            fovRect[0], fovRect[1], fovRect[2], fovRect[3],
            vpRect[0], vpRect[1], vpRect[2], vpRect[3],
            effF.nearZ, effF.farZ, dirY, leftY);
    }
}

void __fastcall Hooked_BeginCamRender(void* vp, void* /*edx*/, void* cam, void* backup) {
    // Never override 3D Manialink / overlay cameras rendered onto the UI quad
    if (t_overlayDepth > 0 || !vp || !cam) {
        g_origBeginCamRender(vp, cam, backup);
        return;
    }

    // Skip cubemap / environment reflection passes (directly on CHmsViewport + 0x664 in TM Turbo)
    {
        uint32_t face = 0xFFFFFFFFu;
        if (SafeReadU32(static_cast<const char*>(vp) + OFF_VP_CUBEMAP_FACE, &face) && face < 6u) {
            g_origBeginCamRender(vp, cam, backup);
            return;
        }
    }

    // Read 3D HUD/overlay flag; Menu/HUD overlay cameras are skipped, while the Map Editor
    // full-screen perspective block-preview overlay camera (farZ >= 100) must use stereo VR pose.
    uint32_t isOverlay3d = 0;
    SafeReadU32(static_cast<const char*>(cam) + OFF_CAM_IS_OVERLAY_3D, &isOverlay3d);

    // Capture original camera state BEFORE calling g_origBeginCamRender so
    // rawFrustum vs effFrustum (FovRect) and InvLoc inside renderState stay exact.
    uint32_t origFovRectEnable = 0;
    SafeReadU32(static_cast<const char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, &origFovRectEnable);

    GmFrustum effFrustum{};
    g_fnCamGetFrustum(cam, &effFrustum);
    GmFrustum rawFrustum = effFrustum;
    if (origFovRectEnable != 0) {
        SafeWriteU32(static_cast<char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, 0);
        g_fnCamGetFrustum(cam, &rawFrustum);
        SafeWriteU32(static_cast<char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, origFovRectEnable);
    }

    if (effFrustum.isOrtho != 0 || effFrustum.farZ < 10.0f) {
        g_origBeginCamRender(vp, cam, backup);
        return;
    }

    GmIso4* pLoc = g_fnCamGetLoc(cam);
    if (!pLoc) {
        g_origBeginCamRender(vp, cam, backup);
        return;
    }
    GmIso4 origLoc = *pLoc;

    float vpRect[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
    if (!SafeReadCamViewportRect(cam, vpRect) ||
        !std::isfinite(vpRect[0]) || !std::isfinite(vpRect[1]) ||
        !std::isfinite(vpRect[2]) || !std::isfinite(vpRect[3])) {
        vpRect[0] = -1.0f; vpRect[1] = -1.0f; vpRect[2] = 1.0f; vpRect[3] = 1.0f;
    }

    float fovRect[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
    if (!SafeReadFloat4(static_cast<const char*>(cam) + OFF_CAM_FOV_RECT, fovRect) ||
        !std::isfinite(fovRect[0]) || !std::isfinite(fovRect[1]) ||
        !std::isfinite(fovRect[2]) || !std::isfinite(fovRect[3])) {
        fovRect[0] = -1.0f; fovRect[1] = -1.0f; fovRect[2] = 1.0f; fovRect[3] = 1.0f;
    }

    VRConfig cfg;
    {
        std::lock_guard<std::mutex> lock(GetVRConfigMutex());
        cfg = GetVRConfig();
    }

    const bool fullScreenVp = (vpRect[2] - vpRect[0]) >= 1.8f && (vpRect[3] - vpRect[1]) >= 1.8f;
    if (void* app = g_app.load(std::memory_order_relaxed)) {
        UpdateEditorStateFromApp(app);
    }
    const bool inRace = GameHooks::IsInRace();
    const int editorKind = inRace ? EDITOR_NONE : GameHooks::GetEditorKind();
    const bool inEditor = !inRace && (editorKind != EDITOR_NONE) && cfg.enableEditorVR;
    const bool inMenu = !inRace && !inEditor;

    if (isOverlay3d != 0) {
        const bool allowEditor3dOverlay =
            inEditor && effFrustum.isOrtho == 0 && effFrustum.farZ >= 100.0f && fullScreenVp;
        if (!allowEditor3dOverlay) {
            if (!inRace && !g_loggedOverlay3dMenuCam.exchange(true, std::memory_order_relaxed)) {
                LOG("Secondary MenuCam (isOverlay3d=%u): ortho=%u near=%.3f far=%.1f eff=(%.3f,%.3f,%.3f,%.3f)",
                    isOverlay3d, effFrustum.isOrtho, effFrustum.nearZ, effFrustum.farZ,
                    effFrustum.tanLeft, effFrustum.tanRight, effFrustum.tanBottom, effFrustum.tanTop);
            }
            g_origBeginCamRender(vp, cam, backup);
            return;
        }
        if (!g_loggedEditorOverlay3dCam.exchange(true, std::memory_order_relaxed)) {
            LOG("Overriding Editor 3D block/cursor overlay cam (isOverlay3d=%u, near=%.3f, far=%.1f)",
                isOverlay3d, effFrustum.nearZ, effFrustum.farZ);
        }
    }

    if (inMenu) {
        if (effFrustum.farZ >= 100.0f && fullScreenVp) {
            const float spanX = effFrustum.tanRight - effFrustum.tanLeft;
            const float spanY = effFrustum.tanTop - effFrustum.tanBottom;
            if (std::isfinite(effFrustum.tanLeft) && std::isfinite(effFrustum.tanRight) &&
                std::isfinite(effFrustum.tanBottom) && std::isfinite(effFrustum.tanTop) &&
                spanX > 0.1f && spanY > 0.1f) {
                const float aspect = spanX / spanY;
                if (aspect >= 1.2f && aspect <= 2.4f) {
                    const ULONGLONG nowMs = GetTickCount64();
                    if (g_lastMenuPickCam == nullptr || (nowMs - g_lastMenuPickCamMs) > 1000 || cam == g_lastMenuPickCam) {
                        OpenXRManager::Get().UpdateMenuCameraFrustum(
                            effFrustum.tanLeft, effFrustum.tanRight,
                            effFrustum.tanBottom, effFrustum.tanTop);
                    }
                }
            }
            const Vec3 origLeft = Normalize({ origLoc.xx, origLoc.yx, origLoc.zx }, { 1.0f, 0.0f, 0.0f });
            const Vec3 origDir  = Normalize({ origLoc.xz, origLoc.yz, origLoc.zz }, { 0.0f, 0.0f, 1.0f });
            LogMenuCamIfChanged(rawFrustum, effFrustum, origFovRectEnable, fovRect, vpRect,
                                origDir.y, origLeft.y);
        } else if (effFrustum.farZ >= 10.0f) {
            if (!g_loggedSecondaryMenuCam.exchange(true, std::memory_order_relaxed)) {
                LOG("Secondary MenuCam (fullScreen=%d, far=%.1f): vpRect=(%.2f,%.2f,%.2f,%.2f) eff=(%.3f,%.3f,%.3f,%.3f)",
                    fullScreenVp ? 1 : 0, effFrustum.farZ,
                    vpRect[0], vpRect[1], vpRect[2], vpRect[3],
                    effFrustum.tanLeft, effFrustum.tanRight, effFrustum.tanBottom, effFrustum.tanTop);
            }
            if (!fullScreenVp) {
                g_origBeginCamRender(vp, cam, backup);
                return;
            }
        }
    } else if (inRace || inEditor) {
        if (!fullScreenVp) {
            g_origBeginCamRender(vp, cam, backup);
            return;
        }
    }

    if (t_rearMirrorPass) {
        if (!inRace || !fullScreenVp) {
            g_origBeginCamRender(vp, cam, backup);
            return;
        }
        GmIso4 chassis{};
        bool chassisFresh = false;
        {
            std::lock_guard<std::mutex> lock(g_chassisMutex);
            if (g_carChassisMs != 0 && (GetTickCount64() - g_carChassisMs) < 250) {
                chassis = g_carChassis;
                chassisFresh = true;
            }
        }
        if (!chassisFresh || !OpenXRManager::Get().IsStereoOverrideActive()) {
            g_origBeginCamRender(vp, cam, backup);
            return;
        }

        const Vec3 carLeft = Normalize({ chassis.xx, chassis.yx, chassis.zx }, { 1.0f, 0.0f, 0.0f });
        const Vec3 carUp   = Normalize({ chassis.xy, chassis.yy, chassis.zy }, { 0.0f, 1.0f, 0.0f });
        const Vec3 carDir  = Normalize({ chassis.xz, chassis.yz, chassis.zz }, { 0.0f, 0.0f, 1.0f });
        const Vec3 carPos  = { chassis.tx, chassis.ty, chassis.tz };

        constexpr float kMirrorDeg2Rad = 0.0174532925f;
        const float pitchRad = std::clamp(cfg.mirrorCamPitchDeg, -30.0f, 30.0f) * kMirrorDeg2Rad;
        Vec3 mirDir  = Normalize((carDir * -std::cos(pitchRad)) + (carUp * std::sin(pitchRad)), { 0.0f, 0.0f, -1.0f });
        Vec3 mirLeft = Normalize({ -carLeft.x, -carLeft.y, -carLeft.z }, { -1.0f, 0.0f, 0.0f });
        Vec3 mirUp   = Normalize(Cross(mirDir, mirLeft), carUp);
        mirLeft      = Normalize(Cross(mirUp, mirDir), mirLeft);
        const float camX = std::clamp(cfg.mirrorCamOffX, -1.5f, 1.5f);
        const float camY = std::clamp(cfg.mirrorCamOffY, -1.2f, 2.5f);
        const float camZ = std::clamp(cfg.mirrorCamOffZ, -3.5f, 2.5f);
        const Vec3 mirPos = carPos
            + (carLeft * (-camX))
            + (carUp   * (cfg.cockpitHeight + 0.42f + camY))
            + (carDir  * (-0.55f + camZ));

        GmIso4 mirLoc{};
        mirLoc.xx = mirLeft.x; mirLoc.xy = mirUp.x; mirLoc.xz = mirDir.x;
        mirLoc.yx = mirLeft.y; mirLoc.yy = mirUp.y; mirLoc.yz = mirDir.y;
        mirLoc.zx = mirLeft.z; mirLoc.zy = mirUp.z; mirLoc.zz = mirDir.z;
        mirLoc.tx = mirPos.x;  mirLoc.ty = mirPos.y;  mirLoc.tz = mirPos.z;

        GmFrustum mirFrustum = rawFrustum;
        mirFrustum.isOrtho   = 0;
        mirFrustum.tanLeft   = -0.680f;
        mirFrustum.tanRight  =  0.680f;
        mirFrustum.tanBottom = -0.255f;
        mirFrustum.tanTop    =  0.255f;
        mirFrustum.nearZ     =  0.25f;

        if (t_depth >= kMaxOverrideDepth) {
            g_origBeginCamRender(vp, cam, backup);
            return;
        }
        t_stack[t_depth++] = {
            vp, cam, backup,
            origLoc, rawFrustum, origFovRectEnable,
            effFrustum, mirFrustum,
            mirLeft, mirUp, mirDir, mirPos,
            mirLeft, mirUp, mirDir, mirPos,
            false, false, 1.0f,
            { 0.0f, 0.0f, 0.0f }, 0.0f,
            false, 0.0f, 0.0f, 0.0f, 0.0f,
            false, {}, {}, {}, {}
        };

        g_fnCamSetLoc(cam, &mirLoc, 0);
        g_fnCamSetFrustum(cam, &mirFrustum);
        SafeWriteU32(static_cast<char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, 0);
        g_origBeginCamRender(vp, cam, backup);
        g_fnCamSetFrustum(cam, &mirFrustum);
        SafeWriteU32(static_cast<char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, 0);

        if (!g_loggedFirstRearMirror.exchange(true, std::memory_order_relaxed)) {
            LOG("First [EXP] Virtual 3D Rearview Mirror render pass active (pos=(%.2f,%.2f,%.2f))",
                mirPos.x, mirPos.y, mirPos.z);
        }
        return;
    }

    if (isOverlay3d == 0 && fullScreenVp) {
        g_lastSceneZMode.store(2u, std::memory_order_relaxed);
        g_lastSceneNearZ.store(rawFrustum.nearZ, std::memory_order_relaxed);
        g_lastSceneFarZ.store(rawFrustum.farZ, std::memory_order_relaxed);
        if (std::isfinite(origLoc.tx) && std::isfinite(origLoc.ty) && std::isfinite(origLoc.tz)) {
            g_lastWorldCamX.store(origLoc.tx, std::memory_order_relaxed);
            g_lastWorldCamY.store(origLoc.ty, std::memory_order_relaxed);
            g_lastWorldCamZ.store(origLoc.tz, std::memory_order_relaxed);
            g_lastWorldCamValid.store(true, std::memory_order_relaxed);
        }
    }

    OpenXRManager::Get().NotifyWorldRendered();

    if (!OpenXRManager::Get().IsStereoOverrideActive()) {
        g_origBeginCamRender(vp, cam, backup);
        return;
    }

    uint32_t eyeIdx = 0;
    XrPosef eyePose{};
    XrFovf eyeFov{};
    XrVector3f headPos{};
    XrVector3f recenterPos{};
    float recenterYaw = 0.0f;
    if (!OpenXRManager::Get().GetEyeRenderData(eyeIdx, eyePose, eyeFov, headPos, recenterPos, recenterYaw)) {
        g_origBeginCamRender(vp, cam, backup);
        return;
    }

    const bool inTabletop = cfg.enableTabletopReplay && GameHooks::IsTabletopDioramaActive();
    float effScale = inEditor
        ? (cfg.worldScale * (editorKind == EDITOR_MAP ? cfg.editorMapWorldScale : 1.0f))
        : cfg.worldScale;
    if (inTabletop) {
        effScale = cfg.worldScale * std::clamp(cfg.tabletopReplayScale, 2.0f, 40.0f);
    }

    GmIso4 baseLoc = origLoc;
    float baseLat = 0.0f;
    float baseHeight = 0.0f;
    float baseFwd = 0.0f;

    GmIso4 cachedChassis{};
    bool cachedChassisFresh = false;
    if (inRace || inTabletop) {
        std::lock_guard<std::mutex> lock(g_chassisMutex);
        if (g_carChassisMs != 0 && (GetTickCount64() - g_carChassisMs) < 250) {
            cachedChassis = g_carChassis;
            cachedChassisFresh = true;
        }
    }

    if (inTabletop) {
        baseLoc = cachedChassisFresh ? cachedChassis : origLoc;
    } else if (inRace && cfg.presetIndex >= 0 && cfg.presetIndex <= 3) {
        if (cachedChassisFresh) {
            baseLoc = cachedChassis;
            if (cfg.presetIndex == 0) { // Cockpit LHD
                baseLat = cfg.cockpitLateral;
                baseHeight = cfg.cockpitHeight;
                baseFwd = cfg.cockpitForward;
            } else if (cfg.presetIndex == 1) { // Cockpit RHD
                baseLat = -cfg.cockpitLateral;
                baseHeight = cfg.cockpitHeight;
                baseFwd = cfg.cockpitForward;
            } else if (cfg.presetIndex == 2) { // Cockpit Center
                baseLat = 0.0f;
                baseHeight = cfg.cockpitHeight;
                baseFwd = cfg.cockpitForward;
            } else { // Hood / Bonnet
                baseLat = 0.0f;
                baseHeight = cfg.hoodHeight;
                baseFwd = cfg.hoodForward;
            }
        }
    }

    Vec3 carLeft = Normalize({ baseLoc.xx, baseLoc.yx, baseLoc.zx }, { 1.0f, 0.0f, 0.0f });
    Vec3 carUp   = Normalize({ baseLoc.xy, baseLoc.yy, baseLoc.zy }, { 0.0f, 1.0f, 0.0f });
    Vec3 carDir  = Normalize({ baseLoc.xz, baseLoc.yz, baseLoc.zz }, { 0.0f, 0.0f, 1.0f });
    Vec3 carPos  = { baseLoc.tx, baseLoc.ty, baseLoc.tz };

    Vec3 anchorLeft = carLeft;
    Vec3 anchorUp   = carUp;
    Vec3 anchorDir  = carDir;
    Vec3 seatPos    = carPos;

    if (inTabletop) {
        const Vec3 worldUp{ 0.0f, 1.0f, 0.0f };
        Vec3 flatBaseDir = Normalize({ carDir.x, 0.0f, carDir.z }, { 0.0f, 0.0f, 1.0f });
        Vec3 flatBaseLeft = Normalize(Cross(worldUp, flatBaseDir), { 1.0f, 0.0f, 0.0f });

        float panX = 0.0f, panY = 0.0f, panZ = 0.0f, yaw = 0.0f, pitch = -0.48f;
        Vec3 tableFocus = carPos;
        {
            std::lock_guard<std::mutex> lock(g_tabletopMutex);
            panX = g_tabletopPan[0];
            panY = g_tabletopPan[1];
            panZ = g_tabletopPan[2];
            yaw  = g_tabletopYaw;
            pitch = g_tabletopPitch;

            const ULONGLONG nowMs = GetTickCount64();
            if (cachedChassisFresh) {
                const float dx = carPos.x - g_tabletopSmoothTarget[0];
                const float dy = carPos.y - g_tabletopSmoothTarget[1];
                const float dz = carPos.z - g_tabletopSmoothTarget[2];
                const float distSq = dx * dx + dy * dy + dz * dz;
                if (!g_tabletopHasSmoothTarget || distSq > 625.0f) {
                    g_tabletopSmoothTarget[0] = carPos.x;
                    g_tabletopSmoothTarget[1] = carPos.y;
                    g_tabletopSmoothTarget[2] = carPos.z;
                    g_tabletopHasSmoothTarget = true;
                } else if (nowMs != g_tabletopLastFrameMs) {
                    const float dt = (g_tabletopLastFrameMs != 0 && nowMs > g_tabletopLastFrameMs)
                        ? std::clamp(static_cast<float>(nowMs - g_tabletopLastFrameMs) / 1000.0f, 0.001f, 0.05f)
                        : 0.011f;
                    const float alpha = 1.0f - std::exp(-5.0f * dt);
                    g_tabletopSmoothTarget[0] += dx * alpha;
                    g_tabletopSmoothTarget[1] += dy * alpha;
                    g_tabletopSmoothTarget[2] += dz * alpha;
                }
                g_tabletopLastFrameMs = nowMs;
                tableFocus = { g_tabletopSmoothTarget[0], g_tabletopSmoothTarget[1], g_tabletopSmoothTarget[2] };
            } else {
                tableFocus = carPos + flatBaseDir * (1.35f * effScale);
            }
        }

        const float cy = std::cos(yaw);
        const float sy = std::sin(yaw);
        const Vec3 yawDir  = Normalize((flatBaseDir * cy) + (flatBaseLeft * sy), flatBaseDir);
        const Vec3 yawLeft = Normalize(Cross(worldUp, yawDir), flatBaseLeft);

        const float cp = std::cos(pitch);
        const float sp = std::sin(pitch);
        anchorDir  = Normalize((yawDir * cp) + (worldUp * sp), yawDir);
        anchorLeft = yawLeft;
        anchorUp   = Normalize(Cross(anchorDir, anchorLeft), worldUp);

        seatPos = tableFocus
                + (yawLeft * (-panX))
                + (worldUp * panY)
                + (yawDir  * panZ)
                - (anchorDir * (1.20f * effScale));

        if (!g_loggedFirstTabletop.exchange(true, std::memory_order_relaxed)) {
            LOG("First Tabletop Diorama VR Replay active (scale=%.1fx, chassisFresh=%d)",
                effScale, cachedChassisFresh ? 1 : 0);
        }
    } else {
        if (!inRace) {
            Vec3 refUp{ 0.0f, 1.0f, 0.0f };
            Vec3 flatLeft = Cross(refUp, carDir);
            if (LenSq(flatLeft) > 1e-4f) {
                anchorDir  = carDir;
                anchorLeft = Normalize(flatLeft, carLeft);
                anchorUp   = Normalize(Cross(anchorDir, anchorLeft), carUp);
            }
        } else if (cfg.horizonLock > 0.001f) {
            Vec3 flatDir{ carDir.x, 0.0f, carDir.z };
            float flatLen = std::sqrt(LenSq(flatDir));
            if (flatLen > 0.1f && carUp.y > 0.05f) {
                float upFactor = std::clamp((carUp.y - 0.05f) / 0.45f, 0.0f, 1.0f);
                float dirFactor = std::clamp((flatLen - 0.1f) / 0.3f, 0.0f, 1.0f);
                float effLock = cfg.horizonLock * dirFactor * upFactor;

                Vec3 horizDir{ flatDir.x / flatLen, 0.0f, flatDir.z / flatLen };
                Vec3 horizUp{ 0.0f, 1.0f, 0.0f };
                anchorDir = Normalize(LerpVec(carDir, horizDir, effLock), carDir);
                anchorUp  = Normalize(LerpVec(carUp, horizUp, effLock), carUp);
                Vec3 crossL = Cross(anchorUp, anchorDir);
                if (LenSq(crossL) > 1e-4f) {
                    anchorLeft = Normalize(crossL, carLeft);
                    anchorUp   = Normalize(Cross(anchorDir, anchorLeft), carUp);
                } else {
                    anchorLeft = carLeft;
                    anchorUp   = carUp;
                    anchorDir  = carDir;
                }
            }
        }

        float gLat = 0.0f, gVert = 0.0f, gLon = 0.0f, apexYaw = 0.0f;
        if (inRace && !inEditor && cfg.presetIndex >= 0 && cfg.presetIndex <= 3 &&
            (cfg.gForceHeadStrength > 0.001f || cfg.lookToApexStrength > 0.001f)) {
            std::lock_guard<std::mutex> lock(g_telemetryMutex);
            if (g_vehicleTelemetry.valid && g_vehicleTelemetryMs != 0 &&
                (GetTickCount64() - g_vehicleTelemetryMs) < 250) {
                if (cfg.gForceHeadStrength > 0.001f) {
                    gLat  = g_vehicleTelemetry.gForceLatM;
                    gVert = g_vehicleTelemetry.gForceVertM;
                    gLon  = g_vehicleTelemetry.gForceLonM;
                }
                if (cfg.lookToApexStrength > 0.001f) {
                    apexYaw = g_vehicleTelemetry.lookToApexYawRad;
                }
            }
        }

        if (std::fabs(apexYaw) > 1e-4f) {
            const float cA = std::cos(apexYaw);
            const float sA = std::sin(apexYaw);
            const Vec3 oldDir  = anchorDir;
            const Vec3 oldLeft = anchorLeft;
            anchorDir  = Normalize((oldDir * cA) + (oldLeft * sA), oldDir);
            anchorLeft = Normalize(Cross(anchorUp, anchorDir), oldLeft);
        }

        seatPos = inRace
            ? (carPos + (carLeft * (baseLat - cfg.offsetX + gLat)) +
                        (carUp   * (baseHeight + cfg.offsetY + gVert)) +
                        (carDir  * (baseFwd + cfg.offsetZ + gLon)))
            : carPos;
    }

    // Seated recenter rotation around +Y in OpenXR space
    Quat unyaw{ 0.0f, std::sin(-0.5f * recenterYaw), 0.0f, std::cos(-0.5f * recenterYaw) };
    Vec3 relPosXR{};
    if (inRace || inEditor) {
        // Scale IPD around center head position in OpenXR tracking space
        Vec3 scaledEyeXR{
            headPos.x + (eyePose.position.x - headPos.x) * cfg.ipdScale,
            headPos.y + (eyePose.position.y - headPos.y) * cfg.ipdScale,
            headPos.z + (eyePose.position.z - headPos.z) * cfg.ipdScale
        };
        relPosXR = RotateVec(unyaw, {
            scaledEyeXR.x - recenterPos.x,
            scaledEyeXR.y - recenterPos.y,
            scaledEyeXR.z - recenterPos.z
        });
    } else {
        // Pin Menu head-center to origLoc.t (zero recenter translation drift against
        // near-camera 3D panels) and scale pure eye IPD to match D=3.6m UI quad stereo.
        constexpr float kMenuIpdScale = 0.15f;
        Vec3 eyeOnlyXR{
            (eyePose.position.x - headPos.x) * cfg.ipdScale * kMenuIpdScale,
            (eyePose.position.y - headPos.y) * cfg.ipdScale * kMenuIpdScale,
            (eyePose.position.z - headPos.z) * cfg.ipdScale * kMenuIpdScale
        };
        relPosXR = RotateVec(unyaw, eyeOnlyXR);
    }

    Quat eyeQ = NormalizeQuat({
        eyePose.orientation.x, eyePose.orientation.y, eyePose.orientation.z, eyePose.orientation.w
    });
    Quat relQuatXR = NormalizeQuat(MulQuat(unyaw, eyeQ));

    // Convert OpenXR (+X Right, +Y Up, -Z Fwd) -> GameBox (+X Left, +Y Up, +Z Fwd)
    Vec3 pTM = Vec3{ -relPosXR.x, relPosXR.y, -relPosXR.z } * effScale;
    Quat qTM = NormalizeQuat({ -relQuatXR.x, relQuatXR.y, -relQuatXR.z, relQuatXR.w });

    Vec3 worldPos = seatPos + (anchorLeft * pTM.x) + (anchorUp * pTM.y) + (anchorDir * pTM.z);

    Vec3 localLeft = RotateVec(qTM, { 1.0f, 0.0f, 0.0f });
    Vec3 localUp   = RotateVec(qTM, { 0.0f, 1.0f, 0.0f });
    Vec3 localDir  = RotateVec(qTM, { 0.0f, 0.0f, 1.0f });

    Vec3 worldLeft = Normalize((anchorLeft * localLeft.x) + (anchorUp * localLeft.y) + (anchorDir * localLeft.z), anchorLeft);
    Vec3 worldUp   = Normalize((anchorLeft * localUp.x)   + (anchorUp * localUp.y)   + (anchorDir * localUp.z),   anchorUp);
    Vec3 worldDir  = Normalize((anchorLeft * localDir.x)  + (anchorUp * localDir.y)  + (anchorDir * localDir.z),  anchorDir);

    if (inEditor) {
        std::lock_guard<std::mutex> lock(g_editorCamMutex);
        g_lastEdCamLeft = anchorLeft;
        g_lastEdCamFwd  = anchorDir;
        g_hasEditorCamFrame = true;
    }

    GmIso4 vrLoc{};
    vrLoc.xx = worldLeft.x; vrLoc.xy = worldUp.x; vrLoc.xz = worldDir.x;
    vrLoc.yx = worldLeft.y; vrLoc.yy = worldUp.y; vrLoc.yz = worldDir.y;
    vrLoc.zx = worldLeft.z; vrLoc.zy = worldUp.z; vrLoc.zz = worldDir.z;
    vrLoc.tx = worldPos.x;  vrLoc.ty = worldPos.y;  vrLoc.tz = worldPos.z;

    GmFrustum vrFrustum = rawFrustum;
    vrFrustum.isOrtho   = 0;
    // GameBox view space has +X = Left and ShaderProj (0x5EB080) negates X into D3D11 NDC:
    // D3D11 right edge (+1) maps to viewX/viewZ = tanLeft (-tan(angleRight)),
    // D3D11 left  edge (-1) maps to viewX/viewZ = tanRight (-tan(angleLeft)).
    vrFrustum.tanLeft   = -std::tan(eyeFov.angleRight);
    vrFrustum.tanRight  = -std::tan(eyeFov.angleLeft);
    vrFrustum.tanBottom = std::tan(eyeFov.angleDown);
    vrFrustum.tanTop    = std::tan(eyeFov.angleUp);
    vrFrustum.nearZ     = inTabletop
        ? std::clamp(cfg.nearZ * std::sqrt(std::clamp(cfg.tabletopReplayScale, 1.0f, 40.0f)), 0.05f, 1.0f)
        : std::clamp(cfg.nearZ, 0.01f, 0.5f);

    if (t_depth >= kMaxOverrideDepth) {
        uint32_t warnIdx = g_leakedStackLogCount.fetch_add(1, std::memory_order_relaxed);
        if (warnIdx < 5 || (warnIdx % 300) == 0) {
            LOG("WARNING: CamOverride stack full (%d/%d); skipping VR override for cam=%p",
                t_depth, kMaxOverrideDepth, cam);
        }
        g_origBeginCamRender(vp, cam, backup);
        return;
    }

    t_stack[t_depth++] = {
        vp, cam, backup,
        origLoc, rawFrustum, origFovRectEnable,
        effFrustum, vrFrustum,
        anchorLeft, anchorUp, anchorDir, seatPos,
        worldLeft, worldUp, worldDir, worldPos,
        inMenu, inEditor, effScale,
        { recenterPos.x, recenterPos.y, recenterPos.z }, recenterYaw,
        false, 0.0f, 0.0f, 0.0f, 0.0f,
        false, {}, {}, {}, {}
    };

    if (inEditor && isOverlay3d == 0 &&
        editorKind == EDITOR_ITEM_VEHICLE &&
        OpenXRManager::Get().IsEditorWorldPickActive()) {
        Vec3 unusedPosW{}, unusedDirW{};
        GmIso4 unusedLoc{};
        ComputeEditorCtrlWorldFrame(t_stack[t_depth - 1], unusedPosW, unusedDirW, unusedLoc);
    }

    // Apply VR pose/frustum BEFORE BeginCamRender so renderState+0x824/0x854 receive vrInvLoc
    g_fnCamSetLoc(cam, &vrLoc, 0);
    g_fnCamSetFrustum(cam, &vrFrustum);
    SafeWriteU32(static_cast<char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, 0);

    g_origBeginCamRender(vp, cam, backup);

    // Re-apply frustum & FovRectEnable=0 after BeginCamRender so 0x5D1070 aspect scaling cannot distort OpenXR FOV
    g_fnCamSetFrustum(cam, &vrFrustum);
    SafeWriteU32(static_cast<char*>(cam) + OFF_CAM_FOV_RECT_ENABLE, 0);

    if (isOverlay3d == 0 && fullScreenVp) {
        g_lastSceneZMode.store(2u, std::memory_order_relaxed);
        g_lastSceneNearZ.store(vrFrustum.nearZ, std::memory_order_relaxed);
        g_lastSceneFarZ.store(vrFrustum.farZ, std::memory_order_relaxed);
        if (std::isfinite(seatPos.x) && std::isfinite(seatPos.y) && std::isfinite(seatPos.z)) {
            g_lastWorldCamX.store(seatPos.x, std::memory_order_relaxed);
            g_lastWorldCamY.store(seatPos.y, std::memory_order_relaxed);
            g_lastWorldCamZ.store(seatPos.z, std::memory_order_relaxed);
            g_lastWorldCamValid.store(true, std::memory_order_relaxed);
        }
    }

    if (inRace) {
        if (!g_loggedFirstOverrideRace.exchange(true, std::memory_order_relaxed)) {
            LOG("First 6DoF VR stereo camera override applied (mode=Race, eye=%u, near=%.3f, far=%.1f)",
                eyeIdx, rawFrustum.nearZ, rawFrustum.farZ);
        }
    } else if (inEditor) {
        if (!g_loggedFirstOverrideEditor.exchange(true, std::memory_order_relaxed)) {
            LOG("First 6DoF VR stereo camera override applied (mode=Editor, kind=%d, scale=%.2f, eye=%u, near=%.3f, far=%.1f)",
                editorKind, effScale, eyeIdx, rawFrustum.nearZ, rawFrustum.farZ);
        }
    } else {
        if (!g_loggedFirstOverrideMenu.exchange(true, std::memory_order_relaxed)) {
            LOG("First 6DoF VR stereo camera override applied (mode=Menu, eye=%u, near=%.3f, far=%.1f)",
                eyeIdx, rawFrustum.nearZ, rawFrustum.farZ);
        }
    }

    OpenXRManager::Get().NotifyEyeRendered(eyeIdx);
}

void __fastcall Hooked_EndCamRender(void* vp, void* /*edx*/, void* cam, void* backup) {
    g_origEndCamRender(vp, cam, backup);

    CamOverrideEntry popped{};
    bool found = false;
    if (t_depth > 0 && t_stack[t_depth - 1].cam == cam && t_stack[t_depth - 1].vp == vp) {
        popped = t_stack[--t_depth];
        found = true;
    } else if (t_depth > 0) {
        // Fallback linear scan if nested out of order
        for (int i = t_depth - 1; i >= 0; --i) {
            if (t_stack[i].cam == cam && t_stack[i].vp == vp) {
                popped = t_stack[i];
                for (int j = i; j < t_depth - 1; ++j) t_stack[j] = t_stack[j + 1];
                --t_depth;
                found = true;
                break;
            }
        }
    }

    if (found) {
        if (popped.isEditorOverride && popped.hasEditorWorldPick && vp) {
            void* vpPicker = nullptr;
            if (SafeReadPtr(static_cast<const char*>(vp) + OFF_VP_PICKER, &vpPicker) && vpPicker) {
                uint32_t hasHit = 0;
                float hitW[3] = {};
                if (SafeReadPickerHit(vpPicker, &hasHit, hitW) && hasHit != 0 &&
                    std::isfinite(hitW[0]) && std::isfinite(hitW[1]) && std::isfinite(hitW[2])) {
                    Vec3 d{
                        hitW[0] - popped.edCtrlPosW.x,
                        hitW[1] - popped.edCtrlPosW.y,
                        hitW[2] - popped.edCtrlPosW.z
                    };
                    float distW = std::sqrt(LenSq(d));
                    if (std::isfinite(distW)) {
                        float distXR = distW / std::max(popped.editorScale, 0.001f);
                        OpenXRManager::Get().ReportEditorWorldPickHit(true, distXR);
                    } else {
                        OpenXRManager::Get().ReportEditorWorldPickHit(false, 0.0f);
                    }
                } else {
                    OpenXRManager::Get().ReportEditorWorldPickHit(false, 0.0f);
                }
            }
        }
        RestoreCameraEntryState(popped);
    }
}

void ApplyMenuDecouplePickRay(CamOverrideEntry* entry, void* cam, void* vp, void* vpPicker,
                              bool updateMenuFrustum) {
    float origPickNDC[2] = {};
    if (!SafeReadFloat2(static_cast<const char*>(vp) + OFF_VP_PICK_NDC, origPickNDC) ||
        !std::isfinite(origPickNDC[0]) || !std::isfinite(origPickNDC[1])) {
        return;
    }

    const float effSpanX = entry->effFrustum.tanRight - entry->effFrustum.tanLeft;
    const float effSpanY = entry->effFrustum.tanTop   - entry->effFrustum.tanBottom;
    const float vrSpanX  = entry->vrFrustum.tanRight  - entry->vrFrustum.tanLeft;
    const float vrSpanY  = entry->vrFrustum.tanTop    - entry->vrFrustum.tanBottom;
    if (!std::isfinite(effSpanX) || !std::isfinite(effSpanY) ||
        !std::isfinite(vrSpanX)  || !std::isfinite(vrSpanY)  ||
        effSpanX <= 1e-4f || effSpanY <= 1e-4f ||
        vrSpanX  <= 1e-4f || vrSpanY  <= 1e-4f) {
        return;
    }

    const float origTanX = entry->effFrustum.tanLeft   + 0.5f * (origPickNDC[0] + 1.0f) * effSpanX;
    const float origTanY = entry->effFrustum.tanBottom + 0.5f * (origPickNDC[1] + 1.0f) * effSpanY;

    const ULONGLONG nowMs = GetTickCount64();
    g_lastMenuPickCam = cam;
    g_lastMenuPickCamMs = nowMs;
    if (updateMenuFrustum) {
        OpenXRManager::Get().UpdateMenuCameraFrustum(
            entry->effFrustum.tanLeft, entry->effFrustum.tanRight,
            entry->effFrustum.tanBottom, entry->effFrustum.tanTop);
    }

    entry->hasSavedOrigPickRay = true;
    entry->hasEditorWorldPick = false;
    entry->origPickNdcX = origPickNDC[0];
    entry->origPickNdcY = origPickNDC[1];
    entry->origPickTanX = origTanX;
    entry->origPickTanY = origTanY;

    g_hasLastMenuOrigPick = true;
    g_lastMenuOrigPickNdcX = origPickNDC[0];
    g_lastMenuOrigPickNdcY = origPickNDC[1];
    g_lastMenuOrigPickTanX = origTanX;
    g_lastMenuOrigPickTanY = origTanY;
    g_lastMenuOrigPickMs = nowMs;

    // 3D Manialink overlays (0x5B9A90) transform camPicker (cam + 0x288) by origLoc (restored by EndCamRender),
    // so camPicker must keep the un-rotated origLoc ray even when the headset looks away (>90 deg).
    RestoreCamPickerOrigRay(cam, origPickNDC[0], origPickNDC[1], origTanX, origTanY);

    const Vec3 vWorld = (entry->anchorLeft * origTanX) + (entry->anchorUp * origTanY) + entry->anchorDir;
    const Vec3 vVr{
        Dot(entry->vrLeft, vWorld),
        Dot(entry->vrUp,   vWorld),
        Dot(entry->vrDir,  vWorld)
    };

    if (!std::isfinite(vVr.x) || !std::isfinite(vVr.y) || !std::isfinite(vVr.z) || vVr.z <= 0.05f) {
        SafeWriteU32(static_cast<char*>(vp) + OFF_VP_PICK_VALID, 0);
        return;
    }

    const float vrTanX = vVr.x / vVr.z;
    const float vrTanY = vVr.y / vVr.z;
    const float vrPickNdcX = 2.0f * (vrTanX - entry->vrFrustum.tanLeft)   / vrSpanX - 1.0f;
    const float vrPickNdcY = 2.0f * (vrTanY - entry->vrFrustum.tanBottom) / vrSpanY - 1.0f;

    const Vec3 deltaW{
        entry->anchorPos.x - entry->vrPos.x,
        entry->anchorPos.y - entry->vrPos.y,
        entry->anchorPos.z - entry->vrPos.z
    };
    const Vec3 originVr{
        Dot(entry->vrLeft, deltaW),
        Dot(entry->vrUp,   deltaW),
        Dot(entry->vrDir,  deltaW)
    };

    if (!std::isfinite(vrPickNdcX) || !std::isfinite(vrPickNdcY) ||
        !std::isfinite(originVr.x) || !std::isfinite(originVr.y) || !std::isfinite(originVr.z)) {
        return;
    }

    char* vpBase = static_cast<char*>(vp);
    SafeWriteFloat2(vpBase + OFF_VP_PICK_NDC,    vrPickNdcX, vrPickNdcY);
    SafeWriteFloat3(vpBase + OFF_VP_PICK_ORIGIN, originVr.x, originVr.y, originVr.z);
    SafeWriteFloat3(vpBase + OFF_VP_PICK_DIR,    vrTanX, vrTanY, 1.0f);

    GmFrustum pickF{};
    if (SafeReadFrustum(vpBase + OFF_VP_PICK_FRUSTUM, &pickF) && pickF.isOrtho == 0) {
        pickF.tanLeft   = vrTanX - 0.02f;
        pickF.tanRight  = vrTanX + 0.02f;
        pickF.tanBottom = vrTanY - 0.02f;
        pickF.tanTop    = vrTanY + 0.02f;
        SafeWriteFrustum(vpBase + OFF_VP_PICK_FRUSTUM, pickF);
    }

    char* vpPickerBase = static_cast<char*>(vpPicker);
    SafeWriteFloat2(vpPickerBase + OFF_PICKER_NDC,    vrPickNdcX, vrPickNdcY);
    SafeWriteFloat3(vpPickerBase + OFF_PICKER_DIR,    vrTanX, vrTanY, 1.0f);
    SafeWriteFloat3(vpPickerBase + OFF_PICKER_ORIGIN, originVr.x, originVr.y, originVr.z);

    if (!g_loggedMenuPickDecouple.exchange(true, std::memory_order_relaxed)) {
        LOG("Decoupled 3D menu picking ray from VR head pose (SetupPickRay hook active)");
    }
}

void ApplyEditorWorldPickRay(CamOverrideEntry* entry, void* cam, void* vp, void* vpPicker) {
    Vec3 ctrlPosW{};
    Vec3 ctrlDirW{};
    GmIso4 ctrlLoc{};
    if (!entry || !ComputeEditorCtrlWorldFrame(*entry, ctrlPosW, ctrlDirW, ctrlLoc)) {
        return;
    }

    const Vec3 deltaVr = ctrlPosW - entry->vrPos;
    const Vec3 originVr{
        Dot(entry->vrLeft, deltaVr),
        Dot(entry->vrUp,   deltaVr),
        Dot(entry->vrDir,  deltaVr)
    };
    const Vec3 dirVr = Normalize({
        Dot(entry->vrLeft, ctrlDirW),
        Dot(entry->vrUp,   ctrlDirW),
        Dot(entry->vrDir,  ctrlDirW)
    });

    if (!std::isfinite(originVr.x) || !std::isfinite(originVr.y) || !std::isfinite(originVr.z) ||
        !std::isfinite(dirVr.x)    || !std::isfinite(dirVr.y)    || !std::isfinite(dirVr.z)) {
        return;
    }

    const float vrSpanX = entry->vrFrustum.tanRight - entry->vrFrustum.tanLeft;
    const float vrSpanY = entry->vrFrustum.tanTop   - entry->vrFrustum.tanBottom;
    if (vrSpanX <= 1e-4f || vrSpanY <= 1e-4f) {
        return;
    }

    char* vpBase       = static_cast<char*>(vp);
    char* vpPickerBase = static_cast<char*>(vpPicker);

    if (dirVr.z <= 0.05f) {
        SafeWriteU32(vpBase + OFF_VP_PICK_VALID, 0);
        return;
    }

    const float farZ = std::max(entry->vrFrustum.farZ, 200.0f);
    const float tanX = dirVr.x / dirVr.z;
    const float tanY = dirVr.y / dirVr.z;
    const Vec3 writeDirVr{ tanX, tanY, 1.0f };

    const float vrPickNdcX = std::clamp(2.0f * (tanX - entry->vrFrustum.tanLeft)   / vrSpanX - 1.0f, -1.0f, 1.0f);
    const float vrPickNdcY = std::clamp(2.0f * (tanY - entry->vrFrustum.tanBottom) / vrSpanY - 1.0f, -1.0f, 1.0f);

    float tA = 0.02f;
    if (originVr.z < 0.15f) {
        tA = (0.15f - originVr.z) / dirVr.z;
    }
    tA = std::clamp(tA, 0.02f, farZ);
    const Vec3 pA = originVr + dirVr * tA;
    const Vec3 pB = originVr + dirVr * farZ;
    const float tXA = (pA.z > 0.05f) ? (pA.x / pA.z) : tanX;
    const float tYA = (pA.z > 0.05f) ? (pA.y / pA.z) : tanY;
    const float tXB = (pB.z > 0.05f) ? (pB.x / pB.z) : tanX;
    const float tYB = (pB.z > 0.05f) ? (pB.y / pB.z) : tanY;

    GmFrustum pickF{};
    if (SafeReadFrustum(vpBase + OFF_VP_PICK_FRUSTUM, &pickF) && pickF.isOrtho == 0) {
        pickF.tanLeft   = std::clamp(std::min(tXA, tXB) - 0.08f, -12.0f, 12.0f);
        pickF.tanRight  = std::clamp(std::max(tXA, tXB) + 0.08f, -12.0f, 12.0f);
        pickF.tanBottom = std::clamp(std::min(tYA, tYB) - 0.08f, -12.0f, 12.0f);
        pickF.tanTop    = std::clamp(std::max(tYA, tYB) + 0.08f, -12.0f, 12.0f);
        SafeWriteFrustum(vpBase + OFF_VP_PICK_FRUSTUM, pickF);
    }

    SafeWriteFloat2(vpBase + OFF_VP_PICK_NDC,    vrPickNdcX, vrPickNdcY);
    SafeWriteFloat3(vpBase + OFF_VP_PICK_ORIGIN, originVr.x, originVr.y, originVr.z);
    SafeWriteFloat3(vpBase + OFF_VP_PICK_DIR,    writeDirVr.x, writeDirVr.y, writeDirVr.z);

    SafeWriteFloat2(vpPickerBase + OFF_PICKER_NDC,       vrPickNdcX, vrPickNdcY);
    SafeWriteFloat3(vpPickerBase + OFF_PICKER_ORIGIN,    originVr.x, originVr.y, originVr.z);
    SafeWriteFloat3(vpPickerBase + OFF_PICKER_DIR,       writeDirVr.x, writeDirVr.y, writeDirVr.z);

    const Vec3 origLeft{ entry->origLoc.xx, entry->origLoc.yx, entry->origLoc.zx };
    const Vec3 origUp  { entry->origLoc.xy, entry->origLoc.yy, entry->origLoc.zy };
    const Vec3 origDir { entry->origLoc.xz, entry->origLoc.yz, entry->origLoc.zz };
    const Vec3 origPos { entry->origLoc.tx, entry->origLoc.ty, entry->origLoc.tz };
    const Vec3 deltaOrigW = ctrlPosW - origPos;
    const Vec3 edOrigInOrig{
        Dot(origLeft, deltaOrigW),
        Dot(origUp,   deltaOrigW),
        Dot(origDir,  deltaOrigW)
    };
    const Vec3 edDirRaw{
        Dot(origLeft, ctrlDirW),
        Dot(origUp,   ctrlDirW),
        Dot(origDir,  ctrlDirW)
    };
    const Vec3 edDirInOrig = (edDirRaw.z > 0.05f)
        ? Vec3{ edDirRaw.x / edDirRaw.z, edDirRaw.y / edDirRaw.z, 1.0f }
        : edDirRaw;

    void* camPicker = nullptr;
    if (SafeReadPtr(static_cast<const char*>(cam) + OFF_CAM_PICKER, &camPicker) && camPicker) {
        char* camPickerBase = static_cast<char*>(camPicker);
        SafeWriteFloat2(camPickerBase + OFF_PICKER_NDC,       vrPickNdcX, vrPickNdcY);
        SafeWriteFloat3(camPickerBase + OFF_PICKER_ORIGIN,    originVr.x, originVr.y, originVr.z);
        SafeWriteFloat3(camPickerBase + OFF_PICKER_DIR,       writeDirVr.x, writeDirVr.y, writeDirVr.z);
    }

    entry->hasEditorWorldPick = true;
    entry->hasSavedOrigPickRay = false;
    entry->edOrigInOrig = edOrigInOrig;
    entry->edDirInOrig  = edDirInOrig;
    entry->edCtrlPosW   = ctrlPosW;
    entry->edCtrlDirW   = ctrlDirW;
    g_hasLastMenuOrigPick = false;

    if (!g_loggedFirstEditorWorldPick.exchange(true, std::memory_order_relaxed)) {
        LOG("Editor 3D direct hand world picking active (SetupPickRay -> VR controller pose)");
    }
}

void __fastcall Hooked_SetupPickRay(void* vp, void* /*edx*/, void* cam, void* rect, void* a4) {
    g_origSetupPickRay(vp, cam, rect, a4);

    if (!vp || !cam || t_depth <= 0) {
        return;
    }

    CamOverrideEntry* entry = nullptr;
    for (int i = t_depth - 1; i >= 0; --i) {
        if (t_stack[i].cam == cam && t_stack[i].vp == vp) {
            entry = &t_stack[i];
            break;
        }
    }
    if (!entry || (!entry->isMenuOverride && !entry->isEditorOverride) ||
        entry->effFrustum.isOrtho != 0 || entry->vrFrustum.isOrtho != 0) {
        return;
    }

    void* vpPicker = nullptr;
    if (!SafeReadPtr(static_cast<const char*>(vp) + OFF_VP_PICKER, &vpPicker) || !vpPicker) {
        return;
    }

    uint32_t pickValid = 0;
    if (!SafeReadU32(static_cast<const char*>(vp) + OFF_VP_PICK_VALID, &pickValid) || pickValid == 0) {
        return;
    }

    uint32_t pickMode = 0;
    if (!SafeReadU32(static_cast<const char*>(vpPicker) + OFF_PICKER_MODE, &pickMode) || pickMode != 0) {
        return;
    }

    if (entry->isEditorOverride) {
        if (OpenXRManager::Get().IsEditorWorldPickActive()) {
            ApplyEditorWorldPickRay(entry, cam, vp, vpPicker);
        } else if (OpenXRManager::Get().IsEditorUiHoverActive()) {
            SafeWriteU32(static_cast<char*>(vp) + OFF_VP_PICK_VALID, 0);
        } else {
            ApplyMenuDecouplePickRay(entry, cam, vp, vpPicker, false);
        }
    } else {
        ApplyMenuDecouplePickRay(entry, cam, vp, vpPicker, true);
    }
}

void __fastcall Hooked_RenderPssmCascades(void* vp, void* /*edx*/, void* lightList, void* cam) {
    const bool prevIn = t_inPssmRender;
    const int baseCount = t_pssmRestoreCount;
    t_inPssmRender = true;

    g_origRenderPssmCascades(vp, lightList, cam);

    for (int i = t_pssmRestoreCount - 1; i >= baseCount; --i) {
        const PssmRestoreEntry& e = t_pssmRestores[i];
        if (e.pssmCfg) {
            SafeWritePssmParams(e.pssmCfg, e.origNF, e.origDistScale, e.origSkipStaticScale);
        }
    }
    t_pssmRestoreCount = baseCount;
    t_inPssmRender = prevIn;
}

void __fastcall Hooked_ComputePssmSplits(void* pssmCfg, void* /*edx*/) {
    if (t_inPssmRender && !t_rearMirrorPass && pssmCfg && GameHooks::IsInRace()) {
        const bool fixOn = GetFixDistantCarShadowsAtomic().load(std::memory_order_relaxed);
        const float scale = std::clamp(GetCarShadowDistScaleAtomic().load(std::memory_order_relaxed), 1.0f, 4.0f);
        if (fixOn || scale > 1.01f) {
            uint32_t activeCount = 0;
            float origNF[5] = {};
            float origDistScale = 1.0f;
            float origSkipScale = 0.0f;
            if (SafeReadPssmParams(pssmCfg, activeCount, origNF, origDistScale, origSkipScale) &&
                activeCount >= 1 && activeCount <= 5 &&
                std::isfinite(origDistScale) && origDistScale > 0.01f &&
                std::isfinite(origSkipScale)) {
                bool validNF = true;
                for (uint32_t i = 0; i < activeCount; ++i) {
                    if (!std::isfinite(origNF[i]) || origNF[i] <= 0.0f) {
                        validNF = false;
                        break;
                    }
                }
                if (validNF) {
                    if (t_pssmRestoreCount < 4) {
                        PssmRestoreEntry& rec = t_pssmRestores[t_pssmRestoreCount++];
                        rec.pssmCfg = pssmCfg;
                        for (int i = 0; i < 5; ++i) rec.origNF[i] = origNF[i];
                        rec.origDistScale = origDistScale;
                        rec.origSkipStaticScale = origSkipScale;
                    }

                    float newNF[5] = {};
                    for (int i = 0; i < 5; ++i) newNF[i] = origNF[i];
                    for (uint32_t i = 0; i < activeCount; ++i) {
                        float factor = scale;
                        if (activeCount > 1) {
                            const float t = static_cast<float>(i) / static_cast<float>(activeCount - 1);
                            factor = 1.0f + (scale - 1.0f) * std::pow(t, 0.85f);
                        }
                        newNF[i] = origNF[i] * factor;
                    }
                    const float newSkipScale = fixOn ? 0.0f : origSkipScale;
                    SafeWritePssmParams(pssmCfg, newNF, origDistScale, newSkipScale);

                    if (!g_loggedPssmNative.exchange(true, std::memory_order_relaxed)) {
                        LOG("PSSM native: count=%u distScale=%.2f skipStatic=%.3f NF=[%.1f, %.1f, %.1f, %.1f, %.1f] -> boost=%.2fx (unskip=%d)",
                            activeCount, origDistScale, origSkipScale,
                            origNF[0], origNF[1], origNF[2], origNF[3], origNF[4],
                            scale, fixOn ? 1 : 0);
                    }
                }
            }
        }
    }
    g_origComputePssmSplits(pssmCfg);
}

void __fastcall Hooked_RenderFrame(void* vp, void* /*edx*/) {
    const int prevDepth = t_renderFrameDepth;
    const bool prevDual = t_dualEyeActive;
    const int prevPass = t_dualEyePass;
    const bool prevMirror = t_rearMirrorPass;
    struct RenderFrameGuard {
        int& depthRef;
        bool& dualRef;
        int& passRef;
        bool& mirRef;
        int prevD;
        bool prevA;
        int prevP;
        bool prevM;
        ~RenderFrameGuard() {
            depthRef = prevD;
            dualRef = prevA;
            passRef = prevP;
            mirRef = prevM;
            if (!prevM) {
                g_rearMirrorPassActive.store(false, std::memory_order_release);
            }
        }
    } guard{ t_renderFrameDepth, t_dualEyeActive, t_dualEyePass, t_rearMirrorPass,
             prevDepth, prevDual, prevPass, prevMirror };
    t_renderFrameDepth = prevDepth + 1;

    bool enableDual = false;
    bool wantMirror = false;
    if (prevDepth == 0 && vp != nullptr) {
        uint32_t face = 0xFFFFFFFFu;
        void* offscreenCam = nullptr;
        if ((!SafeReadU32(static_cast<const char*>(vp) + OFF_VP_CUBEMAP_FACE, &face) || face >= 6u) &&
            SafeReadPtr(static_cast<const char*>(vp) + OFF_VP_OFFSCREEN_CAM, &offscreenCam) &&
            offscreenCam == nullptr) {
            enableDual = OpenXRManager::Get().ShouldUseDualEyeThisFrame();
            if (!prevMirror && GameHooks::IsInRace() && !GameHooks::IsTabletopDioramaActive() &&
                OpenXRManager::Get().ShouldRenderRearMirrorThisFrame()) {
                std::lock_guard<std::mutex> lock(g_chassisMutex);
                wantMirror = (g_carChassisMs != 0 && (GetTickCount64() - g_carChassisMs) < 250);
            }
        }
    }

    if (wantMirror) {
        t_dualEyeActive = false;
        t_dualEyePass = 0;
        t_rearMirrorPass = true;
        g_rearMirrorPassActive.store(true, std::memory_order_release);
        g_origRenderFrame(vp);
        g_rearMirrorPassActive.store(false, std::memory_order_release);
        t_rearMirrorPass = false;
    }

    if (enableDual) {
        t_dualEyeActive = true;
        t_dualEyePass = 0;
        OpenXRManager::Get().BeginDualEyeFrame();
    } else if (prevDepth == 0) {
        t_dualEyeActive = false;
        t_dualEyePass = 0;
    }

    g_origRenderFrame(vp);
}

int __fastcall Hooked_EndStereoEye(void* vp, void* /*edx*/) {
    int origMore = g_origEndStereoEye(vp);
    if (t_rearMirrorPass) {
        return origMore;
    }
    if (origMore == 0 && t_dualEyeActive && t_dualEyePass == 0 && vp != nullptr) {
        uint32_t face = 0xFFFFFFFFu;
        if (!SafeReadU32(static_cast<const char*>(vp) + OFF_VP_CUBEMAP_FACE, &face) || face >= 6u) {
            if (OpenXRManager::Get().FinishDualEyeLeftPass()) {
                t_dualEyePass = 1;
                return 1;
            }
        }
    } else if (t_dualEyeActive && t_dualEyePass == 1) {
        t_dualEyePass = 0;
    }
    return origMore;
}

void __cdecl Hooked_NativeVrDetect(void** outHmd, void* /*config*/, void* /*outErrStr*/) {
    if (outHmd) *outHmd = nullptr;
}

void __cdecl Hooked_OculusDetect() {
}

int __cdecl Hooked_OculusAvail() {
    return 0;
}

bool __cdecl Hooked_OpenVrFalse() {
    return false;
}

bool EnsureMinHookInitialized() {
    if (g_mhInitialized.load(std::memory_order_acquire)) {
        return true;
    }
    MH_STATUS mhInit = MH_Initialize();
    if (mhInit != MH_OK && mhInit != MH_ERROR_ALREADY_INITIALIZED) {
        LOG("ERROR: MH_Initialize failed (%d)", static_cast<int>(mhInit));
        return false;
    }
    g_mhInitialized.store(true, std::memory_order_release);
    return true;
}

void EnsureExeBoundsInitialized(uintptr_t& outBase, uintptr_t& outImageSize) {
    HMODULE exeMod = GetModuleHandleW(nullptr);
    outBase = reinterpret_cast<uintptr_t>(exeMod);
    outImageSize = 0x04000000u;
    if (!exeMod) return;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(outBase);
    if (dos && dos->e_magic == IMAGE_DOS_SIGNATURE) {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(outBase + dos->e_lfanew);
        if (nt && nt->Signature == IMAGE_NT_SIGNATURE && nt->OptionalHeader.SizeOfImage > 0) {
            outImageSize = nt->OptionalHeader.SizeOfImage;
        }
    }
    g_exeBase.store(outBase, std::memory_order_relaxed);
    g_exeSize.store(outImageSize, std::memory_order_relaxed);
}

} // namespace

namespace GameHooks {

void SuppressNativeVr() {
    if (g_nativeVrSuppressed.load(std::memory_order_acquire)) {
        return;
    }

    uintptr_t base = 0;
    uintptr_t imageSize = 0;
    EnsureExeBoundsInitialized(base, imageSize);
    if (base == 0) {
        return;
    }

    if (!EnsureMinHookInitialized()) {
        return;
    }

    auto suppressTarget = [](const char* label, void* target, void* detour, void** orig) {
        if (!target) return;
        MH_STATUS st = MH_CreateHook(target, detour, orig);
        if (st != MH_OK && st != MH_ERROR_ALREADY_CREATED) {
            LOG("WARNING: MH_CreateHook(%s) failed (%d)", label, static_cast<int>(st));
            return;
        }
        st = MH_EnableHook(target);
        if (st != MH_OK && st != MH_ERROR_ENABLED) {
            LOG("WARNING: MH_EnableHook(%s) failed (%d)", label, static_cast<int>(st));
            return;
        }
        LOG("Suppressed native VR routine %s at 0x%llX", label, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(target)));
    };

    const uint8_t pNativeVrDetect[8] = { 0x83, 0x3D, 0x70, 0xB4, 0xC0, 0x01, 0x00, 0x53 };
    const uint8_t pOculusDetect[8]   = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x6A, 0xFF };
    const uint8_t pOculusAvail[8]    = { 0x33, 0xC0, 0x39, 0x05, 0x48, 0x0B, 0xC1, 0x01 };

    if (CheckPrologue("NativeVrDetect", base + RVA_NativeVrDetect, pNativeVrDetect, 8)) {
        suppressTarget("NativeVrDetect", reinterpret_cast<void*>(base + RVA_NativeVrDetect),
                       reinterpret_cast<void*>(Hooked_NativeVrDetect), reinterpret_cast<void**>(&g_origNativeVrDetect));
    } else {
        LOG("WARNING: NativeVrDetect prologue mismatch; skipped.");
    }

    if (CheckPrologue("OculusDetect", base + RVA_OculusDetect, pOculusDetect, 8)) {
        suppressTarget("OculusDetect", reinterpret_cast<void*>(base + RVA_OculusDetect),
                       reinterpret_cast<void*>(Hooked_OculusDetect), reinterpret_cast<void**>(&g_origOculusDetect));
    } else {
        LOG("WARNING: OculusDetect prologue mismatch; skipped.");
    }

    if (CheckPrologue("OculusAvail", base + RVA_OculusAvail, pOculusAvail, 8)) {
        suppressTarget("OculusAvail", reinterpret_cast<void*>(base + RVA_OculusAvail),
                       reinterpret_cast<void*>(Hooked_OculusAvail), reinterpret_cast<void**>(&g_origOculusAvail));
    } else {
        LOG("WARNING: OculusAvail prologue mismatch; skipped.");
    }

    HMODULE openvrMod = GetModuleHandleW(L"openvr_api.dll");
    if (openvrMod) {
        if (void* pHmd = reinterpret_cast<void*>(GetProcAddress(openvrMod, "VR_IsHmdPresent"))) {
            suppressTarget("openvr_api!VR_IsHmdPresent", pHmd,
                           reinterpret_cast<void*>(Hooked_OpenVrFalse), reinterpret_cast<void**>(&g_origOpenVrHmdPresent));
        }
        if (void* pRt = reinterpret_cast<void*>(GetProcAddress(openvrMod, "VR_IsRuntimeInstalled"))) {
            suppressTarget("openvr_api!VR_IsRuntimeInstalled", pRt,
                           reinterpret_cast<void*>(Hooked_OpenVrFalse), reinterpret_cast<void**>(&g_origOpenVrRuntimeInstalled));
        }
    }

    g_nativeVrSuppressed.store(true, std::memory_order_release);
}

bool Install() {
    if (g_installed.load()) return true;

    uintptr_t base = 0;
    uintptr_t imageSize = 0;
    EnsureExeBoundsInitialized(base, imageSize);
    if (base == 0) return false;

    SuppressNativeVr();

    const uint8_t pHeavy[8] = { 0x6A, 0xFF, 0x68, 0xD3, 0xB5, 0x54, 0x01, 0x64 };
    const uint8_t pBegin[8] = { 0x6A, 0xFF, 0x68, 0x1B, 0xB7, 0x53, 0x01, 0x64 };
    const uint8_t pEnd[8]   = { 0x6A, 0xFF, 0x68, 0x58, 0xB7, 0x53, 0x01, 0x64 };
    const uint8_t pGetL[8]  = { 0x8B, 0x15, 0x94, 0x7B, 0xC2, 0x01, 0x64, 0xA1 };
    const uint8_t pSetL[8]  = { 0x66, 0x8B, 0x54, 0x24, 0x08, 0x56, 0x57, 0x64 };
    const uint8_t pGetF[8]  = { 0x83, 0xEC, 0x5C, 0xA1, 0x30, 0x43, 0xBA, 0x01 };
    const uint8_t pSetF[8]  = { 0x8B, 0x15, 0x94, 0x7B, 0xC2, 0x01, 0x64, 0xA1 };

    if (!CheckPrologue("HeavyUpdate",    base + RVA_HeavyUpdate,    pHeavy, 8) ||
        !CheckPrologue("BeginCamRender", base + RVA_BeginCamRender, pBegin, 8) ||
        !CheckPrologue("EndCamRender",   base + RVA_EndCamRender,   pEnd,   8) ||
        !CheckPrologue("CamGetLoc",      base + RVA_CamGetLoc,      pGetL,  8) ||
        !CheckPrologue("CamSetLoc",      base + RVA_CamSetLoc,      pSetL,  8) ||
        !CheckPrologue("CamGetFrustum",  base + RVA_CamGetFrustum,  pGetF,  8) ||
        !CheckPrologue("CamSetFrustum",  base + RVA_CamSetFrustum,  pSetF,  8)) {
        LOG("WARNING: TrackmaniaTurbo.exe version mismatch; disabling native camera hooks (Menu Quad fallback only).");
        return false;
    }

    g_fnCamGetLoc     = reinterpret_cast<PFN_CamGetLoc>(base + RVA_CamGetLoc);
    g_fnCamSetLoc     = reinterpret_cast<PFN_CamSetLoc>(base + RVA_CamSetLoc);
    g_fnCamGetFrustum = reinterpret_cast<PFN_CamGetFrustum>(base + RVA_CamGetFrustum);
    g_fnCamSetFrustum = reinterpret_cast<PFN_CamSetFrustum>(base + RVA_CamSetFrustum);

    if (!EnsureMinHookInitialized()) {
        return false;
    }

    auto hookFn = [](const char* label, uintptr_t target, void* detour, void** orig) -> bool {
        MH_STATUS st = MH_CreateHook(reinterpret_cast<void*>(target), detour, orig);
        if (st != MH_OK) {
            LOG("ERROR: MH_CreateHook(%s) failed (%d)", label, static_cast<int>(st));
            return false;
        }
        st = MH_EnableHook(reinterpret_cast<void*>(target));
        if (st != MH_OK) {
            LOG("ERROR: MH_EnableHook(%s) failed (%d)", label, static_cast<int>(st));
            return false;
        }
        LOG("Hooked %s at 0x%llX", label, static_cast<unsigned long long>(target));
        return true;
    };

    if (!hookFn("HeavyUpdate",    base + RVA_HeavyUpdate,    reinterpret_cast<void*>(Hooked_HeavyUpdate),    reinterpret_cast<void**>(&g_origHeavyUpdate)) ||
        !hookFn("BeginCamRender", base + RVA_BeginCamRender, reinterpret_cast<void*>(Hooked_BeginCamRender), reinterpret_cast<void**>(&g_origBeginCamRender)) ||
        !hookFn("EndCamRender",   base + RVA_EndCamRender,   reinterpret_cast<void*>(Hooked_EndCamRender),   reinterpret_cast<void**>(&g_origEndCamRender))) {
        return false;
    }

    auto tryOptionalHook = [&](const char* label, uintptr_t rva, const uint8_t* prologue, void* detour, void** orig) {
        if (CheckPrologue(label, base + rva, prologue, 8)) {
            if (!hookFn(label, base + rva, detour, orig)) {
                LOG("WARNING: Could not hook %s; optional feature disabled.", label);
            }
        } else {
            LOG("WARNING: %s prologue mismatch; optional feature disabled.", label);
        }
    };

    const uint8_t pOverlays[8]    = { 0x6A, 0xFF, 0x68, 0x40, 0xB3, 0x53, 0x01, 0x64 };
    const uint8_t pTargetSize[8]  = { 0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x14, 0x02, 0x00 };
    const uint8_t pVehInternal[8] = { 0x81, 0xEC, 0xC8, 0x00, 0x00, 0x00, 0xA1, 0x30 };
    const uint8_t pTmRace[8]      = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC };
    const uint8_t pTmRace2[8]     = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC };
    const uint8_t pTmRace3[8]     = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC };
    const uint8_t pPick[8]        = { 0x83, 0xEC, 0x58, 0xA1, 0x30, 0x43, 0xBA, 0x01 };
    const uint8_t pCamRes[8]      = { 0x8B, 0x54, 0x24, 0x04, 0x53, 0x8B, 0xD9, 0x56 };
    const uint8_t pEdOrbUpd[8]    = { 0x56, 0x8B, 0xF1, 0x57, 0x83, 0xBE, 0x34, 0x01 };
    const uint8_t pOrb3dUpd[8]    = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x6A, 0xFF };

    tryOptionalHook("RenderOverlaysInner",    RVA_RenderOverlaysInner,    pOverlays,
                    reinterpret_cast<void*>(Hooked_RenderOverlaysInner),    reinterpret_cast<void**>(&g_origRenderOverlaysInner));
    tryOptionalHook("GetSwapChainTargetSize", RVA_GetSwapChainTargetSize, pTargetSize,
                    reinterpret_cast<void*>(Hooked_GetSwapChainTargetSize), reinterpret_cast<void**>(&g_origGetSwapChainTargetSize));
    tryOptionalHook("VehicleInternalUpdate",  RVA_VehicleInternal_Update, pVehInternal,
                    reinterpret_cast<void*>(Hooked_VehicleInternalUpdate),  reinterpret_cast<void**>(&g_origVehicleInternalUpdate));
    tryOptionalHook("TrackManiaRaceUpdate",   RVA_TrackManiaRace_Update,  pTmRace,
                    reinterpret_cast<void*>(Hooked_TrackManiaRaceUpdate),   reinterpret_cast<void**>(&g_origTrackManiaRaceUpdate));
    tryOptionalHook("TrackManiaRace2Update",  RVA_TrackManiaRace2_Update, pTmRace2,
                    reinterpret_cast<void*>(Hooked_TrackManiaRace2Update),  reinterpret_cast<void**>(&g_origTrackManiaRace2Update));
    tryOptionalHook("TrackManiaRace3Update",  RVA_TrackManiaRace3_Update, pTmRace3,
                    reinterpret_cast<void*>(Hooked_TrackManiaRace3Update),  reinterpret_cast<void**>(&g_origTrackManiaRace3Update));
    tryOptionalHook("SetupPickRay",           RVA_SetupPickRay,           pPick,
                    reinterpret_cast<void*>(Hooked_SetupPickRay),           reinterpret_cast<void**>(&g_origSetupPickRay));
    tryOptionalHook("GetCameraResult",        RVA_GetCameraResult,        pCamRes,
                    reinterpret_cast<void*>(Hooked_GetCameraResult),        reinterpret_cast<void**>(&g_origGetCameraResult));
    tryOptionalHook("EditorOrbitalUpdate",    RVA_EditorOrbital_Update,   pEdOrbUpd,
                    reinterpret_cast<void*>(Hooked_EditorOrbitalUpdate),    reinterpret_cast<void**>(&g_origEditorOrbitalUpdate));
    tryOptionalHook("Orbital3dUpdate",        RVA_Orbital3d_Update,       pOrb3dUpd,
                    reinterpret_cast<void*>(Hooked_Orbital3dUpdate),        reinterpret_cast<void**>(&g_origOrbital3dUpdate));

    const uint8_t pPssmRender[8] = { 0x6A, 0xFF, 0x68, 0x96, 0xDE, 0x53, 0x01, 0x64 };
    const uint8_t pPssmSplits[8] = { 0x6A, 0xFF, 0x68, 0x2E, 0xE1, 0x4F, 0x01, 0x64 };
    tryOptionalHook("RenderPssmCascades", RVA_RenderPssmCascades, pPssmRender,
                    reinterpret_cast<void*>(Hooked_RenderPssmCascades), reinterpret_cast<void**>(&g_origRenderPssmCascades));
    tryOptionalHook("ComputePssmSplits",  RVA_ComputePssmSplits,  pPssmSplits,
                    reinterpret_cast<void*>(Hooked_ComputePssmSplits),  reinterpret_cast<void**>(&g_origComputePssmSplits));

    const uint8_t pRenderFrame[8]  = { 0x51, 0x53, 0x56, 0x8B, 0xF1, 0x33, 0xC0, 0x8B };
    const uint8_t pEndStereoEye[8] = { 0x53, 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0xBE, 0x68 };
    tryOptionalHook("RenderFrame",  RVA_RenderFrame,  pRenderFrame,
                    reinterpret_cast<void*>(Hooked_RenderFrame),  reinterpret_cast<void**>(&g_origRenderFrame));
    tryOptionalHook("EndStereoEye", RVA_EndStereoEye, pEndStereoEye,
                    reinterpret_cast<void*>(Hooked_EndStereoEye), reinterpret_cast<void**>(&g_origEndStereoEye));

    const uint8_t pEdComputeLoc[8] = { 0x83, 0xEC, 0x68, 0xA1, 0x30, 0x43, 0xBA, 0x01 };
    if (CheckPrologue("EditorOrbitalComputeLoc", base + RVA_EditorOrbital_ComputeLoc, pEdComputeLoc, 8)) {
        g_fnEditorOrbitalComputeLoc = reinterpret_cast<PFN_EditorOrbitalComputeLoc>(base + RVA_EditorOrbital_ComputeLoc);
    } else {
        LOG("WARNING: EditorOrbitalComputeLoc prologue mismatch; map editor camera updates delayed by 1 frame.");
    }

    const uint8_t pMwId[8]    = { 0x8B, 0x09, 0x8B, 0xC1, 0x25, 0x00, 0x00, 0x00 };
    const uint8_t pFindEnt[8] = { 0xFF, 0x74, 0x24, 0x04, 0xE8, 0xA7, 0xEF, 0xFF };
    const uint8_t pFindMgr[8] = { 0x56, 0x8B, 0x74, 0x24, 0x08, 0x57, 0x8B, 0x06 };
    if (CheckPrologue("MwIdToCStr", base + RVA_MwIdToCStr, pMwId, 8)) {
        g_fnMwIdToCStr = reinterpret_cast<PFN_MwIdToCStr>(base + RVA_MwIdToCStr);
    } else {
        LOG("WARNING: MwIdToCStr prologue mismatch; per-mode profile detection limited.");
    }
    if (CheckPrologue("FindSceneEntity", base + RVA_FindSceneEntity, pFindEnt, 8)) {
        g_fnFindSceneEntity = reinterpret_cast<PFN_FindSceneEntity>(base + RVA_FindSceneEntity);
    } else {
        LOG("WARNING: FindSceneEntity prologue mismatch; cockpit telemetry disabled.");
    }
    if (CheckPrologue("SceneFindMgrForEntity", base + RVA_SceneFindMgrForEntity, pFindMgr, 8)) {
        g_fnSceneFindMgrForEntity = reinterpret_cast<PFN_SceneFindMgrForEntity>(base + RVA_SceneFindMgrForEntity);
    } else {
        LOG("WARNING: SceneFindMgrForEntity prologue mismatch; cockpit telemetry disabled.");
    }

    g_installed.store(true);
    LOG("Native Trackmania Turbo camera, cockpit, editor & resolution hooks installed successfully!");
    return true;
}

void Uninstall() {
    g_installed.store(false);
    g_loggedFirstOverrideMenu.store(false);
    g_loggedFirstOverrideRace.store(false);
    g_loggedFirstOverrideEditor.store(false);
    g_loggedFirstEditorWorldPick.store(false);
    g_loggedFirstOrbital3d.store(false);
    g_loggedFirstEditorOrbital.store(false);
    g_loggedFirstChassis.store(false);
    g_loggedFirstTelemetry.store(false);
    g_loggedCarModel.store(false);
    g_loggedResOverride.store(false);
    g_loggedSecondaryMenuCam.store(false);
    g_loggedOverlay3dMenuCam.store(false);
    g_loggedEditorOverlay3dCam.store(false);
    g_loggedMenuPickDecouple.store(false);
    g_loggedPreventCarHide.store(false);
    g_loggedCamPickerRestore.store(false);
    g_loggedPssmNative.store(false);
    g_rearMirrorPassActive.store(false);
    g_cachedIsSpectatorOrReplay.store(false);
    g_cachedTabletopActive.store(false);
    g_loggedFirstRearMirror.store(false);
    g_loggedFirstTabletop.store(false);
    ResetTabletopReplayState();
    g_lastSceneNearZ.store(0.03f);
    g_lastSceneFarZ.store(50000.0f);
    g_lastSceneZMode.store(2u);
    g_lastWorldCamX.store(0.0f);
    g_lastWorldCamY.store(0.0f);
    g_lastWorldCamZ.store(0.0f);
    g_lastWorldCamValid.store(false);
    g_leakedStackLogCount.store(0);
    g_app.store(nullptr);
    g_exeBase.store(0);
    g_exeSize.store(0);
    g_camTickSeq.store(0);
    g_lastEditorCamSeq.store(0);
    g_lastRaceCamSeq.store(0);
    g_cachedInEditor.store(false);
    g_cachedEditorKind.store(EDITOR_NONE);
    g_cachedHasActiveMenus.store(false);
    g_lastMenuPickCam = nullptr;
    g_lastMenuPickCamMs = 0;
    g_hasLastMenuOrigPick = false;
    g_lastMenuOrigPickNdcX = 0.0f;
    g_lastMenuOrigPickNdcY = 0.0f;
    g_lastMenuOrigPickTanX = 0.0f;
    g_lastMenuOrigPickTanY = 0.0f;
    g_lastMenuOrigPickMs = 0;
    g_fnEditorOrbitalComputeLoc = nullptr;
    g_fnMwIdToCStr = nullptr;
    g_fnFindSceneEntity = nullptr;
    g_fnSceneFindMgrForEntity = nullptr;
    g_origRenderFrame = nullptr;
    g_origEndStereoEye = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_editorStateMutex);
        g_cachedEditorClassName[0] = '\0';
        g_prevLoggedInEditor = false;
        g_prevLoggedEditorKind = -1;
        g_prevLoggedEditorClass[0] = '\0';
        g_prevLoggedEditorHasMenu = false;
        g_editorBaselinePtr = nullptr;
        g_editorBaselineMenus = 0;
    }
    {
        std::lock_guard<std::mutex> lock(g_editorCtrlMutex);
        g_hasEditorCtrlLoc = false;
        g_editorCtrlPosW[0] = g_editorCtrlPosW[1] = g_editorCtrlPosW[2] = 0.0f;
        g_editorCtrlLocMs = 0;
    }
    {
        std::lock_guard<std::mutex> lock(g_editorCamMutex);
        g_hasEditorCamFrame = false;
    }
    {
        std::lock_guard<std::mutex> lock(g_diagMutex);
        g_hasMenuDiag = false;
    }
    {
        std::lock_guard<std::mutex> lock(g_chassisMutex);
        g_carChassisMs = 0;
    }
    {
        std::lock_guard<std::mutex> lock(g_telemetryMutex);
        g_vehicleTelemetry = {};
        g_vehicleTelemetryMs = 0;
        g_hasPrevDerivChassis = false;
        g_hasPrevVelWorld = false;
        g_smoothGForceLatM = 0.0f;
        g_smoothGForceVertM = 0.0f;
        g_smoothGForceLonM = 0.0f;
        g_smoothLookToApexYaw = 0.0f;
        g_prevWheelsContact = -1;
        g_prevEngineGear = -99;
        g_lastLoggedCarModel[0] = '\0';
    }
    {
        std::lock_guard<std::mutex> lock(g_raceHudMutex);
        g_cachedCpMap = nullptr;
        g_cachedCpBlockCnt = 0;
        g_cachedCpCount = 0;
        g_cachedWpMap = nullptr;
        g_cachedWpBlockCnt = 0;
        g_cachedWpFromLandmarks = false;
        g_lastWpUpgradeCheckMs = 0;
        g_cachedWaypointCount = 0;
        std::memset(g_visitedCp, 0, sizeof(g_visitedCp));
        g_lastNavMap = nullptr;
        g_lastNavLap = -1;
        g_lastNavRaceStart = -1;
        g_lastNavCpIndex = -1;
        g_prevCpProgress = 0;
        g_lastCpCrossMs = 0;
    }
}

bool IsInstalled() {
    return g_installed.load(std::memory_order_relaxed);
}

bool IsInRace() {
    void* app = g_app.load(std::memory_order_relaxed);
    void* pg = nullptr;
    void* ed = nullptr;
    uint32_t menus = 0;
    if (!SafeReadEditorHeader(app, &pg, &ed, &menus)) {
        return false;
    }
    if (pg == nullptr || menus != 0) {
        return false;
    }
    if (ed != nullptr && !IsEditorTestDriveActive(pg, ed)) {
        return false;
    }
    return true;
}

bool IsInShootMania() {
    return false;
}

bool GetShootManiaLiveState(ShootManiaLiveState& outState) {
    outState = ShootManiaLiveState{};
    return false;
}

bool GetShootManiaHudData(ShootManiaHudData& outData) {
    outData = ShootManiaHudData{};
    return false;
}

bool IsInEditor() {
    return g_cachedInEditor.load(std::memory_order_relaxed);
}

EditorKind GetEditorKind() {
    return static_cast<EditorKind>(g_cachedEditorKind.load(std::memory_order_relaxed));
}

bool HasActiveMenus() {
    return g_cachedHasActiveMenus.load(std::memory_order_relaxed);
}

bool GetActiveEditorClassName(char* outBuf, size_t bufSize) {
    if (!outBuf || bufSize < 2) return false;
    std::lock_guard<std::mutex> lock(g_editorStateMutex);
    if (g_cachedEditorClassName[0] == '\0') {
        outBuf[0] = '\0';
        return false;
    }
    snprintf(outBuf, bufSize, "%s", g_cachedEditorClassName);
    return outBuf[0] != '\0';
}

bool GetPainterLiveState(PainterLiveState& outState) {
    outState = PainterLiveState{};
    return false;
}

bool GetVehicleTelemetry(VehicleTelemetry& outTel) {
    std::lock_guard<std::mutex> lock(g_telemetryMutex);
    const uint64_t now = GetTickCount64();
    if (!g_vehicleTelemetry.valid || g_vehicleTelemetryMs == 0 || (now - g_vehicleTelemetryMs) > 400) {
        outTel = {};
        return false;
    }
    outTel = g_vehicleTelemetry;
    return true;
}

int SafeExtractMapWaypoints(void* app, void* pg, void* rootMap, uintptr_t exeBase, uintptr_t exeSize,
                            MapWaypoint* outPts, int maxPts, uint32_t* outBlocksCnt, bool* outFromLandmarks) {
    (void)pg;
    if (outBlocksCnt) *outBlocksCnt = 0;
    if (outFromLandmarks) *outFromLandmarks = false;
    if (!outPts || maxPts <= 0 || !IsCanonAddr(rootMap) || exeBase == 0 || exeSize == 0) {
        return 0;
    }
    const uintptr_t exeEnd = exeBase + exeSize;
    int count = 0;

    __try {
        const char* mapB = static_cast<const char*>(rootMap);
        uint32_t blocksCnt = *reinterpret_cast<const uint32_t*>(mapB + OFF_MAP_BLOCKS_CNT);
        uint32_t aoCnt     = *reinterpret_cast<const uint32_t*>(mapB + OFF_MAP_ANCHORED_CNT);
        if (outBlocksCnt) *outBlocksCnt = blocksCnt + aoCnt;

        // Primary path: CGamePlaygroundResources::Landmarks (engine-computed 3D world coords, Order, flags)
        if (IsCanonAddr(app)) {
            void* gameScene = *reinterpret_cast<void* const*>(static_cast<const char*>(app) + OFF_APP_GAME_SCENE);
            if (HasExeVtable(gameScene, exeBase, exeEnd)) {
                void* pgRes = *reinterpret_cast<void* const*>(static_cast<const char*>(gameScene) + OFF_GAMESCENE_RESOURCES);
                if (HasExeVtable(pgRes, exeBase, exeEnd) &&
                    SafeObjectHasClassId(pgRes, CLSID_CGamePlaygroundResources, exeBase, exeSize)) {
                    const char* resB = static_cast<const char*>(pgRes);
                    void* resMap = *reinterpret_cast<void* const*>(resB + OFF_PGRES_ROOT_MAP);
                    if (resMap == rootMap) {
                        const uint8_t* lmPtr = *reinterpret_cast<const uint8_t* const*>(resB + OFF_PGRES_LANDMARKS_PTR);
                        uint32_t lmCnt = *reinterpret_cast<const uint32_t*>(resB + OFF_PGRES_LANDMARKS_CNT);
                        if (IsCanonAddr(lmPtr) && lmCnt > 0u && lmCnt < 4096u) {
                            for (uint32_t i = 0; i < lmCnt && count < maxPts; ++i) {
                                const uint8_t* lm = lmPtr + static_cast<size_t>(i) * SIZEOF_LANDMARK;
                                const uint32_t flags = *reinterpret_cast<const uint32_t*>(lm + OFF_LM_FLAGS);
                                if ((flags & 0x02u) == 0u) continue;
                                const float* pos = reinterpret_cast<const float*>(lm + OFF_LM_POS);
                                if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) continue;
                                if (std::fabs(pos[0]) > 100000.0f || std::fabs(pos[1]) > 100000.0f || std::fabs(pos[2]) > 100000.0f) continue;

                                outPts[count].x = pos[0];
                                outPts[count].y = pos[1];
                                outPts[count].z = pos[2];
                                outPts[count].order = *reinterpret_cast<const int32_t*>(lm + OFF_LM_ORDER);
                                outPts[count].isCp = ((flags & 0x80u) != 0u) ? 1 : 0;
                                outPts[count].isFinish = ((flags & 0x80u) == 0u) ? 1 : 0;
                                ++count;
                            }
                            if (count > 0) {
                                if (outFromLandmarks) *outFromLandmarks = true;
                                return count;
                            }
                        }
                    }
                }
            }
        }

        // Fallback path: map blocks + anchored objects with corrected EWayPointType (0=Start, 1=Finish, 2=CP, 3=None, 4=StartFinish)
        float sqSize = 32.0f;
        float sqHeight = 8.0f;
        void* coll = *reinterpret_cast<void* const*>(mapB + OFF_MAP_COLLECTION);
        if (IsCanonAddr(coll)) {
            float s = *reinterpret_cast<const float*>(static_cast<const char*>(coll) + OFF_COLL_SQ_SIZE);
            float h = *reinterpret_cast<const float*>(static_cast<const char*>(coll) + OFF_COLL_SQ_HEIGHT);
            if (std::isfinite(s) && s > 1.0f && s < 256.0f) sqSize = s;
            if (std::isfinite(h) && h > 1.0f && h < 256.0f) sqHeight = h;
        }

        void* const* blocksPtr = *reinterpret_cast<void* const* const*>(mapB + OFF_MAP_BLOCKS_PTR);
        if (IsCanonAddr(blocksPtr) && blocksCnt > 0u) {
            const uint32_t safeCnt = (blocksCnt < 20000u) ? blocksCnt : 20000u;
            for (uint32_t i = 0; i < safeCnt && count < maxPts; ++i) {
                void* blk = blocksPtr[i];
                if (!IsCanonAddr(blk)) continue;
                const char* blkB = static_cast<const char*>(blk);
                void* bInfo = *reinterpret_cast<void* const*>(blkB + OFF_BLOCK_INFO);
                if (!IsCanonAddr(bInfo)) continue;
                const char* biB = static_cast<const char*>(bInfo);
                uint32_t wpType = *reinterpret_cast<const uint32_t*>(biB + OFF_BLOCKINFO_WAYPOINT_TYPE);
                if (wpType != 1u && wpType != 2u && wpType != 4u) continue;
                uint32_t cx = *reinterpret_cast<const uint32_t*>(blkB + OFF_BLOCK_COORD_X);
                uint32_t cy = *reinterpret_cast<const uint32_t*>(blkB + OFF_BLOCK_COORD_X + 4);
                uint32_t cz = *reinterpret_cast<const uint32_t*>(blkB + OFF_BLOCK_COORD_X + 8);
                if (cx > 1000u || cy > 1000u || cz > 1000u) continue;

                int32_t ord = 0;
                if (*reinterpret_cast<const uint32_t*>(biB + OFF_BLOCKINFO_HAS_WP_SPEC) != 0u) {
                    void* wpSpec = *reinterpret_cast<void* const*>(blkB + OFF_BLOCK_WP_SPEC);
                    if (IsCanonAddr(wpSpec)) {
                        ord = *reinterpret_cast<const int32_t*>(static_cast<const char*>(wpSpec) + OFF_WPSPEC_ORDER);
                    }
                }

                outPts[count].x = (static_cast<float>(cx) + 0.5f) * sqSize;
                outPts[count].y = static_cast<float>(cy) * sqHeight;
                outPts[count].z = (static_cast<float>(cz) + 0.5f) * sqSize;
                outPts[count].order = ord;
                outPts[count].isFinish = (wpType == 1u || wpType == 4u) ? 1 : 0;
                outPts[count].isCp     = (wpType == 2u) ? 1 : 0;
                ++count;
            }
        }

        void* const* aoPtr = *reinterpret_cast<void* const* const*>(mapB + OFF_MAP_ANCHORED_PTR);
        if (IsCanonAddr(aoPtr) && aoCnt > 0u) {
            const uint32_t safeAo = (aoCnt < 20000u) ? aoCnt : 20000u;
            for (uint32_t i = 0; i < safeAo && count < maxPts; ++i) {
                void* ao = aoPtr[i];
                if (!IsCanonAddr(ao)) continue;
                const char* aoB = static_cast<const char*>(ao);
                void* im = *reinterpret_cast<void* const*>(aoB + OFF_ANCHORED_ITEMMODEL);
                if (!IsCanonAddr(im)) continue;
                uint32_t wpType = *reinterpret_cast<const uint32_t*>(
                    static_cast<const char*>(im) + OFF_ITEMMODEL_WAYPOINT);
                if (wpType != 1u && wpType != 2u && wpType != 4u) continue;
                const float* p = reinterpret_cast<const float*>(aoB + OFF_ANCHORED_POS);
                if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
                if (std::fabs(p[0]) > 100000.0f || std::fabs(p[1]) > 100000.0f || std::fabs(p[2]) > 100000.0f) continue;

                int32_t ord = 0;
                void* wpSpec = *reinterpret_cast<void* const*>(aoB + OFF_ANCHORED_WP_SPEC);
                if (IsCanonAddr(wpSpec)) {
                    ord = *reinterpret_cast<const int32_t*>(static_cast<const char*>(wpSpec) + OFF_WPSPEC_ORDER);
                }

                outPts[count].x = p[0];
                outPts[count].y = p[1];
                outPts[count].z = p[2];
                outPts[count].order = ord;
                outPts[count].isFinish = (wpType == 1u || wpType == 4u) ? 1 : 0;
                outPts[count].isCp     = (wpType == 2u) ? 1 : 0;
                ++count;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = 0;
    }
    return count;
}

bool GetRaceHudData(RaceHudData& outData) {
    outData = {};
    void* app = g_app.load(std::memory_order_relaxed);
    const uintptr_t exeBase = g_exeBase.load(std::memory_order_relaxed);
    const uintptr_t exeSize = g_exeSize.load(std::memory_order_relaxed);
    if (!app || exeBase == 0 || exeSize == 0) {
        return false;
    }

    void* pg = nullptr;
    void* rootMap = nullptr;
    void* player = nullptr;
    uint32_t activeMenus = 0;
    uint32_t inGameMenuFlags = 0;
    if (!SafeReadRaceHudPtrs(app, exeBase, exeSize, &pg, &rootMap, &player, &activeMenus, &inGameMenuFlags) || !pg) {
        std::lock_guard<std::mutex> lock(g_raceHudMutex);
        g_prevCpProgress = 0;
        return false;
    }

    void* tmPlayer = (player && SafeObjectHasClassId(player, CLSID_CTrackManiaPlayer, exeBase, exeSize))
        ? player : nullptr;

    std::lock_guard<std::mutex> lock(g_raceHudMutex);
    if (!SafeReadRaceHudSnapshot(pg, rootMap, tmPlayer, activeMenus, inGameMenuFlags,
                                 exeBase, exeSize,
                                 g_cachedCpMap, g_cachedCpBlockCnt, g_cachedCpCount,
                                 &outData)) {
        outData = {};
        return false;
    }

    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    if (fgPid == GetCurrentProcessId() && (GetAsyncKeyState(VK_TAB) & 0x8000) != 0) {
        outData.tabScoreboardHeld = true;
        outData.isCleanRacing = false;
    }

    const uint64_t nowMs = GetTickCount64();
    const int32_t progressKey = (outData.curCpIndex > 0)
        ? (outData.curLap * 1024 + outData.curCpIndex)
        : 0;
    if (progressKey > 0 && progressKey != g_prevCpProgress) {
        g_lastCpCrossMs = nowMs;
    } else if (outData.raceState == 0 && outData.curCpIndex == 0 && outData.curRaceTimeMs <= 0) {
        g_lastCpCrossMs = 0;
    }
    g_prevCpProgress = progressKey;
    outData.lastCpCrossMs = g_lastCpCrossMs;

    if (outData.valid && IsCanonAddr(rootMap)) {
        const bool mapChanged = (rootMap != g_cachedWpMap || g_cachedCpBlockCnt != g_cachedWpBlockCnt);
        const bool retryLandmarks = !mapChanged && !g_cachedWpFromLandmarks &&
            (nowMs >= g_lastWpUpgradeCheckMs) && ((nowMs - g_lastWpUpgradeCheckMs) >= 250ULL);
        if (mapChanged || retryLandmarks) {
            g_lastWpUpgradeCheckMs = nowMs;
            MapWaypoint tmpPts[kMaxCachedWaypoints] = {};
            uint32_t blkCnt = 0;
            bool fromLm = false;
            const int tmpCnt = SafeExtractMapWaypoints(
                app, pg, rootMap, exeBase, exeSize,
                tmpPts, kMaxCachedWaypoints, &blkCnt, &fromLm);
            if (mapChanged || (fromLm && tmpCnt > 0) || (g_cachedWaypointCount == 0 && tmpCnt > 0)) {
                g_cachedWaypointCount = tmpCnt;
                if (tmpCnt > 0) {
                    std::memcpy(g_cachedWaypoints, tmpPts, static_cast<size_t>(tmpCnt) * sizeof(MapWaypoint));
                }
                g_cachedWpMap = rootMap;
                g_cachedWpBlockCnt = blkCnt;
                g_cachedWpFromLandmarks = fromLm;
                std::memset(g_visitedCp, 0, sizeof(g_visitedCp));
                g_lastNavCpIndex = -1;
                int logCp = 0, logFin = 0;
                for (int i = 0; i < g_cachedWaypointCount; ++i) {
                    if (g_cachedWaypoints[i].isCp) ++logCp;
                    if (g_cachedWaypoints[i].isFinish) ++logFin;
                }
                LOG("HUD Navigator waypoints loaded: %d total (%d CPs, %d finish, src=%s, totalCp=%d)",
                    g_cachedWaypointCount, logCp, logFin,
                    fromLm ? "Landmarks" : "BlocksFallback", outData.totalCheckpoints);
            }
        }

        if (g_cachedWaypointCount > 0) {
            GmIso4 ch{};
            bool hasCh = false;
            {
                std::lock_guard<std::mutex> cLock(g_chassisMutex);
                if (g_carChassisMs != 0 && (nowMs - g_carChassisMs) < 350) {
                    ch = g_carChassis;
                    hasCh = true;
                }
            }

            if (rootMap != g_lastNavMap || outData.curLap != g_lastNavLap ||
                outData.raceStartTimeMs != g_lastNavRaceStart ||
                outData.curCpIndex == 0 || outData.curCpIndex < g_lastNavCpIndex) {
                std::memset(g_visitedCp, 0, sizeof(g_visitedCp));
                g_lastNavCpIndex = outData.curCpIndex;
            }
            g_lastNavMap = rootMap;
            g_lastNavLap = outData.curLap;
            g_lastNavRaceStart = outData.raceStartTimeMs;

            if (hasCh) {
                const Vec3 carLeft = Normalize({ ch.xx, ch.yx, ch.zx }, { 1.0f, 0.0f, 0.0f });
                const Vec3 carDir  = Normalize({ ch.xz, ch.yz, ch.zz }, { 0.0f, 0.0f, 1.0f });
                const Vec3 carPos{ ch.tx, ch.ty, ch.tz };

                if (outData.curCpIndex > g_lastNavCpIndex && g_lastNavCpIndex >= 0) {
                    const int delta = (std::min)(outData.curCpIndex - g_lastNavCpIndex, 4);
                    for (int step = 0; step < delta; ++step) {
                        int nearIdx = -1;
                        float nearD2 = 80.0f * 80.0f;
                        for (int i = 0; i < g_cachedWaypointCount; ++i) {
                            if (!g_cachedWaypoints[i].isCp || g_visitedCp[i]) continue;
                            const float dx = g_cachedWaypoints[i].x - carPos.x;
                            const float dy = g_cachedWaypoints[i].y - carPos.y;
                            const float dz = g_cachedWaypoints[i].z - carPos.z;
                            const float d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 < nearD2) {
                                nearD2 = d2;
                                nearIdx = i;
                            }
                        }
                        if (nearIdx < 0) break;
                        g_visitedCp[nearIdx] = true;
                        const float cx0 = g_cachedWaypoints[nearIdx].x;
                        const float cy0 = g_cachedWaypoints[nearIdx].y;
                        const float cz0 = g_cachedWaypoints[nearIdx].z;
                        for (int i = 0; i < g_cachedWaypointCount; ++i) {
                            if (!g_cachedWaypoints[i].isCp || g_visitedCp[i]) continue;
                            const float dx = g_cachedWaypoints[i].x - cx0;
                            const float dy = g_cachedWaypoints[i].y - cy0;
                            const float dz = g_cachedWaypoints[i].z - cz0;
                            if ((dx * dx + dy * dy + dz * dz) <= (12.0f * 12.0f)) {
                                g_visitedCp[i] = true;
                            }
                        }
                    }
                }
                g_lastNavCpIndex = outData.curCpIndex;

                int cpNodes = 0;
                int unvisitedCpNodes = 0;
                int finNodes = 0;
                int32_t cpOrders[kMaxCachedWaypoints] = {};
                for (int i = 0; i < g_cachedWaypointCount; ++i) {
                    if (g_cachedWaypoints[i].isCp) {
                        cpOrders[cpNodes++] = g_cachedWaypoints[i].order;
                        if (!g_visitedCp[i]) ++unvisitedCpNodes;
                    }
                    if (g_cachedWaypoints[i].isFinish) {
                        ++finNodes;
                    }
                }

                // Collect sorted unique checkpoint order numbers if defined by map
                int uniqueOrdCount = 0;
                int32_t uniqueOrds[kMaxCachedWaypoints] = {};
                if (cpNodes > 0) {
                    std::sort(cpOrders, cpOrders + cpNodes);
                    for (int i = 0; i < cpNodes; ++i) {
                        if (uniqueOrdCount == 0 || cpOrders[i] != uniqueOrds[uniqueOrdCount - 1]) {
                            uniqueOrds[uniqueOrdCount++] = cpOrders[i];
                        }
                    }
                }
                const bool useOrderedCps = (uniqueOrdCount >= 2);
                const bool wantFinish = (finNodes > 0) &&
                    ((outData.totalCheckpoints <= 0 && cpNodes == 0) ||
                     (outData.totalCheckpoints > 0 && outData.curCpIndex >= outData.totalCheckpoints) ||
                     (!useOrderedCps && cpNodes > 0 && unvisitedCpNodes == 0 && outData.curCpIndex > 0));

                int bestIdx = -1;
                float bestScore = 1e30f;

                if (wantFinish) {
                    for (int i = 0; i < g_cachedWaypointCount; ++i) {
                        if (!g_cachedWaypoints[i].isFinish) continue;
                        const float dx = g_cachedWaypoints[i].x - carPos.x;
                        const float dy = g_cachedWaypoints[i].y - carPos.y;
                        const float dz = g_cachedWaypoints[i].z - carPos.z;
                        const float d2 = dx * dx + dy * dy + dz * dz;
                        if (d2 < bestScore) {
                            bestScore = d2;
                            bestIdx = i;
                        }
                    }
                } else if (cpNodes > 0) {
                    if (useOrderedCps) {
                        const int ordIdx = std::clamp(outData.curCpIndex, 0, uniqueOrdCount - 1);
                        const int32_t targetOrder = uniqueOrds[ordIdx];
                        for (int i = 0; i < g_cachedWaypointCount; ++i) {
                            if (!g_cachedWaypoints[i].isCp || g_cachedWaypoints[i].order != targetOrder) continue;
                            const float dx = g_cachedWaypoints[i].x - carPos.x;
                            const float dy = g_cachedWaypoints[i].y - carPos.y;
                            const float dz = g_cachedWaypoints[i].z - carPos.z;
                            const float d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 < bestScore) {
                                bestScore = d2;
                                bestIdx = i;
                            }
                        }
                    }
                    if (bestIdx < 0) {
                        // Pass 0: closest unvisited CP >= 12m away (penalize CPs behind the car)
                        // Pass 1: closest unvisited CP at any distance
                        // Pass 2: fallback closest CP >= 12m away if all were marked visited
                        for (int pass = 0; pass < 3 && bestIdx < 0; ++pass) {
                            bestScore = 1e30f;
                            for (int i = 0; i < g_cachedWaypointCount; ++i) {
                                if (!g_cachedWaypoints[i].isCp) continue;
                                if (pass < 2 && g_visitedCp[i]) continue;
                                const float dx = g_cachedWaypoints[i].x - carPos.x;
                                const float dy = g_cachedWaypoints[i].y - carPos.y;
                                const float dz = g_cachedWaypoints[i].z - carPos.z;
                                const float d2 = dx * dx + dy * dy + dz * dz;
                                if ((pass == 0 || pass == 2) && d2 < (12.0f * 12.0f)) continue;
                                const float fwdDot = dx * carDir.x + dy * carDir.y + dz * carDir.z;
                                const float penalty = ((pass == 0 && fwdDot < -4.0f) ? 2.5f
                                    : ((pass == 2 && fwdDot < -4.0f) ? 4.0f : 1.0f));
                                if (d2 * penalty < bestScore) {
                                    bestScore = d2 * penalty;
                                    bestIdx = i;
                                }
                            }
                        }
                    }
                }

                if (bestIdx >= 0) {
                    const MapWaypoint& wp = g_cachedWaypoints[bestIdx];
                    const float dx = wp.x - carPos.x;
                    const float dy = wp.y - carPos.y;
                    const float dz = wp.z - carPos.z;
                    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                    const float fwdDot = dx * carDir.x + dy * carDir.y + dz * carDir.z;
                    const float rightDot = -(dx * carLeft.x + dy * carLeft.y + dz * carLeft.z);
                    outData.hasCompassTarget = true;
                    outData.compassTargetIsFinish = (wp.isFinish != 0);
                    outData.compassBearingRad = std::atan2(rightDot, fwdDot);
                    outData.compassDistMeters = std::isfinite(dist) ? dist : 0.0f;
                    outData.compassDeltaY = std::isfinite(dy) ? dy : 0.0f;
                }
            }
        }
    }

    return outData.valid;
}

void OnFrameEnd() {
    if (t_depth > 0) {
        uint32_t warnIdx = g_leakedStackLogCount.fetch_add(1, std::memory_order_relaxed);
        if (warnIdx < 5 || (warnIdx % 300) == 0) {
            LOG("WARNING: Unmatched BeginCamRender without EndCamRender at frame end (depth=%d); unwinding stack",
                t_depth);
        }
        for (int i = t_depth - 1; i >= 0; --i) {
            RestoreCameraEntryState(t_stack[i]);
        }
        t_depth = 0;
    }
    const bool inRaceNow = IsInRace();
    if (inRaceNow || OpenXRManager::Get().IsEditorWorldPickActive()) {
        g_hasLastMenuOrigPick = false;
        g_lastMenuPickCam = nullptr;
    }
    if (!inRaceNow) {
        bool clearedModel = false;
        {
            std::lock_guard<std::mutex> lock(g_telemetryMutex);
            const ULONGLONG now = GetTickCount64();
            if (g_vehicleTelemetryMs != 0 && (now - g_vehicleTelemetryMs) > 250) {
                clearedModel = (g_vehicleTelemetry.carModelName[0] != '\0');
                g_vehicleTelemetry.valid = false;
                g_vehicleTelemetry.carModelName[0] = '\0';
                g_vehicleTelemetryMs = 0;
                g_lastLoggedCarModel[0] = '\0';
            }
        }
        if (clearedModel) {
            g_carModelVersion.fetch_add(1, std::memory_order_release);
        }
    }
}

namespace {

bool IsPlaceholderCollName(const char* s) {
    return !s || s[0] == '\0' ||
           _stricmp(s, "_Unassigned") == 0 ||
           _stricmp(s, "Unassigned") == 0 ||
           _stricmp(s, "Unknown Collection") == 0 ||
           _stricmp(s, "Default") == 0 ||
           _stricmp(s, "None") == 0 ||
           _stricmp(s, "ManiaPlanet") == 0 ||
           _stricmp(s, "TMCommon") == 0 ||
           _stricmp(s, "SMCommon") == 0 ||
           _stricmp(s, "Common") == 0 ||
           _stricmp(s, "Vehicles") == 0 ||
           _stricmp(s, "Figurines") == 0 ||
           _stricmp(s, "Actors") == 0;
}

bool IsGenericCarName(const char* s) {
    return IsPlaceholderCollName(s) ||
           _stricmp(s, "CarCommon") == 0 ||
           _stricmp(s, "Vehicle") == 0 ||
           _stricmp(s, "MainBody") == 0;
}

const char* NormalizeTurboCarName(const char* s) {
    if (!s || s[0] == '\0') return nullptr;
    if (_stricmp(s, "Canyon") == 0 || _stricmp(s, "CanyonCar") == 0 || _stricmp(s, "CarCanyon") == 0) {
        return "Canyon";
    }
    if (_stricmp(s, "Valley") == 0 || _stricmp(s, "ValleyCar") == 0 || _stricmp(s, "CarValley") == 0) {
        return "Valley";
    }
    if (_stricmp(s, "Lagoon") == 0 || _stricmp(s, "LagoonCar") == 0 || _stricmp(s, "CarLagoon") == 0) {
        return "Lagoon";
    }
    if (_stricmp(s, "Stadium") == 0 || _stricmp(s, "StadiumCar") == 0 || _stricmp(s, "CarStadium") == 0) {
        return "Stadium";
    }
    return nullptr;
}

void LogProfileDetectionChange(const char* key, const char* mapColl, const char* vehColl,
                               const char* veh, const char* title) {
    static std::mutex s_profLogMtx;
    static char s_lastLoggedKey[128] = {};
    std::lock_guard<std::mutex> lock(s_profLogMtx);
    if (key && key[0] != '\0' && strcmp(s_lastLoggedKey, key) != 0) {
        snprintf(s_lastLoggedKey, sizeof(s_lastLoggedKey), "%s", key);
        LOG("Active mode/car profile detected -> [%s] (mapColl='%s', vehColl='%s', veh='%s', title='%s')",
            key,
            mapColl ? mapColl : "",
            vehColl ? vehColl : "",
            veh ? veh : "",
            title ? title : "");
    }
}

} // namespace

bool GetActiveModeKey(char* outBuf, size_t bufSize) {
    if (!outBuf || bufSize < 2) return false;
    outBuf[0] = '\0';

    void* app = g_app.load(std::memory_order_relaxed);
    if (!app) return false;

    char loadedTitle[96] = {};
    char mapTitle[96] = {};
    char vehicle[64] = {};
    char mapColl[64] = {};
    char vehColl[64] = {};
    bool hasMap = false;

    if (!SafeReadModeComponents(app,
                                loadedTitle, sizeof(loadedTitle),
                                mapTitle, sizeof(mapTitle),
                                vehicle, sizeof(vehicle),
                                mapColl, sizeof(mapColl),
                                &hasMap,
                                vehColl, sizeof(vehColl))) {
        return false;
    }

    if (!hasMap && IsPlaceholderCollName(loadedTitle)) {
        return false;
    }

    const char* rawColl = !IsPlaceholderCollName(vehColl) ? vehColl
                        : (!IsPlaceholderCollName(mapColl) ? mapColl : "");
    if (rawColl[0] != '\0') {
        const char* canon = NormalizeTurboCarName(rawColl);
        snprintf(outBuf, bufSize, "%s", canon ? canon : rawColl);
        return outBuf[0] != '\0';
    }

    const char* fallback = !IsPlaceholderCollName(loadedTitle) ? loadedTitle
                         : (!IsPlaceholderCollName(mapTitle) ? mapTitle : "");
    if (fallback[0] == '\0') return false;
    snprintf(outBuf, bufSize, "%s", fallback);
    return outBuf[0] != '\0';
}

bool GetActiveCarProfileKey(char* outBuf, size_t bufSize, char* outLegacyFallback, size_t fallbackSize) {
    if (outLegacyFallback && fallbackSize > 0) outLegacyFallback[0] = '\0';
    if (!outBuf || bufSize < 2) return false;
    outBuf[0] = '\0';

    void* app = g_app.load(std::memory_order_relaxed);
    char loadedTitle[96] = {};
    char mapTitle[96] = {};
    char vehicle[64] = {};
    char mapColl[64] = {};
    char vehColl[64] = {};
    bool hasMap = false;

    if (app) {
        SafeReadModeComponents(app,
                               loadedTitle, sizeof(loadedTitle),
                               mapTitle, sizeof(mapTitle),
                               vehicle, sizeof(vehicle),
                               mapColl, sizeof(mapColl),
                               &hasMap,
                               vehColl, sizeof(vehColl));
    }

    const char* titleForLegacy = (_stricmp(mapTitle, "TMCE@nadeolabs") == 0)
        ? "TMCE@nadeolabs"
        : (!IsPlaceholderCollName(mapTitle) ? mapTitle
        : (!IsPlaceholderCollName(loadedTitle) ? loadedTitle : ""));
    if (titleForLegacy[0] != '\0' && outLegacyFallback && fallbackSize > 1) {
        snprintf(outLegacyFallback, fallbackSize, "%s", titleForLegacy);
    }

    const char* activeTitle = (mapTitle[0] != '\0') ? mapTitle : loadedTitle;

    // 1. Live non-generic car model from telemetry
    if (IsInRace()) {
        char liveModel[64] = {};
        {
            std::lock_guard<std::mutex> lock(g_telemetryMutex);
            const uint64_t now = GetTickCount64();
            if (g_vehicleTelemetry.valid && g_vehicleTelemetryMs != 0 && (now - g_vehicleTelemetryMs) < 1500) {
                snprintf(liveModel, sizeof(liveModel), "%s", g_vehicleTelemetry.carModelName);
            }
        }
        if (!IsGenericCarName(liveModel)) {
            const char* canon = NormalizeTurboCarName(liveModel);
            if (canon) {
                snprintf(outBuf, bufSize, "%s", canon);
            } else {
                snprintf(outBuf, bufSize, "Car_%s", liveModel);
            }
            LogProfileDetectionChange(outBuf, mapColl, vehColl, liveModel, activeTitle);
            return true;
        }
    }

    // 2. Map vehicle name override (+0x34)
    if (!IsGenericCarName(vehicle)) {
        const char* canon = NormalizeTurboCarName(vehicle);
        if (canon) {
            snprintf(outBuf, bufSize, "%s", canon);
        } else {
            snprintf(outBuf, bufSize, "Car_%s", vehicle);
        }
        LogProfileDetectionChange(outBuf, mapColl, vehColl, vehicle, activeTitle);
        return true;
    }

    // 3. Map vehicle collection override (+0x38)
    if (!IsPlaceholderCollName(vehColl)) {
        const char* canon = NormalizeTurboCarName(vehColl);
        snprintf(outBuf, bufSize, "%s", canon ? canon : vehColl);
        LogProfileDetectionChange(outBuf, mapColl, vehColl, vehicle, activeTitle);
        return true;
    }

    // 4. Map collection / environment (+0x2C, fallback [rootMap+0x28C]+0x3C)
    if (!IsPlaceholderCollName(mapColl)) {
        const char* canon = NormalizeTurboCarName(mapColl);
        snprintf(outBuf, bufSize, "%s", canon ? canon : mapColl);
        LogProfileDetectionChange(outBuf, mapColl, vehColl, vehicle, activeTitle);
        return true;
    }

    // 5. Fallback only once in a race to avoid transient loading-screen flips
    if (!hasMap) {
        return false;
    }
    if (IsInRace() && titleForLegacy[0] != '\0') {
        snprintf(outBuf, bufSize, "%s", titleForLegacy);
        LogProfileDetectionChange(outBuf, mapColl, vehColl, vehicle, activeTitle);
        return true;
    }
    return false;
}

uint32_t GetCarModelVersion() {
    return g_carModelVersion.load(std::memory_order_acquire);
}

void GetLastSceneDepthParams(float& outNearZ, float& outFarZ, uint32_t& outZMode) {
    outNearZ = g_lastSceneNearZ.load(std::memory_order_relaxed);
    outFarZ  = g_lastSceneFarZ.load(std::memory_order_relaxed);
    outZMode = g_lastSceneZMode.load(std::memory_order_relaxed);
}

bool GetLastCameraWorldPos(float outPos[3]) {
    if (!outPos || !g_lastWorldCamValid.load(std::memory_order_relaxed)) {
        return false;
    }
    outPos[0] = g_lastWorldCamX.load(std::memory_order_relaxed);
    outPos[1] = g_lastWorldCamY.load(std::memory_order_relaxed);
    outPos[2] = g_lastWorldCamZ.load(std::memory_order_relaxed);
    return std::isfinite(outPos[0]) && std::isfinite(outPos[1]) && std::isfinite(outPos[2]);
}

bool IsDualEyeHookReady() {
    return g_installed.load(std::memory_order_acquire) &&
           g_origRenderFrame != nullptr &&
           g_origEndStereoEye != nullptr;
}

bool IsRearMirrorHookReady() {
    return g_installed.load(std::memory_order_acquire) &&
           g_origRenderFrame != nullptr &&
           g_origRenderOverlaysInner != nullptr &&
           g_origEndStereoEye != nullptr;
}

bool IsRearMirrorPassActive() {
    return g_rearMirrorPassActive.load(std::memory_order_acquire);
}

bool IsSpectatorOrReplay() {
    return g_cachedIsSpectatorOrReplay.load(std::memory_order_relaxed);
}

bool IsTabletopDioramaActive() {
    return g_cachedTabletopActive.load(std::memory_order_relaxed);
}

void ResetTabletopReplayState() {
    std::lock_guard<std::mutex> lock(g_tabletopMutex);
    g_tabletopPan[0] = 0.0f;
    g_tabletopPan[1] = 0.0f;
    g_tabletopPan[2] = 0.0f;
    g_tabletopYaw = 0.0f;
    g_tabletopPitch = -0.48f;
    g_tabletopCockpitOverride = false;
    g_tabletopHasSmoothTarget = false;
    g_tabletopLastFrameMs = 0;
}

void ApplyTabletopCameraDelta(const TabletopCameraDelta& delta) {
    if (!delta.hasInput) return;

    if (delta.toggleCockpitView) {
        bool nextCockpit = false;
        bool enableTabletop = false;
        {
            std::lock_guard<std::mutex> lock(GetVRConfigMutex());
            enableTabletop = GetVRConfig().enableTabletopReplay;
        }
        {
            std::lock_guard<std::mutex> lock(g_tabletopMutex);
            g_tabletopCockpitOverride = !g_tabletopCockpitOverride;
            nextCockpit = g_tabletopCockpitOverride;
        }
        const bool isSpec = g_cachedIsSpectatorOrReplay.load(std::memory_order_relaxed);
        g_cachedTabletopActive.store(enableTabletop && isSpec && !nextCockpit, std::memory_order_relaxed);
        LOG("Tabletop Replay view toggled -> %s", nextCockpit ? "1:1 Cockpit/Normal Cam" : "Tabletop Diorama");
        return;
    }

    if (delta.resetPose) {
        std::lock_guard<std::mutex> lock(g_tabletopMutex);
        g_tabletopPan[0] = 0.0f;
        g_tabletopPan[1] = 0.0f;
        g_tabletopPan[2] = 0.0f;
        g_tabletopYaw = 0.0f;
        g_tabletopPitch = -0.48f;
    }

    {
        std::lock_guard<std::mutex> lock(g_tabletopMutex);
        if (std::isfinite(delta.panX)) g_tabletopPan[0] = std::clamp(g_tabletopPan[0] + delta.panX, -250.0f, 250.0f);
        if (std::isfinite(delta.panY)) g_tabletopPan[1] = std::clamp(g_tabletopPan[1] + delta.panY, -120.0f, 250.0f);
        if (std::isfinite(delta.panZ)) g_tabletopPan[2] = std::clamp(g_tabletopPan[2] + delta.panZ, -250.0f, 250.0f);
        if (std::isfinite(delta.yawDelta)) g_tabletopYaw = WrapAnglePi(g_tabletopYaw + delta.yawDelta);
        if (std::isfinite(delta.pitchDelta)) g_tabletopPitch = std::clamp(g_tabletopPitch + delta.pitchDelta, -1.35f, 0.25f);
    }

    if (std::isfinite(delta.scaleMul) && std::fabs(delta.scaleMul - 1.0f) > 1e-4f) {
        std::lock_guard<std::mutex> lock(GetVRConfigMutex());
        VRConfig& cfg = GetVRConfig();
        cfg.tabletopReplayScale = std::clamp(cfg.tabletopReplayScale * delta.scaleMul, 2.0f, 40.0f);
    }
}

} // namespace GameHooks

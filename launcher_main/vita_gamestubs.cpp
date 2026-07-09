#include <stdio.h>
#include <string.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include "tier1/interface.h"
#include "eiface.h"
#include "cdll_int.h"
#include "iprediction.h"
#include "icliententitylist.h"
#include "ivguicenterprint.h"
#include "engine/IClientLeafSystem.h"

// sceIoWrite(1, ...) produces TTY output on Vita3K; sceClibPrintf does not (no TTY callback)
#define VITA_TRACE(fmt, ...) do { \
	char _vt_buf[384]; \
	sceClibSnprintf(_vt_buf, sizeof(_vt_buf), "[VITA] " fmt "\n", ##__VA_ARGS__); \
	sceIoWrite(1, _vt_buf, sceClibStrnlen(_vt_buf, sizeof(_vt_buf))); \
} while(0)

// ========== Server Interface Stubs ==========

class CVitaServerGameDLL : public IServerGameDLL
{
public:
	bool DLLInit(CreateInterfaceFn, CreateInterfaceFn, CreateInterfaceFn, CGlobalVars *) override { VITA_TRACE("CVitaServerGameDLL::DLLInit"); return true; }
	bool ReplayInit(CreateInterfaceFn) override { return true; }
	bool GameInit() override { VITA_TRACE("CVitaServerGameDLL::GameInit"); return true; }
	bool LevelInit(char const *, char const *, char const *, char const *, bool, bool) override { VITA_TRACE("CVitaServerGameDLL::LevelInit"); return true; }
	void ServerActivate(edict_t *, int, int) override { VITA_TRACE("CVitaServerGameDLL::ServerActivate"); }
	void GameFrame(bool) override {}
	void PreClientUpdate(bool) override {}
	void LevelShutdown() override {}
	void GameShutdown() override {}
	void DLLShutdown() override {}
	float GetTickInterval() const override { VITA_TRACE("CVitaServerGameDLL::GetTickInterval"); return 0.015f; }
	ServerClass *GetAllServerClasses() override { return NULL; }
	const char *GetGameDescription() override { return "Half-Life 2 Vita"; }
	void CreateNetworkStringTables() override {}
	CSaveRestoreData *SaveInit(int) override { return NULL; }
	void SaveWriteFields(CSaveRestoreData *, const char *, void *, datamap_t *, typedescription_t *, int) override {}
	void SaveReadFields(CSaveRestoreData *, const char *, void *, datamap_t *, typedescription_t *, int) override {}
	void SaveGlobalState(CSaveRestoreData *) override {}
	void RestoreGlobalState(CSaveRestoreData *) override {}
	void PreSave(CSaveRestoreData *) override {}
	void Save(CSaveRestoreData *) override {}
	void GetSaveComment(char *comment, int maxlength, float, float, bool) override { if (maxlength > 0) comment[0] = 0; }
	void WriteSaveHeaders(CSaveRestoreData *) override {}
	void ReadRestoreHeaders(CSaveRestoreData *) override {}
	void Restore(CSaveRestoreData *, bool) override {}
	bool IsRestoring() override { return false; }
	int CreateEntityTransitionList(CSaveRestoreData *, int) override { return 0; }
	void BuildAdjacentMapList() override {}
	bool GetUserMessageInfo(int, char *, int, int &) override { return false; }
	CStandardSendProxies *GetStandardSendProxies() override { return NULL; }
	void PostInit() override {}
	void Think(bool) override {}
	void PreSaveGameLoaded(char const *, bool) override {}
	bool ShouldHideServer() override { return false; }
	void InvalidateMdlCache() override {}
	void OnQueryCvarValueFinished(QueryCvarCookie_t, edict_t *, EQueryCvarValueStatus, const char *, const char *) override {}
	void GameServerSteamAPIActivated() override {}
	void GameServerSteamAPIShutdown() override {}
	void SetServerHibernation(bool) override {}
	IServerGCLobby *GetServerGCLobby() override { return NULL; }
	const char *GetServerBrowserMapOverride() override { return NULL; }
	const char *GetServerBrowserGameData() override { return ""; }
	void Status(void (*)(const char *, ...)) override {}
	void PrepareLevelResources(char *, size_t, char *, size_t) override {}
	ePrepareLevelResourcesResult AsyncPrepareLevelResources(char *, size_t, char *, size_t, float *) override { return ePrepareLevelResources_Prepared; }
	eCanProvideLevelResult CanProvideLevel(char *, int) override { return eCanProvideLevel_CannotProvide; }
	bool IsManualMapChangeOkay(const char **) override { return true; }
};

class CVitaServerGameEnts : public IServerGameEnts
{
public:
	void SetDebugEdictBase(edict_t *) override {}
	void MarkEntitiesAsTouching(edict_t *, edict_t *) override {}
	void FreeContainingEntity(edict_t *) override {}
	edict_t *BaseEntityToEdict(CBaseEntity *) override { return NULL; }
	CBaseEntity *EdictToBaseEntity(edict_t *) override { return NULL; }
	void CheckTransmit(CCheckTransmitInfo *, const unsigned short *, int) override {}
};

class CVitaServerGameClients : public IServerGameClients
{
public:
	void GetPlayerLimits(int &min, int &max, int &defaultMax) const override { min = 1; max = 1; defaultMax = 1; }
	bool ClientConnect(edict_t *, const char *, const char *, char *, int) override { return true; }
	void ClientActive(edict_t *, bool) override {}
	void ClientDisconnect(edict_t *) override {}
	void ClientPutInServer(edict_t *, char const *) override {}
	void ClientCommand(edict_t *, const CCommand &) override {}
	void SetCommandClient(int) override {}
	void ClientSettingsChanged(edict_t *) override {}
	void ClientSetupVisibility(edict_t *, edict_t *, unsigned char *, int) override {}
	float ProcessUsercmds(edict_t *, bf_read *, int, int, int, bool, bool) override { return 0.0f; }
	void PostClientMessagesSent_DEPRECIATED() override {}
	CPlayerState *GetPlayerState(edict_t *) override { return NULL; }
	void ClientEarPosition(edict_t *, Vector *) override {}
	int GetReplayDelay(edict_t *, int &) override { return 0; }
	void GetBugReportInfo(char *, int) override {}
	void NetworkIDValidated(const char *, const char *) override {}
	void ClientCommandKeyValues(edict_t *, KeyValues *) override {}
	void ClientSpawned(edict_t *) override {}
};

class CVitaServerDLLSharedAppSystems : public IServerDLLSharedAppSystems
{
public:
	int Count() override { return 0; }
	char const *GetDllName(int) override { return ""; }
	char const *GetInterfaceName(int) override { return ""; }
};

// ========== Client Interface Stubs ==========

class CVitaClientDLL : public IBaseClientDLL
{
public:
	int Init(CreateInterfaceFn, CreateInterfaceFn, CGlobalVarsBase *) override { VITA_TRACE("CVitaClientDLL::Init"); return 1; }
	void PostInit() override { VITA_TRACE("CVitaClientDLL::PostInit"); }
	void Shutdown() override {}
	bool ReplayInit(CreateInterfaceFn) override { return false; }
	bool ReplayPostInit() override { return false; }
	void LevelInitPreEntity(char const *) override { VITA_TRACE("CVitaClientDLL::LevelInitPreEntity"); }
	void LevelInitPostEntity() override { VITA_TRACE("CVitaClientDLL::LevelInitPostEntity"); }
	void LevelShutdown() override {}
	ClientClass *GetAllClasses() override { VITA_TRACE("CVitaClientDLL::GetAllClasses"); return NULL; }
	int HudVidInit() override { return 0; }
	void HudProcessInput(bool) override {}
	void HudUpdate(bool) override { VITA_TRACE("CVitaClientDLL::HudUpdate"); }
	void HudReset() override {}
	void HudText(char const *) override {}
	void IN_ActivateMouse() override {}
	void IN_DeactivateMouse() override {}
	void IN_Accumulate() override {}
	void IN_ClearStates() override {}
	bool IN_IsKeyDown(const char *, bool &) override { return false; }
	void IN_OnMouseWheeled(int) override {}
	int IN_KeyEvent(int, ButtonCode_t, const char *) override { return 1; }
	void CreateMove(int, float, bool) override {}
	void ExtraMouseSample(float, bool) override {}
	bool WriteUsercmdDeltaToBuffer(bf_write *, int, int, bool) override { return true; }
	void EncodeUserCmdToBuffer(bf_write &, int) override {}
	void DecodeUserCmdFromBuffer(bf_read &, int) override {}
	void View_Render(vrect_t *) override { VITA_TRACE("CVitaClientDLL::View_Render"); }
	void RenderView(const CViewSetup &, int, int) override {}
	void View_Fade(ScreenFade_t *) override {}
	void SetCrosshairAngle(const QAngle &) override {}
	void InitSprite(CEngineSprite *, const char *) override {}
	void ShutdownSprite(CEngineSprite *) override {}
	int GetSpriteSize() const override { return 0; }
	void VoiceStatus(int, qboolean) override {}
	void InstallStringTableCallback(char const *) override {}
	void FrameStageNotify(ClientFrameStage_t stage) override { VITA_TRACE("CVitaClientDLL::FrameStageNotify %d", stage); }
	bool DispatchUserMessage(int, bf_read &) override { return false; }
	CSaveRestoreData *SaveInit(int) override { return NULL; }
	void SaveWriteFields(CSaveRestoreData *, const char *, void *, datamap_t *, typedescription_t *, int) override {}
	void SaveReadFields(CSaveRestoreData *, const char *, void *, datamap_t *, typedescription_t *, int) override {}
	void PreSave(CSaveRestoreData *) override {}
	void Save(CSaveRestoreData *) override {}
	void WriteSaveHeaders(CSaveRestoreData *) override {}
	void ReadRestoreHeaders(CSaveRestoreData *) override {}
	void Restore(CSaveRestoreData *, bool) override {}
	void DispatchOnRestore() override {}
	CStandardRecvProxies *GetStandardRecvProxies() override { return NULL; }
	void WriteSaveGameScreenshot(const char *) override {}
	void EmitSentenceCloseCaption(char const *) override {}
	void EmitCloseCaption(char const *, float) override {}
	bool CanRecordDemo(char *, int) const override { return true; }
	void OnDemoRecordStart(char const *) override {}
	void OnDemoRecordStop() override {}
	void OnDemoPlaybackStart(char const *) override {}
	void OnDemoPlaybackStop() override {}
	bool ShouldDrawDropdownConsole() override { return false; }
	int GetScreenWidth() override { return 960; }
	int GetScreenHeight() override { return 544; }
	void WriteSaveGameScreenshotOfSize(const char *, int, int, bool, bool) override {}
	bool GetPlayerView(CViewSetup &) override { return false; }
	void SetupGameProperties(CUtlVector<XUSER_CONTEXT> &, CUtlVector<XUSER_PROPERTY> &) override {}
	uint GetPresenceID(const char *) override { return 0; }
	const char *GetPropertyIdString(const uint) override { return ""; }
	void GetPropertyDisplayString(uint, uint, char *, int) override {}
	void StartStatsReporting(HANDLE, bool) override {}
	void InvalidateMdlCache() override {}
	void IN_SetSampleTime(float) override {}
	void ReloadFilesInList(IFileList *) override {}
	bool HandleUiToggle() override { return true; }
	bool ShouldAllowConsole() override { return true; }
	CRenamedRecvTableInfo *GetRenamedRecvTableInfos() override { return NULL; }
	CMouthInfo *GetClientUIMouthInfo() override { return NULL; }
	void FileReceived(const char *, unsigned int) override {}
	const char *TranslateEffectForVisionFilter(const char *, const char *) override { return ""; }
	void ClientAdjustStartSoundParams(struct StartSoundParams_t &) override {}
	bool DisconnectAttempt() override { return false; }
	bool IsConnectedUserInfoChangeAllowed(IConVar *) override { return true; }
	void IN_TouchEvent(int, int, int, int) override {}
};

class CVitaPrediction : public IPrediction
{
public:
	void Init() override {}
	void Shutdown() override {}
	void Update(int, bool, int, int) override {}
	void PreEntityPacketReceived(int, int) override {}
	void PostEntityPacketReceived() override {}
	void PostNetworkDataReceived(int) override {}
	void OnReceivedUncompressedPacket() override {}
	void GetViewOrigin(Vector &) override {}
	void SetViewOrigin(Vector &) override {}
	void GetViewAngles(QAngle &) override {}
	void SetViewAngles(QAngle &) override {}
	void GetLocalViewAngles(QAngle &) override {}
	void SetLocalViewAngles(QAngle &) override {}
};

class CVitaClientEntityList : public IClientEntityList
{
public:
	IClientNetworkable *GetClientNetworkable(int) override { return NULL; }
	IClientNetworkable *GetClientNetworkableFromHandle(CBaseHandle) override { return NULL; }
	IClientUnknown *GetClientUnknownFromHandle(CBaseHandle) override { return NULL; }
	IClientEntity *GetClientEntity(int) override { return NULL; }
	IClientEntity *GetClientEntityFromHandle(CBaseHandle) override { return NULL; }
	int NumberOfEntities(bool) override { return 0; }
	int GetHighestEntityIndex() override { return -1; }
	void SetMaxEntities(int) override {}
	int GetMaxEntities() override { return 0; }
};

class CVitaCenterPrint : public ICenterPrint
{
public:
	void SetTextColor(int, int, int, int) override {}
	void Print(char *) override {}
	void Print(wchar_t *) override {}
	void ColorPrint(int, int, int, int, char *) override {}
	void ColorPrint(int, int, int, int, wchar_t *) override {}
	void Clear() override {}
};

class CVitaClientLeafSystem : public IClientLeafSystemEngine
{
public:
	void CreateRenderableHandle(IClientRenderable *, bool) override {}
	void RemoveRenderable(ClientRenderHandle_t) override {}
	void AddRenderableToLeaves(ClientRenderHandle_t, int, unsigned short *) override {}
	void ChangeRenderableRenderGroup(ClientRenderHandle_t, RenderGroup_t) override {}
};

class CVitaClientDLLSharedAppSystems : public IClientDLLSharedAppSystems
{
public:
	int Count() override { return 0; }
	char const *GetDllName(int) override { return ""; }
	char const *GetInterfaceName(int) override { return ""; }
};

// ========== Interface Registration ==========

EXPOSE_SINGLE_INTERFACE(CVitaServerGameDLL, IServerGameDLL, INTERFACEVERSION_SERVERGAMEDLL)
EXPOSE_SINGLE_INTERFACE(CVitaServerGameEnts, IServerGameEnts, INTERFACEVERSION_SERVERGAMEENTS)
EXPOSE_SINGLE_INTERFACE(CVitaServerGameClients, IServerGameClients, INTERFACEVERSION_SERVERGAMECLIENTS)
EXPOSE_SINGLE_INTERFACE(CVitaServerDLLSharedAppSystems, IServerDLLSharedAppSystems, SERVER_DLL_SHARED_APPSYSTEMS)
EXPOSE_SINGLE_INTERFACE(CVitaClientDLL, IBaseClientDLL, CLIENT_DLL_INTERFACE_VERSION)
EXPOSE_SINGLE_INTERFACE(CVitaPrediction, IPrediction, VCLIENT_PREDICTION_INTERFACE_VERSION)
EXPOSE_SINGLE_INTERFACE(CVitaClientEntityList, IClientEntityList, VCLIENTENTITYLIST_INTERFACE_VERSION)
EXPOSE_SINGLE_INTERFACE(CVitaCenterPrint, ICenterPrint, VCENTERPRINT_INTERFACE_VERSION)
EXPOSE_SINGLE_INTERFACE(CVitaClientLeafSystem, IClientLeafSystemEngine, CLIENTLEAFSYSTEM_INTERFACE_VERSION)
EXPOSE_SINGLE_INTERFACE(CVitaClientDLLSharedAppSystems, IClientDLLSharedAppSystems, CLIENT_DLL_SHARED_APPSYSTEMS)

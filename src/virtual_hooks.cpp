/**
 * =============================================================================
 * CS2Fixes
 * Copyright (C) 2023-2026 Source2ZE
 * =============================================================================
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License, version 3.0, as published by the
 * Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "virtual_hooks.h"
#include <algorithm>
#include "adminsystem.h"
#include "cfgparser.h"
#include "commands.h"
#include "common.h"
#include "cs2fixes.h"
#include "cs_gameevents.pb.h"
#include "cstrike15_usermessages.pb.h"
#include "ctimer.h"
#include "detours.h"
#include "engine2/iengineservicemgr.h"
#include "engine2/inetworkgameserver.h"
#include "engine2/ivengineserver2.h"
#include "engine2/serversideclient.h"
#include "entities.h"
#include "entity/ccsplayercontroller.h"
#include "entity/cgameplayerequip.h"
#include "entity/cgamerules.h"
#include "entity/customhudlayout.h"
#include "entity/services.h"
#include "entitylistener.h"
#include "entitysystem.h"
#include "entwatch.h"
#include "eventlistener.h"
#include "gameconfig.h"
#include "gameevents.pb.h"
#include "gametrace.h"
#include "idlemanager.h"
#include "khook_helpers.h"
#include "leader.h"
#include "map_votes.h"
#include "mapmigrations.h"
#include "module.h"
#include "networkstringtabledefs.h"
#include "panoramavote.h"
#include "playermanager.h"
#include "soundeventinfo.h"
#include "soundeventlimiter.h"
#include "tier0/icvar.h"
#include "tier0/splitstring.h"
#include "tier0/vprof.h"
#include "usermessages.pb.h"
#include "votemanager.h"
#include "zombiereborn.h"

#include "tier0/memdbgon.h"

KHOOK_VIRTUAL(GameFrame, &IServerGameDLL::GameFrame, g_pSource2Server, nullptr, Hook_GameFrame_Post);
KHOOK_VIRTUAL(GameServerSteamAPIActivated, &IServerGameDLL::GameServerSteamAPIActivated, g_pSource2Server, Hook_GameServerSteamAPIActivated, nullptr);
KHOOK_VIRTUAL(ApplyGameSettings, &IServerGameDLL::ApplyGameSettings, g_pSource2Server, Hook_ApplyGameSettings, nullptr);
KHOOK_VIRTUAL(ClientActive, &IServerGameClients::ClientActive, g_pSource2GameClients, nullptr, Hook_ClientActive_Post);
KHOOK_VIRTUAL(ClientDisconnect, &IServerGameClients::ClientDisconnect, g_pSource2GameClients, nullptr, Hook_ClientDisconnect_Post);
KHOOK_VIRTUAL(ClientPutInServer, &IServerGameClients::ClientPutInServer, g_pSource2GameClients, nullptr, Hook_ClientPutInServer_Post);
KHOOK_VIRTUAL(ClientSettingsChanged, &IServerGameClients::ClientSettingsChanged, g_pSource2GameClients, Hook_ClientSettingsChanged, nullptr);
KHOOK_VIRTUAL(OnClientConnected, &IServerGameClients::OnClientConnected, g_pSource2GameClients, Hook_OnClientConnected, nullptr);
KHOOK_VIRTUAL(ClientConnect, &IServerGameClients::ClientConnect, g_pSource2GameClients, Hook_ClientConnect, nullptr);
KHOOK_VIRTUAL(ClientCommand, &IServerGameClients::ClientCommand, g_pSource2GameClients, Hook_ClientCommand, nullptr);
KHOOK_VIRTUAL(ClientSvcUserMessage, &IServerGameClients::ClientSvcUserMessage, g_pSource2GameClients, Hook_ClientSvcUserMessage, nullptr);
KHOOK_VIRTUAL(PostEventAbstract, &IGameEventSystem::PostEventAbstract, g_gameEventSystem, Hook_PostEventAbstract, nullptr);
KHOOK_VIRTUAL(StartupServer, &INetworkServerService::StartupServer, g_pNetworkServerService, nullptr, Hook_StartupServer_Post);
KHOOK_VIRTUAL(CheckTransmit, &ISource2GameEntities::CheckTransmit, g_pSource2GameEntities, nullptr, Hook_CheckTransmit_Post);
KHOOK_VIRTUAL(DispatchConCommand, &ICvar::DispatchConCommand, g_pCVar, Hook_DispatchConCommand, nullptr);
KHOOK_VIRTUAL(SwitchToLoop, &IEngineServiceMgr::SwitchToLoop, g_pEngineServiceMgr, Hook_SwitchToLoop, nullptr);
KHOOK_VIRTUAL(UnloadSpawnGroup, &IVEngineServer2::UnloadSpawnGroup, g_pEngineServer2, Hook_UnloadSpawnGroup, nullptr);

KHook::Virtual<IGameTypes, void, const char*, const CUtlStringList&> createWorkshopMapGroupHook(0U, Hook_CreateWorkshopMapGroup, nullptr);
KHook::Virtual<IGameEventManager2, int, const char*, bool> loadEventsFromFileHook(&IGameEventManager2::LoadEventsFromFile, Hook_LoadEventsFromFile, nullptr);
KHook::Virtual<CServerSideClient, bool, const CNetMessagePB<CCLCMsg_VoiceData>&> processVoiceDataHook(&CServerSideClient::ProcessVoiceData, Hook_ProcessVoiceData, nullptr);
KHook::Virtual<CVPhys2World, void, CUtlVector<TouchLinked_t>*, bool> getTouchingListHook(0U, nullptr, Hook_GetTouchingList_Post);
KHook::Virtual<CCSPlayer_MovementServices, void, double> checkMovingGroundHook(0U, Hook_CheckMovingGround, nullptr);
KHook::Virtual<CCSPlayer_WeaponServices, void, CBasePlayerWeapon*, Vector*, Vector*> dropWeaponHook(0U, nullptr, Hook_DropWeapon_Post);
KHook::Virtual<CGamePlayerEquip, void, InputData_t*> playerEquipUseHook(0U, Hook_PlayerEquipUse, nullptr);
KHook::Virtual<CGamePlayerEquip, void, CEntityPrecacheContext*> playerEquipPrecacheHook(0U, Hook_PlayerEquipPrecache, nullptr);
KHook::Virtual<CTriggerGravity, void, CEntityPrecacheContext*> triggerGravityPrecacheHook(0U, nullptr, Hook_TriggerGravityPrecache_Post);
KHook::Virtual<CTriggerGravity, void, CBaseEntity*> triggerGravityEndTouchHook(0U, nullptr, Hook_TriggerGravityEndTouch_Post);
KHook::Virtual<CCSPlayerPawn, bool, CTakeDamageResult*> onTakeDamageAliveHook(0U, Hook_OnTakeDamage_Alive, nullptr);
KHook::Virtual<CCSPlayerPawn, void, const Vector*, const QAngle*, const Vector*> playerPawnTeleportHook(0U, Hook_CCSPlayerPawn_Teleport, Hook_CCSPlayerPawn_Teleport_Post);
KHook::Virtual<CTraceFilter, bool, CEntityInstance*> pushMoveShouldHitEntityHook(&CTraceFilter::ShouldHitEntity, Hook_TraceFilterPushMove_ShouldHitEntity, nullptr);
KHook::Virtual<CTraceFilter, bool, CEntityInstance*> pushFinalShouldHitEntityHook(&CTraceFilter::ShouldHitEntity, Hook_TraceFilterPushFinal_ShouldHitEntity, nullptr);

IGameEventManager2* g_pCGameEventManagerVTable = nullptr;
CVPhys2World* g_pCVPhys2WorldVTable = nullptr;
CCSPlayer_MovementServices* g_pCCSPlayer_MovementServicesVTable = nullptr;
CCSPlayer_WeaponServices* g_pCCSPlayer_WeaponServicesVTable = nullptr;
CGamePlayerEquip* g_pCGamePlayerEquipVTable = nullptr;
CTriggerGravity* g_pTriggerGravityVTable = nullptr;
CCSPlayerPawn* g_pCCSPlayerPawnVTable = nullptr;
CServerSideClient* g_pCServerSideClientVTable = nullptr;
CTraceFilter* g_pCTraceFilterPushMoveVTable = nullptr;
CTraceFilter* g_pCTraceFilterPushFinalVTable = nullptr;

template <typename CLASS, typename RETURN, typename... ARGS>
bool SetupVirtualHook(KHook::Virtual<CLASS, RETURN, ARGS...>& hook, const char* name, CLASS* pInstance = nullptr)
{
	int offset = g_GameConfig->GetOffset(name);
	if (offset == -1)
	{
		Panic("Failed to find offset for %s\n", name);
		g_bRequiredInitLoaded = false;
		return false;
	}

	hook.Configure(offset);

	if (pInstance)
		hook.Add(pInstance);

	return true;
}

template <typename CLASS, typename RETURN, typename... ARGS>
void SetupGlobalVirtualHook(KHook::Virtual<CLASS, RETURN, ARGS...>& hook, CLASS*& pVTable, CModule* module, const char* className, const char* offsetName = nullptr)
{
	if (!pVTable)
		pVTable = (CLASS*)module->FindVirtualTable(className);

	if (!pVTable)
	{
		Panic("Failed to find %s vtable\n", className);
		g_bRequiredInitLoaded = false;
		return;
	}

	if (offsetName && !SetupVirtualHook(hook, offsetName))
		return;

	hook.AddGlobal((CLASS*)&pVTable);
}

void InitVirtualHooks()
{
	SetupVirtualHook(createWorkshopMapGroupHook, "IGameTypes_CreateWorkshopMapGroup", g_pGameTypes);

	SetupGlobalVirtualHook(loadEventsFromFileHook, g_pCGameEventManagerVTable, modules::server, "CGameEventManager");
	SetupGlobalVirtualHook(processVoiceDataHook, g_pCServerSideClientVTable, modules::engine, "CServerSideClient");
	SetupGlobalVirtualHook(getTouchingListHook, g_pCVPhys2WorldVTable, modules::vphysics2, "CVPhys2World", "CVPhys2World::GetTouchingList");
	SetupGlobalVirtualHook(checkMovingGroundHook, g_pCCSPlayer_MovementServicesVTable, modules::server, "CCSPlayer_MovementServices", "CCSPlayer_MovementServices::CheckMovingGround");
	SetupGlobalVirtualHook(dropWeaponHook, g_pCCSPlayer_WeaponServicesVTable, modules::server, "CCSPlayer_WeaponServices", "CCSPlayer_WeaponServices::DropWeapon");
	SetupGlobalVirtualHook(playerEquipUseHook, g_pCGamePlayerEquipVTable, modules::server, "CGamePlayerEquip", "CBaseEntity::Use");
	SetupGlobalVirtualHook(playerEquipPrecacheHook, g_pCGamePlayerEquipVTable, modules::server, "CGamePlayerEquip", "CBaseEntity::Precache");
	SetupGlobalVirtualHook(triggerGravityPrecacheHook, g_pTriggerGravityVTable, modules::server, "CTriggerGravity", "CBaseEntity::Precache");
	SetupGlobalVirtualHook(triggerGravityEndTouchHook, g_pTriggerGravityVTable, modules::server, "CTriggerGravity", "CBaseEntity::EndTouch");
	SetupGlobalVirtualHook(onTakeDamageAliveHook, g_pCCSPlayerPawnVTable, modules::server, "CCSPlayerPawn", "CCSPlayerPawn::OnTakeDamage_Alive");
	SetupGlobalVirtualHook(playerPawnTeleportHook, g_pCCSPlayerPawnVTable, modules::server, "CCSPlayerPawn", "Teleport");
	SetupGlobalVirtualHook(pushMoveShouldHitEntityHook, g_pCTraceFilterPushMoveVTable, modules::server, "CTraceFilterPushMove");
	SetupGlobalVirtualHook(pushFinalShouldHitEntityHook, g_pCTraceFilterPushFinalVTable, modules::server, "CTraceFilterPushFinal");
}

void RemoveVirtualHooks()
{
	loadEventsFromFileHook.RemoveGlobal((IGameEventManager2*)&g_pCGameEventManagerVTable);
	processVoiceDataHook.RemoveGlobal((CServerSideClient*)&g_pCServerSideClientVTable);
	createWorkshopMapGroupHook.Remove(g_pGameTypes);
	getTouchingListHook.RemoveGlobal((CVPhys2World*)&g_pCVPhys2WorldVTable);
	checkMovingGroundHook.RemoveGlobal((CCSPlayer_MovementServices*)&g_pCCSPlayer_MovementServicesVTable);
	dropWeaponHook.RemoveGlobal((CCSPlayer_WeaponServices*)&g_pCCSPlayer_WeaponServicesVTable);
	playerEquipUseHook.RemoveGlobal((CGamePlayerEquip*)&g_pCGamePlayerEquipVTable);
	playerEquipPrecacheHook.RemoveGlobal((CGamePlayerEquip*)&g_pCGamePlayerEquipVTable);
	triggerGravityPrecacheHook.RemoveGlobal((CTriggerGravity*)&g_pTriggerGravityVTable);
	triggerGravityEndTouchHook.RemoveGlobal((CTriggerGravity*)&g_pTriggerGravityVTable);
	onTakeDamageAliveHook.RemoveGlobal((CCSPlayerPawn*)&g_pCCSPlayerPawnVTable);
	playerPawnTeleportHook.RemoveGlobal((CCSPlayerPawn*)&g_pCCSPlayerPawnVTable);
	pushMoveShouldHitEntityHook.RemoveGlobal((CTraceFilter*)&g_pCTraceFilterPushMoveVTable);
	pushFinalShouldHitEntityHook.RemoveGlobal((CTraceFilter*)&g_pCTraceFilterPushFinalVTable);
}

KHook::Return<void> Hook_GameFrame_Post(IServerGameDLL* pThis, bool simulating, bool bFirstTick, bool bLastTick)
{
	/**
	 * simulating:
	 * ***********
	 * true  | game is ticking
	 * false | game is not ticking
	 */

	VPROF_BUDGET("CS2Fixes::Hook_GameFramePost", "CS2FixesPerFrame");

	if (!GetGlobals())
		return {KHook::Action::Ignore};

	if (simulating && g_bHasTicked)
		g_flUniversalTime += GetGlobals()->curtime - g_flLastTickedTime;

	g_flLastTickedTime = GetGlobals()->curtime;
	g_bHasTicked = true;

	RunTimers();
	EntityHandler_OnGameFramePost(simulating, GetGlobals()->tickcount);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_GameServerSteamAPIActivated(IServerGameDLL* pThis)
{
	g_playerManager->OnSteamAPIActivated();

	if (g_cvarVoteManagerEnable.Get() && !g_pMapVoteSystem->IsMapListLoaded())
		g_pMapVoteSystem->LoadMapList();

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ApplyGameSettings(IServerGameDLL* pThis, KeyValues* pKV)
{
	const char* pszMapName;
	uint64 iWorkshopId;

	if (pKV->FindKey("launchoptions") && pKV->FindKey("launchoptions")->FindKey("levelname"))
		pszMapName = pKV->FindKey("launchoptions")->GetString("levelname");
	else
		pszMapName = "";

	if (pKV->FindKey("launchoptions") && pKV->FindKey("launchoptions")->FindKey("customgamemode"))
		iWorkshopId = pKV->FindKey("launchoptions")->GetUint64("customgamemode");
	else
		iWorkshopId = 0;

	g_pCfgParser->ApplyGameSettings(pszMapName);
	g_pMapVoteSystem->ApplyGameSettings(pszMapName, iWorkshopId);
	g_pMapMigrations->ApplyGameSettings(iWorkshopId);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ClientActive_Post(IServerGameClients* pThis, CPlayerSlot slot, bool bLoadGame, const char* pszName, uint64 xuid)
{
	Message("Hook_ClientActive(%d, %d, \"%s\", %lli)\n", slot, bLoadGame, pszName, xuid);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ClientDisconnect_Post(IServerGameClients* pThis, CPlayerSlot slot, ENetworkDisconnectionReason reason, const char* pszName, uint64 xuid, const char* pszNetworkID)
{
	Message("Hook_ClientDisconnect(%d, %d, \"%s\", %lli)\n", slot, reason, pszName, xuid);

	SoundEventLimit_ResetSlot(slot.Get());

	CCSPlayerController* player = CCSPlayerController::FromSlot(slot);

	if (g_cvarEnableZR.Get())
	{
		// Controller team num is not valid post-disconnect, so just check both teams
		if (!ZR_CheckTeamWinConditions(CS_TEAM_T))
			ZR_CheckTeamWinConditions(CS_TEAM_CT);
	}

	ZEPlayer* pPlayer = g_playerManager->GetPlayer(slot);

	if (!pPlayer)
		return {KHook::Action::Ignore};

	// Dont add to c_listdc clients that are downloading MultiAddonManager stuff or were present during a map change
	if (reason != NETWORK_DISCONNECT_LOOPSHUTDOWN && reason != NETWORK_DISCONNECT_SHUTDOWN)
		g_pAdminSystem->AddDisconnectedPlayer(pszName, xuid, pPlayer ? pPlayer->GetIpAddress() : "");

	CCSCustomHudLayout::OnClientDisconnect(slot.Get());
	g_playerManager->OnClientDisconnect(slot);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ClientPutInServer_Post(IServerGameClients* pThis, CPlayerSlot slot, const char* pszName, ClientPutInServerType_t type, uint64 xuid)
{
	Message("Hook_ClientPutInServer(%d, \"%s\", %d, %d, %lli)\n", slot, pszName, type, xuid);

	if (!g_playerManager->GetPlayer(slot))
		return {KHook::Action::Ignore};

	g_playerManager->OnClientPutInServer(slot);

	if (g_cvarEnableZR.Get())
		ZR_Hook_ClientPutInServer(slot, pszName, type, xuid);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ClientSettingsChanged(IServerGameClients* pThis, CPlayerSlot slot)
{
#ifdef _DEBUG
	Message("Hook_ClientSettingsChanged(%d)\n", slot);
#endif

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_OnClientConnected(IServerGameClients* pThis, CPlayerSlot slot, const char* pszName, uint64 xuid, const char* pszNetworkID, const char* pszAddress, bool bFakePlayer)
{
	Message("Hook_OnClientConnected(%d, \"%s\", %lli, \"%s\", \"%s\", %d)\n", slot, pszName, xuid, pszNetworkID, pszAddress, bFakePlayer);

	static ConVarRefAbstract tv_name("tv_name");
	const char* pszTvName = tv_name.GetString().Get();

	// Ideally we would use CServerSideClient::IsHLTV().. but it doesn't work :(
	if (bFakePlayer && V_strcmp(pszName, pszTvName))
		g_playerManager->OnBotConnected(slot);

	return {KHook::Action::Ignore};
}

KHook::Return<bool> Hook_ClientConnect(IServerGameClients* pThis, CPlayerSlot slot, const char* pszName, uint64 xuid, const char* pszNetworkID, bool unk1, CBufferString* pRejectReason)
{
	Message("Hook_ClientConnect(%d, \"%s\", %lli, \"%s\", %d, \"%s\")\n", slot, pszName, xuid, pszNetworkID, unk1, pRejectReason->Get());

	// Player is banned
	if (!g_playerManager->OnClientConnected(slot, xuid, pszNetworkID))
		return {KHook::Action::Supersede, false};

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ClientCommand(IServerGameClients* pThis, CPlayerSlot slot, const CCommand& args)
{
#ifdef _DEBUG
	Message("Hook_ClientCommand(%d, \"%s\")\n", slot, args.GetCommandString());
#endif

	ZEPlayer* pPlayer = g_playerManager->GetPlayer(slot);

	if (g_cvarIdleKickTime.Get() > 0.0f)
	{
		CCSPlayerController* pController = CCSPlayerController::FromSlot(slot);
		if (pPlayer && pController)
		{
			// Only spectators doing spectator commands reset idle timer
			if (pController->m_iTeamNum() == CS_TEAM_SPECTATOR && (!V_stricmp(args[0], "spec_mode") || !V_stricmp(args[0], "spec_prev") || !V_stricmp(args[0], "spec_next")))
				pPlayer->UpdateLastInputTime();
		}
	}

	if (g_cvarVoteManagerEnable.Get() && V_stricmp(args[0], "endmatch_votenextmap") == 0 && args.ArgC() == 2)
	{
		if (g_pMapVoteSystem->RegisterPlayerVote(slot, atoi(args[1])))
			return {KHook::Action::Ignore};
		else
			return {KHook::Action::Supersede};
	}

	if (g_cvarEnableZR.Get() && slot != -1 && !V_strnicmp(args.Arg(0), "jointeam", 8))
	{
		ZR_Hook_ClientCommand_JoinTeam(slot, args);
		return {KHook::Action::Supersede};
	}

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_ClientSvcUserMessage(IServerGameClients* pThis, CPlayerSlot slot, int um_type, uint32 size, const void* buf)
{
	auto pController = CCSPlayerController::FromSlot(slot);

	if (!pController)
		return {KHook::Action::Ignore};

	if (um_type == CS_UM_CustomHudClicked)
	{
		CCSUsrMsg_CustomHudClicked message;

		if (message.ParseFromArray(buf, size))
		{
			CHandle<CCSCustomHudLayout> hLayout = CBaseHandle::FromPackedInt(message.custom_hud_layout());

			if (hLayout.Get())
				hLayout->OnClick(pController, message.button_id());
		}
	}

	return {KHook::Action::Ignore};
}

void SayChatMessageWithTimer(CUserMessageSayText* pMsg)
{
	VPROF("SayChatMessageWithTimer");

	const char* pText = pMsg->text().c_str();
	char buf[256];

	// Filter console message - remove non-alphanumeric chars and convert to lowercase
	uint32 uiTextLength = strlen(pText);
	uint32 uiFilteredTextLength = 0;
	char filteredText[256];

	for (uint32 i = 0; i < uiTextLength; i++)
	{
		if (pText[i] >= 'A' && pText[i] <= 'Z')
			filteredText[uiFilteredTextLength++] = pText[i] + 32;
		if (pText[i] == ' ' || (pText[i] >= '0' && pText[i] <= '9') || (pText[i] >= 'a' && pText[i] <= 'z'))
			filteredText[uiFilteredTextLength++] = pText[i];
	}
	filteredText[uiFilteredTextLength] = '\0';

	// Split console message into words seperated by the space character
	CSplitString words(filteredText, " ");

	// Word count includes the first word "Console:" at index 0, first relevant word is at index 1
	int iWordCount = words.Count();
	uint32 uiTriggerTimerLength = 0;

	if (iWordCount == 2)
		uiTriggerTimerLength = V_StringToUint32(words.Element(1), 0, NULL, NULL, PARSING_FLAG_SKIP_WARNING);

	for (int i = 1; i < iWordCount && uiTriggerTimerLength == 0; i++)
	{
		uint32 uiCurrentValue = V_StringToUint32(words.Element(i), 0, NULL, NULL, PARSING_FLAG_SKIP_WARNING);
		uint32 uiNextWordLength = 0;
		char* pNextWord = NULL;

		if (i + 1 < iWordCount)
		{
			pNextWord = words.Element(i + 1);
			uiNextWordLength = strlen(pNextWord);
		}

		// Case: ... X sec(onds) ... or ... X s ... or ... X min(utes) ...
		if (pNextWord != NULL && uiCurrentValue > 0)
		{
			if (uiNextWordLength == 1)
			{
				if (pNextWord[0] == 's')
					uiTriggerTimerLength = uiCurrentValue;
			}
			else if (uiNextWordLength > 2)
			{
				if (pNextWord[0] == 's' && pNextWord[1] == 'e' && pNextWord[2] == 'c')
					uiTriggerTimerLength = uiCurrentValue;
				if (pNextWord[0] == 'm' && pNextWord[1] == 'i' && pNextWord[2] == 'n')
					uiTriggerTimerLength = uiCurrentValue * 60;
			}
		}

		// Case: ... Xs - only support up to 3 digit numbers (in seconds) for this timer parse method
		if (uiCurrentValue == 0)
		{
			char* pCurrentWord = words.Element(i);
			uint32 uiCurrentScanLength = MIN(strlen(pCurrentWord), 4);

			for (uint32 j = 0; j < uiCurrentScanLength; j++)
			{
				if (pCurrentWord[j] >= '0' && pCurrentWord[j] <= '9')
					continue;

				if (pCurrentWord[j] == 's')
				{
					pCurrentWord[j] = '\0';
					uiTriggerTimerLength = V_StringToUint32(pCurrentWord, 0, NULL, NULL, PARSING_FLAG_SKIP_WARNING);
				}
				break;
			}
		}
	}

	float fCurrentRoundClock = g_pGameRules->m_iRoundTime - (GetGlobals()->curtime - g_pGameRules->m_fRoundStartTime.Get().GetTime());

	// Only display trigger time if the timer is greater than 4 seconds, and time expires within the round
	if ((uiTriggerTimerLength > 4) && (fCurrentRoundClock > uiTriggerTimerLength))
	{
		int iTriggerTime = fCurrentRoundClock - uiTriggerTimerLength;

		// Round timer to nearest whole second
		if ((int)(fCurrentRoundClock - 0.5f) == (int)fCurrentRoundClock)
			iTriggerTime++;

		int mins = iTriggerTime / 60;
		int secs = iTriggerTime % 60;

		V_snprintf(buf, sizeof(buf), "%s %s %s %2d:%02d", " \7CONSOLE:\4", pText + sizeof("Console:"), "\x10- @", mins, secs);
	}
	else
		V_snprintf(buf, sizeof(buf), "%s %s", " \7CONSOLE:\4", pText + sizeof("Console:"));

	pMsg->set_text(buf);
}

CConVar<bool> g_cvarEnableTriggerTimer("cs2f_trigger_timer_enable", FCVAR_NONE, "Whether to process countdown messages said by Console (e.g. Hold for 10 seconds) and append the round time where the countdown resolves", false);
CConVar<bool> g_cvarBlockParticleMsgs("cs2f_block_particle_msgs", FCVAR_NONE, "Whether to block CUserMsg_ParticleManager messages to fix lag/crashes, experimental", false);

// Filters out people using stop/silence sound from hearing the sound events they should not hear
static void StopSound_PostEventAbstract_SosStartSoundEvent(const uint64* clients, const CMsgSosStartSoundEvent* msg)
{
	static std::set<uint32> soundEventHashes;

	ExecuteOnce(
		soundEventHashes.insert(GetSoundEventHash("Weapon_sg556.ZoomIn"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_sg556.ZoomOut"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_AUG.ZoomIn"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_AUG.ZoomOut"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_SSG08.Zoom"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_SSG08.ZoomOut"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_SCAR20.Zoom"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_SCAR20.ZoomOut"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_G3SG1.Zoom"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_G3SG1.ZoomOut"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_AWP.Zoom"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_AWP.ZoomOut"));
		soundEventHashes.insert(GetSoundEventHash("Weapon_Revolver.Prepare"));
		soundEventHashes.insert(GetSoundEventHash("Weapon.AutoSemiAutoSwitch")););

	if (!soundEventHashes.contains(msg->soundevent_hash()))
		return;

	uint64 stopSoundMask = g_playerManager->GetStopSoundMask();
	uint64 silenceSoundMask = g_playerManager->GetSilenceSoundMask();

	if (!msg->has_source_entity_index())
		return;

	CBaseEntity* pSourceEntity = (CBaseEntity*)g_pEntitySystem->GetEntityInstance(CEntityIndex(msg->source_entity_index()));
	int playerSlot = -1;

	if (!pSourceEntity)
		return;

	if (pSourceEntity->IsPawn() && ((CCSPlayerPawn*)pSourceEntity)->GetController())
	{
		playerSlot = ((CCSPlayerPawn*)pSourceEntity)->GetController()->GetPlayerSlot();
	}
	else if (!V_strncasecmp(pSourceEntity->GetClassname(), "weapon_", 7))
	{
		CCSPlayerPawn* pPawn = (CCSPlayerPawn*)pSourceEntity->m_hOwnerEntity().Get();

		if (pPawn && pPawn->IsPawn() && pPawn->GetController())
			playerSlot = pPawn->GetController()->GetPlayerSlot();
	}

	// Remove player who triggered this sound from masks
	// Because some of these sounds never get played locally (Zoom's, Knife Hit/Stab)
	if (playerSlot != -1 && g_playerManager->IsPlayerUsingStopSound(playerSlot))
		stopSoundMask &= ~((uint64)1 << playerSlot);

	if (playerSlot != -1 && g_playerManager->IsPlayerUsingSilenceSound(playerSlot))
		silenceSoundMask &= ~((uint64)1 << playerSlot);

	// Filter out people using stop/silence sound from hearing this sound from other players
	*(uint64*)clients &= ~stopSoundMask;
	*(uint64*)clients &= ~silenceSoundMask;
}

CConVar<bool> g_cvarSoundEventLimitEnable("cs2f_soundevent_limit_enable", FCVAR_NONE, "Whether to limit how many soundevent starts the server sends each client, keeps the client's 512 voice pool from filling up (which breaks voice chat until the game restarts)", false);
CConVar<int> g_cvarSoundEventLimitVoices("cs2f_soundevent_limit_voices", FCVAR_NONE, "Estimated voices each client may have in use from server-sent soundevent starts (live starts x cs2f_soundevent_limit_voices_per_start), the client has 510 usable voices shared with voice chat and sounds the server does not send as soundevents", 256, true, 1, true, CSoundEventLimiter::MAX_BUDGET);
CConVar<float> g_cvarSoundEventLimitVoicesPerStart("cs2f_soundevent_limit_voices_per_start", FCVAR_NONE, "Voices one soundevent start is assumed to use on the client (stock footsteps use 2, landings 4), cs2f_soundevent_limit_voices divided by this is how many starts may be live at once and how fast they are admitted", 2.0f, true, 1.0f, true, CSoundEventLimiter::MAX_VOICES_PER_START);
CConVar<float> g_cvarSoundEventLimitHoldTime("cs2f_soundevent_limit_hold_time", FCVAR_NONE, "Seconds one soundevent start is assumed to keep a voice in use when the soundevent has no duration of its own", 1.0f, true, 0.05f, false, 0.0f);
CConVar<float> g_cvarSoundEventLimitMaxHoldTime("cs2f_soundevent_limit_max_hold_time", FCVAR_NONE, "Longest seconds one soundevent start is counted for when the soundevent has a duration, the duration is one pass of the sound and stops are not tracked, so a long music or ambient soundevent must not hold a voice for minutes", 10.0f, true, 0.25f, false, 0.0f);
CConVar<float> g_cvarSoundEventLimitReserve("cs2f_soundevent_limit_reserve", FCVAR_NONE, "Fraction of the voice budget kept for soundevents that are not being spammed, a soundevent already holding 4 or more voices is refused once the rest is used", 0.25f, true, 0.0f, true, 1.0f);
CConVar<bool> g_cvarSoundEventLimitDebug("cs2f_soundevent_limit_debug", FCVAR_NONE, "Whether to print (at most once per second per player) how many soundevent starts were sent, how many were dropped by the limiter, by the throttle and by the footstep distance limit, and which soundevent was dropped last", false);
CConVar<float> g_cvarSoundEventFootstepMaxDistance("cs2f_soundevent_footstep_max_distance", FCVAR_NONE, "Furthest distance in units a footstep soundevent (steps, landings, water steps and the jump sound) is sent to a living player, 0 to send it to everyone. The game only limits the jump sound itself, to sv_max_distance_transmit_footsteps (1250). Dead players and spectators are not limited", 0.0f, true, 0.0f, false, 0.0f);
CConVar<bool> g_cvarSoundEventThrottleEnable("cs2f_soundevent_throttle_enable", FCVAR_NONE, "Whether to limit how often the same soundevent is started for each client, independent of cs2f_soundevent_limit_enable", false);
CConVar<int> g_cvarSoundEventThrottleMax("cs2f_soundevent_throttle_max", FCVAR_NONE, "How many starts of the same soundevent a client is sent per cs2f_soundevent_throttle_window, the rest of them are dropped", 8, true, 1, false, 0);
CConVar<float> g_cvarSoundEventThrottleWindow("cs2f_soundevent_throttle_window", FCVAR_NONE, "Seconds in which a client is sent at most cs2f_soundevent_throttle_max starts of the same soundevent", 0.5f, true, 0.05f, false, 0.0f);

static CSoundEventStats s_SoundEventStats[CSoundEventLimiter::MAX_SLOTS];

// Shortest time one start with a known duration is counted for
static constexpr float SOUNDEVENT_MIN_HOLD_TIME = 0.25f;

// How long one start of this soundevent is assumed to keep a voice in use: the duration of one pass of the sound when the
// sound system declares one (clamped), cs2f_soundevent_limit_hold_time otherwise. Only the sound system's value is cached,
// the convars are applied on every use
static float GetSoundEventHoldTime(uint32 soundEventHash)
{
	const float flDuration = SoundEventInfo_GetDuration(soundEventHash);

	if (flDuration <= 0.0f)
		return g_cvarSoundEventLimitHoldTime.Get();

	return std::clamp(flDuration, SOUNDEVENT_MIN_HOLD_TIME, MAX(g_cvarSoundEventLimitMaxHoldTime.Get(), SOUNDEVENT_MIN_HOLD_TIME));
}

// Forgets the soundevent limiter's state of one client, call when they disconnect
void SoundEventLimit_ResetSlot(int slot)
{
	g_SoundEventLimiter.Reset(slot);
	g_SoundEventThrottle.Reset(slot);

	if (slot >= 0 && slot < CSoundEventLimiter::MAX_SLOTS)
		s_SoundEventStats[slot] = CSoundEventStats();
}

// Forgets the soundevent limiter's state of every client and what was cached about soundevents, call on map change
void SoundEventLimit_ResetAll()
{
	for (int i = 0; i < CSoundEventLimiter::MAX_SLOTS; i++)
		SoundEventLimit_ResetSlot(i);

	SoundEventInfo_Reset();
}

// The debug line: at most once per second per client, and only when starts were dropped since the previous one
static void SoundEventLimit_PrintStats(int slot, double now)
{
	CSoundEventStats taken;

	if (!s_SoundEventStats[slot].Take(now, taken))
		return;

	// The name of the soundevent dropped last, its hash in hex when the sound system does not know it
	char szHash[16];
	const char* pName = SoundEventInfo_GetName(taken.m_uLastDropped);

	if (!pName)
	{
		V_snprintf(szHash, sizeof(szHash), "0x%08x", taken.m_uLastDropped);
		pName = szHash;
	}

	CCSPlayerController* pController = CCSPlayerController::FromSlot(slot);
	Message("Soundevent limiter: %s (slot %d) %u starts sent, dropped in the last second: %u by the limiter, %u by the throttle, %u by the distance limit, last dropped: %s\n", pController ? pController->GetPlayerName() : "unknown", slot, taken.m_uSent, taken.m_uDroppedBudget, taken.m_uDroppedThrottle, taken.m_uDroppedDistance, pName);
}

// The position a footstep start comes from, false when it has none to measure from
static bool SoundEventLimit_GetFootstepSource(const CMsgSosStartSoundEvent* msg, Vector& vecSource)
{
	// The field defaults to -1 when the start has no source entity
	if (!msg->has_source_entity_index() || msg->source_entity_index() < 0)
		return false;

	CBaseEntity* pSourceEntity = (CBaseEntity*)g_pEntitySystem->GetEntityInstance(CEntityIndex(msg->source_entity_index()));

	if (!pSourceEntity || !pSourceEntity->m_CBodyComponent() || !pSourceEntity->m_CBodyComponent()->m_pSceneNode())
		return false;

	vecSource = pSourceEntity->GetAbsOrigin();
	return true;
}

// Whether a footstep from vecSource is out of range for this client. Only a client whose own pawn is alive listens from
// there, a dead client or a spectator listens from another position and is never out of range
static bool SoundEventLimit_IsFootstepOutOfRange(int slot, const Vector& vecSource, float flMaxDistanceSqr)
{
	CCSPlayerController* pController = CCSPlayerController::FromSlot(slot);

	if (!pController)
		return false;

	CCSPlayerPawn* pPawn = pController->GetPlayerPawn();

	if (!pPawn || !pPawn->IsAlive() || !pPawn->m_CBodyComponent() || !pPawn->m_CBodyComponent()->m_pSceneNode())
		return false;

	return pPawn->GetAbsOrigin().DistToSqr(vecSource) > flMaxDistanceSqr;
}

// Removes clients that are too far from a footstep, over the throttle or whose voice budget is used up from the recipients of this start
static void SoundEventLimit_PostEventAbstract_SosStartSoundEvent(int nClientCount, const uint64* clients, const CMsgSosStartSoundEvent* msg)
{
	uint64* pMask = (uint64*)clients;

	// A negative count makes the engine ignore the mask and send to everyone, nothing to filter then
	if (nClientCount < 0 || *pMask == 0)
		return;

	const bool bThrottle = g_cvarSoundEventThrottleEnable.Get();
	const bool bBudget = g_cvarSoundEventLimitEnable.Get();
	const bool bDebug = g_cvarSoundEventLimitDebug.Get();

	const uint32 hash = msg->soundevent_hash();
	const double now = Plat_FloatTime();

	// Only footsteps the sound system names are measured, a soundevent of a map or an addon is left alone
	const float flMaxDistance = g_cvarSoundEventFootstepMaxDistance.Get();
	Vector vecFootstepSource(0.0f, 0.0f, 0.0f);
	const bool bDistance = flMaxDistance > 0.0f && SoundEventInfo_IsFootstep(hash) && SoundEventLimit_GetFootstepSource(msg, vecFootstepSource);
	const float flMaxDistanceSqr = flMaxDistance * flMaxDistance;

	const int throttleMax = bThrottle ? MAX(g_cvarSoundEventThrottleMax.Get(), 1) : 1;
	const float throttleWindow = bThrottle ? MAX(g_cvarSoundEventThrottleWindow.Get(), 0.05f) : 1.0f;

	const float hold = bBudget ? MAX(GetSoundEventHoldTime(hash), 0.05f) : 1.0f;
	const int budget = bBudget ? std::clamp(g_cvarSoundEventLimitVoices.Get(), 1, CSoundEventLimiter::MAX_BUDGET) : 1;
	const float voicesPerStart = bBudget ? std::clamp(g_cvarSoundEventLimitVoicesPerStart.Get(), 1.0f, CSoundEventLimiter::MAX_VOICES_PER_START) : 1.0f;
	const float reserve = bBudget ? std::clamp(g_cvarSoundEventLimitReserve.Get(), 0.0f, 1.0f) : 0.0f;

	// nClientCount is an upper bound for the slots in the mask, not their number
	for (int i = 0; i < MIN(nClientCount, CSoundEventLimiter::MAX_SLOTS); i++)
	{
		const uint64 bit = (uint64)1 << i;

		if (!(*pMask & bit))
			continue;

		CSoundEventStats& stats = s_SoundEventStats[i];

		// Each mechanism only sees what the ones before it let through: a start that is dropped is not charged to the throttle
		// or the budget
		if (bDistance && SoundEventLimit_IsFootstepOutOfRange(i, vecFootstepSource, flMaxDistanceSqr))
		{
			*pMask &= ~bit;
			stats.m_uDroppedDistance++;
			stats.m_uLastDropped = hash;
		}
		else if (bThrottle && !g_SoundEventThrottle.Admit(i, hash, now, throttleMax, throttleWindow))
		{
			*pMask &= ~bit;
			stats.m_uDroppedThrottle++;
			stats.m_uLastDropped = hash;
		}
		else if (bBudget && !g_SoundEventLimiter.Admit(i, hash, now, hold, budget, voicesPerStart, reserve))
		{
			*pMask &= ~bit;
			stats.m_uDroppedBudget++;
			stats.m_uLastDropped = hash;
		}
		else
		{
			stats.m_uSent++;
		}

		if (bDebug)
			SoundEventLimit_PrintStats(i, now);
	}
}

KHook::Return<void> Hook_PostEventAbstract(IGameEventSystem* pThis, CSplitScreenSlot nSlot, bool bLocalOnly, int nClientCount, const uint64* clients,
										   NetMessageInfo_t* pEvent, const CNetMessage* pData, unsigned long nSize, NetChannelBufType_t bufType)
{
	// Message( "Hook_PostEvent(%d, %d, %d, %lli)\n", nSlot, bLocalOnly, nClientCount, clients );

	if (g_cvarEnableStopSound.Get() && pEvent->m_MessageId == GE_FireBulletsId)
	{
		if (g_playerManager->GetSilenceSoundMask())
		{
			// Post the silenced sound to those who use silencesound
			// Creating a new event object requires us to include the protobuf c files which I didn't feel like doing yet
			// So instead just edit the event in place and reset later
			auto msg = const_cast<CNetMessage*>(pData)->ToPB<CMsgTEFireBullets>();

			int32_t weapon_id = msg->weapon_id();
			int32_t sound_type = msg->sound_type();
			int32_t item_def_index = msg->item_def_index();

			// original weapon_id will override new settings if not removed
			msg->set_weapon_id(0);
			msg->set_sound_type(9);
			msg->set_item_def_index(61); // weapon_usp_silencer

			uint64 clientMask = *(uint64*)clients & g_playerManager->GetSilenceSoundMask();

			hookPostEventAbstract->CallOriginal(pThis, nSlot, bLocalOnly, nClientCount, &clientMask, pEvent, msg, nSize, bufType);

			msg->set_weapon_id(weapon_id);
			msg->set_sound_type(sound_type);
			msg->set_item_def_index(item_def_index);
		}

		// Filter out people using stop/silence sound from the original event
		*(uint64*)clients &= ~g_playerManager->GetStopSoundMask();
		*(uint64*)clients &= ~g_playerManager->GetSilenceSoundMask();
	}
	else if (pEvent->m_MessageId == GE_PlaceDecalEvent)
	{
		*(uint64*)clients &= ~g_playerManager->GetStopDecalsMask();
	}
	else if (pEvent->m_MessageId == GE_Source1LegacyGameEvent)
	{
		if (g_cvarEnableLeader.Get())
			Leader_PostEventAbstract_Source1LegacyGameEvent(clients, pData);
	}
	else if (pEvent->m_MessageId == UM_Shake)
	{
		auto pPBData = const_cast<CNetMessage*>(pData)->ToPB<CUserMessageShake>();
		if (g_cvarMaxShakeAmp.Get() >= 0 && pPBData->amplitude() > g_cvarMaxShakeAmp.Get())
			pPBData->set_amplitude(g_cvarMaxShakeAmp.Get());

		// remove client with noshake from the event
		if (g_cvarEnableNoShake.Get())
			*(uint64*)clients &= ~g_playerManager->GetNoShakeMask();
	}
	else if (pEvent->m_MessageId == GE_SosStartSoundEvent)
	{
		auto msg = const_cast<CNetMessage*>(pData)->ToPB<CMsgSosStartSoundEvent>();

		if (g_cvarEnableZR.Get())
			ZR_PostEventAbstract_SosStartSoundEvent(clients, msg);

		if (g_cvarEnableStopSound.Get())
			StopSound_PostEventAbstract_SosStartSoundEvent(clients, msg);

		// Must stay last: only charge clients for starts they would really receive
		if (g_cvarSoundEventFootstepMaxDistance.Get() > 0.0f || g_cvarSoundEventThrottleEnable.Get() || g_cvarSoundEventLimitEnable.Get())
			SoundEventLimit_PostEventAbstract_SosStartSoundEvent(nClientCount, clients, msg);
	}
	else if (pEvent->m_MessageId == UM_SayText)
	{
		auto msg = const_cast<CNetMessage*>(pData)->ToPB<CUserMessageSayText>();

		if (msg->playerindex() != -1 || V_strncmp(msg->text().c_str(), "Console: ", 9))
			return {KHook::Action::Ignore};

		if (g_cvarEnableTriggerTimer.Get() && GetGlobals() && g_pGameRules)
		{
			SayChatMessageWithTimer(msg);
		}
		else
		{
			char buf[256];
			V_snprintf(buf, sizeof(buf), "%s %s", " \7CONSOLE:\4", msg->text().c_str() + sizeof("Console:"));
			msg->set_text(buf);
		}
	}
	else if (pEvent->m_MessageId == UM_ParticleManager)
	{
		// These messages were previously unused, but recently started being used for weapon particles in the AG2 update
		// Unfortunately, this new system seems extremely unoptimized for 64 players, and was causing severe performance issues & vector overflow client crashes
		if (g_cvarBlockParticleMsgs.Get())
			*(uint64*)clients = 0;
	}

	return {KHook::Action::Ignore};
}

CConVar<CUtlString> g_cvarMotdUrl("cs2f_motd_url", FCVAR_NONE, "Server MOTD URL, shows up as a \"Server Website\" button in scoreboard", "");

KHook::Return<void> Hook_StartupServer_Post(INetworkServerService* pThis, const GameSessionConfiguration_t& config, ISource2WorldSession* pSession, const char* pszMapName)
{
	g_pEntitySystem = GameEntitySystem();
	g_pEntitySystem->AddListenerEntity(g_pEntityListener);

	Message("Hook_StartupServer: %s\n", pszMapName);

	RegisterEventListeners();

	if (g_bHasTicked)
		RemoveTimers(TIMERFLAG_MAP);

	g_bHasTicked = false;

	g_pPanoramaVoteHandler->Reset();
	g_pVoteManager->VoteManager_Init();
	g_pIdleSystem->Reset();
	g_setUnloadingSpawnGroups.clear();

	INetworkStringTable* pInfoPanelTable = g_pNetworkStringTableServer->FindTable("InfoPanel");

	if (pInfoPanelTable && V_strcmp(g_cvarMotdUrl.Get(), ""))
	{
		SetStringUserDataRequest_t pUserData;
		pUserData.m_pRawData = (void*)g_cvarMotdUrl.Get().Get();
		pUserData.m_cbDataSize = g_cvarMotdUrl.Get().Length() + 1;

		pInfoPanelTable->AddString(true, "motd", &pUserData);
	}

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_CheckTransmit_Post(ISource2GameEntities* pThis, CCheckTransmitInfo** ppInfoList, int infoCount, CBitVec<16384>& unionTransmitEdicts,
											CBitVec<16384>&, const Entity2Networkable_t** pNetworkables, const uint16* pEntityIndicies, int nEntities)
{
	if (!g_pEntitySystem || !GetGlobals())
		return {KHook::Action::Ignore};

	VPROF("CS2Fixes::Hook_CheckTransmit");

	for (int i = 0; i < infoCount; i++)
	{
		CCheckTransmitInfo* pInfo = ppInfoList[i];
		CCSPlayerController* pSelfController = CCSPlayerController::FromSlot(pInfo->m_nPlayerSlot);

		if (!pSelfController || !pSelfController->IsConnected())
			continue;

		auto pSelfZEPlayer = g_playerManager->GetPlayer(pInfo->m_nPlayerSlot);

		if (!pSelfZEPlayer)
			continue;

		for (int j = 0; j < GetGlobals()->maxClients; j++)
		{
			CCSPlayerController* pController = CCSPlayerController::FromSlot(j);
			// Always transmit to themselves
			if (!pController || pController->m_bIsHLTV || j == pInfo->m_nPlayerSlot.Get())
				continue;

			// Don't transmit other players' flashlights
			CBarnLight* pFlashLight = pController->IsConnected() ? g_playerManager->GetPlayer(j)->GetFlashLight() : nullptr;

			if (!g_cvarFlashLightTransmitOthers.Get() && pFlashLight)
				pInfo->m_pTransmitEntity->Clear(pFlashLight->entindex());

			// Always transmit other players if spectating
			if (!g_cvarEnableHide.Get() || pSelfController->GetPawnState() == STATE_OBSERVER_MODE)
				continue;

			// Get the actual pawn as the player could be currently spectating
			CCSPlayerPawn* pPawn = pController->GetPlayerPawn();

			if (!pPawn)
				continue;

			// Do not hide leaders or item holders to other players
			ZEPlayer* pOtherZEPlayer = g_playerManager->GetPlayer(j);
			if (pSelfZEPlayer->ShouldBlockTransmit(j) && pOtherZEPlayer && !pOtherZEPlayer->IsLeader() && g_pEWHandler->FindItemInstanceByOwner(j, false, 0) == -1)
			{
				pInfo->m_pTransmitEntity->Clear(pPawn->entindex());
				pInfo->m_pNonTransmitEntity->Set(pPawn->entindex());
			}
		}

		// Don't transmit glow model to it's owner
		CBaseModelEntity* pGlowModel = pSelfZEPlayer->GetGlowModel();

		if (pGlowModel)
			pInfo->m_pTransmitEntity->Clear(pGlowModel->entindex());
	}

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_DispatchConCommand(ICvar* pThis, ConCommandRef cmdHandle, const CCommandContext& ctx, const CCommand& args)
{
	VPROF_BUDGET("CS2Fixes::Hook_DispatchConCommand", "ConCommands");

	if (!g_pEntitySystem)
		return {KHook::Action::Ignore};

	auto iCommandPlayerSlot = ctx.GetPlayerSlot();

	if (!g_cvarEnableCommands.Get())
		return {KHook::Action::Ignore};

	bool bSay = !V_stricmp(args.Arg(0), "say");
	bool bTeamSay = !V_stricmp(args.Arg(0), "say_team");

	if (iCommandPlayerSlot != -1 && (bSay || bTeamSay))
	{
		CCSPlayerController* pController = CCSPlayerController::FromSlot(iCommandPlayerSlot);
		ZEPlayer* pPlayer = pController ? pController->GetZEPlayer() : nullptr;

		// Block chat messages from players not fully ingame, can be interpreted as console messages
		if (!pPlayer || !pPlayer->IsInGame())
		{
			Message("Blocked chat message from user ID %i not fully in game\n", g_pEngineServer2->GetPlayerUserId(iCommandPlayerSlot).Get());
			return {KHook::Action::Supersede};
		}

		bool bGagged = pPlayer->IsGagged();
		bool bFlooding = pPlayer->IsFlooding();
		bool bIsAdmin = pPlayer->IsAdminFlagSet(ADMFLAG_GENERIC);
		bool bAdminChat = bTeamSay && *args[1] == '@';
		bool bSilent = *args[1] == '/' || bAdminChat;
		bool bCommand = *args[1] == '!' || *args[1] == '/';

		// Chat messages should generate events regardless
		if (pController)
		{
			IGameEvent* pEvent = g_gameEventManager->CreateEvent("player_chat");

			if (pEvent)
			{
				pEvent->SetBool("teamonly", bTeamSay);
				pEvent->SetInt("userid", pController->GetPlayerSlot());
				pEvent->SetString("text", args[1]);

				g_gameEventManager->FireEvent(pEvent, true);
			}
		}

		if (!bGagged && !bSilent && !bFlooding)
		{
			hookDispatchConCommand->CallOriginal(pThis, cmdHandle, ctx, args);

			// Reset idle time if message is sent to chat
			if (g_cvarIdleKickTime.Get() > 0.0f)
				pPlayer->UpdateLastInputTime();
		}
		else if (bFlooding)
		{
			if (pController)
				ClientPrint(pController, HUD_PRINTTALK, CHAT_PREFIX "You are flooding the server!");
		}
		else if (bAdminChat && GetGlobals()) // Admin chat can be sent by anyone but only seen by admins, use flood protection here too
		{
			// HACK: At this point, we can safely modify the arg buffer as it won't be passed anywhere else
			// The string here is originally ("@foo bar"), trim it to be (foo bar)
			char* pszMessage = (char*)(args.ArgS() + 2);
			pszMessage[V_strlen(pszMessage) - 1] = 0;

			for (int i = 0; i < GetGlobals()->maxClients; i++)
			{
				ZEPlayer* pPlayer = g_playerManager->GetPlayer(i);

				if (!pPlayer)
					continue;

				if (i == iCommandPlayerSlot.Get() || pPlayer->IsAdminFlagSet(ADMFLAG_GENERIC))
					ClientPrint(CCSPlayerController::FromSlot(i), HUD_PRINTTALK, " \4(%sADMINS) %s:\6 %s", bIsAdmin ? "" : "TO ", pController->GetPlayerName(), pszMessage);
			}
		}

		// Finally, run the chat command if it is one, so anything will print after the player's message
		if (bCommand)
		{
			char* pszMessage = (char*)(args.ArgS() + 1);

			if (pszMessage[0] == '"' || pszMessage[0] == '!' || pszMessage[0] == '/')
				pszMessage += 1;

			// Host_Say at some point removes the trailing " for whatever reason, so we only remove if it was never called
			if ((bGagged || bSilent || bFlooding) && pszMessage[V_strlen(pszMessage) - 1] == '"')
				pszMessage[V_strlen(pszMessage) - 1] = '\0';

			ParseChatCommand(pszMessage, pController);
		}

		return {KHook::Action::Supersede};
	}

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_SwitchToLoop(IEngineServiceMgr* pThis, const char* pszLoopModeName, KeyValues* pKV, uint32 nId, const char* pszAddonName, bool bUnk)
{
	if (pKV && !V_strcmp(pszLoopModeName, "levelload"))
	{
		g_pCfgParser->PreLevelLoad(pKV->GetString("levelname", ""));
		g_pMapMigrations->PreLevelLoad(pKV->GetUint64("customgamemode", 0));
	}

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_UnloadSpawnGroup(IVEngineServer2* pThis, SpawnGroupHandle_t hSpawnGroup, ESpawnGroupUnloadOption eUnloadOption)
{
	g_setUnloadingSpawnGroups.insert(hSpawnGroup);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_CreateWorkshopMapGroup(IGameTypes* pThis, const char* name, const CUtlStringList& mapList)
{
	if (g_cvarVoteManagerEnable.Get() && g_pMapVoteSystem->IsMapListLoaded())
	{
		CUtlStringList workshopMapList;
		g_pMapVoteSystem->CreateWorkshopMapGroup(workshopMapList);
		return KHook::Recall<void (IGameTypes::*)(const char*, const CUtlStringList&)>(nullptr, {KHook::Action::Ignore}, pThis, name, workshopMapList);
	}

	return {KHook::Action::Ignore};
}

KHook::Return<int> Hook_LoadEventsFromFile(IGameEventManager2* pThis, const char* filename, bool bSearchAll)
{
	ExecuteOnce(g_gameEventManager = pThis);

	return {KHook::Action::Ignore};
}

KHook::Return<bool> Hook_ProcessVoiceData(CServerSideClient* pClient, const CNetMessagePB<CCLCMsg_VoiceData>& msg)
{
	ZEPlayer* pPlayer = g_playerManager->GetPlayer(pClient->GetPlayerSlot());

	if (!pPlayer)
		return {KHook::Action::Ignore};

	if (pPlayer->IsMuted())
		return {KHook::Action::Supersede, true};

	if (GetGlobals())
		pPlayer->SetLastVoiceTime(GetGlobals()->curtime);

	return {KHook::Action::Ignore};
}

CConVar<bool> g_cvarFixPhysicsPlayerShuffle("cs2f_shuffle_player_physics_sim", FCVAR_NONE, "Whether to enable shuffle player list in physics simulate", false);

struct TouchLinked_t
{
	uint32_t TouchFlags;

private:
	uint8_t padding_0[20];

public:
	CBaseHandle SourceHandle;
	CBaseHandle TargetHandle;

private:
	uint8_t padding_1[224];

public:
	[[nodiscard]] bool IsUnTouching() const
	{
		return !!(TouchFlags & 0x10);
	}

	[[nodiscard]] bool IsTouching() const
	{
		return (!!(TouchFlags & 4)) || (!!(TouchFlags & 8));
	}
};
static_assert(sizeof(TouchLinked_t) == 256, "Touch_t size mismatch");
KHook::Return<void> Hook_GetTouchingList_Post(CVPhys2World* pThis, CUtlVector<TouchLinked_t>* pList, bool unknown)
{
	if (!g_cvarFixPhysicsPlayerShuffle.Get() || pList->Count() <= 1)
		return {KHook::Action::Ignore};

	// [Kxnrl]
	// seems it sorted by flags?

	if (GetGlobals())
		std::srand(GetGlobals()->tickcount);

	// Fisher-Yates shuffle

	std::vector<TouchLinked_t> touchingLinks;
	std::vector<TouchLinked_t> unTouchLinks;

	for (const auto& link : *pList)
		if (link.IsUnTouching())
			unTouchLinks.push_back(link);
		else
			touchingLinks.push_back(link);

	if (touchingLinks.size() <= 1)
		return {KHook::Action::Ignore};

	for (size_t i = touchingLinks.size() - 1; i > 0; --i)
	{
		const auto j = std::rand() % (i + 1);
		std::swap(touchingLinks[i], touchingLinks[j]);
	}

	pList->Purge();

	for (const auto& link : touchingLinks)
		pList->AddToTail(link);
	for (const auto& link : unTouchLinks)
		pList->AddToTail(link);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_CheckMovingGround(CCSPlayer_MovementServices* pThis, double frametime)
{
	CCSPlayerPawn* pPawn = pThis->GetPawn();

	if (!pPawn || !GetGlobals())
		return {KHook::Action::Ignore};

	CCSPlayerController* pController = pPawn->GetOriginalController();

	if (!pController)
		return {KHook::Action::Ignore};

	int iSlot = pController->GetPlayerSlot();

	static int aPlayerTicks[MAX_PLAYERS] = {0};

	// The point of doing this is to avoid running the function (and applying/resetting basevelocity) multiple times per tick
	// This can happen when the client or server lags
	if (aPlayerTicks[iSlot] == GetGlobals()->tickcount)
		return {KHook::Action::Supersede};

	aPlayerTicks[iSlot] = GetGlobals()->tickcount;

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_DropWeapon_Post(CCSPlayer_WeaponServices* pThis, CBasePlayerWeapon* pWeapon, Vector* pVecTarget, Vector* pVelocity)
{
	if (g_cvarEnableEntWatch.Get())
		EW_DropWeapon(pThis, pWeapon);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_PlayerEquipUse(CGamePlayerEquip* pThis, InputData_t* pInput)
{
	CGamePlayerEquipHandler::Use(pThis, pInput);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_PlayerEquipPrecache(CGamePlayerEquip* pThis, CEntityPrecacheContext* param)
{
	CEntityKeyValues filteredKV;

	if (!CGamePlayerEquipHandler::OnPrecache(pThis, param->m_pKeyValues, &filteredKV))
		return {KHook::Action::Ignore};

	CEntityPrecacheContext context = *param;
	context.m_pKeyValues = &filteredKV;
	return KHook::Recall<void (CGamePlayerEquip::*)(CEntityPrecacheContext*)>(nullptr, {KHook::Action::Ignore}, pThis, &context);
}

KHook::Return<void> Hook_TriggerGravityPrecache_Post(CTriggerGravity* pThis, CEntityPrecacheContext* param)
{
	const auto kv = param->m_pKeyValues;
	CTriggerGravityHandler::OnPrecache(pThis, kv);

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_TriggerGravityEndTouch_Post(CTriggerGravity* pThis, CBaseEntity* pOther)
{
	CTriggerGravityHandler::OnEndTouch(pThis, pOther);

	return {KHook::Action::Ignore};
}

CConVar<bool> g_cvarDropMapWeapons("cs2f_drop_map_weapons", FCVAR_NONE, "Whether to force drop map-spawned weapons on death", false);

KHook::Return<bool> Hook_OnTakeDamage_Alive(CCSPlayerPawn* pPawn, CTakeDamageResult* pDamageResult)
{
	if (g_cvarEnableZR.Get() && ZR_Hook_OnTakeDamage_Alive(pDamageResult->m_pOriginatingInfo, pPawn))
	{
		pDamageResult->m_bWasDamageSuppressed = true;
		pDamageResult->m_flDamageDealt = 0.0f;
		return {KHook::Action::Supersede, false};
	}

	// This is a shit place to be doing this, but player_death event is too late and there is no pre-hook alternative
	// Check if this is going to kill the player
	if (g_cvarDropMapWeapons.Get() && pPawn && pPawn->m_iHealth() <= 0)
	{
		if (g_cvarEnableEntWatch.Get())
		{
			CCSPlayerController* pController = pPawn->GetOriginalController();
			if (pController)
				EW_PlayerDeathPre(pController);
		}

		pPawn->DropMapWeapons();
	}

	return {KHook::Action::Ignore};
}

float g_fTeleportXAngle;

KHook::Return<void> Hook_CCSPlayerPawn_Teleport(CCSPlayerPawn* pPawn, const Vector* pPosition, const QAngle* pAngles, const Vector* pVelocity)
{
	if (!pAngles)
		return {KHook::Action::Ignore};

	g_fTeleportXAngle = pAngles->x;

	QAngle* pCastAngles = const_cast<QAngle*>(pAngles);

	// Post-AG2, changing x or z angles via Teleport on a playermodel will bug out, go through SnapViewAngles for x later instead
	pCastAngles->x = 0.0f;
	pCastAngles->z = 0.0f;

	return {KHook::Action::Ignore};
}

KHook::Return<void> Hook_CCSPlayerPawn_Teleport_Post(CCSPlayerPawn* pPawn, const Vector* pPosition, const QAngle* pAngles, const Vector* pVelocity)
{
	if (!pAngles)
		return {KHook::Action::Ignore};

	// Revert the x edit, z should always be 0
	QAngle* pCastAngles = const_cast<QAngle*>(pAngles);
	pCastAngles->x = g_fTeleportXAngle;

	pPawn->SnapViewAngles(pCastAngles);
	return {KHook::Action::Ignore};
}

KHook::Return<bool> Hook_TraceFilterPushMove_ShouldHitEntity(CTraceFilter* pThis, CEntityInstance* pEntity)
{
	// Pushers are left solid by solid toggle fix, filter them out of push traces instead
	if (IsNonSolidPusher(pEntity, false))
		return {KHook::Action::Supersede, false};

	return {KHook::Action::Ignore};
}

KHook::Return<bool> Hook_TraceFilterPushFinal_ShouldHitEntity(CTraceFilter* pThis, CEntityInstance* pEntity)
{
	// Pushers are left solid by solid toggle fix, filter them out of push traces instead
	if (IsNonSolidPusher(pEntity, true))
		return {KHook::Action::Supersede, false};

	return {KHook::Action::Ignore};
}

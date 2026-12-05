#include "pch-il2cpp.h"
#include "_hooks.h"
#include "utility.h"
#include "state.hpp"
#include "game.h"
#include "logger.h"
#include "utility.h"
#include "replay.hpp"
#include "profiler.h"
#include <sstream>
#include "esp.hpp"
#include "toasts.hpp"
#include "console.hpp"
#include <chrono>
#include "achievements.hpp"

using namespace std::string_view_literals;

static bool autoStartedGame = false;
extern bool editingAutoStartPlayerCount;

static std::string strToLower(std::string str) {
    std::string new_str = "";
    for (auto i : str) {
        new_str += char(std::tolower(i));
    }
    return new_str;
}

static bool OpenDoor(OpenableDoor* door) {
    if ("PlainDoor"sv == door->klass->name) {
        app::PlainDoor_SetDoorway(reinterpret_cast<PlainDoor*>(door), true, {});
    }
    else if ("MushroomWallDoor"sv == door->klass->name) {
        app::MushroomWallDoor_SetDoorway(reinterpret_cast<MushroomWallDoor*>(door), true, {});
    }
    else {
        return false;
    }
    State.rpcQueue.push(new RpcUpdateSystem(SystemTypes__Enum::Doors, door->fields.Id | 64));
    return true;
}

const ptrdiff_t GetRoleCount(RoleType role, bool excludeSelf = false)
{
    if (excludeSelf) {
        std::array<RoleType, Game::MAX_PLAYERS> assignedRolesCopy = {};
        std::copy(std::begin(State.assignedRoles), std::end(State.assignedRoles), std::begin(assignedRolesCopy));
        if (*Game::pLocalPlayer != NULL) assignedRolesCopy[(*Game::pLocalPlayer)->fields.PlayerId] = RoleType::Random;
        return std::count_if(assignedRolesCopy.cbegin(), assignedRolesCopy.cend(), [role](RoleType i) {return i == role; });
    }
    return std::count_if(State.assignedRoles.cbegin(), State.assignedRoles.cend(), [role](RoleType i) {return i == role; });
}

static void onGameEnd() {
    try {
        LOG_DEBUG("Reset All");
        Replay::Reset();
        State.liveReplayEvents.clear();
        State.modUsers.clear();
        State.activeImpersonation = false;
        State.FollowerCam = nullptr;
        State.shadowCollab = nullptr;
        //State.EnableZoom = false;
        State.FreeCam = false;
        State.MatchEnd = std::chrono::system_clock::now();
        std::fill(State.assignedRoles.begin(), State.assignedRoles.end(), RoleType::Random); //Clear Pre assigned roles to avoid bugs.
        State.engineers_amount = 0;
        State.scientists_amount = 0;
        State.shapeshifters_amount = 0;
        State.impostors_amount = 0;
        State.crewmates_amount = 0; //We need to reset these. Or if the host doesn't turn on host tab ,these value won't update.
        State.IsRevived = false;
        State.protectMonitor.clear();
        State.vanishedPlayers.clear();
        State.validDeadBodyIds.clear();
        State.ventTpSeqIds.clear();
        State.SpamVentTpEveryoneRandom = false;
        State.SpamVentTpEveryone = false;
        State.spamRandomVentTpPlayers.clear();
        State.spamZiplinePlayers.clear();
        State.spamVentTpPlayers.clear();
        State.VoteKicks = 0;
        State.OutfitCooldown = GetFps();
        State.CanChangeOutfit = false;
        State.GameLoaded = false;
        State.RealRole = RoleTypes__Enum::Crewmate;
        State.mapType = Settings::MapType::Ship;
        State.SpeedrunTimer = 0.f;
        State.GameModeDurationTimer = 0.f;
        State.GameModeDurationOver = false;
        autoStartedGame = false;
        State.ChatFocused = false;
        State.MIG_ThemeChanged = true;
        State.DisableHud = false;
        State.ControlPet = false;
        State.petPos = { NULL, NULL };
        State.playerToAttach = {};
        State.DisableControlPetHand = false;
        State.ChatSpamMode = 0;
        State.HasSpawnedIn = false;
        State.Firework = false;
        
        State.VoteOffPlayerId = Game::HasNotVoted;

        State.ShouldSendMapSpawn = false;
        State.spawnedMapIds.clear();

        if (State.PanicMode && State.TempPanicMode) {
            State.PanicMode = false;
            State.TempPanicMode = false;
        }

        State.voteMonitor.clear();
        State.judgedPlayerId = -1;
        State.tournamentFirstMeetingOver = false;
        State.tournamentKillCaps.clear();
        State.tournamentAssignedImpostors.clear();
        State.tournamentAliveImpostors.clear();
        State.tournamentCallers.clear();
        State.tournamentCalledOut.clear();
        State.tournamentCorrectCallers.clear();
        State.tournamentAllTasksCompleted.clear();
        State.checkedPlayerIds.clear();
        State.sickoRpcSentPlayerIds.clear();
        State.SpeedrunOver = false;
        State.JoinedLobby = false;
        State.SpamZiplineEveryone = false;
        State.KillImmunityForEveryone = false;
        State.AntiExploit_IsTeleportingSelf = false;
        State.AntiExploit_IsClimbingZipline = false;

        State.ColorCycledPlayers.clear();
        State.VoteImmunePlayers.clear();
        State.KillImmunePlayers.clear();

        drawing_t& instance = Esp::GetDrawing();
        synchronized(instance.m_DrawingMutex) {
            instance.m_Players = {};
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in onGameEnd (InnerNetClient)");
    }
}

void RemoveExcessDisabledTasks(std::vector<TaskTypes__Enum> taskList) {
    uint8_t numTasks = 0;
    for (auto taskType : taskList) {
        int32_t taskId = (int32_t)taskType;
        if (State.DisabledTaskTypes.count(taskId) > 0) numTasks++;
        if (numTasks == (uint8_t)taskList.size()) State.DisabledTaskTypes.erase(taskId);
    }

}

void dInnerNetClient_Update(InnerNetClient* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dInnerNetClient_Update executed", false);
    try {
        if (State.unlockAllAchievements) {
            Achievements::UnlockAll();
            State.unlockAllAchievements = false;
        }

        if (!State.PanicMode) {
            if (IsHost() && !State.Mod_PendingRulesMessages.empty()) {
                State.Mod_PendingRulesDelay -= Time_get_deltaTime(NULL);
                if (State.Mod_PendingRulesDelay <= 0.f) {
                    std::string nextRulesMsg = State.Mod_PendingRulesMessages.front();
                    State.Mod_PendingRulesMessages.pop();
                    PlayerControl_RpcSendChat(*Game::pLocalPlayer, convert_to_string(nextRulesMsg), NULL);
                    State.Mod_PendingRulesDelay = 2.0f;
                }
            }
            static bool onStart = true;
            if (!IsInLobby()) {
                State.LobbyTimer = 600.f;
                State.JoinedAsHost = false;
            }

            if (!IsInGame()) {
                if (State.PlayMedbayScan) {
                    State.PlayMedbayScan = false;
                }
                if (State.PlayWeaponsAnimation) {
                    State.PlayWeaponsAnimation = false;
                }
            }

            if ((IsInGame() || IsInLobby()) && State.CanChangeOutfit) { //removed hotkeynoclip cuz even if noclip setting is saved and turned on it doesn't work
                if (!(GetPlayerData(*Game::pLocalPlayer)->fields.IsDead)) {
                    if (!State.PanicMode && (State.NoClip || State.IsRevived))
                        app::GameObject_set_layer(app::Component_get_gameObject((Component_1*)(*Game::pLocalPlayer), NULL), app::LayerMask_NameToLayer(convert_to_string("Ghost"), NULL), NULL);
                    else
                        app::GameObject_set_layer(app::Component_get_gameObject((Component_1*)(*Game::pLocalPlayer), NULL), app::LayerMask_NameToLayer(convert_to_string("Players"), NULL), NULL);
                }
                else
                    app::GameObject_set_layer(app::Component_get_gameObject((Component_1*)(*Game::pLocalPlayer), NULL), app::LayerMask_NameToLayer(convert_to_string("Ghost"), NULL), NULL);
                /*for (auto player : GetAllPlayerControl()) {
                    if (player != *Game::pLocalPlayer)
                        app::GameObject_set_layer(app::Component_get_gameObject((Component_1*)(player), NULL), app::LayerMask_NameToLayer(convert_to_string("Ghost"), NULL), NULL);
                }*/ //unintentionally prevents admin from working, workaround can be found later
            }

            if (!IsInGame()) {
                State.InMeeting = false;
                State.DisableLights = false;
                State.DisableLightSwitches = false;
                State.DisableComms = false;
                State.DisableReactor = false;
                State.DisableOxygen = false;
                State.InfiniteMushroomMixup = false;
                State.AutoRepairSabotage = false;
                State.CloseAllDoors = false;
                State.SpamReport = false;
                State.DisableVents = false;
                State.SpamMovingPlatform = false;

                if (!IsInLobby()) {
                    State.selectedPlayers = {};
                    //State.EnableZoom = false; //intended as we don't want stuff like the taskbar and danger meter disappearing on game start
                    State.FreeCam = false; //moving after game start / on joining new game
                    State.ChatFocused = false; //failsafe
                    State.Firework = false;
                }
            }
            else {
                if (!State.rpcQueue.empty()) {
                    auto rpc = State.rpcQueue.front();
                    //Looks like there is a check on Task completion when u are dead.
                    //The maximum amount of Tasks that can be completed per Update is at 6 (but it's 1 cuz u still get kicked).
                    static auto maxProcessedTasks = 0;
                    if (!State.SafeMode) {
                        maxProcessedTasks = 765; //max tasks per task type = 255, # task types = 3, max tasks = 765 simple math
                    }
                    else {
                        maxProcessedTasks = 1; //originally 6
                    }
                    auto processedTaskCompletes = 0;
                    if (dynamic_cast<RpcCompleteTask*>(rpc))
                    {
                        if (processedTaskCompletes < maxProcessedTasks)
                        {
                            State.rpcQueue.pop();
                            rpc->Process();
                            processedTaskCompletes++;
                        }
                    }
                    else
                    {
                        State.rpcQueue.pop();
                        rpc->Process();
                    }
                    delete rpc;
                }

                if (State.CloseAllDoors) {
                    for (auto door : State.mapDoors) {
                        State.rpcQueue.push(new RpcCloseDoorsOfType(door, false));
                    }
                    State.CloseAllDoors = false;
                }

                if (State.MoveInVentAndShapeshift && (((*Game::pLocalPlayer)->fields.inVent) || (*Game::pLocalPlayer)->fields.shapeshifting)) {
                    (*Game::pLocalPlayer)->fields.moveable = true;
                }

                if (IsHost() && State.GameLoaded && State.UseGameModeDuration && !State.GameModeDurationOver) {
                    State.GameModeDurationTimer += Time_get_deltaTime(NULL);
                    if (State.GameModeDurationTimer >= (float)State.GameModeDuration) {
                        State.GameModeDurationOver = true; 
                        GameManager_RpcEndGame(GameManager__TypeInfo->static_fields->_Instance_k__BackingField, GameOverReason__Enum::ImpostorDisconnect, false, NULL);
                    }
                }
            }

            if ((IsInGame() || IsInLobby()) &&
                *Game::pLocalPlayer != nullptr && (*Game::pLocalPlayer)->fields.MyPhysics != nullptr) {
                auto local = *Game::pLocalPlayer;
                auto pData = GetPlayerData(local);

                if (State.AlwaysMove && !State.ChatFocused &&
                    !local->fields.petting && !local->fields.walkingToVent && State.HasSpawnedIn)
                    (*Game::pLocalPlayer)->fields.moveable = true;

                if (State.FakeAlive && pData->fields.IsDead) {
                    pData->fields.IsDead = false;
                }
            }

            if (State.SnipeColor && (IsInGame() || IsInLobby()) && !(State.Cycler && State.RandomColor)) {
                auto outfit = GetPlayerOutfit(GetPlayerData(*Game::pLocalPlayer));
                if ((!State.SafeMode || IsColorAvailable(State.SelectedColorId)) && outfit != NULL &&
                    outfit->fields.ColorId != State.SelectedColorId) {
                    std::queue<RPCInterface*>* queue = nullptr;
                    if (IsInGame())
                        queue = &State.rpcQueue;
                    else if (IsInLobby())
                        queue = &State.lobbyRpcQueue;

                    if (!IsHost() && State.SafeMode) {
                        queue->push(new RpcSetColor(State.SelectedColorId));
                        LOG_INFO("Successfully sniped your desired color!");
                    }
                    else {
                        queue->push(new RpcForceColor(*Game::pLocalPlayer, State.SelectedColorId));
                        LOG_INFO("Successfully sniped your desired color!");
                    }
                }
            }

            if (State.SpoofLevel && (IsInGame() || IsInLobby()) && !State.activeImpersonation) {
                int fakeLevel = State.SafeMode ? std::clamp(State.FakeLevel, 1, 100001) : State.FakeLevel;
                if (IsInGame() && (GetPlayerData(*Game::pLocalPlayer)->fields.PlayerLevel + 1) != fakeLevel)
                    State.rpcQueue.push(new RpcSetLevel(*Game::pLocalPlayer, fakeLevel));
                else if (IsInLobby() && (GetPlayerData(*Game::pLocalPlayer)->fields.PlayerLevel + 1) != fakeLevel)
                    State.lobbyRpcQueue.push(new RpcSetLevel(*Game::pLocalPlayer, fakeLevel));
            }

            if (IsInLobby()) {
                if (State.originalName == "-") {
                    auto outfit = GetPlayerOutfit(GetPlayerData(*Game::pLocalPlayer));
                    if (outfit != NULL) {
                        State.originalName = convert_from_string(outfit->fields.PlayerName);
                        State.originalPet = outfit->fields.PetId;
                        State.originalSkin = outfit->fields.SkinId;
                        State.originalHat = outfit->fields.HatId;
                        State.originalVisor = outfit->fields.VisorId;
                        State.originalNamePlate = outfit->fields.NamePlateId;
                    }
                }

                if (!State.lobbyRpcQueue.empty()) {
                    auto rpc = State.lobbyRpcQueue.front();
                    State.lobbyRpcQueue.pop();

                    rpc->Process();
                    delete rpc;
                }
            }

            static int rpcDelay = 0;
            if ((IsInGame() || IsInLobby()) && !State.taskRpcQueue.empty()) {
                if (rpcDelay <= 0) {
                    auto rpc = State.taskRpcQueue.front();
                    State.taskRpcQueue.pop();
                    rpc->Process();
                    delete rpc;
                    rpcDelay = State.SafeMode ? int(0.1 * GetFps()) : 0;
                }
                else rpcDelay--;
            }

            if (!IsInGame() && !State.rpcQueue.empty()) State.rpcQueue = {};
            if (!IsInLobby() && !State.lobbyRpcQueue.empty()) State.lobbyRpcQueue = {};
            if (!IsInGame() && !IsInLobby() && !State.taskRpcQueue.empty()) State.taskRpcQueue = {};

            if ((IsInGame() || IsInLobby()) && GameOptions().GetGameMode() == GameModes__Enum::Normal && GetPlayerData(*Game::pLocalPlayer) != NULL) {
                if ((IsHost() || !State.SafeMode) && State.Impostor_NoKillCooldown) {
                    if (GameLogicOptions().GetKillCooldown() > 0)
                        (*Game::pLocalPlayer)->fields.killTimer = 0.f;
                    else
                        GameLogicOptions().SetFloat(app::FloatOptionNames__Enum::KillCooldown, 0.0042069f); //force cooldown > 0 as ur unable to kill otherwise
                }
                if (IsInGame() && State.InfiniteMeetings) {
                    (*Game::pLocalPlayer)->fields.RemainingEmergencies = 69420;
                    //if (GameOptions().HasOptions())
                        //(*Game::pShipStatus)->fields.EmergencyCooldown = (float)GameOptions().GetInt(app::Int32OptionNames__Enum::EmergencyCooldown);
                }
            }
            if ((IsInGame() || IsInLobby()) && GameOptions().GetGameMode() == GameModes__Enum::HideNSeek && State.Impostor_NoKillCooldown) {
                auto localData = GetPlayerData(*Game::pLocalPlayer);
                app::RoleBehaviour* playerRole = localData->fields.Role;
                app::RoleTypes__Enum role = playerRole != nullptr ? (playerRole)->fields.Role : app::RoleTypes__Enum::Crewmate;
                if (IsHost() || !State.SafeMode) (*Game::pLocalPlayer)->fields.killTimer = 0;
            }

            static int weaponsDelay = 0;

            if (weaponsDelay <= 0 && IsInGame()) {
                if (State.PlayWeaponsAnimation == true) {
                    State.rpcQueue.push(new RpcPlayAnimation(6));
                    weaponsDelay = GetFps(); //Should be approximately 1 second
                }
            }
            else {
                weaponsDelay--;
            }

            if (State.Cycler && State.CycleName) {
                State.SetName = false;
                State.ServerSideCustomName = false;
            }

            if (State.CycleForEveryone) {
                if (State.CycleName)
                    State.ForceNameForEveryone = false;
                if (State.RandomColor)
                    State.ForceColorForEveryone = false;
            }

            /*if (!IsHost()) {
                State.DisableMeetings = false;
                State.DisableSabotages = false;
                State.NoGameEnd = false;
                State.ForceColorForEveryone = false;
            }*/

            if (!IsHost() && State.SafeMode) {
                //State.CycleForEveryone = false;
                //State.ForceNameForEveryone = false;
                State.TeleportEveryone = false;
                //State.GodMode = false;
            }

            if (State.CycleTimer < 0.25f) State.CycleTimer = 0.25f;
            if (State.HostCycleTimer < 0.1f) State.HostCycleTimer = 0.1f;

            // Resolve missing host name when joining through a code / invite using GetHostUsername which is known to work
            if (!State.LobbyHistory.empty() && State.LobbyHistory.front().HostName.empty() && IsInLobby()) {
                std::string host = GetHostUsername();
                if (!host.empty())
                    State.LobbyHistory.front().HostName = RemoveHtmlTags(host);
            }

            if (State.VotekickRejoinPending) {
                State.VotekickRejoinDelay -= Time_get_deltaTime(NULL);
                if (State.VotekickRejoinDelay <= 0.f) {
                    State.VotekickRejoinPending = false;
                    State.JoinLobbyCode = State.VotekickRejoinLobbyCode;
                    State.JoinLobby = true;
                }
            }

            // static int joinDelay = 0;
            // if (joinDelay > 0) joinDelay--;
            if (State.JoinLobby/* && joinDelay <= 0*/) {
                AmongUsClient_ExitGame(*Game::pAmongUsClient, DisconnectReasons__Enum::ExitGame, NULL);
                void* routine = AmongUsClient_CoFindGameInfoFromCodeAndJoin(*Game::pAmongUsClient,
                    GameCode_GameNameToInt(convert_to_string(State.JoinLobbyCode), NULL),
                    NULL);
                if (routine != NULL)
                    MonoBehaviour_StartCoroutine((MonoBehaviour*)*Game::pAmongUsClient, routine, NULL);
                State.JoinLobby = false;
                // joinDelay = 100;
            }

            static int reportDelay = 0;
            if (reportDelay <= 0 && State.SpamReport && (IsHost() || !State.SafeMode) && IsInGame()) {
                for (auto p : GetAllPlayerControl()) {
                    if (State.InMeeting)
                        State.rpcQueue.push(new RpcForceMeeting(p, PlayerSelection(p)));
                    else
                        State.rpcQueue.push(new RpcReportBody(PlayerSelection(p)));
                }
                reportDelay = 50; //Should be approximately 1 second
            }
            else {
                reportDelay--;
            }

            if (State.CrashSpamReport && IsInGame() && !State.GameLoaded) {
                State.rpcQueue.push(new RpcReportBody({}));
            }

            static int nameChangeCycleDelay = 0; //If we spam too many name changes, we're banned
            if (nameChangeCycleDelay <= 0 && State.SetName && !State.activeImpersonation && !State.ServerSideCustomName && !State.SafeMode) {
                if ((((IsInGame() || IsInLobby()) && (convert_from_string(NetworkedPlayerInfo_get_PlayerName(GetPlayerData(*Game::pLocalPlayer), nullptr)) != State.userName))
                    || ((!IsInGame() && !IsInLobby()) && GetPlayerName() != State.userName))
                    && !State.userName.empty() && (IsNameValid(State.userName) || (IsHost() || !State.SafeMode))) {
                    //SetPlayerName(State.userName);
                    //LOG_INFO("Name mismatch, setting name to \"" + State.userName + "\"");
                    if (IsInGame())
                        State.rpcQueue.push(new RpcSetName(State.userName));
                    else if (IsInLobby())
                        State.lobbyRpcQueue.push(new RpcSetName(State.userName));
                    nameChangeCycleDelay = 10; //Should be approximately 0.2 second
                }
            }
            else if (!State.SafeMode) {
                nameChangeCycleDelay--;
            }

            static int changeCycleDelay = 0; //controls the actual cosmetic cycler

            if (State.Cycler)
                State.CycleBetweenPlayers = false;
            if (State.CycleBetweenPlayers)
                State.Cycler = false;

            if ((!State.InMeeting || State.CycleInMeeting) && State.CanChangeOutfit) {
                if (changeCycleDelay <= 0) {
                    static int nameCtr = 0;

                    if (State.Cycler && !State.SafeMode && State.CycleName) {
                        // no need to check for name validity anymore, since name changing is only possible with reduced anticheats

                        // way better to look at
                        std::string randomName = "";
                        if (State.cyclerNameGeneration == 2 && !State.cyclerUserNames.empty()) {
                            if ((size_t)nameCtr >= State.cyclerUserNames.size()) nameCtr = 0;
                            randomName = State.cyclerUserNames[nameCtr];
                        }

                        if (State.CycleForEveryone) {
                            if (randomName.empty())
                                randomName = GenerateRandomString(State.cyclerNameGeneration == 1);

                            for (auto p : GetAllPlayerControl()) {
                                if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                PlayerControl_RpcSetName(p, convert_to_string(randomName), NULL);
                            }
                        }
                        else if (!State.activeImpersonation)
                            PlayerControl_RpcSetName(*Game::pLocalPlayer, convert_to_string(randomName), NULL);
                        nameCtr++;
                    }

                    if ((State.Cycler && State.RandomColor) || ((IsHost() || !State.SafeMode) && State.ColorCycledPlayers.size() != 0)) {
                        if ((IsHost() || !State.SafeMode) && (State.CycleForEveryone || State.ColorCycledPlayers.size() != 0)) {
                            for (auto p : GetAllPlayerControl()) {
                                if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                bool isColorCycling = std::find(State.ColorCycledPlayers.begin(), State.ColorCycledPlayers.end(), p->fields.PlayerId) != State.ColorCycledPlayers.end();
                                if (!State.CycleForEveryone && !isColorCycling &&
                                    !(State.Cycler && State.RandomColor && p == *Game::pLocalPlayer)) continue;

                                PlayerControl_RpcSetColor(p, GetRandomColorId(), NULL);
                            }
                        }
                        else if (!State.activeImpersonation) {
                            if (IsHost()) PlayerControl_RpcSetColor(*Game::pLocalPlayer, GetRandomColorId(), NULL);
                            else PlayerControl_CmdCheckColor(*Game::pLocalPlayer, GetRandomColorId(), NULL);
                        }
                    }

                    if (State.Cycler && (!State.activeImpersonation || (!State.SafeMode && State.CycleForEveryone))) {
                        if (State.RandomHat) {
                            std::vector availableHats = GetAllHats();
                            if (!State.SafeMode && State.CycleForEveryone) {
                                for (auto p : GetAllPlayerControl()) {
                                    if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                    PlayerControl_RpcSetHat(p, convert_to_string(availableHats[randi(0, (int)availableHats.size() - 1)]), NULL);
                                }
                            }
                            else if (!State.activeImpersonation)
                                PlayerControl_RpcSetHat(*Game::pLocalPlayer, convert_to_string(availableHats[randi(0, (int)availableHats.size() - 1)]), NULL);
                        }

                        if (State.RandomVisor) {
                            std::vector availableVisors = GetAllVisors();
                            if (!State.SafeMode && State.CycleForEveryone) {
                                for (auto p : GetAllPlayerControl()) {
                                    if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                    PlayerControl_RpcSetVisor(p, convert_to_string(availableVisors[randi(0, (int)availableVisors.size() - 1)]), NULL);
                                }
                            }
                            else if (!State.activeImpersonation)
                                PlayerControl_RpcSetVisor(*Game::pLocalPlayer, convert_to_string(availableVisors[randi(0, (int)availableVisors.size() - 1)]), NULL);
                        }

                        if (State.RandomSkin) {
                            std::vector availableSkins = GetAllSkins();
                            if (!State.SafeMode && State.CycleForEveryone) {
                                for (auto p : GetAllPlayerControl()) {
                                    if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                    PlayerControl_RpcSetSkin(p, convert_to_string(availableSkins[randi(0, (int)availableSkins.size() - 1)]), NULL);
                                }
                            }
                            else if (!State.activeImpersonation)
                                PlayerControl_RpcSetSkin(*Game::pLocalPlayer, convert_to_string(availableSkins[randi(0, (int)availableSkins.size() - 1)]), NULL);
                        }

                        if (State.RandomPet) {
                            std::vector availablePets = GetAllPets();
                            if (!State.SafeMode && State.CycleForEveryone) {
                                for (auto p : GetAllPlayerControl()) {
                                    if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                    PlayerControl_RpcSetPet(p, convert_to_string(availablePets[randi(0, (int)availablePets.size() - 1)]), NULL);
                                }
                            }
                            else if (!State.activeImpersonation)
                                PlayerControl_RpcSetPet(*Game::pLocalPlayer, convert_to_string(availablePets[randi(0, (int)availablePets.size() - 1)]), NULL);
                        }

                        if (State.RandomNamePlate) {
                            std::vector availableNamePlates = GetAllNamePlates();
                            if (!State.SafeMode && State.CycleForEveryone) {
                                for (auto p : GetAllPlayerControl()) {
                                    if (p == *Game::pLocalPlayer && State.activeImpersonation) continue;
                                    PlayerControl_RpcSetNamePlate(p, convert_to_string(availableNamePlates[randi(0, (int)availableNamePlates.size() - 1)]), NULL);
                                }
                            }
                            else if (!State.activeImpersonation)
                                PlayerControl_RpcSetNamePlate(*Game::pLocalPlayer, convert_to_string(availableNamePlates[randi(0, (int)availableNamePlates.size() - 1)]), NULL);
                        }
                    }
                    changeCycleDelay = int((IsHost() ? State.HostCycleTimer : State.CycleTimer) * GetFps());
                }
                else changeCycleDelay--;
            }

            if ((IsHost() || !State.SafeMode) && State.ForceColorForEveryone)
            {
                static int forceColorDelay = 0;
                for (auto player : GetAllPlayerControl()) {
                    if (forceColorDelay <= 0) {
                        auto outfit = GetPlayerOutfit(GetPlayerData(player));
                        auto colorId = outfit->fields.ColorId;
                        if (IsInGame() && colorId != State.HostSelectedColorId)
                            State.rpcQueue.push(new RpcForceColor(player, State.HostSelectedColorId));
                        else if (IsInLobby() && colorId != State.HostSelectedColorId)
                            State.lobbyRpcQueue.push(new RpcForceColor(player, State.HostSelectedColorId));
                        forceColorDelay = int(0.5 * GetFps());
                    }
                    else {
                        forceColorDelay--;
                    }
                }
            }

            if ((/*IsHost() || */!State.SafeMode) && State.ForceNameForEveryone) {
                static int forceNameDelay = 0;
                if (forceNameDelay <= 0) {
                    for (auto player : GetAllPlayerControl()) {
                        if (player == *Game::pLocalPlayer && State.SetName) continue;
                        if (!(State.CustomName && State.ServerSideCustomName && (player == *Game::pLocalPlayer || State.CustomNameForEveryone))) {
                            auto outfit = GetPlayerOutfit(GetPlayerData(player));
                            std::string playerName = convert_from_string(NetworkedPlayerInfo_get_PlayerName(GetPlayerData(player), nullptr));
                            std::string newName = std::format("{}<size=0><{}></size>", State.hostUserName, player->fields.PlayerId);
                            if (playerName == newName) continue;
                            if (IsHost()) {
                                PlayerControl_RpcSetName(player, convert_to_string(newName), NULL);
                                continue;
                            }
                            if (!State.SafeMode)
                                PlayerControl_CmdCheckName(player, convert_to_string(newName), NULL);
                        }
                    }
                    forceNameDelay = int(0.5 * GetFps());
                }
                else if (!State.SafeMode) {
                    forceNameDelay--;
                }
            }

            static float playerCycleDelay = 0;

            if (State.CycleBetweenPlayers && (IsInGame() || IsInLobby()) && (!State.InMeeting || State.CycleInMeeting) && State.CanChangeOutfit) {
                if (playerCycleDelay <= 0) {
                    std::vector<PlayerControl*> players = {};
                    for (auto player : GetAllPlayerControl()) {
                        if (GetPlayerData(player)->fields.Disconnected || player == *Game::pLocalPlayer)
                            continue; //we don't want to crash or expose ourselves
                        players.push_back(player);
                    }
                    if (players.empty())
                        playerCycleDelay = (IsHost() ? State.HostCycleTimer : State.CycleTimer) * GetFps();
                    else if (IsInGame() || IsInLobby()) {
                        int rand = randi(0, (int)players.size() - 1);
                        NetworkedPlayerInfo_PlayerOutfit* outfit = GetPlayerOutfit(GetPlayerData(players[rand]));
                        if (!State.SafeMode) ImpersonateName(GetPlayerData(players[rand]));
                        ImpersonateOutfit(outfit);
                        State.rpcQueue.push(new RpcSetLevel(*Game::pLocalPlayer, GetPlayerData(players[rand])->fields.PlayerLevel));
                        playerCycleDelay = (IsHost() ? State.HostCycleTimer : State.CycleTimer) * GetFps();
                        State.activeImpersonation = true;
                    }
                }
                else if (playerCycleDelay > 0)
                    playerCycleDelay--;
                else
                    playerCycleDelay = 0;
            }

            static int attachDelay = 0;
            auto playerToAttach = State.playerToAttach.validate();

            if (State.ActiveAttach && State.playerToAttach.has_value()) {
                if (attachDelay <= 0) {
                    auto pos = GetTrueAdjustedPosition(playerToAttach.get_PlayerControl());
                    if (State.AprilFoolsMode) pos.x -= (randi(0, 1) ? 0.5f : 0.2f);
                    CustomNetworkTransform_RpcSnapTo((*Game::pLocalPlayer)->fields.NetTransform, pos, NULL);
                    attachDelay = int(0.1 * GetFps());
                }
                else attachDelay--;
            }

            // Shift/Ctrl + Right-click Teleport
            static int ctrlRightClickDelay = 0;

            if ((IsInGame() || IsInLobby()) && !State.InMeeting && State.ShiftRightClickTP) {
                ImVec2 mouse = ImGui::GetMousePos();
                float xOffset = (DirectX::GetWindowSize(true).x - DirectX::GetWindowSize(false).x) / 2.f;
                float yOffset = (DirectX::GetWindowSize(true).y - DirectX::GetWindowSize(false).y) / 2.f;
                Vector2 target = { mouse.x + xOffset, (DirectX::GetWindowSize(true).y - mouse.y - yOffset) };
                bool isValid = target.x != 0.f && target.y != 0.f; // Prevent teleporting to origin
                if (isValid && ImGui::IsKeyDown(VK_SHIFT) && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                    if (State.ControlPet) {
                        State.petPos = ScreenToWorld(target);
                    }
                    else {
                        if (IsInGame()) State.rpcQueue.push(new RpcSnapTo(ScreenToWorld(target)));
                        if (IsInLobby()) State.lobbyRpcQueue.push(new RpcSnapTo(ScreenToWorld(target)));
                    }
                }
                else if (isValid && ImGui::IsKeyDown(VK_CONTROL) && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                    if (ctrlRightClickDelay <= 0) {
                        if (State.ControlPet) {
                            State.petPos = ScreenToWorld(target);
                        }
                        else {
                            if (IsInGame()) State.rpcQueue.push(new RpcSnapTo(ScreenToWorld(target)));
                            if (IsInLobby()) State.lobbyRpcQueue.push(new RpcSnapTo(ScreenToWorld(target)));
                        }
                        ctrlRightClickDelay = int(0.1 * GetFps());
                    }
                    else ctrlRightClickDelay--;
                }
            }

            if ((IsInGame() || IsInLobby()) && State.GodMode && ((IsHost() && IsInGame()) || !State.SafeMode)) {
                if (State.protectMonitor.find((*Game::pLocalPlayer)->fields.PlayerId) == State.protectMonitor.end()) {
                    PlayerControl_RpcProtectPlayer(*Game::pLocalPlayer, *Game::pLocalPlayer, GetPlayerOutfit(GetPlayerData(*Game::pLocalPlayer))->fields.ColorId, NULL);
                }
            }

            if (IsInGame() || IsInLobby()) {
                float aliveSpeed = 2.5f, ghostSpeed = 3.f;
                if ((*Game::pLocalPlayer)->fields.inMovingPlat)
                    (*Game::pLocalPlayer)->fields.MyPhysics->fields.Speed = aliveSpeed; //remove speed on moving platform to avoid slowing down
                else
                    (*Game::pLocalPlayer)->fields.MyPhysics->fields.Speed = State.MultiplySpeed ? (float)(aliveSpeed * State.PlayerSpeed) : aliveSpeed;
                (*Game::pLocalPlayer)->fields.MyPhysics->fields.GhostSpeed = State.MultiplySpeed ? (float)(ghostSpeed * State.PlayerSpeed) : ghostSpeed;
            }
            if (IsInGame() || IsInLobby()) {
                auto localData = GetPlayerData(*Game::pLocalPlayer);
                auto roleType = localData->fields.RoleType;
                bool roleAssigned = (*Game::pLocalPlayer)->fields.roleAssigned;

                if (!localData->fields.IsDead && (State.RealRole == RoleTypes__Enum::GuardianAngel || State.RealRole == RoleTypes__Enum::CrewmateGhost || State.RealRole == RoleTypes__Enum::ImpostorGhost))
                    State.IsRevived = true;
                else
                    State.IsRevived = false;

                std::queue<RPCInterface*>* queue = IsInGame() ? &State.rpcQueue : &State.lobbyRpcQueue;
                if (!IsHost() && (IsInMultiplayerGame() || IsInLobby())) {
                    if (roleType == RoleTypes__Enum::GuardianAngel && State.RealRole != RoleTypes__Enum::GuardianAngel) {
                        queue->push(new SetRole(RoleTypes__Enum::CrewmateGhost)); //prevent being unable to protect
                    }
                }
                static float slackerTimer = 0.f;
                if (!IsInGame()) slackerTimer = 0.f;
                if (!IsInGame() && !IsInLobby()) {
                    State.VoteImmunePlayers.clear();
                }
                
                if (IsHost() && IsInLobby() && State.AutoStartGame && (600 - State.LobbyTimer) >= State.AutoStartTimer && !autoStartedGame) {
                    autoStartedGame = true;
                    InnerNetClient_SendStartGame(__this, NULL);
                }



                if (IsHost() && IsInGame() && State.AutoKickSlackers) {
                    slackerTimer += Time_get_deltaTime(NULL);
                    if (slackerTimer >= (float)State.AutoKickSlackersGrace) {
                        for (auto pc : GetAllPlayerControl()) {
                            if (pc == nullptr || pc == *Game::pLocalPlayer) continue;
                            auto pd = GetPlayerData(pc);
                            if (pd == nullptr || pd->fields.Disconnected) continue;
                            if (PlayerIsImpostor(pd)) continue;
                            auto tasks = GetNormalPlayerTasks(pc);
                            if (tasks.empty()) continue;
                            int total = (int)tasks.size();
                            int completed = 0;
                            for (auto task : tasks) {
                                if (task != nullptr && NormalPlayerTask_get_IsComplete(task, NULL))
                                    completed++;
                            }
                            int pct = (total > 0) ? (completed * 100 / total) : 100;
                            if (pct < State.AutoKickSlackersThreshold) {
                                std::string fc = convert_from_string(pd->fields.FriendCode);
                                bool whitelisted = std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), fc) != State.WhitelistFriendCodes.end();
                                if (!whitelisted || !State.AutoKickSlackersIgnoreWhitelist) {
                                    std::string playerName = convert_from_string(NetworkedPlayerInfo_get_PlayerName(pd, NULL));
                                    LOG_DEBUG("Task Enforcer: kicking " + playerName + " (" + std::to_string(pct) + "% tasks)");
                                    std::string msg = std::format("{} was kicked by Task Enforcer ({}/{}% tasks)", playerName, pct, State.AutoKickSlackersThreshold);
                                    InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), pc->fields._.OwnerId, false, NULL);
                                    
                                    Toasts::AddToast("Task Enforcer", msg, ImVec4(0.f, 1.f, 0.f, 1.f));
                                }
                            }
                        }
                        slackerTimer = 0.f;
                    }
                }

                if (IsInGame() && (*Game::pShipStatus) != NULL) {
                    const std::vector<const char*> SHIPVENTS = { "Admin", "Hallway", "Cafeteria", "Electrical", "Upper Engine", "Security", "Medbay", "Weapons", "Lower Reactor", "Lower Engine", "Shields", "Upper Reactor", "Upper Navigation", "Lower Navigation" };
                    const std::vector<const char*> HQVENTS = { "Balcony", "Cafeteria", "Reactor", "Laboratory", "Office", "Admin", "Greenhouse", "Medbay", "Decontamination", "Locker Room", "Launchpad" };
                    const std::vector<const char*> PBVENTS = { "Security", "Electrical", "O2", "Communications", "Office", "Admin", "Laboratory", "Lava Pool", "Storage", "Right Seismic", "Left Seismic", "Outside Admin" };
                    const std::vector<const char*> AIRSHIPVENTS = { "Vault", "Cockpit", "Viewing Deck", "Engine", "Kitchen", "Lower Main Hall", "Upper Main Hall", "Right Gap Room", "Left Gap Room", "Showers", "Records", "Cargo Bay" };
                    const std::vector<const char*> FUNGLEVENTS = { "Communications", "Kitchen", "Lookout", "Outside Dorm", "Laboratory", "Reactor", "Jungle (Laboratory)", "Jungle (Greenhouse)", "Splash Zone", "Cafeteria" };

                    std::vector<const char*> allVents;
                    switch (State.mapType) {
                    case Settings::MapType::Ship:
                        allVents = SHIPVENTS;
                        break;
                    case Settings::MapType::Hq:
                        allVents = HQVENTS;
                        break;
                    case Settings::MapType::Pb:
                        allVents = PBVENTS;
                        break;
                    case Settings::MapType::Airship:
                        allVents = AIRSHIPVENTS;
                        break;
                    case Settings::MapType::Fungle:
                        allVents = FUNGLEVENTS;
                        break;
                    }
                    int hqOffset = (int)(State.mapType == Settings::MapType::Hq);

                    static float ventTpDelay = 0.f;
                    if (ventTpDelay <= 0.f) {
                        if (State.SpamVentTpEveryoneRandom || State.spamRandomVentTpPlayers.size() != 0) {
                            for (auto p : GetAllPlayerControl()) {
                                if (State.IgnoreVentTpSelf && p == *Game::pLocalPlayer) continue;
                                if (!State.SpamVentTpEveryoneRandom) {
                                    auto it = std::find(State.spamRandomVentTpPlayers.begin(), State.spamRandomVentTpPlayers.end(), p->fields.PlayerId);
                                    if (it == State.spamRandomVentTpPlayers.end()) continue;
                                }

                                int ventId = randi(0 + hqOffset, (int)allVents.size() - 1 + hqOffset);

                                if (IsHost() || !State.SafeMode)
                                    PlayerPhysics_RpcBootFromVent(p->fields.MyPhysics, ventId, NULL);
                                else
                                    SendBootVentNonHost(p, ventId);

                                if (p == *Game::pLocalPlayer) State.AntiExploit_IsTeleportingSelf = true;
                            }
                        }

                        else if (State.SpamVentTpEveryone || !State.spamVentTpPlayers.empty()) {
                            for (auto p : GetAllPlayerControl()) {
                                if (p == NULL) continue;
                                if (State.IgnoreVentTpSelf && p == *Game::pLocalPlayer) continue;

                                bool isSpamVentedSeparately = State.spamVentTpPlayers.find(p->fields.PlayerId) != State.spamVentTpPlayers.end();

                                if (!State.SpamVentTpEveryone && !isSpamVentedSeparately) continue;

                                int ventId = isSpamVentedSeparately ? State.spamVentTpPlayers.at(p->fields.PlayerId) : State.SelectedVentId;

                                if (IsHost() || !State.SafeMode)
                                    PlayerPhysics_RpcBootFromVent(p->fields.MyPhysics, ventId, NULL);
                                else
                                    SendBootVentNonHost(p, ventId);

                                if (p == *Game::pLocalPlayer) State.AntiExploit_IsTeleportingSelf = true;
                            }
                        }
                        ventTpDelay = 0.75f;
                    }
                    else ventTpDelay -= Time_get_deltaTime(NULL);
                }

                if (!State.SafeMode && IsInGame() && *Game::pShipStatus != NULL && State.mapType == Settings::MapType::Fungle) {
                    static float ziplineClimbDelay = 0.f;
                    static bool ziplineTop = false;

                    if (State.SpamZiplineEveryone || !State.spamZiplinePlayers.empty()) {
                        if (ziplineClimbDelay <= 0.f) {
                            for (auto p : GetAllPlayerControl()) {
                                if (p == NULL) continue;
                                if (State.IgnoreZiplineSelf && p == *Game::pLocalPlayer) continue;
                                
                                if (!State.SpamZiplineEveryone) {
                                    auto it = std::find(State.spamZiplinePlayers.begin(), State.spamZiplinePlayers.end(), p->fields.PlayerId);
                                    if (it == State.spamZiplinePlayers.end()) continue;
                                }

                                auto ziplineBehaviour = (ZiplineBehaviour*)((FungleShipStatus*)(*Game::pShipStatus))->fields._Zipline_k__BackingField;
                                if (ziplineBehaviour == NULL) continue;

                                PlayerControl_RpcUseZipline(p, p, ziplineBehaviour, ziplineTop, NULL);
                            }
                            ziplineTop = !ziplineTop;
                            ziplineClimbDelay = 2.5f;
                        }
                        else ziplineClimbDelay -= Time_get_deltaTime(NULL);
                    }
                    else ziplineClimbDelay = 0.f;
                }

                /*if (IsHost() && State.AutoStartGamePlayers && IsInLobby() && !editingAutoStartPlayerCount && !autoStartedGame) {  //this makes sure they dont start the game by mistake, if they are typing a 2 digit number eg 12
                    int playerCount = 0;
                    for (auto p : GetAllPlayerControl()) {
                        if (!p->fields.isNew) playerCount++;
                    }
                    if (playerCount >= State.AutoStartPlayerCount) {
                        autoStartedGame = true;
                        AmongUsClient_KickNotJoinedPlayers(*Game::pAmongUsClient, NULL);
                        InnerNetClient_SendStartGame((InnerNetClient*)(*Game::pAmongUsClient), NULL);
                    }
                }*/

                static int sabotageDelay = 0;
                static bool fixSabotage = false;
                if (sabotageDelay <= 0) {
                    if (IsInGame()) {
                        if (State.mapType != Settings::MapType::Fungle && State.DisableLightSwitches) {
                            for (int i = 0; i < 5; ++i) {
                                if (randi(0, 1)) ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::Electrical, i, NULL);
                            }
                        }
                        if (fixSabotage) {
                            RepairSabotage(*Game::pLocalPlayer);
                            if (State.SpamDoors) {
                                for (auto door : il2cpp::Array((*Game::pShipStatus)->fields.AllDoors)) {
                                    ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::Doors, (uint8_t)(door->fields.Id | 64), NULL);
                                    ShipStatus_UpdateSystem(*Game::pShipStatus, SystemTypes__Enum::Doors, *Game::pLocalPlayer, (uint8_t)(door->fields.Id | 64), NULL);
                                }
                            }
                        }
                        else {
                            if (State.DisableComms) {
                                ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::Comms, 128, NULL);
                            }
                            if (State.DisableReactor) {
                                if (State.mapType == Settings::MapType::Ship || State.mapType == Settings::MapType::Hq || State.mapType == Settings::MapType::Fungle)
                                    ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::Reactor, 128, NULL);
                                else if (State.mapType == Settings::MapType::Pb)
                                    ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::Laboratory, 128, NULL);
                                else if (State.mapType == Settings::MapType::Airship)
                                    ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::HeliSabotage, 128, NULL);
                            }
                            if ((State.mapType == Settings::MapType::Ship || State.mapType == Settings::MapType::Hq) && State.DisableOxygen) {
                                ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::LifeSupp, 128, NULL);
                            }
                            if (State.mapType == Settings::MapType::Fungle && State.InfiniteMushroomMixup) {
                                ShipStatus_RpcUpdateSystem(*Game::pShipStatus, SystemTypes__Enum::MushroomMixupSabotage, 1, NULL);
                            }
                            if ((State.mapType == Settings::MapType::Pb || State.mapType == Settings::MapType::Airship || State.mapType == Settings::MapType::Fungle)
                                && State.SpamDoors) {
                                for (auto door : il2cpp::Array((*Game::pShipStatus)->fields.AllDoors)) {
                                    ShipStatus_RpcCloseDoorsOfType(*Game::pShipStatus, door->fields.Room, NULL);
                                }
                            }
                        }
                    }
                    sabotageDelay = int(0.2 * GetFps());
                }
                else sabotageDelay--;
            }

            if (!IsHost() && (IsInGame() || IsInLobby())) {
                State.DisableCallId = false;
                State.DisableKills = false;
                State.DisableMeetings = false;
                State.DisableSabotages = false;
            }
        }

        if (State.BanEveryone || State.KickEveryone) {
            auto allPlayers = GetAllPlayerControl();

            uint32_t localPlayerId = 0;
            if (Game::pLocalPlayer && *Game::pLocalPlayer)
                localPlayerId = (*Game::pLocalPlayer)->fields.PlayerId;

            auto now = std::chrono::steady_clock::now();

            for (auto playerControl : allPlayers) {
                if (!playerControl || playerControl->fields.PlayerId == localPlayerId) continue;

                auto playerData = GetPlayerDataById(playerControl->fields.PlayerId);
                if (!playerData) continue;

                if (State.Ban_IgnoreWhitelist && std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), convert_from_string(playerData->fields.FriendCode)) != State.WhitelistFriendCodes.end()) {
                    continue;
                }

                if (playerData->fields.ClientId == (*Game::pAmongUsClient)->fields._.ClientId) continue;
                // IS skill issues moment

                uint32_t playerId = playerControl->fields.PlayerId;

                if (State.playerPunishTimers.find(playerId) == State.playerPunishTimers.end()) {
                    State.playerPunishTimers[playerId] = now;
                }

                float delaySeconds = State.AutoPunishDelay;
                auto elapsed = std::chrono::duration<float>(now - State.playerPunishTimers[playerId]).count();

                if (elapsed >= delaySeconds) {
                    bool ShouldBan = State.BanEveryone;
                    app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), playerControl->fields._.OwnerId, ShouldBan, NULL);
                    State.playerPunishTimers.erase(playerId);
                }
            }

            std::vector<uint32_t> activeIds;
            for (auto player : allPlayers) {
                if (player) activeIds.push_back(player->fields.PlayerId);
            }

            for (auto it = State.playerPunishTimers.begin(); it != State.playerPunishTimers.end();) {
                if (std::find(activeIds.begin(), activeIds.end(), it->first) == activeIds.end()) {
                    it = State.playerPunishTimers.erase(it);
                }
                else {
                    ++it;
                }
            }
        }
        
        if (State.KickByLockedName) {
            const auto allPlayers = GetAllPlayerControl();

            const std::unordered_set<std::string> BannedNamesSet(State.LockedNames.begin(), State.LockedNames.end());

            for (auto* pc : allPlayers) {
                if (!pc || pc == *Game::pLocalPlayer) continue;

                auto* pd = GetPlayerDataById(pc->fields.PlayerId);
                if (!pd) continue;

                const std::string name = strToLower(RemoveHtmlTags(convert_from_string(GetPlayerOutfit(GetPlayerData(pc))->fields.PlayerName)));
                const std::string puid = convert_from_string(pd->fields.Puid);
                const std::string fc = convert_from_string(pd->fields.FriendCode);

                State.CurrentNames.insert(name);

                if (!BannedNamesSet.contains(name)) continue;

                if (State.Ban_IgnoreWhitelist &&
                    std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), fc) != State.WhitelistFriendCodes.end()) {
                    continue;
                }

                if (pd->fields.ClientId == (*Game::pAmongUsClient)->fields._.ClientId) continue; // Don't kick yourself

                State.CurrentForbiddenNames.insert(name);

                if (State.ForbiddenNames.contains(name)) continue;

                State.ForbiddenNames.insert(name);

                app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), pc->fields._.OwnerId, false, NULL);

                const std::string kickMsg = std::format("{} was detected by Name-Checker!", name);
                Toasts::AddToast("Name-Checker", kickMsg, ImVec4(0.f, 1.f, 0.f, 1.f));

                if (State.ShowPDataByNC) {
                    const std::string pdataMsg = std::format("<#ff033e><font=\"Barlow-Regular Outline\"><b>Name-Checker ~ Player Data:\n<voffset=-0.5>*</voffset> [<#FFF>{}</color>]\n\n<size=75%>Product User ID: <#FFF>{}</color>\nFriend Code: <#FFF>{}</b></font></size></color>", name, puid.empty() ? "<#F00>NONE</color>" : puid, fc.empty() ? "<#F00>NONE</color>" : fc);
                    ChatController_AddChatWarning(Game::HudManager.GetInstance()->fields.Chat, convert_to_string(pdataMsg), NULL);
                }
            }

            State.ForbiddenNames = std::move(State.CurrentForbiddenNames);
        }

        if (State.KickByWhitelist) {
            const auto allPlayers = GetAllPlayerControl();

            for (auto* pc : allPlayers) {
                if (!pc) continue;

                if (pc->fields.PlayerId == (*Game::pLocalPlayer)->fields.PlayerId) continue;

                auto* pd = GetPlayerDataById(pc->fields.PlayerId);
                if (!pd) continue;

                const std::string name = RemoveHtmlTags(convert_from_string(GetPlayerOutfit(GetPlayerData(pc))->fields.PlayerName));
                const std::string fc = convert_from_string(pd->fields.FriendCode);

                if (std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), fc) != State.WhitelistFriendCodes.end()) {
                    continue;
                }

                InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), pc->fields._.OwnerId, false, NULL);

                if (State.WhitelistNotifications && State.NotifiedFriendCodes.find(fc) == State.NotifiedFriendCodes.end()) {
                    State.NotifiedFriendCodes.insert(fc);

                    std::string pdataMsg = std::format("<font=\"Barlow-Regular Outline\"><b><#FFF>({})</color> <#ff033e>tried to join to your server, but was kicked by a whitelist.</color></b></font></material>\n\n", fc);

                    if (State.ExtraCommands) {
                        pdataMsg += std::format("<font=\"Barlow-Regular Outline\"><b><#0F0>Use the command: <#fff>\"/Add {}\"</color>\nto whitelist player!</color></b></font></material>", fc);
                    }

                    ChatController_AddChatWarning(Game::HudManager.GetInstance()->fields.Chat, convert_to_string(pdataMsg), NULL);
                }
            }
        }
        if (!IsInLobby() && !IsInGame()) {
            State.NotifiedFriendCodes.clear();
        }

        if (State.BanLeavers) {
            auto allPlayers = GetAllPlayerControl();
            std::unordered_set<std::string> currentFriendCodes;

            std::string localFC;
            if (*Game::pLocalPlayer) {
                if (auto* localPD = GetPlayerDataById((*Game::pLocalPlayer)->fields.PlayerId)) {
                    localFC = convert_from_string(localPD->fields.FriendCode);
                }
            }

            for (auto* pc : allPlayers) {
                if (!pc || pc == *Game::pLocalPlayer) continue;

                auto* pd = GetPlayerDataById(pc->fields.PlayerId);
                if (!pd) continue;

                const std::string fc = convert_from_string(pd->fields.FriendCode);
                if (fc == localFC) continue;

                currentFriendCodes.insert(fc);

                if (State.Ban_IgnoreWhitelist && std::ranges::find(State.WhitelistFriendCodes, fc) != State.WhitelistFriendCodes.end()) continue;

                State.activeFriendCodes.insert(fc);

                if (State.joinLeaveCount[fc] > static_cast<int>(State.LeaveCount) - 1) {
                    app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), pc->fields._.OwnerId, true, nullptr);

                    if (State.BL_AutoLeavers && std::ranges::find(State.BlacklistFriendCodes, fc) == State.BlacklistFriendCodes.end()) {
                        State.BlacklistFriendCodes.push_back(fc);
                    }

                    State.activeFriendCodes.erase(fc);
                }
            }

            for (const auto& fc : State.activeFriendCodes) {
                if (fc != localFC && currentFriendCodes.find(fc) == currentFriendCodes.end()) {
                    State.joinLeaveCount[fc]++;
                }
            }

            for (auto it = State.activeFriendCodes.begin(); it != State.activeFriendCodes.end(); ) {
                if (currentFriendCodes.find(*it) == currentFriendCodes.end() && *it != localFC)
                    it = State.activeFriendCodes.erase(it);
                else
                    ++it;
            }

            if (!localFC.empty()) {
                State.joinLeaveCount[localFC] = 0;
                State.activeFriendCodes.erase(localFC);
            }
        }

        if (!IsInLobby() && !IsInGame()) {
            State.joinLeaveCount.clear();
            State.activeFriendCodes.clear();
        }

        if (State.BanWarned || State.KickWarned) {
            auto allPlayers = GetAllPlayerControl();
            std::unordered_set<std::string> currentNotifiedCodes;

            for (auto playerControl : allPlayers) {
                if (!playerControl || playerControl == *Game::pLocalPlayer) continue;

                auto playerData = GetPlayerDataById(playerControl->fields.PlayerId);
                if (!playerData) continue;

                std::string friendCode = convert_from_string(playerData->fields.FriendCode);

                if (State.Ban_IgnoreWhitelist &&
                    std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), friendCode) != State.WhitelistFriendCodes.end()) {
                    continue;
                }

                int warnCount = State.WarnedFriendCodes[friendCode];

                if (warnCount >= State.MaxWarns) {
                    currentNotifiedCodes.insert(friendCode);

                    if (State.NotifiedWarnedPlayers.contains(friendCode)) continue;

                    State.NotifiedWarnedPlayers.insert(friendCode);

                    std::string action = State.BanWarned ? "banned" : "kicked";
                    std::string kickMsg = std::format("{} was {} for receiving {} warns", friendCode, action, State.MaxWarns);
                    Toasts::AddToast(State.BanWarned ? "Ban by Warns" : "Kick by Warns", kickMsg, ImVec4(1.f, 0.f, 0.f, 1.f));

                    if (State.BanWarned) {
                        app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), playerControl->fields._.OwnerId, true, NULL);
                    }
                    else if (State.KickWarned) {
                        app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), playerControl->fields._.OwnerId, false, NULL);
                    }
                }
            }
            State.NotifiedWarnedPlayers = std::move(currentNotifiedCodes);
        }

        static bool hasExited = false;
        static bool wasLowFps = false;

        if (State.LeaveDueLFPS) {
            const auto currentTime = std::chrono::steady_clock::now();
            const std::chrono::duration<float> elapsed = currentTime - State.lastFrameTime;
            State.lastFrameTime = currentTime;

            const float fps = 1.0f / elapsed.count();

            if (IsInLobby() || IsInGame()) {
                if (fps < static_cast<float>(State.minFpsThreshold)) {
                    if (!wasLowFps) {
                        State.lowFpsStartTime = currentTime;
                        wasLowFps = true;
                    }
                    else {
                        if (!hasExited && std::chrono::duration<float>(currentTime - State.lowFpsStartTime).count() >= 0.35f) {
                            app::AmongUsClient_ExitGame((*Game::pAmongUsClient), DisconnectReasons__Enum::ExitGame, NULL);
                            hasExited = true;
                        }
                    }
                }
                else {
                    wasLowFps = false;
                }
            }
            else {
                hasExited = false;
                wasLowFps = false;
            }
        }

        if (State.TempBanEnabled) {
            static auto lastCheck = std::chrono::system_clock::now();
            auto now = std::chrono::system_clock::now();

            if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCheck).count() >= 100) /* <- trigger threshold (0,1 sec) */ {
                for (auto it = State.TempBannedFCs.begin(); it != State.TempBannedFCs.end();) {
                    if (now >= it->second) {
                        it = State.TempBannedFCs.erase(it);
                        State.Save();
                    }
                    else {
                        if (IsInGame() || IsInLobby()) {
                            for (auto p : GetAllPlayerControl()) {
                                if (convert_from_string(p->fields.FriendCode) == it->first) {
                                    // Re-ban temp-banned:
                                    if (IsInGame()) {
                                        State.rpcQueue.push(new PunishPlayer(p, false));
                                    }
                                    if (IsInLobby()) {
                                        State.lobbyRpcQueue.push(new PunishPlayer(p, false));
                                    }
                                }
                            }
                        }
                        ++it;
                    }
                }
                lastCheck = now;
            }
        }

        if (IsInLobby() && IsHost() && GameOptionsManager_get_HasOptions(GameOptionsManager_get_Instance(NULL), NULL) && *Game::pLocalPlayer != NULL) {
            GameOptions options;
            if (State.AutoHostRole) {
                int index = (*Game::pLocalPlayer)->fields.PlayerId;
                auto assignedRole = State.assignedRoles[index];
                if (assignedRole != State.HostRoleToSet) {
                    int totalEngineers = (int)GetRoleCount(RoleType::Engineer, true) + (State.HostRoleToSet == RoleType::Engineer);
                    int totalScientists = (int)GetRoleCount(RoleType::Scientist, true) + (State.HostRoleToSet == RoleType::Scientist);
                    int totalTrackers = (int)GetRoleCount(RoleType::Tracker, true) + (State.HostRoleToSet == RoleType::Tracker);
                    int totalNoisemakers = (int)GetRoleCount(RoleType::Noisemaker, true) + (State.HostRoleToSet == RoleType::Noisemaker);
                    int totalDetectives = (int)GetRoleCount(RoleType::Detective, true) + (State.HostRoleToSet == RoleType::Detective);
                    int totalJudges = (int)GetRoleCount(RoleType::Judge, true) + (State.HostRoleToSet == RoleType::Judge);
                    int totalShapeshifters = (int)GetRoleCount(RoleType::Shapeshifter, true) + (State.HostRoleToSet == RoleType::Shapeshifter);
                    int totalPhantoms = (int)GetRoleCount(RoleType::Phantom, true) + (State.HostRoleToSet == RoleType::Phantom);
                    int totalVipers = (int)GetRoleCount(RoleType::Viper, true) + (State.HostRoleToSet == RoleType::Viper);
                    int totalImpostors = (int)GetRoleCount(RoleType::Impostor, true) + (State.HostRoleToSet == RoleType::Impostor);
                    int totalCrewmates = (int)GetRoleCount(RoleType::Crewmate, true) + (State.HostRoleToSet == RoleType::Crewmate);

                    int maxImpostors = GetMaxImpostorAmount((int)GetAllPlayerData().size());
                    int sumOfImpostorRoles = totalImpostors + totalShapeshifters + totalPhantoms + totalVipers;
                    int sumOfCrewmateRoles = totalEngineers + totalScientists + totalTrackers + totalNoisemakers + totalDetectives + totalJudges + totalCrewmates;

                    if (State.HostRoleToSet == RoleType::Impostor || State.HostRoleToSet == RoleType::Shapeshifter || State.HostRoleToSet == RoleType::Phantom || State.HostRoleToSet == RoleType::Viper) {
                        if (sumOfImpostorRoles <= maxImpostors) {
                            if (options.GetGameMode() == GameModes__Enum::HideNSeek) State.HostRoleToSet = RoleType::Impostor;
                            State.assignedRoles[index] = State.HostRoleToSet;
                        }
                    }
                    else {
                        if (sumOfCrewmateRoles <= (int)GetAllPlayerData().size() - maxImpostors) {
                            if (options.GetGameMode() == GameModes__Enum::HideNSeek) State.HostRoleToSet = RoleType::Engineer;
                            State.assignedRoles[index] = State.HostRoleToSet;
                        }
                    }
                }
            }
        }

        if (State.murderLoop) {
            auto selectedPlayer = State.selectedPlayer.validate();
            if (State.murderDelay <= 0) {
                if (State.murderCount > 0 && selectedPlayer.has_value() && !selectedPlayer.get_PlayerData()->fields.Disconnected) {
                    if (IsInGame()) {
                        State.rpcQueue.push(new RpcMurderLoop(*Game::pLocalPlayer, selectedPlayer.get_PlayerControl(), 1, false));
                    }
                    else if (IsInLobby()) {
                        State.lobbyRpcQueue.push(new RpcMurderLoop(*Game::pLocalPlayer, selectedPlayer.get_PlayerControl(), 1, false));
                    }
                    State.murderDelay = GetFps() / 12;
                    State.murderCount--;
                }
                else {
                    State.murderLoop = false;
                    State.murderCount = 0;
                }
            }
            else State.murderDelay--;
        }

        if (State.farmLoop) {
            if (State.farmDelay <= 0 && *Game::pLocalPlayer != NULL) {
                if (State.farmCount > 0) {                    
                    uint8_t rpcFlag = 2;

                    auto writer = BeginPackedMessage();

                    for (int i = 0; i < GetMessagePackingLimit(); ++i) {
                        BeginSubMessage(writer, (*Game::pLocalPlayer)->fields._.NetId);
                        MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::MurderPlayer, NULL);
                        MessageExtensions_WriteNetObject(writer, (InnerNetObject*)(*Game::pLocalPlayer), NULL);
                        MessageWriter_WriteInt32(writer, (int32_t)MurderResultFlags__Enum::Succeeded, NULL);
                        EndSubMessage(writer);
                    }

                    EndPackedMessage(writer);

                    State.farmDelay = GetFps() / 15;
                    State.farmCount--;
                }
                else {
                    State.farmLoop = false;
                    State.farmCount = 0;
                }
            }
            else State.farmDelay--;
        }

        if (State.suicideLoop) {
            auto selectedPlayer = State.selectedPlayer.validate();
            if (State.suicideDelay <= 0) {
                if (State.suicideCount > 0 && selectedPlayer.has_value() && !selectedPlayer.get_PlayerData()->fields.Disconnected) {
                    if (IsInGame()) {
                        State.rpcQueue.push(new RpcMurderPlayer(selectedPlayer.get_PlayerControl(), selectedPlayer.get_PlayerControl()));
                    }
                    else if (IsInLobby()) {
                        State.lobbyRpcQueue.push(new RpcMurderPlayer(selectedPlayer.get_PlayerControl(), selectedPlayer.get_PlayerControl()));
                    }
                    State.suicideDelay = GetFps() / 12;
                    State.suicideCount--;
                }
                else {
                    State.suicideLoop = false;
                    State.suicideCount = 0;
                }
            }
            else State.suicideDelay--;
        }

        if (IsHost() && !State.DisabledTaskTypes.empty() && GameOptions().HasOptions()) {
            // we want to preserve the task counts set by the host,
            // so we get rid of one excess common task to assign that task instead

            RemoveExcessDisabledTasks(GetMapCommonTasks());
            RemoveExcessDisabledTasks(GetMapShortTasks());
            RemoveExcessDisabledTasks(GetMapLongTasks());
        }

        if (State.noDisguisesUpdateFlag) {
            State.noDisguisesUpdateFlag = false;

            if (IsInGame() || IsInLobby()) {
                for (auto pc : GetAllPlayerControl()) {
                    UpdateDisguiseOutfit(pc);
                }
            }
        }

        if (State.versionShowerTMP != nullptr && 
            (State.CurrentScene == "MainMenu" || State.CurrentScene == "MatchMaking")) {
            auto ambienceGO = GameObject_Find(
                convert_to_string(State.CurrentScene == "MainMenu" ? "Ambience" : "starfield"), NULL);
            auto ambience = GameObject_get_transform(ambienceGO, NULL);
            Transform_set_localScale(ambience,
                State.PanicMode || !State.ShowMoreStars ? Vector3(1.f, 1.f, 1.f) : Vector3(0.5f, 0.5f, 1.f),
                NULL);

            int watermarkSize = 100;
            if (!State.PanicMode && !State.HideWatermark) {
                if (State.CurrentScene == "FindAGame") watermarkSize = 60;
                else if (State.CurrentScene == "MainMenu") watermarkSize = 75;
            }
            std::string spoofVersionText = "";
            if (State.SpoofAUVersion && !State.HideWatermark) {
                switch (State.FakeAUVersion) {
                case 0: // AU v16.0.0 / v16.0.2
                    spoofVersionText = " <#fb0>[Spoofing v16.0.2]</color>";
                    break;
                case 1: // AU v16.0.5 / v16.1.0
                    spoofVersionText = " <#fb0>[Spoofing v16.1.0]</color>";
                    break;
                }
            }
            // std::string watermarkOffset = State.CurrentScene == "MMOnline" ? "<#0000>00000</color>" : "";
            /*std::string sickoText = "<#ff006c>SickoMenu</color>";
            std::string goatText = "<#ef0143>g0aty</color>";
            std::string sickoVersionText = "<#fb0>" + State.SickoVersion + "</color>";
            if (State.SickoVersion.find("pr") != std::string::npos || State.SickoVersion.find("rc") != std::string::npos) {
                sickoVersionText = "<#a700ff>" + State.SickoVersion + "</color>";
            }*/
            std::string sickoText = "";
            std::string versionText = "";
            std::string goatText = "";
            if (!State.HideWatermark) {
                static uint8_t gradientOffset = 0;
                static int gradientDelay = 0;
                sickoText = GetGradientUsername("SickoMenu", ImVec4(1.f, 0.f, 0.424f, 1.f),
                    State.CurrentScene == "MainMenu" && !State.CleanMainMenu ? ImVec4(0.751f, 0.037f, 0.34f, 1.f) :
                    ImVec4(0.502f, 0.075f, 0.256f, 1.f),
                    gradientOffset);

                if (State.SickoVersion.find("pr") != std::string::npos || State.SickoVersion.find("rc") != std::string::npos) {
                    versionText = GetGradientUsername(State.SickoVersion, ImVec4(0.656f, 0.f, 1.f, 1.f),
                        State.CurrentScene == "MainMenu" && !State.CleanMainMenu ? ImVec4(0.495f, 0.f, 0.812f, 1.f) :
                        ImVec4(0.334f, 0.f, 0.624f, 1.f),
                        gradientOffset);
                }
                else {
                    // versionText = "<#fb0>" + State.SickoVersion + "</color>";
                    versionText = GetGradientUsername(State.SickoVersion, ImVec4(1.f, 0.733f, 0.f, 1.f), ImVec4(0.733f, 0.533f, 0.f, 1.f), gradientOffset);
                }

                goatText = GetGradientUsername("g0aty", ImVec4(0.937f, 0.004f, 0.263f, 1.f),
                    State.CurrentScene == "MainMenu" && !State.CleanMainMenu ? ImVec4(0.733f, 0.006f, 0.21f, 1.f) :
                    ImVec4(0.529f, 0.008f, 0.157f, 1.f),
                    gradientOffset);

                if (gradientDelay <= 0) {
                    gradientOffset++;
                    gradientDelay = (int)(0.1 * GetFps());
                }
                else gradientDelay--;
            }
            std::string watermarkText = /*State.AprilFoolsMode ? std::format(" • {} <#fb0>{}</color> <#ca08ff>[{} Mode]</color> by {}", sickoText,
                State.SickoVersion, State.DiddyPartyMode ? "Diddy Party" : (IsChatCensored() || IsStreamerMode() ? "F***son" : "Fuckson"), goatText) :*/
                std::format(" \u2022 <b>{} {}</b> by <b>{}</b>", sickoText, versionText, goatText);
            std::string vsText = std::format("<size={}%>{}{}{}{}</color></size>",
                watermarkSize, !State.PanicMode && State.DarkMode ? "<#666>" : "<#fff>", State.versionShowerDefaultText, spoofVersionText,
                State.PanicMode || State.HideWatermark ? "" : watermarkText);
            TMP_Text_set_text(State.versionShowerTMP, convert_to_string(vsText), nullptr);
        }
    }
    catch (Exception* ex) {
        onGameEnd();
        InnerNetClient_DisconnectInternal(__this, DisconnectReasons__Enum::Error, convert_to_string("InnerNetClient_Update exception"), NULL);
        InnerNetClient_EnqueueDisconnect(__this, DisconnectReasons__Enum::Error, convert_to_string("InnerNetClient_Update exception"), NULL);
        LOG_DEBUG("InnerNetClient_Update Exception " + convert_from_string(ex->fields._message));
    }
    catch (...) {
        LOG_ERROR("Exception occurred in InnerNetClient_Update (InnerNetClient)");
    }
    Application_set_targetFrameRate(State.GameFPS > 10 ? State.GameFPS : 60, NULL);
    InnerNetClient_Update(__this, method);

    if (!State.PanicMode) {
        static int SpamPlatformDelay = 10;
        if (SpamPlatformDelay <= 0) {
            if (State.SpamMovingPlatform) {
                State.rpcQueue.push(new RpcUsePlatform());
                SpamPlatformDelay = 10;
            }
        }
        else {
            SpamPlatformDelay--;
        }


        static int AutoRepairSabotageDelay = 100;
        if (AutoRepairSabotageDelay <= 0) {
            if (State.AutoRepairSabotage) {
                RepairSabotage(*Game::pLocalPlayer);
                AutoRepairSabotageDelay = 100;
            }
        }
        else {
            AutoRepairSabotageDelay--;
        }
    }

    if (State.FollowerCam != nullptr && State.shadowCollab != nullptr) {
        auto hud = Game::HudManager.GetInstance();
        auto chatState = hud->fields.Chat->fields.state;
        bool chatOpen = chatState == ChatControllerState__Enum::Open || chatState == ChatControllerState__Enum::Opening || chatState == ChatControllerState__Enum::Closing;

        auto fullScreen = hud->fields.FullScreen;
        Color fullScreenCol = fullScreen != NULL ? SpriteRenderer_get_color(fullScreen, NULL) : Color(1.f, 1.f, 1.f, 0.f);
        bool isFullScreenActive = fullScreen != NULL &&
            ((fullScreenCol.r == 0.f && fullScreenCol.g == 0.f && fullScreenCol.b == 0.f) || fullScreenCol.a <= 0.05f) &&
            GameObject_GetActive(Component_get_gameObject((Component_1*)fullScreen, NULL), NULL);

        auto gameMenu = hud->fields.GameMenu;
        bool isGameMenuActive = gameMenu != NULL &&
            GameObject_GetActive(Component_get_gameObject((Component_1*)gameMenu, NULL), NULL);

        bool isKillOverlayActive = hud->fields.KillOverlay != NULL &&
            KillOverlay_get_IsOpen((KillOverlay*)hud->fields.KillOverlay, NULL);

        float oldCamHeight = Camera_get_orthographicSize(State.FollowerCam, NULL);
        // State.EnableZoom_ResolutionSetFlag = false;

        auto mig = MatchInfoGuide_get_Instance(NULL);
        bool migOpen = mig != NULL && MatchInfoGuide_get_IsActive(mig, NULL);

        bool shouldEnableZoom = (!State.InMeeting && !State.InExileUI &&
            !chatOpen && !migOpen && !isFullScreenActive && !isGameMenuActive && !isKillOverlayActive &&
            (State.GameLoaded || (IsInLobby() && State.LobbyTimer <= 600.f - (Time_get_deltaTime(NULL) * 20) )) && !State.PanicMode);
        // from my testing, deltaTime * 20 doesn't cause UI bugs in the lobby
        float camHeight = shouldEnableZoom && State.EnableZoom ?
            (State.CameraHeight * 3) : 3.f;

        float del = camHeight - oldCamHeight;
        float step = std::abs(del) * Time_get_deltaTime(NULL) * 12;

        float newCamHeight = 0.f;
        float precision = 1e-6f;

        if (!State.EnableZoom_SmoothZoom || !shouldEnableZoom) newCamHeight = camHeight;
        else if (del < 0.f) newCamHeight = (std::max)(camHeight, oldCamHeight - step);
        else if (del > 0.f) newCamHeight = (std::min)(camHeight, oldCamHeight + step);

        if (std::abs(del) > precision) { // minimize floating point errors
            State.HasRefreshedUI = false;
            Camera_set_orthographicSize(State.FollowerCam, newCamHeight, NULL);
            // State.EnableZoom_PreResolutionSetCamHeight = newCamHeight;
            float aspect = Camera_get_aspect(State.FollowerCam, NULL);
            Camera_set_orthographicSize(State.shadowCollab->fields.ShadowCamera, newCamHeight, NULL);
            Camera_set_orthographicSize(hud->fields.UICamera, newCamHeight, NULL);
            auto shadowQuadTransform = Component_get_transform((Component_1*)State.shadowCollab->fields.ShadowQuad, NULL);
            Transform_set_localScale(shadowQuadTransform, { newCamHeight * aspect * 2.f, newCamHeight * 2.f, 0.f }, NULL);
            // rescale most UI elements accordingly (done in KeyboardJoystick.cpp)
        }
        else if (!State.HasRefreshedUI) {
            State.HasRefreshedUI = true;
        }

        /*if (State.EnableZoom && !State.InMeeting && !chatOpen && (State.GameLoaded || IsInLobby()) && !State.PanicMode) //chat button disappears after meeting
            Camera_set_orthographicSize(State.FollowerCam, State.CameraHeight * 3, NULL);
        else
            Camera_set_orthographicSize(State.FollowerCam, 3.0f, NULL);*/
        
        Transform* cameraTransform = Component_get_transform((Component_1*)State.FollowerCam, NULL);
        Vector3 cameraVector3 = Transform_get_position(cameraTransform, NULL);
        if (State.EnableZoom && !State.InMeeting && State.CameraHeight > 3.0f)
            Transform_set_position(cameraTransform, { cameraVector3.x, cameraVector3.y, 100 }, NULL);
    }

    if (!State.PanicMode && (IsInGame() || IsInLobby())) {
        if (State.FreeCam) {
            auto mainCamera = Camera_get_main(NULL);

            Transform* cameraTransform = Component_get_transform((Component_1*)mainCamera, NULL);
            Vector3 cameraVector3 = Transform_get_position(cameraTransform, NULL);

            if (State.camPos.x == NULL) {
                State.camPos = cameraVector3;
            }
            if (State.prevCamPos.x == NULL) {
                State.prevCamPos = cameraVector3;
            }

            auto kbjPlayer = (Player*)KeyboardJoystick__TypeInfo->static_fields->player;
            // BYTE arr[256];
            if (/*GetKeyboardState(arr) && */kbjPlayer != NULL && !State.ChatFocused)
            {
                // adhere to the game's keybinds, which can be changed in game

                float xOffset = 0, yOffset = 0;
                if (Player_GetButton(kbjPlayer, 44, NULL) /*(arr[0x57] & 0x80) != 0*/) {
                    yOffset = 1;
                }
                if (Player_GetButton(kbjPlayer, 39, NULL) /*(arr[0x41] & 0x80) != 0*/) {
                    xOffset = -1;
                }
                if (Player_GetButton(kbjPlayer, 42, NULL) /*(arr[0x53] & 0x80) != 0*/) {
                    yOffset = -1;
                }
                if (Player_GetButton(kbjPlayer, 40, NULL) /*(arr[0x44] & 0x80) != 0*/)
                {
                    xOffset = 1;
                }
                float magnitude = (xOffset == 0 && yOffset == 0) ? 1 : sqrt(xOffset * xOffset + yOffset * yOffset);

                float del = Time_get_deltaTime(NULL); // in seconds
                //check for zero and prevent you from moving ~1.414 times faster diagonally
                State.camPos.x += float(del * State.FreeCamSpeed * 3.f * xOffset / magnitude);
                State.camPos.y += float(del * State.FreeCamSpeed * 3.f * yOffset / magnitude);
                // 3 is multiplied because that is 1x speed as the ghost
            }

            Transform_set_position(cameraTransform, { State.camPos.x, State.camPos.y }, NULL);
        }

        auto local = *Game::pLocalPlayer;

        static float petRpcDelay = 0.f;
        if (State.ControlPet && *Game::pLocalPlayer != nullptr && (IsInGame() || IsInLobby())) {
            // reference: https://github.com/MrDiamond64/Hydra/blob/main/src/routines/PetPlayer.cs

            if (State.petPos.x == NULL) {
                State.petPos = GetTrueAdjustedPosition(*Game::pLocalPlayer);
            }

            auto kbjPlayer = (Player*)KeyboardJoystick__TypeInfo->static_fields->player;
            // BYTE arr[256];
            if (/*GetKeyboardState(arr) && */kbjPlayer != NULL && !State.ChatFocused)
            {
                float xOffset = 0, yOffset = 0;
                if (Player_GetButton(kbjPlayer, 44, NULL) /*(arr[0x57] & 0x80) != 0*/) {
                    yOffset = 1;
                }
                if (Player_GetButton(kbjPlayer, 39, NULL) /*(arr[0x41] & 0x80) != 0*/) {
                    xOffset = -1;
                }
                if (Player_GetButton(kbjPlayer, 42, NULL) /*(arr[0x53] & 0x80) != 0*/) {
                    yOffset = -1;
                }
                if (Player_GetButton(kbjPlayer, 40, NULL) /*(arr[0x44] & 0x80) != 0*/)
                {
                    xOffset = 1;
                }
                float magnitude = (xOffset == 0 && yOffset == 0) ? 1 : sqrt(xOffset * xOffset + yOffset * yOffset);

                float del = Time_get_deltaTime(NULL); // in seconds
                //check for zero and prevent you from moving ~1.414 times faster diagonally

                if (!State.FreeCam) {
                    State.petPos.x += float(del * 5.f * xOffset / magnitude);
                    State.petPos.y += float(del * 5.f * yOffset / magnitude);
                }
            }

            auto mainCamera = Camera_get_main(NULL);
            Transform* cameraTransform = Component_get_transform((Component_1*)mainCamera, NULL);
            Vector3 cameraVector3 = Transform_get_position(cameraTransform, NULL);

            if (!State.FreeCam) {
                Transform_set_position(cameraTransform, { State.petPos.x, State.petPos.y }, NULL);
            }

            if (State.prevCamPos.x == NULL) {
                State.prevCamPos = cameraVector3;
            }

            if (petRpcDelay <= 0.f && local->fields.MyPhysics != NULL) {
                auto currentPet = local->fields.cosmetics->fields.currentPet;
                PetBehaviour_SetGettingPet(currentPet, true, State.petPos, NULL);

                // auto pettingHand = CosmeticsLayer_get_PettingHand(local->fields.cosmetics, NULL);
                // PlayerPettingHand_StartPet(pettingHand, currentPet, NULL);
                // else PlayerPettingHand_StopPetting(pettingHand, NULL);

                auto inc = (InnerNetClient*)(*Game::pAmongUsClient);
                Vector2 localPos = { 10000.f * std::cos(Time_get_time(NULL)), 10000.f * std::sin(Time_get_time(NULL)) };

                auto writer = InnerNetClient_StartRpcImmediately(inc,
                    local->fields.MyPhysics->fields._.NetId, (uint8_t)RpcCalls__Enum::Pet,
                    SendOption__Enum::Reliable, -1, NULL);
                NetHelpers_WriteVector2(localPos, writer, NULL);
                NetHelpers_WriteVector2(State.petPos, writer, NULL);
                InnerNetClient_FinishRpcImmediately(inc, writer, NULL);

                petRpcDelay = (1.f / 30.f);
            }
            else petRpcDelay -= Time_get_deltaTime(NULL);
        }
        else petRpcDelay = 0.f;

        auto localData = GetPlayerData(local);
        static float fireworkRpcDelay = 0.f;

        if (IsHost() && State.Firework && local != nullptr && localData != nullptr &&
            (!local->fields.roleAssigned || localData->fields.RoleType == RoleTypes__Enum::Phantom)) {
            if (fireworkRpcDelay <= 0.f) {
                RoleTypes__Enum prevRole = localData->fields.RoleType;

                auto writer = BeginPackedMessage();

                if (!local->fields.roleAssigned && prevRole != RoleTypes__Enum::Phantom) {
                    // set our role temporarily to phantom to show the animation for everyone
                    RoleManager_SetRole(Game::RoleManager.GetInstance(), local, RoleTypes__Enum::Phantom, NULL);
                    BeginSubMessage(writer, local->fields._.NetId);
                    MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::SetRole, NULL);
                    MessageWriter_WriteUShort(writer, (uint16_t)RoleTypes__Enum::Phantom, NULL);
                    MessageWriter_WriteBoolean(writer, true, NULL); // the role should be able to be overridden
                    EndSubMessage(writer);
                }

                for (size_t i = 0; i < 2; ++i) {
                    bool isAppearing = (bool)i;

                    dPlayerControl_SetRoleInvisibility(local, !isAppearing, true, true, NULL);

                    BeginSubMessage(writer, local->fields._.NetId);
                    MessageWriter_WriteByte(writer, (uint8_t)(isAppearing ? RpcCalls__Enum::StartAppear : RpcCalls__Enum::StartVanish), NULL);
                    if (isAppearing) MessageWriter_WriteBoolean(writer, true, NULL);
                    EndSubMessage(writer);
                }

                if (!local->fields.roleAssigned && prevRole != RoleTypes__Enum::Phantom) {
                    // reset our role
                    RoleManager_SetRole(Game::RoleManager.GetInstance(), local, prevRole, NULL);
                    BeginSubMessage(writer, local->fields._.NetId);
                    MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::SetRole, NULL);
                    MessageWriter_WriteUShort(writer, (uint16_t)prevRole, NULL);
                    MessageWriter_WriteBoolean(writer, true, NULL); // the role should be able to be overridden
                    EndSubMessage(writer);
                }

                EndPackedMessage(writer);

                fireworkRpcDelay = 0.1f;
            }
            else fireworkRpcDelay -= Time_get_deltaTime(NULL);
        }
        else fireworkRpcDelay = 0.f;
    }

    if (State.DisableControlPetHand && (IsInGame() || IsInLobby())) {
        auto inc = (InnerNetClient*)(*Game::pAmongUsClient);
        auto local = *Game::pLocalPlayer;

        if (local != NULL) {
            auto writer = InnerNetClient_StartRpcImmediately(inc,
                local->fields.MyPhysics->fields._.NetId, (uint8_t)RpcCalls__Enum::Pet,
                SendOption__Enum::Reliable, -1, NULL);
            NetHelpers_WriteVector2(PlayerControl_GetTruePosition(local, NULL), writer, NULL);
            NetHelpers_WriteVector2(State.petPos, writer, NULL);
            InnerNetClient_FinishRpcImmediately(inc, writer, NULL);
            // move hand back to local player to not leave a lingering pet for others

            auto writer2 = InnerNetClient_StartRpcImmediately(inc,
                local->fields.MyPhysics->fields._.NetId, (uint8_t)RpcCalls__Enum::CancelPet,
                SendOption__Enum::Reliable, -1, NULL);
            InnerNetClient_FinishRpcImmediately(inc, writer2, NULL);

            PlayerPhysics_CancelPet(local->fields.MyPhysics, NULL);
        }

        State.petPos = { NULL, NULL };
        State.DisableControlPetHand = false;
    }

    if (State.OverflowTimer > 0.f) {
        State.OverflowTimer -= Time_get_deltaTime(NULL);
        if (State.OverflowTimer < 0.f) State.OverflowTimer = 0.f;
    }
}

void dAmongUsClient_OnGameJoined(AmongUsClient* __this, String* gameIdString, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dAmongUsClient_OnGameJoined executed", false);
    try {
        State.AutoJoinLobby = false;
        if (!State.PanicMode) {
            Log.Debug("Joined lobby " + convert_from_string(gameIdString));
            State.LastLobbyJoined = convert_from_string(gameIdString);

            std::string code = convert_from_string(InnerNet_GameCode_IntToGameName(
                __this->fields._.GameId, NULL));
            if (!code.empty() && code != "LWQQQQ" && code != "QQQQQQ") {
                std::string existingHost = "";
                bool found = false;
                for (auto it = State.LobbyHistory.begin(); it != State.LobbyHistory.end(); ++it) {
                    if (it->Code == code) {
                        existingHost = it->HostName;
                        State.LobbyHistory.erase(it);
                        found = true;
                        break;
                    }
                }

                auto cacheIt = State.LobbyHostCache.find(code);
                std::string hostName = (cacheIt != State.LobbyHostCache.end())
                    ? cacheIt->second
                    : existingHost;

                decltype(State.LobbyHistory)::value_type lobby;
                lobby.Code = code;
                lobby.HostName = hostName;
                State.LobbyHistory.push_front(lobby);
                while ((int)State.LobbyHistory.size() > State.LobbyHistoryMaxStored)
                    State.LobbyHistory.pop_back();
                State.Save();
            }
            State.LobbyHostCache.clear();
            State.assignedRolesPlayer.fill(nullptr);
            State.assignedRoles.fill(RoleType::Random);

            if (!State.PendingRejoinTargetFC.empty())
                State.PendingRejoinReady = true;
            else
                State.VotekickRejoinCount.clear();

            /*if (!State.PanicMode) {
                State.PanicMode = true;
                State.TempPanicMode = true;
            }*/
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in AmongUsClient_OnGameJoined (InnerNetClient)");
    }
    AmongUsClient_OnGameJoined(__this, gameIdString, method);
}

void dAmongUsClient_OnPlayerLeft(AmongUsClient* __this, ClientData* data, DisconnectReasons__Enum reason, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dAmongUsClient_OnPlayerLeft executed", false);
    try {
        State.BlinkPlayersTab = true;
        if (data->fields.Character) { // Don't use Object_1_IsNotNull().
            auto playerInfo = GetPlayerData(data->fields.Character);

            const std::string playerName = convert_from_string(data->fields.PlayerName);
            const std::string stringReason = GetDisconnectReasonString(reason);

            Log.Debug(playerName + " left by reason: " + stringReason);

            uint8_t playerId = data->fields.Character->fields.PlayerId;

            if (State.judgedPlayerId == playerId)
                State.judgedPlayerId = -1;

            if (State.playerToAttach.get_PlayerId() == playerId)
                State.playerToAttach = {};

            if (State.modUsers.find(playerId) != State.modUsers.end())
                State.modUsers.erase(playerId);

            if (State.spamVentTpPlayers.find(playerId) != State.spamVentTpPlayers.end())
                State.spamVentTpPlayers.erase(playerId);

            if (State.sickoRpcSentPlayerIds.find(playerId) != State.sickoRpcSentPlayerIds.end())
                State.sickoRpcSentPlayerIds.erase(playerId);

            auto it = std::find(State.spamRandomVentTpPlayers.begin(), State.spamRandomVentTpPlayers.end(), playerId);
            if (it != State.spamRandomVentTpPlayers.end())
                State.spamRandomVentTpPlayers.erase(it);

            auto it2 = std::find(State.spamZiplinePlayers.begin(), State.spamZiplinePlayers.end(), playerId);
            if (it2 != State.spamZiplinePlayers.end())
                State.spamZiplinePlayers.erase(it2);

            auto colorCycleIt = std::find(State.ColorCycledPlayers.begin(), State.ColorCycledPlayers.end(), playerId);
            if (colorCycleIt != State.ColorCycledPlayers.end()) {
                State.ColorCycledPlayers.erase(colorCycleIt);
            }

            auto voteIt = std::find(State.VoteImmunePlayers.begin(), State.VoteImmunePlayers.end(), playerId);
            if (voteIt != State.VoteImmunePlayers.end()) {
                State.VoteImmunePlayers.erase(voteIt);

                if (State.VoteRedirectTargets.find(playerId) != State.VoteRedirectTargets.end())
                    State.VoteRedirectTargets.erase(playerId);
            }

            auto killIt = std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), playerId);
            if (killIt != State.KillImmunePlayers.end()) {
                State.KillImmunePlayers.erase(killIt);
            }

            auto cpiIt = std::find(State.checkedPlayerIds.begin(), State.checkedPlayerIds.end(), playerId);
            if (cpiIt != State.checkedPlayerIds.end()) {
                State.checkedPlayerIds.erase(cpiIt);
            }

            if (auto evtPlayer = GetEventPlayer(playerInfo); evtPlayer) {
                synchronized(Replay::replayEventMutex) {
                    auto source = evtPlayer.value();
                    State.liveReplayEvents.emplace_back(std::make_unique<DisconnectEvent>(source));
                    State.liveConsoleEvents.emplace_back(std::make_unique<DisconnectEvent>(source));

                    if (State.ShowConsoleEventsAsToasts &&
                        ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_DISCONNECT) &&
                        ConsoleGui::IsPlayerFiltered(playerInfo->fields.PlayerId)) {
                        std::string toastContent = std::format("{} ({}) left the game!",
                            source.playerName, GetColorName(source.colorId));
                        Toasts::AddToast("Player Disconnected", toastContent, ImVec4(1.f, 1.f, 1.f, 1.f));
                    }
                }
            }

            if (!State.PanicMode && State.ExtendedNotifications) {
                const bool smacPunished = State.SMAC_PunishedPlayers.find(playerId) != State.SMAC_PunishedPlayers.end();

                if (smacPunished) {
                    State.SMAC_PunishedPlayers.erase(playerId);
                }

                if (!smacPunished) {
                    if (auto* notifier = (NotificationPopper*)Game::HudManager.GetInstance()->fields.Notifier) {
                        std::string notifyText = "Left: " + convert_from_string(data->fields.PlayerName) + " | Reason: " + stringReason;
                        NotificationPopper_AddDisconnectMessage(notifier, convert_to_string(notifyText), nullptr);
                        State.IgnoreOriginalInit_NotificationPopper = true;
                    }
                }
            }
        }
        else {
            //Found this happens on game ending occasionally
            //Log.Info(std::format("Client {} has left the game.", data->fields.Id));
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in AmongUsClient_OnPlayerLeft (InnerNetClient)");
    }
    AmongUsClient_OnPlayerLeft(__this, data, reason, method);
    State.MIG_ThemeChanged = true;
}

void dAmongUsClient_OnPlayerJoined(AmongUsClient* __this, ClientData* data, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dAmongUsClient_OnPlayerJoined executed", false);
    State.BlinkPlayersTab = true;

    if (!data) {
        AmongUsClient_OnPlayerJoined(__this, data, method);
        return;
    }

    if (!State.PanicMode && State.ExtendedNotifications) {
        std::string name = data->fields.PlayerName != nullptr ? convert_from_string(data->fields.PlayerName) : "<N/A>";
        std::string friendCode = data->fields.FriendCode != nullptr ? convert_from_string(data->fields.FriendCode) : "<N/A>";

        if (friendCode.empty()) friendCode = "N/A";

        if (auto* notifier = (NotificationPopper*)Game::HudManager.GetInstance()->fields.Notifier) {
            AudioClip* soundBackup = notifier->fields.playerDisconnectSound;
            Color colorBackup = notifier->fields.disconnectColor;

            notifier->fields.disconnectColor = Color(0.278f, 1.0f, 0.278f, 1.0f);
            notifier->fields.playerDisconnectSound = nullptr;

            std::string notifyText = std::format("Joined: <noparse>{}</noparse> | <noparse>{}</noparse>", name, friendCode);
            NotificationPopper_AddDisconnectMessage(notifier, convert_to_string(notifyText), nullptr);

            notifier->fields.playerDisconnectSound = soundBackup;
            notifier->fields.disconnectColor = colorBackup;
        }
    }

    AmongUsClient_OnPlayerJoined(__this, data, method);
}

void dLobbyNotificationMessage_SetUp(LobbyNotificationMessage* __this, String* item, Sprite* icon, Color textColor, void* onDestroy, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dLobbyNotificationMessage_SetUp executed", false);
    LobbyNotificationMessage_SetUp(__this, item, icon, textColor, onDestroy, method);

    if (textColor.r == 0.278f && textColor.g == 1.0f && textColor.b == 0.278f && textColor.a == 1.0f) {
        // check for the color being green to flip the sprite when needed
        SpriteRenderer_set_flipX(__this->fields.Icon, true, NULL);
    }
}

bool bogusTransformSnap(PlayerSelection& _player, Vector2 newPosition)
{
    const auto& player = _player.validate();
    if (!player.has_value())
        Log.Debug("bogusTransformSnap received invalid player!");
    if (!player.has_value()) return false; //Error getting playercontroller
    //if (player.is_LocalPlayer()) return false;
    if (player.get_PlayerControl()->fields.inVent) return false; //Vent buttons are warps
    if (GameObject_get_layer(app::Component_get_gameObject((Component_1*)player.get_PlayerControl(), NULL), NULL) == LayerMask_NameToLayer(convert_to_string("Ghost"), NULL))
        return false; //For some reason the playercontroller is not marked dead at this point, so we check what layer the player is on
    auto currentPosition = PlayerControl_GetTruePosition(player.get_PlayerControl(), NULL);
    auto distanceToTarget = (int32_t)Vector2_Distance(currentPosition, newPosition, NULL); //rounding off as the smallest kill distance is zero
    std::vector<float> killDistances = { 1.0f, 1.8f, 2.5f }; //proper kill distance check
    auto killDistance = killDistances[std::clamp(GameOptions().GetInt(app::Int32OptionNames__Enum::KillDistance), 0, 2)];
    auto initialSpawnLocation = GetSpawnLocation(player.get_PlayerControl()->fields.PlayerId, (int)il2cpp::List((*Game::pGameData)->fields.AllPlayers).size(), true);
    auto meetingSpawnLocation = GetSpawnLocation(player.get_PlayerControl()->fields.PlayerId, (int)il2cpp::List((*Game::pGameData)->fields.AllPlayers).size(), false);
    if (Equals(initialSpawnLocation, newPosition)) return false;
    if (Equals(meetingSpawnLocation, newPosition)) return false;  //You are warped to your spawn at meetings and start of games
    //if (IsAirshipSpawnLocation(newPosition)) return false;
    if (PlayerIsImpostor(player.get_PlayerData()) && distanceToTarget <= killDistance)
        return false;
    std::ostringstream ss;

    ss << "From " << +currentPosition.x << "," << +currentPosition.y << " to " << +newPosition.x << "," << +newPosition.y << std::endl;
    ss << "Range to target " << +distanceToTarget << ", KillDistance: " << +killDistance << std::endl;
    ss << "Initial Spawn Location " << +initialSpawnLocation.x << "," << +initialSpawnLocation.y << std::endl;
    ss << "Meeting Spawn Location " << +meetingSpawnLocation.x << "," << +meetingSpawnLocation.y << std::endl;
    ss << "-------";
    Log.Debug(ss.str());
    return true; //We have ruled out all possible scenarios.  Off with his head!
}

void dCustomNetworkTransform_SnapTo(CustomNetworkTransform* __this, Vector2 position, uint16_t minSid, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dCustomNetworkTransform_SnapTo executed", false);
    /*try {//Leave this out until we fix it.
        if (!State.PanicMode) {
            if (!IsInGame()) {
                CustomNetworkTransform_SnapTo(__this, position, minSid, method);
                return;
            }

            for (auto p : GetAllPlayerControl()) {
                if (p->fields.NetTransform == __this) {
                    PlayerSelection pSel = PlayerSelection(p);
                    if (bogusTransformSnap(pSel, position))
                    {
                        synchronized(Replay::replayEventMutex) {
                            State.liveReplayEvents.emplace_back(std::make_unique<CheatDetectedEvent>(GetEventPlayer(GetPlayerData(p)).value(), CHEAT_ACTIONS::CHEAT_TELEPORT));
                        }
                    }
                    break;
                }
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in CustomNetworkTransform_SnapTo (InnerNetClient)");
    }*/
    CustomNetworkTransform_SnapTo(__this, position, minSid, method);
}

void dAmongUsClient_OnGameEnd(AmongUsClient* __this, EndGameResult* endGameResult, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dAmongUsClient_OnGameEnd executed", false);
    try {
        if (*Game::pLocalPlayer != NULL && GetPlayerData(*Game::pLocalPlayer)->fields.RoleType == RoleTypes__Enum::Shapeshifter)
            RoleManager_SetRole(Game::RoleManager.GetInstance(), *Game::pLocalPlayer, RoleTypes__Enum::Impostor, NULL);
        //fixes game crashing on ending with shapeshifter
        bool impostorWin = false;
        auto reason = endGameResult->fields.GameOverReason;
        switch (reason) {
        case GameOverReason__Enum::HideAndSeek_ImpostorsByKills:
        case GameOverReason__Enum::ImpostorsByKill:
        case GameOverReason__Enum::ImpostorsBySabotage:
        case GameOverReason__Enum::ImpostorsByVote:
        case GameOverReason__Enum::CrewmateDisconnect:
            impostorWin = true;
            break;
        }
        std::string winnersText = "Game Winners: ";
        int count = 0;
        for (auto p : GetAllPlayerData()) {
            if (IsHost() && !State.PanicMode && State.TournamentMode) {
                if (p == NULL) continue;
                auto friendCode = convert_from_string(p->fields.FriendCode);
                if (impostorWin) {
                    if (State.tournamentAliveImpostors == State.tournamentAssignedImpostors && PlayerIsImpostor(p)) {
                        State.tournamentPoints[friendCode] += 2; //AllImpsWin
                        LOG_DEBUG(std::format("Added 2 points to {} for all impostors win", ToString(p)).c_str());
                        State.tournamentWinPoints[friendCode] += 1;
                    }
                    else if (PlayerIsImpostor(p)) {
                        if (State.tournamentAliveImpostors.size() == 1 && !p->fields.IsDead) {
                            State.tournamentPoints[friendCode] += 2; //ImpWin
                            LOG_DEBUG(std::format("Added 2 points to {} for solo win", ToString(p)).c_str());
                            State.tournamentWinPoints[friendCode] += 2;
                        }
                        else {
                            State.tournamentPoints[friendCode] += 1; //ImpWin
                            LOG_DEBUG(std::format("Added 1 point to {} for impostor win", ToString(p)).c_str());
                            State.tournamentWinPoints[friendCode] += 1;
                        }
                    }
                }
                else {
                    if (PlayerIsImpostor(p)) {
                        State.tournamentPoints[friendCode] -= 1; //ImpLose
                        LOG_DEBUG(std::format("Deducted -1 point from {} for impostor loss", ToString(p)).c_str());
                    }
                    else {
                        State.tournamentPoints[friendCode] += 2; //CrewWin
                        LOG_DEBUG(std::format("Added 2 points to {} for crewmate win", ToString(p)).c_str());
                        State.tournamentWinPoints[friendCode] += 1;
                    }
                }
            }
            auto name = convert_from_string(GetPlayerOutfit(p)->fields.PlayerName);
            if ((impostorWin && PlayerIsImpostor(p)) || (!impostorWin && !PlayerIsImpostor(p))) {
                winnersText += name + ", ";
                count++;
            }
        }
        if (count == 0) LOG_DEBUG("No one was a winner in the game.");
        else LOG_DEBUG(winnersText.substr(0, (size_t)winnersText.size() - 2));

        onGameEnd();
    }
    catch (...) {
        LOG_ERROR("Exception occurred in AmongUsClient_OnGameEnd (InnerNetClient)");
    }
    AmongUsClient_OnGameEnd(__this, endGameResult, method);
}

void dInnerNetClient_DisconnectInternal(InnerNetClient* __this, DisconnectReasons__Enum reason, String* stringReason, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dInnerNetClient_DisconnectInternal executed", false);
    try {
        // IsInGame() || IsInLobby()
        if (__this->fields.GameState == InnerNetClient_GameStates__Enum::Started
            || __this->fields.GameState == InnerNetClient_GameStates__Enum::Joined
            || __this->fields.NetworkMode == NetworkModes__Enum::FreePlay) {
            onGameEnd();
            State.LastDisconnectReason = reason;
            if (reason == DisconnectReasons__Enum::Banned || reason == DisconnectReasons__Enum::ConnectionLimit || reason == DisconnectReasons__Enum::GameNotFound || reason == DisconnectReasons__Enum::ServerError)
                State.AutoJoinLobby = false;
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in InnerNetClient_DisconnectInternal (InnerNetClient)");
    }
    InnerNetClient_DisconnectInternal(__this, reason, stringReason, method);
}

void dInnerNetClient_EnqueueDisconnect(InnerNetClient* __this, DisconnectReasons__Enum reason, String* stringReason, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dInnerNetClient_EnqueueDisconnect executed", false);
    try {
        std::string reasonStr = convert_from_string(stringReason);
        if (reason == DisconnectReasons__Enum::Error &&
            (reasonStr == "Timeout while waiting for player ID assignment" || reasonStr == "Timeout while waiting for player data containers"))
            return;
        State.FollowerCam = nullptr;
        onGameEnd(); //removed antiban cuz it glitches the game
    }
    catch (...) {
        LOG_ERROR("Exception occurred in InnerNetClient_EnqueueDisconnect (InnerNetClient)");
    }
    return InnerNetClient_EnqueueDisconnect(__this, reason, stringReason, method);
}

void dGameManager_RpcEndGame(GameManager* __this, GameOverReason__Enum endReason, bool showAd, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dGameManager_RpcEndGame executed", false);
    if (!State.PanicMode && IsHost() && (State.NoGameEnd || State.GameMode != 0))
        return;
    GameManager_RpcEndGame(__this, endReason, showAd, method);
}

void dKillOverlay_ShowKillAnimation_1(KillOverlay* __this, NetworkedPlayerInfo* killer, NetworkedPlayerInfo* victim, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dKillOverlay_ShowKillAnimation_1 executed", false);
    try {
        if (!State.PanicMode && State.DisableKillAnimation)
            return;
    }
    catch (...) {
        Log.Debug("Exception occurred in KillOverlay_ShowKillAnimation_1 (InnerNetClient)");
    }
    return KillOverlay_ShowKillAnimation_1(__this, killer, victim, method);
}

float dLogicOptions_GetKillDistance(LogicOptions* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dLogicOptions_GetKillDistance executed", false);

    return LogicOptions_GetKillDistance(__this, method);
}

void dLadder_SetDestinationCooldown(Ladder* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dLadder_SetDestinationCooldown executed", false);
    try {
        if (!State.PanicMode && State.NoLadderZiplineCooldown) {
            __this->fields._CoolDown_k__BackingField = 0.f;
            return;
        }
    }
    catch (...) {
        Log.Debug("Exception occurred in Ladder_SetDestinationCooldown (InnerNetClient)");
    }
    return Ladder_SetDestinationCooldown(__this, method);
}

void dVoteBanSystem_AddVote(VoteBanSystem* __this, int32_t srcClient, int32_t clientId, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dVoteBanSystem_AddVote executed", false);
    try {
        PlayerControl* sourcePlayer = *Game::pLocalPlayer;
        PlayerControl* affectedPlayer = *Game::pLocalPlayer;

        for (auto p : GetAllPlayerControl()) {
            if (p->fields._.OwnerId == srcClient) sourcePlayer = p;
            if (p->fields._.OwnerId == clientId) affectedPlayer = p;
        }
        if (sourcePlayer == NULL || affectedPlayer == NULL) return;

        std::string sourceplayerName = convert_from_string(NetworkedPlayerInfo_get_PlayerName(GetPlayerData(sourcePlayer), nullptr));
        std::string affectedplayerName = convert_from_string(NetworkedPlayerInfo_get_PlayerName(GetPlayerData(affectedPlayer), nullptr));

        if (clientId == (*Game::pLocalPlayer)->fields._.OwnerId) {
            State.VoteKicks++;
            if (State.ShowVoteKicks) {
                Toasts::AddToast("Votekick Alert", RemoveHtmlTags(sourceplayerName) + " attempted to votekick you!", ImVec4(1.f, 0.f, 0.f, 1.f));
            }
        }

        if (IsHost()) {
            if (affectedPlayer == *Game::pLocalPlayer && !State.PanicMode && State.AntiExploit_VotekicksAgainstSelfHost)
                return; // anti kick as host
            if (sourcePlayer == *Game::pLocalPlayer) {
                InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), clientId, false, NULL);
                return;
            }
            if (State.DisableAllVotekicks) return;
        }

        if (State.AutoRejoinOnKick && !IsHost() && IsInLobby()
            && sourcePlayer == *Game::pLocalPlayer
            && !State.LastLobbyJoined.empty()) {
            int& count = State.VotekickRejoinCount[clientId];
            count++;
            if (count <= 2) {
                auto affectedData = GetPlayerData(affectedPlayer);
                if (affectedData != nullptr) {
                    std::string fc = convert_from_string(affectedData->fields.FriendCode);
                    State.PendingRejoinTargetFC = fc.empty()
                        ? convert_from_string(NetworkedPlayerInfo_get_PlayerName(affectedData, nullptr))
                        : fc;
                }
                else
                    State.PendingRejoinTargetFC = convert_from_string(NetworkedPlayerInfo_get_PlayerName(GetPlayerData(affectedPlayer), nullptr));
                State.VotekickRejoinLobbyCode = State.LastLobbyJoined;
                State.VotekickRejoinPending = true;
                State.VotekickRejoinDelay = 0.25f; // a small delay to let the votekick go through.
            }
        }
        LOG_DEBUG(sourceplayerName + " attempted to votekick " + affectedplayerName);
    }
    catch (...) {
        LOG_ERROR("Exception occurred in VoteBanSystem_AddVote (InnerNetClient)");
    }
    return VoteBanSystem_AddVote(__this, srcClient, clientId, method);
}

void dDisconnectPopup_DoShow(DisconnectPopup* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dDisconnectPopup_DoShow executed", false);
    DisconnectPopup_DoShow(__this, method);
    bool shouldCopyCode = State.AutoCopyLobbyCode && State.LastLobbyJoined != "";
    if (!State.PanicMode || State.TempPanicMode) {
        switch (((InnerNetClient*)(*Game::pAmongUsClient))->fields.LastDisconnectReason) {
        case DisconnectReasons__Enum::Hacking: {
            TMP_Text_set_text((TMP_Text*)__this->fields._textArea,
                convert_to_string(std::format("You were banned for hacking.\n\n{}{}",
                    shouldCopyCode ? "Lobby Code has been copied to the clipboard." : "Please stop.",
                    State.SafeMode ? "" : "\n\nDisabling safe mode isn't recommended on official servers!")), NULL);
        }
        break;
        /*case DisconnectReasons__Enum::Kicked: {
            TMP_Text_set_text((TMP_Text*)__this->fields._textArea,
                convert_to_string(std::format("You were kicked from the lobby.\n\n{}",
                    shouldCopyCode ? "Lobby Code has been copied to the clipboard." : "You can rejoin the lobby if it hasn't started.")), NULL);
        }
        break;
        case DisconnectReasons__Enum::Banned: {
            TMP_Text_set_text((TMP_Text*)__this->fields._textArea,
                convert_to_string(std::format("You were banned from the lobby.\n\n{}",
                    shouldCopyCode ? "Lobby Code has been copied to the clipboard." : "You can rejoin the lobby by changing your IP address.")), NULL);
        }
        break;*/
        default: {
            std::string prevText = convert_from_string(TMP_Text_get_text((TMP_Text*)__this->fields._textArea, NULL));
            TMP_Text_set_text((TMP_Text*)__this->fields._textArea,
                convert_to_string(std::format("{}{}", prevText,
                    shouldCopyCode ? "\n\nLobby Code has been copied to the clipboard." : "")), NULL);
        }
        break;
        }
        if (shouldCopyCode) ClipboardHelper_PutClipboardString(convert_to_string(State.LastLobbyJoined), NULL);
    }
}

bool dGameManager_DidImpostorsWin(GameManager* __this, GameOverReason__Enum reason, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dGameManager_DidImpostorsWin executed", false);
    return GameManager_DidImpostorsWin(__this, reason, method);
}

void dInnerNetClient_SetEndpoint(InnerNetClient* __this, String* addr, uint16_t port, bool dtls, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dInnerNetClient_SetEndpoint executed", false);

    if (!State.PanicMode) {
        try {
            if (State.UseCustomServer && !State.CustomServerIp.empty()) {
                addr = convert_to_string(State.CustomServerIp);
                port = State.CustomServerPort;
            }

            if (State.ForceDTLS) {
                dtls = true;
            }
        }
        catch (...) {
            LOG_ERROR("Exception in dInnerNetClient_SetEndpoint");
        }
    }

    InnerNetClient_SetEndpoint(__this, addr, port, dtls, method);
}

// Ignores the original NotificationPopper initialization method
void dNotificationPopper_AddDisconnectMessage(NotificationPopper* __this, String* item, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dNotificationPopper_AddDisconnectMessage executed", false);

    if (State.IgnoreOriginalInit_NotificationPopper) {
        State.IgnoreOriginalInit_NotificationPopper = false;
        return;
    }

    NotificationPopper_AddDisconnectMessage(__this, item, method);
}

void dCustomNetworkTransform_HandleRpc(CustomNetworkTransform* __this, uint8_t callId, MessageReader* reader, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dCustomNetworkTransform_HandleRpc executed", false);

    if (!State.PanicMode && callId == (uint8_t)RpcCalls__Enum::SnapTo &&
        __this->fields.myPlayer == *Game::pLocalPlayer && State.AntiExploit_UnauthorizedTeleports) return;

    CustomNetworkTransform_HandleRpc(__this, callId, reader, method);
}

void* dAmongUsClient_CoStartGame(AmongUsClient* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dAmongUsClient_CoStartGame executed", false);

    if (State.IsGivingDisconnectPenalty) {
        if (--State.DisconnectPenaltyCount <= 0) State.IsGivingDisconnectPenalty = false;
        return nullptr;
    }

    return AmongUsClient_CoStartGame(__this, method);
}

void dInnerNetClient_Spawn(InnerNetClient* __this, InnerNetObject* netObjParent, int32_t ownerId, SpawnFlags__Enum flags, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dInnerNetClient_Spawn executed", false);
    InnerNetClient_Spawn(__this, netObjParent, ownerId, flags, method);

    if ((InnerNetObject*)(*Game::pShipStatus) == netObjParent) {
        State.spawnedMapIds.insert((*Game::pShipStatus)->fields._.NetId);
    }
}

void* dInnerNetClient_HandleGameDataInner(InnerNetClient* __this, MessageReader* reader, int32_t msgNum, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dInnerNetClient_HandleGameDataInner executed", false);

    uint8_t DESPAWN_FLAG = 5;
    if (reader->fields.Tag != DESPAWN_FLAG || !IsHost() || State.PanicMode || !State.AntiExploit_UnauthorizedDespawnsHost)
        return InnerNetClient_HandleGameDataInner(__this, reader, msgNum, method);

    // other players shouldn't be despawning net objects when we're the host
    MessageReader_Recycle(reader, NULL);
    return nullptr; // don't execute the coroutine at all
}

bool dInnerNetObjectCollection_TryAddNetObject(InnerNetObjectCollection* __this, InnerNetObject* obj, MethodInfo* method) {
    bool ret = InnerNetObjectCollection_TryAddNetObject(__this, obj, method);

    if (obj != nullptr && (ShipStatus*)obj != nullptr) {
        for (auto p : GetAllPlayerControl()) {
            bool isKillImmune = (p == *Game::pLocalPlayer && State.KillImmunity) || State.KillImmunityForEveryone ||
                std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p->fields.PlayerId) != State.KillImmunePlayers.end();

            if (!isKillImmune) continue;
            SendKillImmuneToggle(true, p);
        }
    }

    return ret;
}
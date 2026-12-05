#include "pch-il2cpp.h"
#include "_hooks.h"
#include "game.h"
#include "state.hpp"
#include "toasts.hpp"
#include "console.hpp"
#include "esp.hpp"
#include "_rpc.h"
#include "replay.hpp"
#include "profiler.h"
#include <iostream>
#include <optional>
#include "logger.h"

using namespace std::chrono;

struct PlayerActivityInfo {
    Vector2 lastPosition;
    time_point<steady_clock> lastMoveTime;
    bool hasEnteredGame = false;
    bool hasReceivedWarning = false;
    bool hasReceivedExtraTimeInMeeting = false;
};

std::unordered_map<int, PlayerActivityInfo> playerActivityMap;

void dPlayerControl_CompleteTask(PlayerControl* __this, uint32_t idx, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CompleteTask executed", false);
    try {
        std::optional<TaskTypes__Enum> taskType = std::nullopt;

        auto normalPlayerTasks = GetNormalPlayerTasks(__this);
        for (auto normalPlayerTask : normalPlayerTasks)
            if (normalPlayerTask->fields._._Id_k__BackingField == idx) taskType = normalPlayerTask->fields._.TaskType;

        if (!taskType.has_value() && State.Enable_SMAC && State.SMAC_CheckTaskCompletion && IsInGame() && __this != *Game::pLocalPlayer) {
            SMAC_OnCheatDetected(__this, "Abnormal Task Completion (Invalid Task ID)");
        }

        synchronized(Replay::replayEventMutex) {
            auto source = GetEventPlayerControl(__this).value();
            auto pos = PlayerControl_GetTruePosition(__this, NULL);
            State.liveReplayEvents.emplace_back(std::make_unique<TaskCompletedEvent>(source, taskType, pos));
            State.liveConsoleEvents.emplace_back(std::make_unique<TaskCompletedEvent>(source, taskType, pos));

            if (State.ShowConsoleEventsAsToasts &&
                ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_TASK) &&
                ConsoleGui::IsPlayerFiltered(__this->fields.PlayerId)) {
                std::string toastContent = std::format("{} ({}) completed {} in {}!",
                    source.playerName, GetColorName(source.colorId),
                    (taskType.has_value()) ? TranslateTaskTypes(*taskType) : "UNKNOWN",
                    TranslateSystemTypes(GetSystemTypes(pos)));
                Toasts::AddToast("Task Completed", toastContent, ImVec4(0.f, 1.f, 0.f, 1.f));
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_CompleteTask (PlayerControl)");
    }
    PlayerControl_CompleteTask(__this, idx, method);
    State.MIG_ThemeChanged = true; // update player tasks live on the MatchInfoGuide
}

static Color32 GetKillCooldownColor(float killTimer) {
    if (killTimer < 2.0) {
        return app::Color32_op_Implicit(Palette__TypeInfo->static_fields->ImpostorRed, NULL);
    }
    else if (killTimer < 5.0) {
        return app::Color32_op_Implicit(Palette__TypeInfo->static_fields->Orange, NULL);
    }
    else {
        return app::Color32_op_Implicit(Palette__TypeInfo->static_fields->White, NULL);
    }
}

static std::string DisplayScore(float f) {
    return std::format("{}", f == (int)f ? (int)f : f);
}

static std::string getHexCodeFromImVec4(ImVec4 vec) {
    return std::format("<#{:02x}{:02x}{:02x}{:02x}>",
        int(vec.x * 255), int(vec.y * 255), int(vec.z * 255), int(vec.w * 255));
}

void checkPlatformSpoof(PlayerControl* pc) {
    if (!State.SMAC_CheckPlatformSpoof || (*Game::pAmongUsClient)->fields._.NetworkMode == NetworkModes__Enum::LocalGame) return;

    ClientData* client = InnerNetClient_GetClientFromCharacter((InnerNetClient*)(*Game::pAmongUsClient), pc, NULL);
    if (client == NULL || client->fields.PlatformData == NULL) return;

    PlatformSpecificData* psd = client->fields.PlatformData;

    std::string platformName = convert_from_string(psd->fields.PlatformName);
    uint64_t xboxId = psd->fields.XboxPlatformId;
    uint64_t psnId = psd->fields.PsnPlatformId;

    bool isSpoofed = false;

    switch (psd->fields.Platform) {
    case Platforms__Enum::StandaloneEpicPC:
    case Platforms__Enum::StandaloneSteamPC:
    case Platforms__Enum::StandaloneMac:
    case Platforms__Enum::StandaloneItch:
    case Platforms__Enum::IPhone:
    case Platforms__Enum::Android:
    case (Platforms__Enum)112: // starlight
        if (platformName != "TESTNAME" || xboxId != 0 || psnId != 0) isSpoofed = true;
        break;
    case Platforms__Enum::StandaloneWin10:
        if (platformName != "TESTNAME" || xboxId == 0 || psnId != 0) isSpoofed = true;
        break;
    case Platforms__Enum::Switch:
        if (platformName == "TESTNAME" || xboxId != 0 || psnId != 0) isSpoofed = true;
        break;
    case Platforms__Enum::Xbox:
        if (platformName == "TESTNAME" || xboxId == 0 || psnId != 0) isSpoofed = true;
        break;
    case Platforms__Enum::Playstation:
        if (platformName == "TESTNAME" || xboxId != 0 || psnId == 0)  isSpoofed = true;
        break;
    default:
        isSpoofed = true;
        break;
    }

    if (isSpoofed) SMAC_OnCheatDetected(pc, "Abnormal Platform");
}

float dPlayerControl_fixedUpdateTimer = 50;
float dPlayerControl_fixedUpdateCount = 0;
void dPlayerControl_FixedUpdate(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_FixedUpdate executed", false);
    try {
        dPlayerControl_fixedUpdateTimer = round(1.f / Time_get_fixedDeltaTime(nullptr));
        if ((IsInGame() || IsInLobby())) {
            if (!__this || !(*Game::pLocalPlayer)) return;
            auto playerData = GetPlayerData(__this);
            auto localData = GetPlayerData(*Game::pLocalPlayer);
            if (!playerData || !localData) return;

            if (Object_1_IsNull((Object_1*)__this->fields.cosmetics)) return;

            auto nameTextTMP = __this->fields.cosmetics->fields.nameText;

            if (!State.PanicMode && IsInGame() && State.DisableVents && __this->fields.inVent &&
                (__this != *Game::pLocalPlayer || !State.PauseVentBlockingWhileVenting)) {
                if (State.rpcCooldown == 0) {
                    //copy rpc code so that we don't spam the rpc queue
                    il2cpp::Array<Vent__Array> allVents = (*Game::pShipStatus)->fields._AllVents_k__BackingField;
                    for (auto vent : allVents) {
                        VentilationSystem_Update(VentilationSystem_Operation__Enum::BootImpostors, vent->fields.Id, NULL);
                    }
                    State.rpcCooldown = 15;
                }
                else {
                    State.rpcCooldown--;
                }
            }

            Game::PlayerId playerId = __this->fields.PlayerId;

            if (std::find(State.checkedPlayerIds.begin(), State.checkedPlayerIds.end(), playerId) == State.checkedPlayerIds.end()) {
                State.checkedPlayerIds.push_back(__this->fields.PlayerId);

                std::string friendCode = convert_from_string(playerData->fields.FriendCode);

                if (!State.PanicMode && (IsInGame() || IsInLobby()) && State.SMAC_PunishBlacklist) {
                    bool isInBlacklistAlready = std::find(State.BlacklistFriendCodes.begin(), State.BlacklistFriendCodes.end(), friendCode) != State.BlacklistFriendCodes.end();
                    if (!friendCode.empty() && isInBlacklistAlready && __this->fields._.OwnerId != (*Game::pAmongUsClient)->fields._.ClientId) {
                        SMAC_OnCheatDetected(__this, "<#f00>Blacklisted!</color>");
                    }
                }

                auto local = *Game::pLocalPlayer;
                auto localData = GetPlayerData(local);

                if (State.SMAC_CheckFriendcode && __this != local && friendCode.empty() &&
                    (*Game::pAmongUsClient)->fields._.NetworkMode != NetworkModes__Enum::LocalGame) {
                    SMAC_OnCheatDetected(__this, "Abnormal Friend Code");
                }
                checkPlatformSpoof(__this);
            }

            if (State.sickoRpcSentPlayerIds.find(playerId) == State.sickoRpcSentPlayerIds.end()) {
                State.sickoRpcSentPlayerIds[playerId] = 0.f;
            }
            else if (State.sickoRpcSentPlayerIds[playerId] >= 0.f) { // the rpc is marked as sent if it's -1
                if (State.sickoRpcSentPlayerIds[playerId] < 2.f)
                    State.sickoRpcSentPlayerIds[playerId] += Time_get_fixedDeltaTime(NULL);

                if (!State.PanicMode && State.ModDetection && State.sickoRpcSentPlayerIds[playerId] >= 2.f) {
                    uint8_t rpcCall = (uint8_t)420;
                    /*switch (State.BroadcastedMod) {
                    case 1:
                        rpcCall = (uint8_t)42069;
                        break;
                    case 2:
                        rpcCall = (uint8_t)250;
                        break;
                    }*/
                    // SickoMenu users and other mod users can detect this rpc
                    MessageWriter* writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient),
                        (*Game::pLocalPlayer)->fields._.NetId, rpcCall, SendOption__Enum::Reliable,
                        __this->fields._.OwnerId, NULL);
                    MessageWriter_WriteString(writer, convert_to_string(State.SickoVersion), NULL);
                    InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);

                    State.sickoRpcSentPlayerIds[playerId] = -1.f; // don't send the rpc to the player anymore
                }
            }

            bool isMushroomMixedUp = false;

            if (State.mapType == Settings::MapType::Fungle && GetPlayerTasks(*Game::pLocalPlayer).has_value()) {
                for (auto task : GetPlayerTasks(*Game::pLocalPlayer).value()) {
                    if (task->fields.TaskType == TaskTypes__Enum::MushroomMixupSabotage) {
                        isMushroomMixedUp = true;
                        // this fixes https://github.com/g0aty/SickoMenu/issues/560
                        break;
                    }
                }
            }

            std::string playerName = convert_from_string(NetworkedPlayerInfo_GetPlayerName(playerData,
                (!State.PanicMode && State.NoDisguises && __this != *Game::pLocalPlayer) || isMushroomMixedUp ?
                PlayerOutfitType__Enum::Default : __this->fields._CurrentOutfitType_k__BackingField, NULL));
            auto client = InnerNetClient_GetClientFromCharacter((InnerNetClient*)(*Game::pAmongUsClient), __this, NULL);

            if (playerName.empty() && client != NULL) {
                playerName = convert_from_string(client->fields.PlayerName);
                PlayerControl_SetName(__this, client->fields.PlayerName, NULL);
            }

            static int nameDelay = 0;
            static uint8_t offset = 0; // This should be unsigned or modulo will give unexpected negative results

            if (!State.PanicMode && State.CustomName) {
                if ((/*IsHost() || */!State.SafeMode) && State.ServerSideCustomName) {
                    if (nameDelay <= 0) {
                        auto customName = GetCustomName(convert_from_string(NetworkedPlayerInfo_get_PlayerName(GetPlayerData(__this), nullptr)), false, 0, offset);
                        if (State.ForceNameForEveryone && !(__this == *Game::pLocalPlayer && State.SetName)) customName = GetCustomName(State.hostUserName, true, __this->fields.PlayerId);
                        if ((__this == *Game::pLocalPlayer || State.CustomNameForEveryone) &&
                            customName != convert_from_string(
                                State.SetName && __this == *Game::pLocalPlayer ? convert_to_string(State.userName) :
                                NetworkedPlayerInfo_get_PlayerName(GetPlayerData(__this), nullptr))) {
                            if (IsInGame()) State.rpcQueue.push(new RpcForceName(__this, customName));
                            if (IsInLobby()) State.lobbyRpcQueue.push(new RpcForceName(__this, customName));
                        }
                        nameDelay = int(0.2 * GetFps());
                        offset++;
                    }
                    else nameDelay--;
                }
                else {
                    if (__this == *Game::pLocalPlayer || State.CustomNameForEveryone) {
                        if (nameDelay <= 0) {
                            offset++;
                            nameDelay = int(0.1 / Time_get_fixedDeltaTime(NULL));
                        }
                        else nameDelay--;
                        playerName = GetCustomName(playerName, false, 0, offset);
                    }
                }
            }

            bool hideName = (isMushroomMixedUp && (State.PanicMode || !State.NoDisguises || __this == *Game::pLocalPlayer)) ||
                (GameOptions().GetGameMode() == GameModes__Enum::HideNSeek &&
                !(GameOptions().GetBool(app::BoolOptionNames__Enum::ShowCrewmateNames)));

            bool shouldSeeName = ((!State.PanicMode && (State.RevealRoles || State.ShowKillCD || State.PlayerColoredDots)) || !hideName) && PlayerControl_get_Visible(__this, NULL);

            if (State.PlayerColoredDots && shouldSeeName && !State.PanicMode)
            {
                auto realOutfit = GetPlayerOutfit(playerData);
                Color32&& nameColor = GetPlayerColor(realOutfit->fields.ColorId);
                std::string dot = std::format("<#{:02x}{:02x}{:02x}{:02x}> ●</color>",
                    nameColor.r, nameColor.g, nameColor.b,
                    nameColor.a);

                playerName = "<#0000>● </color>" + playerName + dot;
            }

            if (IsInLobby() && State.RevealRoles) {
                Color32&& roleColor = app::Color32_op_Implicit(GetRoleColor(playerData->fields.Role), NULL);
                playerName = std::format("<#{:02x}{:02x}{:02x}{:02x}>{}</color>",
                    roleColor.r, roleColor.g, roleColor.b,
                    roleColor.a, playerName);
            }

            /*if (IsHost() && State.TournamentMode &&
                std::find(State.tournamentFriendCodes.begin(), State.tournamentFriendCodes.end(), convert_from_string(playerData->fields.FriendCode)) != State.tournamentFriendCodes.end()) {
                auto fc = convert_from_string(playerData->fields.FriendCode);
                float points = State.tournamentPoints[fc], win = State.tournamentWinPoints[fc],
                    callout = State.tournamentCalloutPoints[fc], death = State.tournamentEarlyDeathPoints[fc];
                std::string pointsHeader = std::format("Your Points: <#0f0>{} Normal</color>, <#9ef>{} +W, {} +C, {} +D</color>", DisplayScore(points),
                    DisplayScore(win), DisplayScore(callout), DisplayScore(death)).c_str();
                playerName = std::format("<size=50%>{}</size>\n{}\n<size=50%><#0000>0</color></size>", pointsHeader, playerName);
            }*/ //removed on request

            if (State.ShowPlayerInfo && IsInLobby() && !State.PanicMode)
            {
                uint32_t playerLevel = playerData->fields.PlayerLevel + 1;
                uint8_t playerId = GetPlayerControlById(playerData->fields.PlayerId)->fields._.OwnerId;
                ClientData* host = InnerNetClient_GetHost((InnerNetClient*)(*Game::pAmongUsClient), NULL);
                ClientData* client = InnerNetClient_GetClientFromCharacter((InnerNetClient*)(*Game::pAmongUsClient), __this, NULL);
                std::string platformId = "Unknown";
                if (client != NULL) {
                    auto platform = client->fields.PlatformData->fields.Platform;
                    if (client->fields.Character == *Game::pLocalPlayer && State.SpoofPlatform) {
                        if (State.FakePlatform == 11) platform = (Platforms__Enum)112; // starlight
                        else platform = Platforms__Enum(State.FakePlatform + 1); //fix incorrect platform showing for yourself
                    }
                    platformId = GetPlatformName(platform);
                }

                std::string sickoVersionText = "<#fb0>" + State.SickoVersion + "</color>";
                if (State.SickoVersion.find("pr") != std::string::npos || State.SickoVersion.find("rc") != std::string::npos) {
                    sickoVersionText = "<#a700ff>" + State.SickoVersion + "</color>";
                }
                std::string localPlayerMod = State.modUsers.find((*Game::pLocalPlayer)->fields.PlayerId) == State.modUsers.end() ?
                    "<#ff006c>SickoMenu</color> " + sickoVersionText :
                    State.modUsers.at((*Game::pLocalPlayer)->fields.PlayerId)[0];
                /*if (State.ModDetection) {
                    switch (State.BroadcastedMod) {
                    case 1:
                        localPlayerMod = "<#f55>AmongUsMenu</color>";
                        break;
                    case 2:
                        localPlayerMod = "<#f00>KillNetwork</color>";
                        break;
                    }
                }*/

                std::string userMod = "";
                if (State.modUsers.find(playerData->fields.PlayerId) != State.modUsers.end()) {
                    userMod = State.modUsers.at(__this->fields.PlayerId)[0];
                    if (!State.modUsers.at(__this->fields.PlayerId)[1].empty()) {
                        userMod += " " + State.modUsers.at(__this->fields.PlayerId)[1];
                    }
                }
                if (__this == *Game::pLocalPlayer && userMod.empty() && State.ModDetection)
                    userMod = "<#ff006c>SickoMenu</color> " + sickoVersionText;

                std::string modUsage = !userMod.empty() ?
                    std::format(" {}[{} User]</color>", getHexCodeFromImVec4(State.ModUsageColor),
                        userMod) : "";
                std::string friendCode = convert_from_string(playerData->fields.FriendCode);
                std::string listed = "";
                bool isBlacklisted = std::find(State.BlacklistFriendCodes.begin(), State.BlacklistFriendCodes.end(), friendCode) != State.BlacklistFriendCodes.end();
                bool isWhitelisted = std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), friendCode) != State.WhitelistFriendCodes.end();
                bool isNameLocked = std::find(State.LockedNames.begin(), State.LockedNames.end(), playerName) != State.LockedNames.end();

                std::string nameCheckerCol = getHexCodeFromImVec4(State.NameCheckerColor);
                std::string playerIdCol = getHexCodeFromImVec4(State.PlayerIdColor);
                std::string levelCol = getHexCodeFromImVec4(State.LevelColor);
                std::string platformCol = getHexCodeFromImVec4(State.PlatformColor);
                std::string hostCol = getHexCodeFromImVec4(State.HostColor);
                std::string friendCol = getHexCodeFromImVec4(State.FriendCodeColor);

                /*if (isNameLocked && isBlacklisted) {
                    listed = nameCheckerCol + "[!]</color> + " + playerIdCol + "[-]</color> ";
                }
                else if (isNameLocked && isWhitelisted) {
                    listed = nameCheckerCol + "[!]</color> + " + levelCol + "[+]</color> ";
                }
                else if (isBlacklisted) {
                    listed = playerIdCol + "[-]</color> ";
                }
                else if (isWhitelisted) {
                    listed = levelCol + "[+]</color> ";
                }
                else if (isNameLocked) {
                    listed = nameCheckerCol + "[!]</color> ";
                }*/

                std::string levelText = std::format("{}{}ID {}</color> {}Level {}</color> {}({})</color>{}</color>",
                    listed, playerIdCol, playerData->fields.PlayerId, levelCol, playerLevel, platformCol, platformId, modUsage);
                if (IsStreamerMode() || __this == *Game::pLocalPlayer || (isWhitelisted && State.HideWhitelistedPlayerInfo))
                    friendCode = "[Hidden]";

                if (isNameLocked) playerName = nameCheckerCol + playerName + "</color>";
                if (isBlacklisted) friendCode = playerIdCol + friendCode + "</color>";
                if (isWhitelisted) friendCode = levelCol + friendCode + "</color>";

                if (client != NULL && client == host) {
                    if (friendCode == "" && !IsStreamerMode())
                        playerName = "<size=1.4>" + hostCol + "[HOST]</color> " + levelText + "</size></color>\n" + playerName + "</color>\n<size=1.4><#0000>0</color>" + friendCol + "No Friend Code</color><#0000>0</color>";
                    else
                        playerName = "<size=1.4>" + hostCol + "[HOST]</color> " + levelText + "</size></color>\n" + playerName + "</color>\n<size=1.4><#0000>0</color>" + friendCol + friendCode + "</color><#0000>0</color>";
                }
                else {
                    if (friendCode == "" && !IsStreamerMode())
                        playerName = "<size=1.4>" + levelText + "</size></color>\n" + playerName + "</color>\n<size=1.4><#0000>0</color>" + friendCol + "No Friend Code</color><#0000>0</color>";
                    else
                        playerName = "<size=1.4>" + levelText + "</size></color>\n" + playerName + "</color>\n<size=1.4><#0000>0</color>" + friendCol + friendCode + "</color><#0000>0</color>";
                }
            }

            // don't render this during a meeting, since this is already shown in the MeetingHud interface
            if (!State.InMeeting) {
                if (IsInGame() && ((State.RevealRoles && shouldSeeName) || (IsHost() && (State.TournamentMode || State.TaskSpeedrun))) && !State.PanicMode)
                {
                    std::string roleName = GetRoleName(playerData->fields.Role, State.AbbreviatedRoleNames, State.LocalizeRoleNames);
                    int completedTasks = 0;
                    int totalTasks = 0;
                    auto tasks = GetNormalPlayerTasks(__this);
                    for (auto task : tasks)
                    {
                        if (task == nullptr) continue;
                        if (task->fields.taskStep == task->fields.MaxStep) {
                            completedTasks++;
                            totalTasks++;
                        }
                        else totalTasks++;
                    }

                    if (totalTasks != 0 && PlayerControl_AllTasksCompleted(__this, NULL)) {
                        if (IsHost() && State.TournamentMode && !PlayerIsImpostor(playerData) &&
                            std::find(State.tournamentAllTasksCompleted.begin(), State.tournamentAllTasksCompleted.end(), playerData->fields.PlayerId) == State.tournamentAllTasksCompleted.end()) {
                            UpdatePoints(playerData, 1);
                            LOG_DEBUG(std::format("Added 1 point to {} for completing tasks", ToString(playerData)).c_str());
                            State.tournamentAllTasksCompleted.push_back(playerData->fields.PlayerId);
                        }
                        if (IsHost() && State.TaskSpeedrun && !State.SpeedrunOver) {
                            int speedrunTimer = int(State.SpeedrunTimer);
                            std::string timerDisplay = std::format("<#fff><size=50%><#0000>0</color></size>\n{}\n<#0f0><size=50%>All Tasks Completed in {}:{}{}</size></color></color>", playerName, int(speedrunTimer / 60), speedrunTimer % 60 < 10 ? "0" : "", speedrunTimer % 60);
                            PlayerControl_SetName(__this, convert_to_string(timerDisplay), NULL);
                            // SetName RPC is patched for host as well, so we use the client sided variation of it
                            PlayerControl_RpcSetRole(__this, RoleTypes__Enum::ImpostorGhost, false, NULL);
                            std::string playerName = convert_from_string(GetPlayerOutfit(playerData)->fields.PlayerName);
                            State.SpeedrunOver = true; //prevent duplicate timer

                            GameOverReason__Enum endReason = GameOptions().HasOptions() && GameOptions().GetGameMode() == GameModes__Enum::HideNSeek ?
                                GameOverReason__Enum::HideAndSeek_ImpostorsByKills : GameOverReason__Enum::ImpostorsByKill;
                            GameManager_RpcEndGame(GameManager__TypeInfo->static_fields->_Instance_k__BackingField, endReason, false, NULL);
                        }
                    }

                    if (State.RevealRoles) {
                        Color32&& roleColor = app::Color32_op_Implicit(GetRoleColor(playerData->fields.Role), NULL);
                        if (totalTasks == 0 || (PlayerIsImpostor(playerData) && completedTasks == 0)) {
                            playerName = "<size=1.4>" + roleName + "\n</size>" + playerName + "\n<size=1.4><#0000>0</color>";
                            playerName = std::format("<#{:02x}{:02x}{:02x}{:02x}>{}",
                                roleColor.r, roleColor.g, roleColor.b,
                                roleColor.a, playerName);
                        }
                        else {
                            playerName = "\n</size>" + playerName + "\n<size=1.4><#0000>0</color>";
                            playerName = std::format("<#{:02x}{:02x}{:02x}{:02x}><size=1.4>{} ({:d}/{:d}) {}",
                                roleColor.r, roleColor.g, roleColor.b,
                                roleColor.a, roleName, completedTasks, totalTasks, playerName);
                        }
                    }
                }
                else {
                    bool shouldSeeImpostor = PlayerIsImpostor(playerData) && PlayerIsImpostor(localData);
                    Color32&& roleColor = app::Color32_op_Implicit(shouldSeeImpostor ?
                        Palette__TypeInfo->static_fields->ImpostorRed :
                        Palette__TypeInfo->static_fields->White, NULL);

                    playerName = std::format("<#{:02x}{:02x}{:02x}{:02x}>{}</color>",
                        roleColor.r, roleColor.g, roleColor.b,
                        roleColor.a, playerName);
                }

                if (IsInGame() && State.ShowKillCD
                    && !playerData->fields.IsDead
                    && playerData->fields.Role
                    && playerData->fields.Role->fields.CanUseKillButton
                    && shouldSeeName
                    && !State.PanicMode) {
                    if (State.RevealRoles) {
                        float killTimer = __this->fields.killTimer;
                        Color32&& color = GetKillCooldownColor(killTimer);
                        playerName += std::format("<size=1.4><#{:02x}{:02x}{:02x}{:02x}>Kill Cooldown: {:.2f}s<#0000>0",
                            color.r, color.g, color.b, color.a,
                            killTimer);
                    }
                    else {
                        float killTimer = __this->fields.killTimer;
                        Color32&& color = GetKillCooldownColor(killTimer);
                        playerName = "<size=1.4><#0000>0\n</color></size>" + playerName;
                        playerName += std::format("\n<size=1.4><#{:02x}{:02x}{:02x}{:02x}>Kill Cooldown: {:.2f}s",
                            color.r, color.g, color.b, color.a,
                            killTimer);
                    }
                }

                if (IsInGame() && !shouldSeeName) {
                    playerName = "<#0000>0</color>";
                }
            }

            if ((IsHost() || !State.SafeMode) && State.TeleportEveryone && (IsInGame() && !State.InMeeting)
                && State.ShiftRightClickTP && (ImGui::IsKeyPressed(VK_SHIFT) || ImGui::IsKeyDown(VK_SHIFT))
                && (ImGui::IsKeyPressed(0x12) || ImGui::IsKeyDown(0x12)) && ImGui::IsMouseClicked(ImGuiMouseButton_Right)
                && !State.PanicMode) {
                ImVec2 mouse = ImGui::GetMousePos();
                Vector2 target = {
                    (mouse.x - DirectX::GetWindowSize(true).x / 2) + DirectX::GetWindowSize(true).x / 2,
                    ((mouse.y - DirectX::GetWindowSize(true).y / 2) - DirectX::GetWindowSize(true).y / 2) * -1.0f
                };
                for (auto player : GetAllPlayerControl())
                    State.rpcQueue.push(new RpcForceSnapTo(player, ScreenToWorld(target)));
            }

            else if ((IsHost() || !State.SafeMode) && State.TeleportEveryone && IsInLobby() && State.ShiftRightClickTP
                && (ImGui::IsKeyPressed(VK_SHIFT) || ImGui::IsKeyDown(VK_SHIFT))
                && (ImGui::IsKeyPressed(0x12) || ImGui::IsKeyDown(0x12)) && ImGui::IsMouseClicked(ImGuiMouseButton_Right)
                && !State.PanicMode) {
                ImVec2 mouse = ImGui::GetMousePos();
                float xOffset = (DirectX::GetWindowSize(true).x - DirectX::GetWindowSize(false).x) / 2.f;
                float yOffset = (DirectX::GetWindowSize(true).y - DirectX::GetWindowSize(false).y) / 2.f;
                Vector2 target = {
                    mouse.x + xOffset,
                    (mouse.y + yOffset - DirectX::GetWindowSize(true).y) * -1.0f
                };
                for (auto player : GetAllPlayerControl())
                    State.lobbyRpcQueue.push(new RpcForceSnapTo(player, ScreenToWorld(target)));
            }
            if (!State.PanicMode) {
                if (State.RotateEveryone) {
                    static float f = 0.f;
                    static float rotateDelay = 0;
                    if (!State.SafeMode && State.RotateServerSide) {
                        if (rotateDelay <= 0) {
                            Vector2 position = GetTrueAdjustedPosition(*Game::pLocalPlayer);
                            for (auto player : GetAllPlayerControl()) {
                                auto rotationOffset = (360 * player->fields.PlayerId / GetAllPlayerControl().size());
                                float num = (State.RotateRadius * cos(f + rotationOffset)) + position.x;
                                float num2 = (State.RotateRadius * sin(f + rotationOffset)) + position.y;
                                Vector2 target = { num, num2 };
                                if (player != *Game::pLocalPlayer) {
                                    if (IsInGame()) State.rpcQueue.push(new RpcForceSnapTo(player, target));
                                    if (IsInLobby()) State.lobbyRpcQueue.push(new RpcForceSnapTo(player, target));
                                }
                            }
                            rotateDelay = 25 * float(GetAllPlayerControl().size());
                            f += 36 * 0.017453292f;
                        }
                        else {
                            rotateDelay--;
                        }
                    }
                    else {
                        Vector2 position = GetTrueAdjustedPosition(*Game::pLocalPlayer);
                        if (rotateDelay <= 0) {
                            for (auto player : GetAllPlayerControl()) {
                                if (player == *Game::pLocalPlayer) continue;
                                auto rotationOffset = (360 * player->fields.PlayerId / GetAllPlayerControl().size());
                                float num = (State.RotateRadius * cos(f + rotationOffset)) + position.x;
                                float num2 = (State.RotateRadius * sin(f + rotationOffset)) + position.y;
                                Vector2 target = { num, num2 };
                                CustomNetworkTransform_SnapTo(player->fields.NetTransform, target, player->fields.NetTransform->fields.lastSequenceId + 1, NULL);
                                rotateDelay = 0;//25 * float(GetAllPlayerControl().size());
                                f += 360 * 0.017453292f / float(GetAllPlayerControl().size());
                            }
                        }
                        else {
                            rotateDelay--;
                        }
                    }
                }
                if (State.ChatSpam && (IsInGame() || IsInLobby())) {
                    static float spamDelay = 15;
                    static int chatCount = 0;
                    auto player = !State.SafeMode && State.playerToChatAs.has_value() ? State.playerToChatAs.validate().get_PlayerControl() : *Game::pLocalPlayer;
                    for (auto p : GetAllPlayerControl()) {
                        if (p == player || State.ChatSpamEveryone) {
                            if (!State.SafeMode && (State.ChatSpamMode == 0 || State.ChatSpamMode == 2)) {
                                auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), player->fields._.NetId,
                                    uint8_t(RpcCalls__Enum::SendChat), SendOption__Enum::Reliable, -1, NULL);
                                MessageWriter_WriteString(writer, convert_to_string(State.chatMessage), NULL);
                                InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
                                ChatController_AddChat(Game::HudManager.GetInstance()->fields.Chat, player, convert_to_string(State.chatMessage), false, NULL);
                            }
                            else if (State.ChatSpamMode == 1 || (State.ChatSpamMode == 2 && ((IsHost() && IsInGame()) || !State.SafeMode))) {
                                PlayerControl_RpcSendChatNote(player, p->fields.PlayerId, (ChatNoteTypes__Enum)1, NULL);
                            }
                        }
                    }
                }

                if (State.CrashChatSpam && (IsInGame() || IsInLobby())) {
                    static float spamDelay = 0;
                    auto player = !State.SafeMode && State.playerToChatAs.has_value() ? State.playerToChatAs.validate().get_PlayerControl() : *Game::pLocalPlayer;
                    for (auto p : GetAllPlayerControl()) {
                        if (p == player || State.CrashChatSpam) {
                            if (!State.SafeMode && State.CrashChatSpamMode == 1) {
                                auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), player->fields._.NetId,
                                    uint8_t(RpcCalls__Enum::SendChat), SendOption__Enum::Reliable, -1, NULL);
                                MessageWriter_WriteString(writer, convert_to_string(State.chatMessage), NULL);
                                InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
                                ChatController_AddChat(Game::HudManager.GetInstance()->fields.Chat, player, convert_to_string(State.chatMessage), false, NULL);
                            }
                            else if (State.CrashChatSpamMode == 1) {
                                PlayerControl_RpcSendChatNote(player, p->fields.PlayerId, (ChatNoteTypes__Enum)2, NULL);
                            }
                        }
                    }
                }
            }

            String* playerNameStr = convert_to_string(playerName);
            app::TMP_Text_set_text((app::TMP_Text*)nameTextTMP, playerNameStr, NULL);

            if (IsColorBlindMode()) {
                auto colorBlindText = __this->fields.cosmetics->fields.colorBlindText;
                String* text = TMP_Text_get_text((TMP_Text*)colorBlindText, NULL);
                if (!State.PanicMode && ((State.ShowPlayerInfo && IsInLobby()) || (State.ShowKillCD && IsInGame() &&
                    playerData->fields.Role && playerData->fields.Role->fields.CanUseKillButton)))
                    text = convert_from_string(text).find("\n\n") == std::string::npos ? convert_to_string("\n\n" + convert_from_string(text)) : text;
                else
                    text = convert_from_string(text).find("\n\n") != std::string::npos ? convert_to_string(convert_from_string(text).substr(2)) : text;
                TMP_Text_set_text((app::TMP_Text*)colorBlindText, text, NULL);
            }

            // SeeProtect
            do {
                if (__this->fields.protectedByGuardianId < 0)
                    break;
                if (localData->fields.IsDead)
                    break;
                GameOptions options;
                if (PlayerIsImpostor(localData)
					&& options.GetBool(app::BoolOptionNames__Enum::ImpostorsCanSeeProtect))
					break;
                bool isPlaying = false;
                for (auto anim : il2cpp::List(__this->fields.currentRoleAnimations))
                    if (anim->fields.effectType == RoleEffectAnimation_EffectType__Enum::ProtectLoop) {
                        isPlaying = true;
                        break;
                    }
                if (isPlaying == (State.ShowProtections && !State.PanicMode))
                    break;
                if (!State.ShowProtections || State.PanicMode)
                    app::PlayerControl_RemoveProtection(__this, nullptr);
                std::pair<int32_t/*ColorId*/, float/*Time*/> pair;
                synchronized(State.protectMutex) {
                    pair = State.protectMonitor[__this->fields.PlayerId];
                }
                const float ProtectionDurationSeconds = options.GetFloat(app::FloatOptionNames__Enum::ProtectionDurationSeconds, 1.0F);
                float _Duration = ProtectionDurationSeconds - (app::Time_get_time(nullptr) - pair.second);
                options.SetFloat(app::FloatOptionNames__Enum::ProtectionDurationSeconds, _Duration);
                if (_Duration > 0.f)
                    app::PlayerControl_TurnOnProtection(__this, State.ShowProtections, pair.first, __this->fields.protectedByGuardianId, nullptr);
                options.SetFloat(app::FloatOptionNames__Enum::ProtectionDurationSeconds, ProtectionDurationSeconds);
            } while (0);

            /*if ((State.Wallhack || State.IsRevived) && __this == *Game::pLocalPlayer && !State.FreeCam
                && !State.playerToFollow.has_value() && !State.PanicMode) {
                auto mainCamera = Camera_get_main(NULL);

                Transform* cameraTransform = Component_get_transform((Component_1*)mainCamera, NULL);
                Vector3 cameraVector3 = Transform_get_position(cameraTransform, NULL);
                Transform_set_position(cameraTransform, { cameraVector3.x, cameraVector3.y, 1000 }, NULL);
            }*/

            if (__this == *Game::pLocalPlayer) {
                if (State.FollowerCam == nullptr) {
                    for (auto cam : GetAllCameras()) {
                        if (Camera_get_orthographicSize(cam, NULL) == 3.0f) {
                            State.FollowerCam = cam;
                            break;
                        }
                    };
                }
                bool canUseKillButton = PlayerIsImpostor(playerData) || ((IsHost() || !State.SafeMode) && !State.PanicMode && State.UnlockKillButton);
                if (!State.PanicMode && State.Impostor_ForceKillCooldownDrain && canUseKillButton && !playerData->fields.IsDead &&
                    !__this->fields.ForceKillTimerContinue && !PlayerControl_get_IsKillTimerEnabled(__this, nullptr)) {
                    __this->fields.killTimer = (std::max)(__this->fields.killTimer - app::Time_get_fixedDeltaTime(nullptr), 0.f);

                    if (Game::HudManager.IsInstanceExists() && GameOptions().HasOptions()) {
                        auto killButton = (ActionButton*)Game::HudManager.GetInstance()->fields.KillButton;
                        if (killButton != nullptr)
                            ActionButton_SetCoolDown(killButton, __this->fields.killTimer, GameOptions().GetKillCooldown(), NULL);
                    }
                }
                // zoom code moved to InnerNetClient_Update hook for smoother zoom
            }
            else if (auto role = playerData->fields.Role) {
                // ESP: Calculate Kill Cooldown
                if (role->fields.CanUseKillButton && !playerData->fields.IsDead) {
                    if (__this->fields.ForceKillTimerContinue
                        || dPlayerControl_get_IsKillTimerEnabled(__this, nullptr)) {
                        __this->fields.killTimer = (std::max)(__this->fields.killTimer - app::Time_get_fixedDeltaTime(nullptr), 0.f);
                    }
                }
            }

            /*bool shouldSeeGhost = (State.ShowGhosts && !State.PanicMode) || localData->fields.IsDead;
            if (playerData->fields.IsDead && __this->fields.cosmetics != NULL) {
                auto nameObject = Component_get_gameObject((Component_1*)__this->fields.cosmetics->fields.nameText, NULL);
                GameObject_SetActive(nameObject, true, NULL);
            }*/

            bool shouldSeePhantom = __this == *Game::pLocalPlayer || PlayerIsImpostor(localData) || localData->fields.IsDead;
            auto roleType = playerData->fields.RoleType;

            if (roleType == RoleTypes__Enum::Phantom && !shouldSeePhantom) {
                auto phantomRole = (PhantomRole*)(playerData->fields.Role);
                bool isFullyVanished = phantomRole->fields.isInvisible;
                if (isFullyVanished && __this->fields.invisibilityAlpha < 0.5f && State.ShowPhantoms) {
                    PlayerControl_SetInvisibility(__this, false, NULL);
                    bool wasDead = false;
                    auto local = GetPlayerData(*Game::pLocalPlayer);
                    if (__this != NULL && local != NULL && !local->fields.IsDead) {
                        local->fields.IsDead = true;
                        wasDead = true;
                    }
                    PlayerControl_SetInvisibility(__this, true, NULL);
                    if (wasDead) {
                        local->fields.IsDead = false;
                    }
                }
                if (isFullyVanished && __this->fields.invisibilityAlpha == 0.5f && !State.ShowPhantoms) {
                    PlayerControl_SetInvisibility(__this, true, NULL);
                }
            }

            if (!State.FreeCam && !State.ControlPet && __this == *Game::pLocalPlayer && State.prevCamPos.x != NULL) {
                auto mainCamera = Camera_get_main(NULL);

                Transform* cameraTransform = Component_get_transform((Component_1*)mainCamera, NULL);
                Vector3 cameraVector3 = Transform_get_position(cameraTransform, NULL);
                Transform_set_position(cameraTransform, State.prevCamPos, NULL);

                State.camPos = { NULL, NULL, NULL };
                State.prevCamPos = { NULL, NULL, NULL };
            }
            // freecam code moved to InnerNetClient_Update hook for smoother camera movement
        }
        auto playerData = GetPlayerData(__this);
        // We should have this in a scope so that the lock guard only locks the right things
        {
            Vector2 localPos = GetTrueAdjustedPosition(*Game::pLocalPlayer);
            if (!State.PanicMode) {
                if (State.FreeCam) {
                    auto mainCamera = Camera_get_main(NULL);
                    Transform* cameraTransform = Component_get_transform((Component_1*)mainCamera, NULL);
                    Vector3 cameraVector3 = Transform_get_position(cameraTransform, NULL);
                    localPos = { cameraVector3.x, cameraVector3.y };
                }
                else if (auto playerToFollow = State.playerToFollow.validate(); playerToFollow.has_value()) {
                    localPos = GetTrueAdjustedPosition(playerToFollow.get_PlayerControl());
                }
                else if (State.ControlPet) {
                    localPos = State.petPos;
                }
            }

            ImVec2 localScreenPosition = WorldToScreen(localPos);

            Vector2 playerPos = GetTrueAdjustedPosition(__this);

            Vector2 prevPlayerPos;
            synchronized(Replay::replayEventMutex) {
                auto& lastPos = State.lastWalkEventPosPerPlayer[__this->fields.PlayerId];
                prevPlayerPos = { lastPos.x, lastPos.y };
                lastPos.x = playerPos.x;
                lastPos.y = playerPos.y;
            }

            // only update our counter if fixedUpdate is executed on local player
            if (__this == *Game::pLocalPlayer)
                dPlayerControl_fixedUpdateCount++;

            if (State.Replay_IsPlaying
                && !State.Replay_IsLive
                && dPlayerControl_fixedUpdateCount >= dPlayerControl_fixedUpdateTimer)
            {
                dPlayerControl_fixedUpdateCount = 0;
                State.MatchCurrent += std::chrono::seconds(1);
            }

            if (IsInGame() && !State.InMeeting)
            {
                Profiler::BeginSample("WalkEventCreation");
                float dist = GetDistanceBetweenPoints_Unity(playerPos, prevPlayerPos);
                // NOTE:
                // the localplayer moves even while standing still, by the tiniest amount.
                // hopefully 0.01 will be big enough to filter that out but small enough to catch every real movement
                if (dist > 0.01f)
                {
                    synchronized(Replay::replayEventMutex) {
                        // NOTE:
                        // we do not add walkevents to liveReplayEvents. linedata contains everything we need for live visualization.
                        const auto outfit = GetPlayerOutfit(playerData);
                        const auto& map = maps[(size_t)State.mapType];
                        ImVec2 mapPos_pre = { map.x_offset + (playerPos.x * map.scale), map.y_offset - (playerPos.y * map.scale) };
                        if (State.replayWalkPolylineByPlayer.find(__this->fields.PlayerId) == State.replayWalkPolylineByPlayer.end())
                        {
                            // first-time init
                            State.replayWalkPolylineByPlayer[__this->fields.PlayerId] = {};
                            State.replayWalkPolylineByPlayer[__this->fields.PlayerId].pendingPoints.reserve(100);
                            State.replayWalkPolylineByPlayer[__this->fields.PlayerId].pendingTimeStamps.reserve(100);
                        }
                        auto& plrLineData = State.replayWalkPolylineByPlayer[__this->fields.PlayerId];
                        plrLineData.playerId = __this->fields.PlayerId;
                        plrLineData.colorId = outfit ? outfit->fields.ColorId : Game::NoColorId;
                        plrLineData.pendingPoints.push_back(mapPos_pre);
                        plrLineData.pendingTimeStamps.emplace_back(std::chrono::system_clock::now());
                        if (plrLineData.pendingPoints.size() >= 100) {
                            DoPolylineSimplification(plrLineData.pendingPoints, plrLineData.pendingTimeStamps,
                                plrLineData.simplifiedPoints, plrLineData.simplifiedTimeStamps, 50.f, true);
                        }
                    }
                }
                Profiler::EndSample("WalkEventCreation");
            }
            auto outfit = GetPlayerOutfit(playerData);
            EspPlayerData espPlayerData;
            espPlayerData.Position = WorldToScreen(playerPos);
            espPlayerData.Color = ImVec4(0.f, 0.f, 0.f, 0.f);
            bool shouldShowRoleBased = (PlayerIsImpostor(playerData) && State.ShowEsp_Imp) ||
                (!PlayerIsImpostor(playerData) && State.ShowEsp_Crew);

            if (shouldShowRoleBased) {
                if (State.ShowEsp_RoleBased) {
                    espPlayerData.Color = AmongUsColorToImVec4(GetRoleColor(playerData->fields.Role));
                }
                else if (outfit != NULL) {
                    espPlayerData.Color = AmongUsColorToImVec4(GetPlayerColor(outfit->fields.ColorId));
                }
            }

            if (outfit != NULL) {
                espPlayerData.Name = convert_from_string(NetworkedPlayerInfo_get_PlayerName(playerData, nullptr));
            }
            else espPlayerData.Name = "<Unknown>";

            espPlayerData.OnScreen = IsWithinScreenBounds(playerPos);
            espPlayerData.Distance = Vector2_Distance(localPos, playerPos, nullptr);
            espPlayerData.playerData = PlayerSelection(__this);

            drawing_t& instance = Esp::GetDrawing();
            synchronized(instance.m_DrawingMutex) {
                instance.LocalPosition = localScreenPosition;
                instance.m_Players[playerData->fields.PlayerId] = espPlayerData;
            }
        }

        if (IsHost()) {
            if (State.KickAFK) {
                static bool wasInMeetingLastFrame = false;

                float extraTime = State.SecondChance ? State.AddExtraTime : 0.0f;
                float extraTimeThreshold = State.SecondChance ? State.ExtraTimeThreshold : 0.0f;

                if (wasInMeetingLastFrame && !State.InMeeting) {
                    for (auto& [id, info] : playerActivityMap) {
                        info.hasReceivedExtraTimeInMeeting = false;
                    }
                }
                wasInMeetingLastFrame = State.InMeeting;

                std::vector<int> toKick;

                for (auto player : GetAllPlayerControl()) {
                    if (player == *Game::pLocalPlayer) continue;

                    auto* playerData2 = GetPlayerData(player);
                    if (!playerData2) continue;

                    int playerId = player->fields._.OwnerId;
                    Vector2 currentPosition = GetTrueAdjustedPosition(player);
                    auto& info = playerActivityMap[playerId];

                    if (!info.hasEnteredGame) {
                        info = { currentPosition, steady_clock::now(), true, false, false };
                        continue;
                    }

                    auto now = steady_clock::now();

                    if (currentPosition.x != info.lastPosition.x || currentPosition.y != info.lastPosition.y) {
                        info.lastPosition = currentPosition;
                        info.lastMoveTime = now;
                        info.hasReceivedWarning = false;
                        continue;
                    }

                    float elapsed = duration_cast<duration<float>>(now - info.lastMoveTime).count();
                    float remainingTime = State.TimerAFK - elapsed;

                    if (State.InMeeting) {
                        if (remainingTime < extraTimeThreshold && !info.hasReceivedExtraTimeInMeeting) {
                            info.lastMoveTime -= duration_cast<steady_clock::duration>(duration<float>(extraTime));
                            info.hasReceivedExtraTimeInMeeting = true;
                        }
                        continue;
                    }

                    if (IsInGame() && State.NotificationsAFK && remainingTime <= State.NotificationTimeWarn && !info.hasReceivedWarning) {
                        info.hasReceivedWarning = true;

                        std::string nickname = RemoveHtmlTags(convert_from_string(GetPlayerOutfit(playerData2)->fields.PlayerName));
                        int secondsLeft = static_cast<int>(std::clamp(remainingTime, 0.0f, State.NotificationTimeWarn)) + 1;

                        std::string warning = std::format("{} will be kicked in {} seconds due to inactivity!", nickname, secondsLeft);

                        Toasts::AddToast("Kick AFK Players", warning, ImVec4(1.f, 0.5f, 0.5f, 1.f));
                    }

                    if (elapsed > State.TimerAFK) {
                        toKick.push_back(playerId);
                    }
                }

                for (int id : toKick) {
                    app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), id, false, nullptr);
                    playerActivityMap.erase(id);
                }
            }
        }
        if (IsInLobby() || IsInMultiplayerGame()) {
            TrackPlayers();
        }
    }
    catch (...) {
        //LOG_ERROR("Exception occurred in PlayerControl_FixedUpdate (PlayerControl)");
    }
    PlayerControl_FixedUpdate(__this, method);
}

void dPlayerControl_RpcSyncSettings(PlayerControl* __this, Byte__Array* optionsByteArray, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcSyncSettings executed", false);
    try {
// SaveGameOptions();
    }
    catch (...) {
        LOG_ERROR("Exception occurred in RpcSyncSettings (PlayerControl)");
    }
    //PlayerControl_RpcSyncSettings(__this, optionsByteArray, method);
}

bool dPlayerControl_get_CanMove(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_get_CanMove executed", false);

    try {
        if (__this == NULL || GetPlayerData(__this) == NULL || __this->fields.MyPhysics == NULL) return false;
        if (!State.HasSpawnedIn && PlayerControl_get_CanMove(__this, method) && State.CanChangeOutfit)
            State.HasSpawnedIn = true;

        auto myPhysics = __this->fields.MyPhysics;

        if (!State.PanicMode && __this == *Game::pLocalPlayer) {
            if ( (State.AlwaysMove || (State.MoveInVentAndShapeshift && (__this->fields.inVent || __this->fields.shapeshifting)) ) &&
                !State.ChatFocused && !__this->fields.petting && !__this->fields.walkingToVent && State.HasSpawnedIn) {
                return true;
            }
        }
    }
    catch (...) {
        Log.Debug("Exception occurred in PlayerControl_get_CanMove (PlayerControl)");
    }
    return PlayerControl_get_CanMove(__this, method);
}

void dPlayerControl_OnGameStart(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_OnGameStart executed", false);
    try {
        State.GameLoaded = true;

        if (State.Overflow && __this == *Game::pLocalPlayer &&
            convert_from_string(GetPlayerOutfit(GetPlayerData(__this))->fields.NamePlateId) == "missing") {
            PlayerControl_RpcSetNamePlate(__this, convert_to_string(State.OverflowCachedNamePlate), NULL);
        }

        if (__this == *Game::pLocalPlayer && !State.PanicMode) {
            if (State.ControlPet) {
                State.petPos = PlayerControl_GetTruePosition(*Game::pLocalPlayer, NULL);
            }
        }

        if (IsHost() && State.BattleRoyale) {
            for (auto p : GetAllPlayerControl()) {
                if (p != *Game::pLocalPlayer) RoleManager_SetRole(Game::RoleManager.GetInstance(), p, RoleTypes__Enum::Crewmate, NULL);
            }
        }

        if (IsHost() && State.SpectatorMode && (GetNormalPlayerTasks(*Game::pLocalPlayer).size() != 0 || GetPlayerData(*Game::pLocalPlayer)->fields.RoleType != RoleTypes__Enum::CrewmateGhost)) {
            PlayerControl_RpcSetRole(*Game::pLocalPlayer, RoleTypes__Enum::ImpostorGhost, false, NULL);
            PlayerControl_RpcSetRole(*Game::pLocalPlayer, RoleTypes__Enum::CrewmateGhost, false, NULL);
        }

        if (__this == *Game::pLocalPlayer && !State.PanicMode && State.Impostor_ForceKillCooldownDrain) __this->fields.killTimer = 0.f;
        // the kill cooldown isn't checked by the server right after the game started
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_OnGameStart (PlayerControl)");
    }
    PlayerControl_OnGameStart(__this, method);
}

void dPlayerControl_MurderPlayer(PlayerControl* __this, PlayerControl* target, MurderResultFlags__Enum resultFlags, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_MurderPlayer executed", false);
    try {
        if (IsInLobby() && target == *Game::pLocalPlayer) return; // you send RpcSetScanner every time you get killed, which isn't allowed in the lobby
        if (static_cast<int32_t>(resultFlags) & static_cast<int32_t>(MurderResultFlags__Enum::FailedError)) {
            app::PlayerControl_MurderPlayer(__this, target, resultFlags, method);

            bool isKillImmune = (target == *Game::pLocalPlayer && State.KillImmunity) || State.KillImmunityForEveryone ||
                std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), target->fields.PlayerId) != State.KillImmunePlayers.end();

            if (!State.PanicMode && State.KillImmunity && isKillImmune) {
                if (target == *Game::pLocalPlayer) {
                    std::string killNotif = std::format("{} tried to kill you, but failed!",
                        convert_from_string(GetPlayerOutfit(GetPlayerData(__this))->fields.PlayerName));

                    Toasts::AddToast("Kill Immunity", killNotif, ImVec4(1.f, 0.f, 0.f, 1.f));
                }

                if (Game::RoleManager.IsInstanceExists() && Game::RoleManager.GetInstance()->fields.protectAnim != nullptr &&
                    Component_get_transform((Component_1*)target, NULL) != nullptr) {
                    auto protectAnim = (RoleEffectAnimation*)Object_1_Instantiate_Transform((Object*)Game::RoleManager.GetInstance()->fields.protectAnim,
                        Component_get_transform((Component_1*)target, NULL), NULL);
                    if (protectAnim != nullptr) {
                        SpriteRenderer_set_color(protectAnim->fields.Renderer, Color(1.f, 0.f, 0.f, 1.f), NULL); // set the "shield" color to red
                        protectAnim->fields.UseSound = nullptr; // disable the shield breaking sound

                        RoleEffectAnimation_SetMaskLayerBasedOnWhoShouldSee(protectAnim, true, NULL);
                        RoleEffectAnimation_Play(protectAnim, target, nullptr, false, RoleEffectAnimation_SoundType__Enum::None, 0.f, true, 0.f, NULL);
                    }
                }
            }
            return;
        }

        if (static_cast<int32_t>(resultFlags) & static_cast<int32_t>(MurderResultFlags__Enum::Succeeded)) {
            State.validDeadBodyIds.push_back(target->fields.PlayerId);
        }
        auto killer = GetEventPlayerControl(__this);
        auto victim = GetEventPlayerControl(target);
        auto killerData = GetPlayerData(__this);
        auto victimData = GetPlayerData(target);
        // if (target == *Game::pLocalPlayer && (victimData->fields.IsDead || State.IsRevived) && (IsInMultiplayerGame() || IsInLobby())) return; //prevent ban exploit
        // if (victimData->fields.IsDead && State.LevelFarm) return; //prevent lag caused by multiple bodies
        if (killer && victim) {
            auto source = killer.value();
            if (!PlayerIsImpostor(killerData) || (PlayerIsImpostor(killerData) && (killerData->fields.IsDead || (victimData->fields.IsDead || PlayerIsImpostor(victimData))))) {
                synchronized(Replay::replayEventMutex) {
                    State.liveReplayEvents.emplace_back(std::make_unique<CheatDetectedEvent>(source, CHEAT_ACTIONS::CHEAT_KILL_IMPOSTOR));
                    State.liveConsoleEvents.emplace_back(std::make_unique<CheatDetectedEvent>(source, CHEAT_ACTIONS::CHEAT_KILL_IMPOSTOR));

                    if (State.ShowConsoleEventsAsToasts &&
                        ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_CHEAT) &&
                        ConsoleGui::IsPlayerFiltered(killerData->fields.PlayerId)) {
                        std::string toastContent = std::format("Cheat detected from {} ({}): Killed abnormally",
                            source.playerName, GetColorName(source.colorId));
                        Toasts::AddToast("Cheat Detected", toastContent, ImVec4(1.f, 0.f, 0.f, 1.f));
                    }
                }
                /*if (State.SafeMode && State.Enable_SMAC && State.SMAC_CheckMurder)
                    SMAC_OnCheatDetected(__this, "Abnormal Murder Player (Killing Impostor/Ghost)");*/
            }
            synchronized(Replay::replayEventMutex) {
                State.liveReplayEvents.emplace_back(std::make_unique<KillEvent>(source, victim.value(), PlayerControl_GetTruePosition(__this, NULL), PlayerControl_GetTruePosition(target, NULL)));
                State.liveConsoleEvents.emplace_back(std::make_unique<KillEvent>(source, victim.value(), PlayerControl_GetTruePosition(__this, NULL), PlayerControl_GetTruePosition(target, NULL)));
                
                if (State.ShowConsoleEventsAsToasts &&
                    ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_KILL) &&
                    ConsoleGui::IsPlayerFiltered(killerData->fields.PlayerId)) {
                    std::string toastContent = std::format("{} ({}) killed {} ({}){}!",
                        source.playerName, GetColorName(source.colorId),
                        victim.value().playerName, GetColorName(victim.value().colorId),
                        victim.value().isProtected ? " [Protected]" : "");
                    Toasts::AddToast("Player Killed", toastContent, ImVec4(1.f, 0.f, 0.f, 1.f));
                }
                State.replayDeathTimePerPlayer[target->fields.PlayerId] = std::chrono::system_clock::now();
            }
        }

        if (IsHost() && State.TournamentMode) {
            auto killerFc = convert_from_string(GetPlayerData(__this)->fields.FriendCode);
            auto targetData = GetPlayerData(target);

            if (std::find(State.tournamentAliveImpostors.begin(), State.tournamentAliveImpostors.end(), killerFc) != State.tournamentAliveImpostors.end()) {
                if (State.tournamentKillCaps[killerFc] < 3.f) {
                    UpdatePoints(killerData, 1.f);
                    LOG_DEBUG(std::format("Added 1 point to {} for killing", ToString(killerData)).c_str());
                    State.tournamentKillCaps[killerFc] += 1.f;
                }
            }
            if (!State.tournamentFirstMeetingOver) {
                State.tournamentEarlyDeathPoints[convert_from_string(target->fields.FriendCode)] += 1.f;
            }
            /*auto targetFc = convert_from_string(targetData->fields.FriendCode);
            for (auto i : State.tournamentCorrectCallers) {
                if (i.first == targetFc && !GetPlayerDataById(i.second)->fields.IsDead) {
                    UpdatePoints(targetData, 1.f); //callout is correct, and the player that called them out dies before the impostor is voted
                    break;
                }
            }*/ // Removed on request
        }

        // ESP: Reset Kill Cooldown
        if (__this->fields._.OwnerId != (*Game::pAmongUsClient)->fields._.ClientId) {
            if (!target || target->fields.protectedByGuardianId < 0)
                __this->fields.killTimer = (std::max)(GameOptions().GetKillCooldown(), 0.f);
			else
				__this->fields.killTimer = (std::max)(GameOptions().GetKillCooldown() * 0.5f, 0.f);
            //STREAM_DEBUG("Player " << ToString(__this) << " KillTimer " << __this->fields.killTimer);
        }

        do {
            if (!State.ShowProtections) break;
            if (!target || target->fields.protectedByGuardianId < 0)
                break;
            if (__this->fields._.OwnerId == (*Game::pAmongUsClient)->fields._.ClientId)
                break; // AmKiller
            if (auto localData = GetPlayerData(*Game::pLocalPlayer);
                !localData || !localData->fields.Role
                || localData->fields.Role->fields.Role == RoleTypes__Enum::GuardianAngel)
                break; // AmAngel
            int prev = target->fields.protectedByGuardianId;
            PlayerControl_ShowFailedMurder(target, nullptr);
            target->fields.protectedByGuardianId = prev;
        } while (false);
        if (__this == *Game::pLocalPlayer && State.confuser && State.confuseOnKill) {
            ControlAppearance(true);
            Toasts::AddToast("Confuser", "Randomized your outfit as you killed someone!", ImVec4(0.f, 1.f, 1.f, 1.f));
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_MurderPlayer (PlayerControl)");
    }
    PlayerControl_MurderPlayer(__this, target, resultFlags, method);

    if (!State.PanicMode && State.ReportOnMurder && (!(__this == *Game::pLocalPlayer || PlayerIsImpostor(GetPlayerData(*Game::pLocalPlayer))) || !State.PreventSelfReport)) {
        PlayerControl_CmdReportDeadBody(*Game::pLocalPlayer, GetPlayerData(target), nullptr);
    }
}

void dPlayerControl_CmdCheckMurder(PlayerControl* __this, PlayerControl* target, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckMurder executed", false);
    if (!State.PanicMode) {
        if (State.DisableKills || (IsHost() && State.GodMode && target == *Game::pLocalPlayer)) return;

        if (IsHost() || !State.SafeMode) {
            if (target->fields.protectedByGuardianId >= 0 && State.BypassAngelProt) {
                // use a batched message for guaranteed killing

                uint8_t gameDataTag = 5, rpcFlag = 2;

                auto writer = MessageWriter_Get(SendOption__Enum::Reliable, NULL);
                MessageWriter_StartMessage(writer, gameDataTag, NULL);
                MessageWriter_WriteInt32(writer, (*Game::pAmongUsClient)->fields._.GameId, NULL);

                MessageWriter_StartMessage(writer, rpcFlag, NULL);
                MessageWriter_WritePacked(writer, (*Game::pLocalPlayer)->fields._.NetId, NULL);
                MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::MurderPlayer, NULL);
                MessageExtensions_WriteNetObject(writer, (InnerNetObject*)target, NULL);
                MessageWriter_WriteInt32(writer, (int32_t)MurderResultFlags__Enum::Succeeded, NULL);
                MessageWriter_EndMessage(writer, NULL);

                MessageWriter_EndMessage(writer, NULL);
                InnerNetClient_SendOrDisconnect((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
                MessageWriter_Recycle(writer, NULL);

                PlayerControl_MurderPlayer(*Game::pLocalPlayer, target, MurderResultFlags__Enum::Succeeded, NULL);
            }
            else
                PlayerControl_RpcMurderPlayer(*Game::pLocalPlayer, target, true, NULL);
        }
        else {
            PlayerControl_CmdCheckMurder(__this, target, NULL);
        }
    }
    else PlayerControl_CmdCheckMurder(__this, target, method);
}

void dPlayerControl_CheckMurder(PlayerControl* __this, PlayerControl* target, MethodInfo* method) {
    // NOTE: This is unused in official Innersloth servers under normal protocol (+0)
    if (!IsHost() || IsInLobby()) {
        if (State.SafeMode && State.Enable_SMAC && State.SMAC_CheckMurder) SMAC_OnCheatDetected(__this, "Abnormal Murder Player");
        return; // Don't send direct murder as non-host or in lobby
    }
    if (IsHost() && State.BattleRoyale && State.DisableHostAnticheat)
        return PlayerControl_RpcMurderPlayer(__this, target, true, NULL); // Force succeed murder in battle royale
    auto pData = GetPlayerData(__this), tData = GetPlayerData(target);
    if (!PlayerIsImpostor(pData)) {
        if (State.SafeMode && State.Enable_SMAC && State.SMAC_CheckMurder) SMAC_OnCheatDetected(__this, "Abnormal Murder Player");
        return; // Don't send direct murder from crewmate
    }
    else {
        /*if (pData->fields.IsDead || tData->fields.IsDead || PlayerIsImpostor(tData)) {
            if (State.SafeMode && State.Enable_SMAC && State.SMAC_CheckMurder) SMAC_OnCheatDetected(__this, "Abnormal Murder Player");
            return; // Don't send direct murder from dead impostor or to dead target or to an impostor
        }*/
        if (target->fields.protectedByGuardianId > 0) {
            return PlayerControl_RpcMurderPlayer(__this, target, false, NULL);
            // Show failed murder
        }
    }
    PlayerControl_CheckMurder(__this, target, method);
}

void dPlayerControl_RpcShapeshift(PlayerControl* __this, PlayerControl* target, bool animate, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcShapeshift executed", false);
    if (!State.PanicMode && __this == *Game::pLocalPlayer) PlayerControl_RpcShapeshift(__this, target, (State.PanicMode ? animate : (!State.AnimationlessShapeshift && animate)), method);
    else PlayerControl_RpcShapeshift(__this, target, animate, method);
}

void dPlayerControl_CmdCheckShapeshift(PlayerControl* __this, PlayerControl* target, bool animate, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckShapeshift executed", false);
    if (!State.PanicMode && !State.SafeMode && __this == *Game::pLocalPlayer) PlayerControl_RpcShapeshift(__this, target, (!State.AnimationlessShapeshift && animate), method);
    else if (IsInGame()) PlayerControl_CmdCheckShapeshift(__this, target, (State.PanicMode ? animate : (!State.AnimationlessShapeshift && animate)), method);
}

void dPlayerControl_CmdCheckRevertShapeshift(PlayerControl* __this, bool animate, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckRevertShapeshift executed", false);
    if (!State.PanicMode && !State.SafeMode && __this == *Game::pLocalPlayer) PlayerControl_RpcShapeshift(__this, __this, (!State.AnimationlessShapeshift && animate), method);
    else if (IsInGame()) PlayerControl_CmdCheckRevertShapeshift(__this, (State.PanicMode ? animate : (!State.AnimationlessShapeshift && animate)), method);
}

/*void dPlayerControl_RpcRevertShapeshift(PlayerControl* __this, bool animate, MethodInfo* method)
{
    try {
        if (__this == *Game::pLocalPlayer && GetPlayerOutfit(GetPlayerData(*Game::pLocalPlayer)) == GetPlayerOutfit(GetPlayerData(*Game::pLocalPlayer), true))
            return;
        if (!animate)
            PlayerControl_RpcShapeshift(__this, __this, false, method);
        if (animate)
            PlayerControl_RpcShapeshift(__this, __this, !State.AnimationlessShapeshift, method); //cuz game kicks u if u shapeshift in the lobby
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_RpcRevertShapeshift (PlayerControl)");
    }
}*/

void dPlayerControl_StartMeeting(PlayerControl* __this, NetworkedPlayerInfo* target, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_StartMeeting executed", false);
    State.BlinkPlayersTab = true;
    try {
        if (!State.PanicMode && IsHost() && (State.DisableMeetings || (State.BattleRoyale || State.TaskSpeedrun))) {
            return;
        }

        if (State.Enable_SMAC && State.SMAC_CheckReport) {
            if (IsInLobby()) {
                SMAC_OnCheatDetected(__this, "Abnormal Meeting");
            }
            if (IsInGame() && ((target != NULL && !target->fields.IsDead) || GameOptions().GetGameMode() == GameModes__Enum::HideNSeek)) {
                SMAC_OnCheatDetected(__this, "Abnormal Meeting");
            }
        }
        synchronized(Replay::replayEventMutex) {
            auto source = GetEventPlayerControl(__this).value();
            auto tgt = GetEventPlayer(target);
            State.liveReplayEvents.emplace_back(std::make_unique<ReportDeadBodyEvent>(source, tgt, PlayerControl_GetTruePosition(__this, NULL), GetTargetPosition(target)));
            State.liveConsoleEvents.emplace_back(std::make_unique<ReportDeadBodyEvent>(source, tgt, PlayerControl_GetTruePosition(__this, NULL), GetTargetPosition(target)));
            
            if (State.ShowConsoleEventsAsToasts &&
                ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_REPORT) &&
                ConsoleGui::IsPlayerFiltered(__this->fields.PlayerId)) {
                std::string toastContent = std::format("{} ({}) {}!",
                    source.playerName, GetColorName(source.colorId),
                    tgt.has_value() ? "reported the dead body of " + tgt->playerName + " (" + GetColorName(tgt->colorId) + ")" :
                    "called a meeting");
                Toasts::AddToast(tgt.has_value() ? "Dead Body Reported" : "Meeting Called", toastContent,
                    tgt.has_value() ? ImVec4(1.f, 0.5f, 0.f, 1.f) : ImVec4(1.f, 1.f, 0, 1.f));
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_StartMeeting (PlayerControl)");
    }
    PlayerControl_StartMeeting(__this, target, method);
}

void dPlayerControl_HandleRpc(PlayerControl* __this, uint8_t callId, MessageReader* reader, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_HandleRpc executed", false);
    int32_t pos = reader->fields._position, head = reader->fields.readHead;
    try {
        if (State.IgnoreRPCs && callId != (uint8_t)RpcCalls__Enum::CheckName && callId != (uint8_t)RpcCalls__Enum::CheckColor && callId != (uint8_t)RpcCalls__Enum::SendChat)
            return;
        HandleRpc(__this, callId, reader);
        SMAC_HandleRpc(__this, callId, reader);
        /*if (!State.PanicMode && IsHost() && State.TournamentMode && !(State.DisableMeetings || (State.BattleRoyale || State.TaskSpeedrun)) && callId == (uint8_t)RpcCalls__Enum::ReportDeadBody) {
            for (auto p : GetAllPlayerControl()) {
                if (p != *Game::pLocalPlayer) {
                    auto playerData = GetPlayerData(p);
                    std::string pointsName = std::format("<size=50%><#0f0>Player ID {}</color></size>\n{}\n<size=50%><#0000>0</color></size>", p->fields.PlayerId,
                        convert_from_string(GetPlayerOutfit(playerData)->fields.PlayerName));
                    auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), __this->fields._.NetId,
                        uint8_t(RpcCalls__Enum::SetName), SendOption__Enum::Reliable, __this->fields._.OwnerId, NULL);
                    MessageWriter_WriteString(writer, convert_to_string(pointsName), NULL);
                    InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
                }
            }
        }*/
        if (Object_1_IsNull((Object_1*)*Game::pShipStatus) &&
                (callId == (uint8_t)RpcCalls__Enum::CloseDoorsOfType || callId == (uint8_t)RpcCalls__Enum::UpdateSystem))
            return;
        if (IsHost() && ((((!State.PanicMode && State.DisableMeetings) || (State.BattleRoyale || State.TaskSpeedrun)) &&
            (callId == (uint8_t)RpcCalls__Enum::ReportDeadBody || callId == (uint8_t)RpcCalls__Enum::StartMeeting)) ||
            ((State.DisableSabotages || (State.BattleRoyale || State.TaskSpeedrun)) &&
                ((callId == (uint8_t)RpcCalls__Enum::CloseDoorsOfType && State.mapType != Settings::MapType::Hq) || callId == (uint8_t)RpcCalls__Enum::UpdateSystem))))
            //we cannot prevent murderplayer because the player will force it
            return;
        if (IsHost() && !State.PanicMode && callId == (uint8_t)RpcCalls__Enum::CloseDoorsOfType &&
            State.DisabledSabotageTypes.count((int)SystemTypes__Enum::Doors))
            return;
        if (!State.GameLoaded && (callId == (uint8_t)RpcCalls__Enum::ReportDeadBody || callId == (uint8_t)RpcCalls__Enum::StartMeeting) &&
            !State.PanicMode && State.AntiExploit_CrashLobbyHost)
            return;
        if (!State.PanicMode && State.DisableKills && callId == (uint8_t)RpcCalls__Enum::CheckMurder) {
            //PlayerControl* target = MessageExtensions_ReadNetObject_1(reader, NULL);
            //PlayerControl_RpcProtectPlayer(*Game::pLocalPlayer, target, GetPlayerOutfit(GetPlayerData(target))->fields.ColorId, NULL);
        }

        if (__this == *Game::pLocalPlayer && callId == (uint8_t)RpcCalls__Enum::UseZipline) {
            if (State.AntiExploit_IsClimbingZipline) State.AntiExploit_IsClimbingZipline = false;
            else if (!State.PanicMode && State.AntiExploit_UnauthorizedZiplines) return;
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_HandleRpc (PlayerControl)");
    }
    reader->fields._position = pos;
    reader->fields.readHead = head;
    PlayerControl_HandleRpc(__this, callId, reader, NULL);
}

void dRenderer_set_enabled(Renderer* __this, bool value, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dRenderer_set_enabled executed", false);
    try {//If we're already rendering it, lets skip checking if we should
        if (!State.PanicMode) {
            if ((IsInGame() || IsInLobby()) && !value && State.ShowGhosts && __this != nullptr)
            {
                Transform* rendererTrans = app::Component_get_transform(reinterpret_cast<app::Component_1*>(__this), NULL);
                if (rendererTrans != NULL)
                {
                    Transform* root = app::Transform_GetRoot(rendererTrans, NULL); // docs say GetRoot never returns NULL, so no need to check it
                    for (auto player : GetAllPlayerControl())
                    {
                        auto playerInfo = GetPlayerData(player);
                        if (player == nullptr || playerInfo == nullptr) break; //This happens sometimes during loading

                        if (playerInfo->fields.IsDead)
                        {
                            // TO-DO:
                            // figure out if a reference to the Renderer component can be gotten, otherwise just use UnityEngine's GetComponentInChildren<T> function
                            // was: player->fields.MyPhysics->fields.rend
                            Transform* playerTrans = app::Component_get_transform(reinterpret_cast<app::Component_1*>(player), NULL);
                            if (playerTrans == NULL) continue;
                            Transform* playerRoot = app::Transform_GetRoot(playerTrans, NULL); // docs say GetRoot never returns NULL, so no need to check it
                            if (root == playerRoot)
                            {
                                value = true;
                            }
                        }
                    }
                }
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in Renderer_set_enabled (PlayerControl)");
    }
    Renderer_set_enabled(__this, value, method);
}

void dGameObject_SetActive(GameObject* __this, bool value, MethodInfo* method)
{
    if (State.ShowHookLogs) Log.HookDebug("Hook dGameObject_SetActive executed", false);
    try {
        if (!State.PanicMode && (IsInGame() || IsInLobby()) && !value) {
            //If we're already rendering it, lets skip checking if we should
            for (auto player : GetAllPlayerControl()) {
                if (!player) continue;
                auto playerInfo = GetPlayerData(player);
                if (!playerInfo || !player->fields.cosmetics || !player->fields.visibilityItems) break; //This happens sometimes during loading
                if (((playerInfo->fields.IsDead && State.ShowGhosts) || (!playerInfo->fields.IsDead && player->fields.shouldAppearInvisible && State.ShowPhantoms)) ||
                    (!playerInfo->fields.IsDead && State.RevealRoles))
                {
                    auto nameObject = Component_get_gameObject((Component_1*)player->fields.cosmetics->fields.nameText, NULL);
                    if (nameObject == __this) {
                        value = true;
                        break;
                    }
                }
                else if ((playerInfo->fields.IsDead || (!playerInfo->fields.IsDead && player->fields.shouldAppearInvisible))
                    && !State.RevealRoles) {
                    auto nameObject = Component_get_gameObject((Component_1*)player->fields.cosmetics->fields.nameText, NULL);
                    if (nameObject == __this) {
                        value = false;
                        break;
                    }
                }
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in GameObject_SetActive (PlayerControl)");
    }
    GameObject_SetActive(__this, value, method);
}

void dPlayerControl_CmdReportDeadBody(PlayerControl* __this, NetworkedPlayerInfo* target, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdReportDeadBody executed", false);
    try {
        if (!State.PanicMode && IsHost() && (State.DisableMeetings || (State.BattleRoyale || State.TaskSpeedrun))) {
            return;
        }
    }
    catch (...) {
        Log.Debug("Exception occurred in CmdReportDeadBody (PlayerControl)");
    }
    PlayerControl_CmdReportDeadBody(__this, target, method);
}

void dPlayerControl_RpcStartMeeting(PlayerControl* __this, NetworkedPlayerInfo* target, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcStartMeeting executed", false);
    try {
        if (!State.PanicMode && IsHost() && (State.DisableMeetings || (State.BattleRoyale || State.TaskSpeedrun))) {
            return;
        }
    }
    catch (...) {
        Log.Debug("Exception occurred in PlayerControl_RpcStartMeeting (PlayerControl)");
    }
    PlayerControl_RpcStartMeeting(__this, target, method);
}

void dPlayerControl_Shapeshift(PlayerControl* __this, PlayerControl* target, bool animate, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_Shapeshift executed", false);
    try {
        synchronized(Replay::replayEventMutex) {
            auto source = GetEventPlayerControl(__this).value();
            auto tgt = GetEventPlayerControl(target).value();
            State.liveReplayEvents.emplace_back(std::make_unique<ShapeShiftEvent>(source, tgt));
            State.liveConsoleEvents.emplace_back(std::make_unique<ShapeShiftEvent>(source, tgt));

            if (State.ShowConsoleEventsAsToasts &&
                ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_SHAPESHIFT) &&
                ConsoleGui::IsPlayerFiltered(__this->fields.PlayerId)) {
                bool isShifting = __this != target;

                std::string toastContent = std::format("{} ({}) {}!",
                    source.playerName, GetColorName(source.colorId),
                    isShifting ? "shapeshifted into " + tgt.playerName + " (" + GetColorName(tgt.colorId) + ")" :
                    "unshifted");
                Toasts::AddToast(isShifting ? "Player Shapeshifted" : "Player Unshifted", toastContent, ImVec4(1.f, 0.5f, 0.f, 1.f));
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_Shapeshift (PlayerControl)");
    }
    PlayerControl_Shapeshift(__this, target, animate, method);
}

void dPlayerControl_ProtectPlayer(PlayerControl* __this, PlayerControl* target, int32_t colorId, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_ProtectPlayer executed", false);
    try {
        if (SYNCHRONIZED(Replay::replayEventMutex); target != nullptr) {
            auto source = GetEventPlayerControl(__this).value();
            auto tgt = GetEventPlayerControl(target).value();
            State.liveReplayEvents.emplace_back(std::make_unique<ProtectPlayerEvent>(source, tgt));
            State.liveConsoleEvents.emplace_back(std::make_unique<ProtectPlayerEvent>(source, tgt));

            if (State.ShowConsoleEventsAsToasts &&
                ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_PROTECTPLAYER) &&
                ConsoleGui::IsPlayerFiltered(__this->fields.PlayerId)) {
                std::string toastContent = std::format("{} ({}) protected {} ({})!",
                    source.playerName, GetColorName(source.colorId),
                    tgt.playerName, GetColorName(tgt.colorId));
                Toasts::AddToast("Player Protected", toastContent, ImVec4(0.1f, 0.75f, 0.75f, 1.f));
            }
        }
        /*else {
            SMAC_OnCheatDetected(__this, "Overloading");
            return;
        }*/
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_ProtectPlayer (PlayerControl)");
    }
    PlayerControl_ProtectPlayer(__this, target, colorId, method);
}

void dPlayerControl_TurnOnProtection(PlayerControl* __this, bool visible, int32_t colorId, int32_t guardianPlayerId, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_TurnOnProtection executed", false);
    try {
        app::PlayerControl_TurnOnProtection(__this, visible || State.ShowProtections, colorId, guardianPlayerId, method);
        std::pair pair{ colorId, app::Time_get_time(nullptr) };
        synchronized(State.protectMutex) {
            State.protectMonitor[__this->fields.PlayerId] = pair;
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in PlayerControl_TurnOnProtection (PlayerControl)");
        app::PlayerControl_TurnOnProtection(__this, visible, colorId, guardianPlayerId, method);
    }
}

void dPlayerControl_RemoveProtection(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RemoveProtection executed", false);
    try {
        State.protectMonitor.erase(__this->fields.PlayerId);
    }
    catch (...) {
        Log.Debug("Exception occurred in PlayerControl_RemoveProtection (PlayerControl)");
    }
    PlayerControl_RemoveProtection(__this, method);
}

PlayerControl* getValidKillTarget() {
    if (*Game::pLocalPlayer == NULL || IsInLobby() || GetPlayerData(*Game::pLocalPlayer) == NULL)
        return NULL;

    bool amImpostor = PlayerIsImpostor(GetPlayerData(*Game::pLocalPlayer));
    bool amDead = GetPlayerData(*Game::pLocalPlayer)->fields.IsDead;

    if (State.PanicMode && !amImpostor) return NULL;
    if (amDead) return NULL;
    if ((*Game::pLocalPlayer)->fields.invisibilityAlpha < 1.f && GetPlayerData(*Game::pLocalPlayer)->fields.RoleType == RoleTypes__Enum::Phantom &&
        (!((IsHost() || !State.SafeMode) && (State.KillInVanish || State.Firework)) || State.PanicMode)) return NULL;
    if (!(State.UnlockKillButton && (IsHost() || !State.SafeMode)) && !amImpostor) return NULL;
    if (!(*Game::pLocalPlayer)->fields.moveable) return NULL;

    PlayerControl* result = NULL;

    float defaultKillDist = 2.5f;
    if (!State.PanicMode && State.ModifyKillDistance) defaultKillDist = State.KillDistance;
    else {
        int32_t killDistSetting = GameOptions().HasOptions() ? GameOptions().GetInt(Int32OptionNames__Enum::KillDistance) : 1;
        switch (killDistSetting) {
        case 0:
            defaultKillDist = 1.f;
            break; //short
        case 1:
            defaultKillDist = 1.8f;
            break; //medium
        case 2:
            defaultKillDist = 2.5f;
            break; //long
        }
    }
    float maxDist = (!State.PanicMode && State.InfiniteKillRange) ? FLT_MAX : defaultKillDist; //medium kill distance is 1.8
    auto localPos = GetTrueAdjustedPosition(*Game::pLocalPlayer);

    for (auto pc : GetAllPlayerControl()) {
        if (pc == NULL || pc == *Game::pLocalPlayer || GetPlayerData(pc) == NULL) continue; // don't kill yourself

        auto pData = GetPlayerData(pc);
        if (pc->fields.inVent && !((IsHost() || !State.SafeMode) && State.ShowPlayersInVents) ) continue; // don't kill people in vents if you can't see them
        if (pData->fields.IsDead) continue; // don't kill ghosts
        if (PlayerIsImpostor(pData) && (State.PanicMode || !State.KillImpostors)) continue; // don't kill impostors

        float currentDist = GetDistanceBetweenPoints_Unity(GetTrueAdjustedPosition(pc), localPos);
        if (currentDist < maxDist) {
            result = pc;
            maxDist = currentDist;
        }
    }

    return result;
}

void dKillButton_SetTarget(KillButton* __this, PlayerControl* target, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dKillButton_SetTarget executed", false);
    auto result = getValidKillTarget();
    KillButton_SetTarget(__this, result, method);
}

void dKillButton_DoClick(KillButton* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dKillButton_DoClick executed", false);
    if (State.UnlockKillButton && !PlayerIsImpostor(GetPlayerData(*Game::pLocalPlayer)))
        __this->fields._.isCoolingDown = false;
    // as crewmate, isCoolingDown is set to true for some reason
    // this does have the side effect of giving us zero kill cooldown,
    // but who really cares, you're going to kill again anyway!
    KillButton_DoClick(__this, method);
}

PlayerControl* dImpostorRole_FindClosestTarget(ImpostorRole* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dImpostorRole_FindClosestTarget executed", false);

    return ImpostorRole_FindClosestTarget(__this, method);
}

float dConsole_CanUse(Console* __this, NetworkedPlayerInfo* pc, bool* canUse, bool* couldUse, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dConsole_CanUse executed", false);
    try {
        if (!State.PanicMode) {
            std::vector<int> sabotageTaskIds = { 0, 1, 2 }; //don't prevent impostor from fixing sabotages
            if (State.DoTasksAsImpostor || !PlayerIsImpostor(GetPlayerData(*Game::pLocalPlayer)))
                __this->fields.AllowImpostor = true;
            else if (std::find(sabotageTaskIds.begin(), sabotageTaskIds.end(), __this->fields.ConsoleId) == sabotageTaskIds.end())
                __this->fields.AllowImpostor = false;
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in Console_CanUse (PlayerControl)");
    }
    return Console_CanUse(__this, pc, canUse, couldUse, method);
}

void* dPlayerControl_CoSetRole(PlayerControl* __this, RoleTypes__Enum role, bool canOverride, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CoSetRole executed", false);
    if (__this == *Game::pLocalPlayer) State.RealRole = role;
    State.MIG_ThemeChanged = true; // update player roles live on the MatchInfoGuide
    if (!IsInMultiplayerGame() || __this != *Game::pLocalPlayer || !State.AutoFakeRole) {
        return PlayerControl_CoSetRole(__this, role, canOverride, method);
    }
    bool hasAlreadySetRole = role == RoleTypes__Enum::GuardianAngel || role == RoleTypes__Enum::CrewmateGhost || role == RoleTypes__Enum::ImpostorGhost;
    bool roleAllowed = false;
    switch (State.FakeRoleId) {
    case (int)RoleTypes__Enum::Crewmate:
    case (int)RoleTypes__Enum::Engineer:
    case (int)RoleTypes__Enum::Scientist:
    case (int)RoleTypes__Enum::Noisemaker:
    case (int)RoleTypes__Enum::Tracker:
    case (int)RoleTypes__Enum::Detective:
    case (int)RoleTypes__Enum::CrewmateGhost:
    case (int)RoleTypes__Enum::ImpostorGhost:
    case (int)RoleTypes__Enum::GuardianAngel:
        roleAllowed = true;
        break;
    case (int)RoleTypes__Enum::Impostor:
        if ((!IsHost() && State.SafeMode) || State.RealRole != RoleTypes__Enum::Impostor || State.RealRole != RoleTypes__Enum::Shapeshifter || State.RealRole != RoleTypes__Enum::Phantom || State.RealRole != RoleTypes__Enum::Viper) {
            roleAllowed = false;
            break;
        }
        roleAllowed = true;
        break;
    case (int)RoleTypes__Enum::Shapeshifter:
        if (State.RealRole != RoleTypes__Enum::Shapeshifter) {
            roleAllowed = false;
            break;
        }
        roleAllowed = true;
        break;
    case (int)RoleTypes__Enum::Phantom:
        if (State.RealRole != RoleTypes__Enum::Phantom) {
            roleAllowed = false;
            break;
        }
        roleAllowed = true;
        break;
    case (int)RoleTypes__Enum::Viper:
        if (State.RealRole != RoleTypes__Enum::Viper) {
            roleAllowed = false;
            break;
        }
        roleAllowed = true;
        break;
    default:
        roleAllowed = false;
        break;
    }
    if (State.AutoFakeRole && !hasAlreadySetRole && roleAllowed) {
        role = (RoleTypes__Enum)State.FakeRoleId;
    }
    return PlayerControl_CoSetRole(__this, role, canOverride, method);
}

void dNetworkedPlayerInfo_Serialize(NetworkedPlayerInfo* __this, MessageWriter* writer, bool initialState, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dNetworkedPlayerInfo_Serialize executed", false);
    if (GetPlayerData(*Game::pLocalPlayer) == __this) {
        if (State.SpoofFriendCode) __this->fields.FriendCode = convert_to_string(State.FakeFriendCode);
    }
    NetworkedPlayerInfo_Serialize(__this, writer, initialState, NULL);
}

void dNetworkedPlayerInfo_Deserialize(NetworkedPlayerInfo* __this, MessageReader* reader, bool initialState, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dNetworkedPlayerInfo_Deserialize executed", false);

    NetworkedPlayerInfo_Deserialize(__this, reader, initialState, NULL);
}

void dPlayerControl_CmdCheckVanish(PlayerControl* __this, float maxDuration, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckVanish executed", false);
    if ((IsHost() || !State.SafeMode) && __this == *Game::pLocalPlayer) {
        // the StartVanish rpc has more lenient anticheat checks as compared to CheckVanish, which allows us to vanish without cooldown, and even in the lobby
        // CheckVanish is used to show the vanishing animation to ourselves as well
        PlayerControl_CheckVanish(__this, NULL);
        return;
    }
    PlayerControl_CmdCheckVanish(__this, maxDuration, method);
}

void dPlayerControl_CmdCheckAppear(PlayerControl* __this, bool shouldAnimate, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckAppear executed", false);
    if ((IsHost() || !State.SafeMode) && __this == *Game::pLocalPlayer) {
        // the StartAppear rpc has more lenient anticheat checks as compared to CheckAppear, which allows us to appear without cooldown, and even in the lobby
        // CheckAppear is used to show the appearing animation to ourselves as well
        PlayerControl_CheckAppear(__this, shouldAnimate, NULL);
        return;
    }
    PlayerControl_CmdCheckAppear(__this, shouldAnimate, method);
}

/*void dPlayerControl_SetInvisibility(PlayerControl* __this, bool isActive, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_SetInvisibility executed", false);
    if (!State.PanicMode && State.ShowPhantoms) {
        bool wasDead = false;
        auto local = GetPlayerData(*Game::pLocalPlayer);
        if (__this != NULL && local != NULL && !local->fields.IsDead) {
            local->fields.IsDead = true;
            wasDead = true;
        }
        synchronized(Replay::replayEventMutex) {
            State.liveReplayEvents.emplace_back(std::make_unique<PhantomEvent>(GetEventPlayerControl(__this).value(),
                isActive ? PHANTOM_ACTIONS::PHANTOM_VANISH : PHANTOM_ACTIONS::PHANTOM_APPEAR));
        }
        PlayerControl_SetInvisibility(__this, isActive, method);
        if (wasDead) {
            local->fields.IsDead = false;
        }
        return;
    }

    PlayerControl_SetInvisibility(__this, isActive, method);
}*/

void dPlayerControl_SetRoleInvisibility(PlayerControl* __this, bool isActive, bool shouldAnimate, bool playFullAnimation, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_SetRoleInvisibility executed", false);
    /*if (!State.PanicMode && State.ShowPhantoms) {
        bool wasDead = false;
        auto local = GetPlayerData(*Game::pLocalPlayer);
        if (__this != NULL && local != NULL && !local->fields.IsDead) {
            local->fields.IsDead = true;
            wasDead = true;
        }
        synchronized(Replay::replayEventMutex) {
            State.liveReplayEvents.emplace_back(std::make_unique<PhantomEvent>(GetEventPlayerControl(__this).value(),
                isActive ? PHANTOM_ACTIONS::PHANTOM_VANISH : PHANTOM_ACTIONS::PHANTOM_APPEAR));
        }
        PlayerControl_SetInvisibility(__this, isActive, method);
        if (wasDead) {
            local->fields.IsDead = false;
        }
        return;
    }*/
    synchronized(Replay::replayEventMutex) {
        auto source = GetEventPlayerControl(__this).value();
        auto action = isActive ? PHANTOM_ACTIONS::PHANTOM_VANISH : PHANTOM_ACTIONS::PHANTOM_APPEAR;
        State.liveReplayEvents.emplace_back(std::make_unique<PhantomEvent>(source, action));
        State.liveConsoleEvents.emplace_back(std::make_unique<PhantomEvent>(source, action));

        if (State.ShowConsoleEventsAsToasts &&
            ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_PHANTOM) &&
            ConsoleGui::IsPlayerFiltered(__this->fields.PlayerId)) {
            std::string toastContent = std::format("{} ({}) {}!",
                source.playerName, GetColorName(source.colorId),
                isActive ? "vanished" : "appeared");
            Toasts::AddToast(isActive ? "Player Vanished" : "Player Appeared", toastContent,
                isActive ? ImVec4(1.f, 0.f, 0.f, 1.f) : ImVec4(0.f, 1.f, 0.f, 1.f));
        }
    }
    auto pData = GetPlayerData(__this);

    auto it = std::find(State.vanishedPlayers.begin(), State.vanishedPlayers.end(), __this->fields.PlayerId);

    if (pData != NULL && pData->fields.RoleType == RoleTypes__Enum::Phantom && isActive) {
        if (it == State.vanishedPlayers.end()) State.vanishedPlayers.push_back(__this->fields.PlayerId);
    }
    else {
        if (it != State.vanishedPlayers.end()) State.vanishedPlayers.erase(it);
    }

    PlayerControl_SetRoleInvisibility(__this, isActive, shouldAnimate, playFullAnimation, method);
}

void dPlayerControl_CmdCheckProtect(PlayerControl* __this, PlayerControl* target, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckProtect executed", false);
    if (!State.PanicMode && IsInGame()) {
        if (IsHost() && IsInGame())
            PlayerControl_RpcProtectPlayer(__this, target, GetPlayerOutfit(GetPlayerData(__this))->fields.ColorId, NULL);
        else
            PlayerControl_CmdCheckProtect(__this, target, method);
    }
    else if (IsInGame()) PlayerControl_CmdCheckProtect(__this, target, method);
}

void dPlayerControl_SetLevel(PlayerControl* __this, uint32_t level, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_SetLevel executed", false);

    uint32_t playerLevel = level + 1;

    if (State.SMAC_CheckLevel && (IsInGame() ||
        ((State.SMAC_HighLevel != 0 && playerLevel >= (uint32_t)State.SMAC_HighLevel) || (State.SMAC_LowLevel != 0 && playerLevel <= (uint32_t)State.SMAC_LowLevel)))) {
        SMAC_OnCheatDetected(__this, "Abnormal Level");
    }

    if (__this != *Game::pLocalPlayer && level > 2147483647) level = 2147483647; //anti level 0 exploit

    PlayerControl_SetLevel(__this, level, method);
}

PlayerBodyTypes__Enum dHideAndSeekManager_GetBodyType(HideAndSeekManager* __this, PlayerControl* player, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dHideAndSeekManager_GetBodyType executed", false);
    if (!State.PanicMode && State.ChangeBodyType) {
        bool isImpostor = PlayerIsImpostor(GetPlayerData(player));
        switch (State.BodyType) {
        case 0:
            return isImpostor ? PlayerBodyTypes__Enum::Seeker : PlayerBodyTypes__Enum::Normal;
        case 1:
            return isImpostor ? PlayerBodyTypes__Enum::Seeker : PlayerBodyTypes__Enum::Horse;
        case 2:
            return isImpostor ? PlayerBodyTypes__Enum::LongSeeker : PlayerBodyTypes__Enum::Long;
        default:
            return isImpostor ? PlayerBodyTypes__Enum::Seeker : PlayerBodyTypes__Enum::Normal;
        }
    }
    return HideAndSeekManager_GetBodyType(__this, player, method);
}

PlayerBodyTypes__Enum dNormalGameManager_GetBodyType(NormalGameManager* __this, PlayerControl* player, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dNormalGameManager_GetBodyType executed", false);
    if (!State.PanicMode && State.ChangeBodyType) {
        switch (State.BodyType) {
        case 0:
            return PlayerBodyTypes__Enum::Normal;
        case 1:
            return PlayerBodyTypes__Enum::Horse;
        case 2:
            return PlayerBodyTypes__Enum::Long;
        }
    }
    return NormalGameManager_GetBodyType(__this, player, method);
}

float dPlayerControl_get_CalculatedAlpha(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_get_CalculatedAlpha executed", false);
    return PlayerControl_get_CalculatedAlpha(__this, method);
}

bool dPlayerControl_get_Visible(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_get_Visible executed", false);
    return PlayerControl_get_Visible(__this, method);
}

bool dPlayerControl_IsFlashlightEnabled(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_IsFlashlightEnabled executed", false);
    if (!State.PanicMode && State.MaxVision) return false;
    return PlayerControl_IsFlashlightEnabled(__this, method);
}

void dPlayerControl_OnDestroy(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_OnDestroy executed", false);
    State.BlinkPlayersTab = true;
    PlayerControl_OnDestroy(__this, method);
}

void dBanMenu_Select(BanMenu* __this, int32_t clientId, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dBanMenu_Select executed", false);
    BanMenu_Select(__this, clientId, method);
}

void dPlayerControl_RpcPlayAnimation(PlayerControl* __this, uint8_t animType, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcPlayAnimation executed", false);
    bool visualsOn = GameOptions().GetBool(BoolOptionNames__Enum::VisualTasks, false);
    if (!State.PanicMode && State.BypassVisualTasks && !visualsOn) {
        PlayerControl_PlayAnimation(__this, animType, NULL);
        auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), __this->fields._.NetId, uint8_t(RpcCalls__Enum::PlayAnimation), SendOption__Enum::Reliable, -1, NULL);
        MessageWriter_WriteByte(writer, animType, NULL);
        InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
        return;
    }
    PlayerControl_RpcPlayAnimation(__this, animType, method);
}

void dPlayerControl_RpcSetScanner(PlayerControl* __this, bool value, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcSetScanner executed", false);
    bool visualsOn = GameOptions().GetBool(BoolOptionNames__Enum::VisualTasks, false);
    if (((!State.PanicMode && State.BypassVisualTasks) || !value) && !visualsOn) {
        __this->fields.scannerCount++;
        PlayerControl_SetScanner(*Game::pLocalPlayer, value, __this->fields.scannerCount);
        auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), __this->fields._.NetId,
            uint8_t(RpcCalls__Enum::SetScanner), SendOption__Enum::Reliable, -1, NULL);
        MessageWriter_WriteBoolean(writer, value, NULL);
        MessageWriter_WriteByte(writer, __this->fields.scannerCount, NULL);
        InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
        return;
    }
    PlayerControl_RpcSetScanner(__this, value, method);
}

void dPlayerControl_RpcSetRole(PlayerControl* __this, RoleTypes__Enum roleType, bool canOverrideRole, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcSetRole executed", false);
    if (IsHost() && State.GodMode && __this == *Game::pLocalPlayer &&
        (roleType == RoleTypes__Enum::CrewmateGhost || roleType == RoleTypes__Enum::GuardianAngel || roleType == RoleTypes__Enum::ImpostorGhost)) return;
    PlayerControl_RpcSetRole(__this, roleType, canOverrideRole, method);
}

void* dPlayerControl_Start(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_Start executed", false);
    auto ret = PlayerControl_Start(__this, method);
    return ret;
}

void dViperDeadBody_FixedUpdate(ViperDeadBody* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dViperDeadBody_FixedUpdate executed", false);
    ViperDeadBody_FixedUpdate(__this, method);
    if ((!__this->fields.victimDissolving && __this->fields.dissolveStage == 2) || __this->fields.maxDissolveTime <= 0.f) {
        auto it = std::find(State.validDeadBodyIds.begin(), State.validDeadBodyIds.end(), __this->fields.myController->fields.PlayerId);
        if (it != State.validDeadBodyIds.end())
            State.validDeadBodyIds.erase(it);
    }
}

void dPlayerControl_RpcSetNamePlate(PlayerControl* __this, String* namePlateId, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcSetNamePlate executed", false);
    // if a nameplate isn't set by us, previously joined clients think that our data hasn't fully loaded in
    // reference: PlayerControl.Start
    // this leads to the 30 second timeout triggering, kicking all previously joined players for a "network error"
    if (!State.PanicMode && State.Overflow) {
        State.OverflowTimer = 30.f;
        State.OverflowCachedNamePlate = convert_from_string(namePlateId);
        return;
    }
    PlayerControl_RpcSetNamePlate(__this, namePlateId, method);
}

void dPlayerControl_Die(PlayerControl* __this, int32_t reason, bool assignGhostRole, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_Die executed", false);
    PlayerControl_Die(__this, reason, assignGhostRole, method);
    State.MIG_ThemeChanged = true;
    // when someone is exiled, their role is set with RoleManager_SetRole, which is inlined
}

void dPlayerControl_SetKillTimer(PlayerControl* __this, float time, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_SetKillTimer executed", false);

    if (__this == *Game::pLocalPlayer && !State.PanicMode &&
        (IsHost() || !State.SafeMode) && State.Impostor_NoKillCooldown)
        time = 0.f;

    PlayerControl_SetKillTimer(__this, time, method);
}

void dPlayerControl_CheckColor(PlayerControl* __this, uint8_t bodyColor, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CheckColor executed", false);

    if (State.PanicMode || !State.AllowPreferredColor) {
        PlayerControl_CheckColor(__this, bodyColor, method);
        return;
    }

    PlayerControl_RpcSetColor(__this, bodyColor, NULL);
}

void dPlayerControl_CmdCheckUseZipline(PlayerControl* __this, PlayerControl* target, ZiplineBehaviour* ziplineBehaviour, bool fromTop, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_CmdCheckUseZipline executed", false);
    PlayerControl_CmdCheckUseZipline(__this, target, ziplineBehaviour, fromTop, method);

    if (__this == *Game::pLocalPlayer && target == *Game::pLocalPlayer)
        State.AntiExploit_IsClimbingZipline = true;
}

void dPlayerControl_RawSetOutfit(PlayerControl* __this, NetworkedPlayerInfo_PlayerOutfit* newOutfit, PlayerOutfitType__Enum type, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RawSetOutfit executed", false);
    PlayerControl_RawSetOutfit(__this, newOutfit, type, method);
    UpdateDisguiseOutfit(__this);
}

void dPlayerControl_RpcSetStartCounter(PlayerControl* __this, int32_t secondsLeft, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_RpcSetStartCounter executed", false);

    bool LocalInLobby = (*Game::pAmongUsClient)->fields._.NetworkMode == NetworkModes__Enum::LocalGame && (*Game::pAmongUsClient)->fields._.GameState == InnerNetClient_GameStates__Enum::Joined;
    if (State.SafeMode && !LocalInLobby) {
        // vanilla lobbies don't let you go above 5 for start cooldown, and -1 is used to cancel the start cooldown

        if (secondsLeft < -1) secondsLeft = -1;
        if (secondsLeft > 5) secondsLeft = (secondsLeft - 1) % 5 + 1;
        // make the start counter loop between 5 and 1 for other players
    }

    PlayerControl_RpcSetStartCounter(__this, secondsLeft, method);
}

bool dPlayerControl_get_IsKillTimerEnabled(PlayerControl* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerControl_get_IsKillTimerEnabled executed", false);
    return PlayerControl_get_IsKillTimerEnabled(__this, method);
}
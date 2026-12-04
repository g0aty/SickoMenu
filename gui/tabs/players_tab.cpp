#include "pch-il2cpp.h"
#include "players_tab.h"
#include "game.h"
#include "state.hpp"
#include "toasts.hpp"
#include "utility.h"
#include "gui-helpers.hpp"
#include <future>
#include <_hooks.h>
#include <unordered_map>

namespace PlayersTab {
    int framesPassed = -1;
    Vector2 previousPlayerPosition;
    static std::string forcedName = "";
    static int forcedColor = 0;

    enum Groups {
        Player,
        Trolling,
        Info,
    };

    static bool openPlayer = true;
    static bool openTrolling = false;
    static bool openInfo = false;

    static bool selectingShiftingToPlayer = false;
    static bool selectingTurningToPlayer = false;
    static std::vector<Game::PlayerId> playersToShift = {};
    static std::string playerToShiftName = "";

    void CloseOtherGroups(Groups group) {
        openPlayer = group == Groups::Player;
        openTrolling = group == Groups::Trolling;
        openInfo = group == Groups::Info;
    }

    void OpenSubGroup(const std::string& name) {
        if (name == "Player") CloseOtherGroups(Groups::Player);
        else if (name == "Trolling") CloseOtherGroups(Groups::Trolling);
        else if (name == "Info" && (IsInMultiplayerGame() || IsInLobby())) CloseOtherGroups(Groups::Info);
    }

    bool ShouldUsePlayerPicker() {
        return selectingShiftingToPlayer || selectingTurningToPlayer;
    }

    std::string GetPlayerPickerDetails() {
        if (selectingShiftingToPlayer) {
            return playerToShiftName.empty() ?
                std::format("Select a player to shift {} players to...", playersToShift.size()) :
                "Select a player to shift " + playerToShiftName + " to...";
        }

        if (selectingTurningToPlayer) {
            return playerToShiftName.empty() ?
                std::format("Select a player to turn {} players into...", playersToShift.size()) :
                "Select a player to turn " + playerToShiftName + " into...";
        }

        return "";
    }

    struct CachedPlayerData {
        PlayerControl* controlPtr = nullptr;
        std::string nameRaw;
        std::string nameClean;
        std::string friendCode;
        std::string puid;
        std::string platform;
        std::string platformName;
        uint64_t psnId = 0;
        uint64_t xboxId = 0;

        std::string finalDisplayName;
        ImVec4 finalColor;
        std::string selectableId;
        std::string colorButtonId;
        int lastUpdateFrame = 0;
        bool isCached = false;
    };

    static std::unordered_map<uint8_t, CachedPlayerData> g_PlayerCache;
    static int g_FrameCounter = 0;

    const int CACHE_UPDATE_FREQ_NORMAL = 60;
    const int CACHE_UPDATE_FREQ_MEETING = 180;

    bool showHiddenInfo = false;

    void ClearCache() {
        g_PlayerCache.clear();
    }

    std::string GetPlatformString(PlayerControl* playerCtrl, app::ClientData* client, uint64_t& outPsn, uint64_t& outXbox, std::string& platformName) {
        if (client == NULL || client->fields.PlatformData == NULL || playerCtrl->fields._.OwnerId != client->fields.Id) {
            return "Unknown (Unknown)";
        }

        auto platform = client->fields.PlatformData->fields.Platform;

        if (client->fields.Character == *Game::pLocalPlayer && State.SpoofPlatform) {
            if (State.FakePlatform == 11) platform = (Platforms__Enum)112; // starlight
            else platform = Platforms__Enum(State.FakePlatform + 1); //fix incorrect platform showing for yourself

            outPsn = State.FakePlatform == (int)Platforms__Enum::Playstation ? State.FakePsnId : 0;
            outXbox = State.FakePlatform == (int)Platforms__Enum::Xbox || State.FakePlatform == (int)Platforms__Enum::StandaloneWin10 ?
                State.FakeXboxId : 0;
            platformName = State.SpoofPlName ? State.FakePlName : "TESTNAME";
        }
        else {
            outPsn = client->fields.PlatformData->fields.PsnPlatformId;
            outXbox = client->fields.PlatformData->fields.XboxPlatformId;
            platformName = convert_from_string(client->fields.PlatformData->fields.PlatformName);
        }

        // By default, all players have "TESTNAME", except Switch/PlayStation/XBOX (using account names)
        return GetPlatformName(platform, true);
    }

    void Render() {
        g_FrameCounter++;

        if ((IsInGame() || IsInLobby())) {
            ColorMapping FAKEROLE_NAMES_COLOR[] = {
                {"Crewmate",		State.CrewmateColor},
                {"Impostor",		State.ImpostorColor},
                {"Scientist",		State.ScientistColor},
                {"Engineer",		State.EngineerColor},
                {"Guardian Angel",	State.GuardianAngelColor},
                {"Shapeshifter",	State.ShapeshifterColor},
                {"Crewmate Ghost",  State.CrewmateGhostColor},
                {"Impostor Ghost",	State.ImpostorGhostColor},
                {"Noisemaker",		State.NoisemakerColor},
                {"Phantom",			State.PhantomColor},
                {"Tracker",			State.TrackerColor},
                {"Detective",		State.DetectiveColor},
                {"Viper",			State.ViperColor},
                {"Judge",           State.JudgeColor},
                {"Influencer",      State.InfluencerColor},
            }; // needs to be updated every render

            ColorMapping GHOSTROLE_NAMES_COLOR[] = {
                {"Guardian Angel",	State.GuardianAngelColor},
                {"Crewmate Ghost",  State.CrewmateGhostColor},
                {"Impostor Ghost",	State.ImpostorGhostColor},
                {"Influencer",	    State.InfluencerColor},

            }; // this too

            ImGui::SameLine(100 * State.dpiScale);
            ImGui::BeginChild("players#list", ImVec2(200, 0) * State.dpiScale, true, ImGuiWindowFlags_NoBackground);

            if (!State.selectedPlayer.has_value() || State.selectedPlayer.validate().is_Disconnected()) {
                State.selectedPlayer = {};
            }

            if (!State.PendingRejoinTargetFC.empty() && State.PendingRejoinReady) {
                for (auto pc : GetAllPlayerControl()) {
                    if (pc == nullptr) continue;
                    auto pd = GetPlayerData(pc);
                    if (pd == nullptr || pd->fields.Disconnected) continue;
                    std::string fc = convert_from_string(pd->fields.FriendCode);
                    std::string name = convert_from_string(NetworkedPlayerInfo_get_PlayerName(pd, nullptr));
                    if (fc == State.PendingRejoinTargetFC || name == State.PendingRejoinTargetFC) {
                        State.selectedPlayer = PlayerSelection(pc);
                        State.selectedPlayers = { pd->fields.PlayerId };
                        State.PendingRejoinTargetFC = "";
                        State.PendingRejoinReady = false;
                        break;
                    }
                }
            }

            if ((selectingShiftingToPlayer || selectingTurningToPlayer) && !((IsHost() && IsInGame()) || !State.SafeMode)) {
                selectingShiftingToPlayer = false;
                selectingTurningToPlayer = false;
                playersToShift = {};
                playerToShiftName = "";
            }

            if (playersToShift.size() != 0) {
                std::vector<Game::PlayerId> newPlayersToShift = {};
                std::string pName = "";

                for (auto pId : playersToShift) {
                    auto pc = GetPlayerControlById(pId);
                    if (pc == NULL) continue;

                    auto outfit = GetPlayerOutfit(GetPlayerData(pc));
                    if (outfit != NULL) {
                        pName = convert_from_string(outfit->fields.PlayerName);
                        newPlayersToShift.push_back(pId);
                    }
                }

                if (newPlayersToShift.size() == 1) playerToShiftName = pName;
                playersToShift = newPlayersToShift;
            }

            auto selectedPlayer = State.selectedPlayer.validate();
            bool shouldEndListBox = ImGui::ListBoxHeader("###players#list", ImVec2(200, 230) * State.dpiScale);
            auto localData = GetPlayerData(*Game::pLocalPlayer);

            State.currentPlayers.clear();
            std::vector<uint8_t> activeIds;

            auto allControllers = GetAllPlayerControl();
            for (auto playerCtrl : allControllers) {
                if (playerCtrl == NULL) continue;
                auto playerData = GetPlayerData(playerCtrl);
                if (playerData == NULL || playerData->fields.Disconnected) continue;

                uint8_t pid = playerData->fields.PlayerId;
                State.currentPlayers.insert(pid);
                activeIds.push_back(pid);

                CachedPlayerData& cache = g_PlayerCache[pid];

                if (cache.controlPtr != playerCtrl) {
                    cache = CachedPlayerData();
                    cache.controlPtr = playerCtrl;
                    cache.isCached = false;
                }

                int updateFrequency = State.InMeeting ? CACHE_UPDATE_FREQ_MEETING : CACHE_UPDATE_FREQ_NORMAL;

                bool needsUpdate = !cache.isCached || ((g_FrameCounter - cache.lastUpdateFrame) > updateFrequency);

                if (needsUpdate) {
                    app::NetworkedPlayerInfo_PlayerOutfit* outfit = GetPlayerOutfit(playerData);

                    if (outfit) {
                        cache.nameRaw = convert_from_string(NetworkedPlayerInfo_get_PlayerName(playerData, nullptr));
                        cache.nameClean = RemoveHtmlTags(cache.nameRaw);
                        cache.friendCode = convert_from_string(playerData->fields.FriendCode);
                        cache.puid = convert_from_string(playerData->fields.Puid);

                        app::ClientData* client = (app::ClientData*)app::InnerNetClient_GetClientFromCharacter((app::InnerNetClient*)(*Game::pAmongUsClient), playerCtrl, NULL);
                        cache.platform = GetPlatformString(playerCtrl, client, cache.psnId, cache.xboxId, cache.platformName);

                        if (!cache.isCached) {
                            cache.selectableId = "##" + ToString(pid);
                            cache.isCached = true;
                        }

                        std::string tempName = cache.nameClean;
                        ImVec4 tempColor = State.LightMode ? AmongUsColorToImVec4(Palette__TypeInfo->static_fields->Black) : AmongUsColorToImVec4(Palette__TypeInfo->static_fields->White);

                        if (IsInMultiplayerGame() || IsInLobby()) {
                            bool isBlacklisted = std::find(State.BlacklistFriendCodes.begin(), State.BlacklistFriendCodes.end(), cache.friendCode) != State.BlacklistFriendCodes.end();
                            bool isWhitelisted = std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), cache.friendCode) != State.WhitelistFriendCodes.end();
                            bool isNameLocked = std::find(State.LockedNames.begin(), State.LockedNames.end(), tempName) != State.LockedNames.end();

                            if (isNameLocked && isBlacklisted) {
                                tempName = "[!] + [-] " + tempName;
                                tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->ImpostorRed);
                            }
                            else if (isNameLocked && isWhitelisted) {
                                tempName = "[!] + [+] " + tempName;
                                tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->CrewmateBlue);
                            }
                            else if (isBlacklisted) {
                                tempName = "[-] " + tempName;
                                tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->ImpostorRed);
                            }
                            else if (isWhitelisted) {
                                tempName = "[+] " + tempName;
                                tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->CrewmateBlue);
                            }
                            else if (isNameLocked) {
                                tempName = "[!] " + tempName;
                                tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->Orange);
                            }
                            else if (localData && PlayerIsImpostor(localData) && PlayerIsImpostor(playerData))
                                tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->ImpostorRoleRed);
                            else if ((playerCtrl == *Game::pLocalPlayer && State.ModDetection) || State.modUsers.count(pid)) {
                                std::string modName = State.modUsers.count(pid) ? RemoveHtmlTags(State.modUsers.at(pid)[0]) : "SickoMenu";
                                if (modName == "KillNetwork")
                                    tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->ImpostorRed);
                                else if (modName == "BetterAmongUs")
                                    tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->LogSuccessColor);
                                else if (modName == "AmongUsMenu")
                                    tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->Orange);
                                else if (modName == "HostGuard")
                                    tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->LightBlue);
                                else if (modName == "ChocooMenu")
                                    tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->Purple);
                                else if (modName == "Unknown")
                                    tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->DisabledGrey);
                                else if (modName == "SickoMenu")
                                    tempColor = ImVec4(1.f, 0.f, 0.424f, 1.f);
                                else if (modName == "SlopMenuCrew")
                                    tempColor = ImVec4(0.744f, 0.855f, 0.1227f, 1.f);
                            }
                        }

                        if (State.RevealRoles) {
                            std::string roleName = GetRoleName(playerData->fields.Role, State.AbbreviatedRoleNames, State.LocalizeRoleNames);
                            tempName = tempName + " (" + roleName + ")";
                            tempColor = AmongUsColorToImVec4(GetRoleColor(playerData->fields.Role, true));
                        }

                        if (playerData->fields.IsDead)
                            tempColor = AmongUsColorToImVec4(Palette__TypeInfo->static_fields->DisabledGrey);

                        cache.finalDisplayName = tempName;
                        cache.finalColor = tempColor;
                        cache.colorButtonId = "##" + tempName + "_ColorButton";
                        cache.lastUpdateFrame = g_FrameCounter;

                        tempColor.w *= State.MenuThemeColor.w;
                    }
                }
            }

            for (auto it = g_PlayerCache.begin(); it != g_PlayerCache.end(); ) {
                if (State.currentPlayers.find(it->first) == State.currentPlayers.end()) {
                    it = g_PlayerCache.erase(it);
                }
                else {
                    ++it;
                }
            }

            for (auto it = State.knownPlayers.begin(); it != State.knownPlayers.end(); ) {
                if (State.currentPlayers.find(*it) == State.currentPlayers.end()) {
                    State.newPlayersAppear.erase(*it);
                    State.finishedPlayers.erase(*it);
                    it = State.knownPlayers.erase(it);
                }
                else {
                    ++it;
                }
            }

            for (auto it = State.newPlayersAppear.begin(); it != State.newPlayersAppear.end(); ) {
                if (State.finishedPlayers.find(it->first) != State.finishedPlayers.end()) {
                    it = State.newPlayersAppear.erase(it);
                }
                else {
                    ++it;
                }
            }

            for (auto playerCtrl : allControllers) {
                if (playerCtrl == NULL) continue;

                auto player = PlayerSelection(playerCtrl);
                if (!player.has_value()) continue;

                auto playerData = GetPlayerData(playerCtrl);
                if (playerData == NULL || playerData->fields.Disconnected) continue;

                app::NetworkedPlayerInfo_PlayerOutfit* outfit = GetPlayerOutfit(playerData);
                if (outfit == NULL) continue;

                uint8_t pid = playerData->fields.PlayerId;

                auto it = g_PlayerCache.find(pid);
                if (it == g_PlayerCache.end()) continue;
                CachedPlayerData& cached = it->second;

                const char* displayPlayerNameC = cached.finalDisplayName.c_str();
                const char* selectableIdC = cached.selectableId.c_str();
                const char* colorButtonIdC = cached.colorButtonId.c_str();

                ImVec4 nameColor = cached.finalColor;

                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0) * State.dpiScale);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0) * State.dpiScale);

                bool isSelected = std::find(State.selectedPlayers.begin(), State.selectedPlayers.end(), player.get_PlayerId()) != State.selectedPlayers.end();

                if (ImGui::Selectable(selectableIdC, !ShouldUsePlayerPicker() && isSelected)) {
                    if (ShouldUsePlayerPicker()) {
                        std::queue<RPCInterface*>* queue = nullptr;
                        if (IsInGame())
                            queue = &State.rpcQueue;
                        else if (IsInLobby())
                            queue = &State.lobbyRpcQueue;

                        if ((selectingShiftingToPlayer || selectingTurningToPlayer) && !playersToShift.empty()) {
                            for (auto pId : playersToShift) {
                                auto pc = GetPlayerControlById(pId);
                                if (pc == NULL) continue;

                                if (IsHost()) queue->push(new RpcShapeshiftAsHost(pc, player, selectingShiftingToPlayer));
                                else queue->push(new RpcShapeshift(pc, player, selectingShiftingToPlayer));
                            }

                            selectingShiftingToPlayer = false;
                            selectingTurningToPlayer = false;
                        }
                        playersToShift = {};
                        playerToShiftName = "";
                    }
                    else {
                        bool isCtrl = ImGui::IsKeyDown(0x11) || ImGui::IsKeyDown(0xA2) || ImGui::IsKeyDown(0xA3);
                        bool isShifted = ImGui::IsKeyDown(0x10);

                        if (isCtrl) {
                            if (isShifted) {
                                if (State.selectedPlayers.size() == activeIds.size()) {
                                    State.selectedPlayers.clear();
                                    State.selectedPlayer = {};
                                }
                                else {
                                    State.selectedPlayers.clear();
                                    for (auto p : allControllers) {
                                        if (p) {
                                            State.selectedPlayers.push_back(p->fields.PlayerId);
                                            State.selectedPlayer = PlayerSelection(p);
                                        }
                                    }
                                }
                            }
                            else {
                                auto it_sel = std::find(State.selectedPlayers.begin(), State.selectedPlayers.end(), player.get_PlayerId());
                                if (it_sel != State.selectedPlayers.end()) {
                                    State.selectedPlayers.erase(it_sel);
                                    if (State.selectedPlayers.empty()) {
                                        State.selectedPlayer = {};
                                        selectedPlayer = State.selectedPlayer.validate();
                                        if (State.selectedPlayer.has_value()) {
                                            forcedName = cached.nameRaw;
                                            forcedColor = outfit->fields.ColorId;
                                        }
                                    }
                                }
                                else {
                                    State.selectedPlayers.push_back(player.get_PlayerId());
                                    State.selectedPlayer = player.validate();
                                    selectedPlayer = player.validate();
                                    if (State.selectedPlayer.has_value()) {
                                        forcedName = cached.nameRaw;
                                        forcedColor = outfit->fields.ColorId;
                                    }
                                }
                            }
                        }
                        else {
                            State.selectedPlayer = player.validate();
                            selectedPlayer = player.validate();
                            State.selectedPlayers = { player.get_PlayerId() };
                            if (State.selectedPlayer.has_value()) {
                                forcedName = cached.nameRaw;
                                forcedColor = outfit->fields.ColorId;
                            }
                        }
                    }

                    showHiddenInfo = false; // always reset the show state after selection
                }

                ImGui::SameLine();
                auto playerColor = AmongUsColorToImVec4(GetPlayerColor(outfit->fields.ColorId));
                playerColor.w = State.MenuThemeColor.w;
                ImGui::ColorButton(colorButtonIdC, playerColor, ImGuiColorEditFlags_NoBorder | ImGuiColorEditFlags_NoTooltip);
                ImGui::SameLine();
                ImGui::PopStyleVar(2);
                ImGui::Dummy(ImVec2(0, 0) * State.dpiScale);
                ImGui::SameLine();

                if (displayPlayerNameC[0] != '\0') {
                    State.currentPlayers.insert(pid);

                    if (State.knownPlayers.find(pid) == State.knownPlayers.end() && State.finishedPlayers.find(pid) == State.finishedPlayers.end()) {
                        State.knownPlayers.insert(pid);
                        State.newPlayersAppear[pid] = std::chrono::steady_clock::now();
                    }

                    float alpha = 1.0f;
                    auto it_appear = State.newPlayersAppear.find(pid);
                    if (it_appear != State.newPlayersAppear.end()) {
                        auto now = std::chrono::steady_clock::now();
                        float elapsed = std::chrono::duration<float>(now - it_appear->second).count();

                        if (elapsed < State.appearDuration) {
                            float t = elapsed / State.appearDuration;
                            t = sinf(t * 3.14159265f / 2.0f);
                            alpha = t;
                        }
                        else {
                            alpha = 1.0f;
                            State.newPlayersAppear.erase(pid);
                            State.finishedPlayers.insert(pid);
                        }
                    }

                    nameColor.w *= alpha;
                    ImGui::TextColored(nameColor, displayPlayerNameC);
                }
            }
            if (shouldEndListBox)
                ImGui::ListBoxFooter();

            std::vector<PlayerSelection> selectedPlayers = {};
            for (auto id : State.selectedPlayers) {
                auto playerCtrl = GetPlayerControlById(id);
                if (!playerCtrl) continue;
                auto validPlayer = PlayerSelection(playerCtrl).validate();
                if (!validPlayer.has_value() || validPlayer.is_Disconnected()) continue;
                selectedPlayers.push_back(PlayerSelection(playerCtrl));
            }

            /*if () {
                ImGui::NewLine();

                if (ColoredButton(ImVec4(1.f, 0.f, 0.f, 1.f), "Cancel Action")) {
                    selectingShiftingToPlayer = false;
                    selectingTurningToPlayer = false;
                    playersToShift = {};
                    playerToShiftName = "";
                }
            }*/
            if (!ShouldUsePlayerPicker() && selectedPlayer.has_value() && !selectedPlayer.is_Disconnected() && selectedPlayers.size() == 1)
            {
                uint8_t selectedPid = selectedPlayer.get_PlayerData()->fields.PlayerId;

                auto it = g_PlayerCache.find(selectedPid);
                if (it != g_PlayerCache.end())
                {
                    CachedPlayerData& cachedDetails = it->second;

                    if (!selectedPlayer.get_PlayerControl()->fields.notRealPlayer && selectedPlayer.get_PlayerData() != NULL) {
                        bool isUsingMod = (selectedPlayer.is_LocalPlayer() && State.ModDetection) || State.modUsers.count(selectedPid);
                        ImGui::Text("Is using Modified Client: %s", isUsingMod ? "Yes" : "No");
                        if (isUsingMod) ImGui::Text("Mod Name: %s", selectedPlayer.is_LocalPlayer() ? "SickoMenu" : RemoveHtmlTags(State.modUsers.at(selectedPid)[0]).c_str());
                        if (isUsingMod && ((selectedPlayer.is_LocalPlayer() && State.ModDetection) || !State.modUsers.at(selectedPid)[1].empty()))
                            ImGui::Text("Mod Version: %s", selectedPlayer.is_LocalPlayer() ? State.SickoVersion.c_str() : RemoveHtmlTags(State.modUsers.at(selectedPid)[1]).c_str());

                        ImGui::Text("Player ID: %d", selectedPid);

                        /*std::string puid = cachedDetails.puid;
                        std::string puidText = std::format("PUID:\n{}", (!IsStreamerMode()) ? puid : ((puid != "") ? puid.substr(0, 1) + "..." : ""));
                        if (puid != "") {
                            ImGui::Text(const_cast<char*>(puidText.c_str()));
                        }*/

                        uint32_t playerLevel = selectedPlayer.get_PlayerData()->fields.PlayerLevel + 1;
                        ImGui::Text("Level: %d", playerLevel);

                        ImGui::TextWrapped("Platform: %s", cachedDetails.platform.c_str());

                        std::string friendCode = cachedDetails.friendCode;
                        std::string puid = cachedDetails.puid;
                        bool isWhitelisted = std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), friendCode) != State.WhitelistFriendCodes.end();
                        bool shouldTryHidingInfo = selectedPlayer.is_LocalPlayer() || (isWhitelisted && State.HideWhitelistedPlayerInfo);

                        if (shouldTryHidingInfo) {
                            if (AnimatedButton(showHiddenInfo ? "Hide Sensitive Info" : "Show Sensitive Info")) showHiddenInfo = !showHiddenInfo;
                        }

                        if (!shouldTryHidingInfo || showHiddenInfo) {
                            std::string friendCodeText = std::format("Friend Code: {}", (!IsStreamerMode()) ? friendCode : (!friendCode.empty() ? friendCode.substr(0, 1) + "..." : ""));
                            if (!friendCode.empty()) {
                                ImGui::TextWrapped(const_cast<char*>(friendCodeText.c_str()));
                            }
                            std::string puidText = std::format("PUID: {}", (!IsStreamerMode()) ? puid : (!puid.empty() ? puid.substr(0, 1) + "..." : ""));
                            if (!puid.empty()) {
                                ImGui::TextWrapped(const_cast<char*>(puidText.c_str()));
                            }

                            if (!cachedDetails.platformName.empty() && cachedDetails.platformName != "TESTNAME")
                                ImGui::TextWrapped("Platform Name: %s", cachedDetails.platformName.c_str());
                            if (cachedDetails.psnId != 0)
                                ImGui::TextWrapped("PSN Platform ID: %llu", cachedDetails.psnId);
                            if (cachedDetails.xboxId != 0)
                                ImGui::TextWrapped("Xbox Platform ID: %llu", cachedDetails.xboxId);
                        }
                    }
                    else {
                        ImGui::Text("Is using Modified Client: No");
                        ImGui::Text("Player ID: %d", selectedPid);
                        uint32_t playerLevel = selectedPlayer.get_PlayerData()->fields.PlayerLevel + 1;
                        ImGui::Text("Level: %d", playerLevel);
                    }
                }
            }
            else if (!ShouldUsePlayerPicker()) {
                if (!IsInGame() && !IsInLobby()) ClearCache();
            }

            ImGui::EndChild();
            if (ShouldUsePlayerPicker()) {
                ImGui::SameLine();
                ImGui::BeginChild("playerpicker#actions", ImVec2(300, 0)* State.dpiScale, true, ImGuiWindowFlags_NoBackground);
                
                ImGui::Text(GetPlayerPickerDetails().c_str());
                
                ImGui::NewLine();

                if (ColoredButton(ImVec4(1.f, 0.f, 0.f, 1.f), "Cancel")) {
                    selectingShiftingToPlayer = false;
                    selectingTurningToPlayer = false;
                    playersToShift = {};
                    playerToShiftName = "";
                }

                ImGui::EndChild();
            }
            else {
                ImGui::SameLine();
                ImGui::BeginChild("players#buttons", ImVec2(300, 0) * State.dpiScale, true, ImGuiWindowFlags_NoBackground);
                if (selectedPlayer.has_value()) {
                    if (TabGroup("Player", openPlayer)) {
                        CloseOtherGroups(Groups::Player);
                    }
                    ImGui::SameLine();
                    if (TabGroup("Trolling", openTrolling)) {
                        CloseOtherGroups(Groups::Trolling);
                    }
                    if (IsInMultiplayerGame() || IsInLobby()) ImGui::SameLine();
                    if ((IsInMultiplayerGame() || IsInLobby()) && TabGroup("Info", openInfo)) {
                        CloseOtherGroups(Groups::Info);
                    }
                }
                ImGui::BeginChild("players#actions", ImVec2(300, 0) * State.dpiScale, true, ImGuiWindowFlags_NoBackground);
                if (openPlayer && selectedPlayer.has_value())
                {
                    if (State.DisableMeetings && IsHost()) ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "Meetings have been disabled.");
                    GameOptions options;
                    if (IsInGame() && !GetPlayerData(*Game::pLocalPlayer)->fields.IsDead && (!State.DisableMeetings || !IsHost())) { //Player selection doesn't matter
                        if (!State.InMeeting) {
                            if (AnimatedButton("Call Meeting")) {
                                RepairSabotage(*Game::pLocalPlayer);
                                State.rpcQueue.push(new RpcReportBody({}));
                            }
                        }
                        else if (IsHost() || !State.SafeMode) {
                            if (AnimatedButton("Call Meeting")) {
                                RepairSabotage(*Game::pLocalPlayer);
                                State.rpcQueue.push(new RpcForceMeeting(*Game::pLocalPlayer, {}));
                            }
                        }
                    }
                    if ((IsHost() || !State.SafeMode) && State.InMeeting && AnimatedButton("Skip Vote by All")) {
                        State.VoteOffPlayerId = Game::SkippedVote;
                        for (auto player : GetAllPlayerControl()) {
                            /*if (player != selectedPlayer.get_PlayerControl()) {
                                State.rpcQueue.push(new RpcClearVote(player));
                            }*/
                            State.rpcQueue.push(new RpcVotePlayer(player, player, true));
                        }
                    }

                    if (IsInGame() && !State.DisableMeetings && selectedPlayers.size() == 1) {
                        ImGui::NewLine();
                        int playerId = (int)(State.selectedPlayer.get_PlayerId());
                        auto it = std::find(State.validDeadBodyIds.begin(), State.validDeadBodyIds.end(), playerId);
                        // ensure that the dead body actually exists, otherwise we get kicked by the anticheat if we aren't hosting
                        if (!State.InMeeting && it != State.validDeadBodyIds.end()) {
                            if (!GetPlayerData(*Game::pLocalPlayer)->fields.IsDead && AnimatedButton("Report Body")) {
                                State.rpcQueue.push(new RpcReportBody(State.selectedPlayer));
                            }
                        }
                        else if (IsHost() || !State.SafeMode) {
                            if (AnimatedButton("Report Body")) {
                                State.rpcQueue.push(new RpcForceMeeting(*Game::pLocalPlayer, State.selectedPlayer));
                            }
                        }
                    }

                    if (!selectedPlayer.is_Disconnected() && selectedPlayers.size() == 1 && selectedPlayer.has_value())
                    {
                        if (State.playerToFollow.equals(State.selectedPlayer) ||
                            (selectedPlayer.is_LocalPlayer() && State.playerToFollow.has_value())) {
                            if (AnimatedButton("Stop Spectating")) {
                                State.playerToFollow = {};
                            }
                        }
                        else {
                            if (!selectedPlayer.is_LocalPlayer() && AnimatedButton("Spectate")) {
                                State.FreeCam = false;
                                State.playerToFollow = State.selectedPlayer;
                            }
                        }
                    }

                    if (IsInGame() && PlayerIsImpostor(GetPlayerData(*Game::pLocalPlayer))
                        && !GetPlayerData(*Game::pLocalPlayer)->fields.IsDead && ((*Game::pLocalPlayer)->fields.killTimer <= 0.0f)
                        && !State.InMeeting &&
                        !State.selectedPlayer.validate().get_PlayerData()->fields.IsDead)
                    {
                        if (AnimatedButton("Kill"))
                        {
                            if (IsHost() || !State.SafeMode)
                                State.rpcQueue.push(new RpcMurderPlayer(*Game::pLocalPlayer, State.selectedPlayer.validate().get_PlayerControl()));
                            else
                                State.rpcQueue.push(new CmdCheckMurder(State.selectedPlayer));
                        }
                    }
                    else if (IsHost() || !State.SafeMode) {
                        if (IsInGame() && AnimatedButton("Kill"))
                        {
                            for (PlayerSelection p : selectedPlayers) {
                                auto validPlayer = p.validate();
                                if (IsInGame()) {
                                    State.rpcQueue.push(new RpcMurderPlayer(*Game::pLocalPlayer, validPlayer.get_PlayerControl()));
                                }
                                else if (IsInLobby()) {
                                    State.lobbyRpcQueue.push(new RpcMurderPlayer((*Game::pLocalPlayer), validPlayer.get_PlayerControl()));
                                }
                            }
                        }
                    }
                    if (IsInGame() && PlayerIsImpostor(GetPlayerData(*Game::pLocalPlayer))
                        && !GetPlayerData(*Game::pLocalPlayer)->fields.IsDead && ((*Game::pLocalPlayer)->fields.killTimer <= 0.0f)
                        && !State.InMeeting &&
                        !State.selectedPlayer.validate().get_PlayerData()->fields.IsDead)
                    {
                        ImGui::SameLine();
                        if (AnimatedButton("Telekill"))
                        {
                            previousPlayerPosition = GetTrueAdjustedPosition(*Game::pLocalPlayer);
                            for (auto p : selectedPlayers) {
                                auto validPlayer = p.validate();
                                if (IsHost() || !State.SafeMode)
                                    State.rpcQueue.push(new RpcMurderPlayer(*Game::pLocalPlayer, validPlayer.get_PlayerControl()));
                                else
                                    State.rpcQueue.push(new CmdCheckMurder(p));
                            }
                            framesPassed = 40;
                        }
                    }
                    else if (IsInGame() && (IsHost() || !State.SafeMode)) {
                        ImGui::SameLine();
                        if (AnimatedButton("Telekill"))
                        {
                            previousPlayerPosition = GetTrueAdjustedPosition(*Game::pLocalPlayer);
                            for (auto p : selectedPlayers) {
                                auto validPlayer = p.validate();
                                if (IsInGame()) {
                                    State.rpcQueue.push(new RpcMurderPlayer((*Game::pLocalPlayer), validPlayer.get_PlayerControl()));
                                }
                                else if (IsInLobby()) {
                                    State.lobbyRpcQueue.push(new RpcMurderPlayer((*Game::pLocalPlayer), validPlayer.get_PlayerControl()));
                                }
                            }
                            framesPassed = 40;
                        }
                    }

                    if ((IsInMultiplayerGame() || IsInLobby()) && (!selectedPlayer.is_LocalPlayer() || selectedPlayers.size() != 1)) {
                        if (IsHost() && AnimatedButton("Kick")) {
                            State.selectedPlayer = {};
                            State.selectedPlayers.clear();
                            auto future = std::async(std::launch::async, [&]() {
                                for (auto p : selectedPlayers) {
                                    if (p.has_value() && p.validate().get_PlayerControl() != *Game::pLocalPlayer)
                                        app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), p.validate().get_PlayerControl()->fields._.OwnerId, false, NULL);
                                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                }
                                });
                            future.get();
                        }

                        if (AnimatedButton("Votekick")) {
                            if (IsHost()) {
                                State.selectedPlayer = {};
                                State.selectedPlayers.clear();
                            }
                            for (auto p : selectedPlayers) {
                                if (p.has_value() && p.validate().is_LocalPlayer()) continue;
                                auto future = std::async(std::launch::async, [&]() {
                                    for (auto p : selectedPlayers) {
                                        if (p.has_value() && p.validate().get_PlayerControl() != *Game::pLocalPlayer) {
                                            if (IsInGame()) {
                                                State.rpcQueue.push(new RpcVoteKick(p.validate().get_PlayerControl()));
                                            }
                                            else if (IsInLobby()) {
                                                State.lobbyRpcQueue.push(new RpcVoteKick(p.validate().get_PlayerControl()));
                                            }
                                        }
                                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                    }
                                    });
                                future.get();
                            }
                        }

                        auto hostId = ((InnerNetClient*)(*Game::pAmongUsClient))->fields.HostId;

                        if (!State.SafeMode) {
                            if (AnimatedButton("Attempt to Kick")) {
                                State.selectedPlayer = {};
                                State.selectedPlayers.clear();
                                for (auto p : selectedPlayers) {
                                    if (p.has_value() && p.validate().is_LocalPlayer()) continue;
                                    if (IsInGame()) {
                                        State.rpcQueue.push(new RpcVoteKick(p.validate().get_PlayerControl(), true));
                                    }
                                    else if (IsInLobby()) {
                                        State.lobbyRpcQueue.push(new RpcVoteKick(p.validate().get_PlayerControl(), true));
                                    }
                                }
                            }
                        }
                        else if (IsInGame() && (!selectedPlayer.is_Host() || selectedPlayers.size() != 1)) {
                            if (AnimatedButton("Attempt to Ban")) {
                                for (auto p : selectedPlayers) {
                                    if (p.has_value() && p.validate().is_LocalPlayer()) continue;
                                    if (p.has_value() &&
                                        p.validate().get_PlayerControl()->fields._.NetId == hostId) continue;
                                    State.rpcQueue.push(new AttemptToBan(p.validate().get_PlayerControl()));
                                }
                            }
                        }

                        if (IsHost() && AnimatedButton("Ban")) {
                            State.selectedPlayer = {};
                            State.selectedPlayers.clear();
                            auto future = std::async(std::launch::async, [&]() {
                                for (auto p : selectedPlayers) {
                                    if (p.has_value() && p.validate().is_LocalPlayer()) continue;
                                    app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), p.validate().get_PlayerControl()->fields._.OwnerId, true, NULL);
                                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                }
                                });
                            future.get();
                        }

                        std::string friendCode = convert_from_string(selectedPlayer.get_PlayerData()->fields.FriendCode);
                        std::string nickname = RemoveHtmlTags(convert_from_string(GetPlayerOutfit(selectedPlayer.get_PlayerData())->fields.PlayerName));

                        if (selectedPlayers.size() == 1 && friendCode != "") {
                            Game::PlayerId playerId = selectedPlayer.get_PlayerControl()->fields.PlayerId;
                            if (std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), friendCode) == State.WhitelistFriendCodes.end()) {
                                if (std::find(State.BlacklistFriendCodes.begin(), State.BlacklistFriendCodes.end(), friendCode) != State.BlacklistFriendCodes.end()) {
                                    if (AnimatedButton("Remove from Blacklist")) {
                                        State.BlacklistFriendCodes.erase(std::find(State.BlacklistFriendCodes.begin(), State.BlacklistFriendCodes.end(), friendCode));
                                        State.Save();
                                    }
                                }
                                else if (AnimatedButton("Add to Blacklist")) {
                                    State.BlacklistFriendCodes.push_back(friendCode);
                                    State.Save();
                                }
                            }
                            if (std::find(State.BlacklistFriendCodes.begin(), State.BlacklistFriendCodes.end(), friendCode) == State.BlacklistFriendCodes.end()) {
                                if (std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), friendCode) != State.WhitelistFriendCodes.end()) {
                                    if (AnimatedButton("Remove from Whitelist")) {
                                        State.WhitelistFriendCodes.erase(std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(), friendCode));
                                        State.Save();
                                    }
                                }
                                else if (AnimatedButton("Add to Whitelist")) {
                                    State.WhitelistFriendCodes.push_back(friendCode);
                                    State.Save();
                                }
                            }
                            ImGui::Dummy(ImVec2(10, 10) * State.dpiScale);
                            if (selectedPlayers.size() == 1 && nickname != "") {
                                std::transform(nickname.begin(), nickname.end(), nickname.begin(), ::tolower);
                                // Convert the name into lowercase
                                Game::PlayerId playerId = selectedPlayer.get_PlayerControl()->fields.PlayerId;
                                if (std::find(State.LockedNames.begin(), State.LockedNames.end(), nickname) != State.LockedNames.end()) {
                                    if (AnimatedButton("Remove Nickname from Name-Checker")) {
                                        State.LockedNames.erase(std::remove(State.LockedNames.begin(), State.LockedNames.end(), nickname), State.LockedNames.end());
                                        State.Save();
                                    }
                                }
                                else {
                                    if (AnimatedButton("Add Nickname to Name-Checker")) {
                                        State.LockedNames.push_back(nickname);
                                        State.Save();
                                    }
                                }
                            }
                        }
                    }

                    if (framesPassed == 0)
                    {
                        if (IsInGame())
                            State.rpcQueue.push(new RpcSnapTo(previousPlayerPosition));
                        else if (IsInLobby())
                            State.lobbyRpcQueue.push(new RpcSnapTo(previousPlayerPosition));
                        framesPassed--;
                    }
                    else framesPassed--;

                    app::RoleBehaviour* playerRole = localData->fields.Role;
                    app::RoleTypes__Enum role = playerRole != nullptr ? playerRole->fields.Role : app::RoleTypes__Enum::Crewmate;

                    if (selectedPlayers.size() == 1) {
                        if ((IsHost() && IsInGame()) || !State.SafeMode)
                        {
                            if (AnimatedButton("Shapeshift To"))
                            {
                                std::queue<RPCInterface*>* queue = nullptr;
                                if (IsInGame())
                                    queue = &State.rpcQueue;
                                else if (IsInLobby())
                                    queue = &State.lobbyRpcQueue;

                                if (IsHost() && IsInGame())
                                    queue->push(new RpcShapeshiftAsHost(*Game::pLocalPlayer, State.selectedPlayer, true));
                                else
                                    queue->push(new RpcShapeshift(*Game::pLocalPlayer, State.selectedPlayer, true));
                            }
                            ImGui::SameLine();
                            if (AnimatedButton("Turn Into"))
                            {
                                std::queue<RPCInterface*>* queue = nullptr;
                                if (IsInGame())
                                    queue = &State.rpcQueue;
                                else if (IsInLobby())
                                    queue = &State.lobbyRpcQueue;

                                if (IsHost() && IsInGame())
                                    queue->push(new RpcShapeshiftAsHost(*Game::pLocalPlayer, State.selectedPlayer, false));
                                else
                                    queue->push(new RpcShapeshift(*Game::pLocalPlayer, State.selectedPlayer, false));
                            }
                        }
                        else if (State.RealRole == RoleTypes__Enum::Shapeshifter && role == RoleTypes__Enum::Shapeshifter) {
                            app::ShapeshifterRole* shapeshifterRole = (app::ShapeshifterRole*)playerRole;
                            if (selectedPlayers.size() == 1 && shapeshifterRole->fields.cooldownSecondsRemaining <= 0) {
                                if (AnimatedButton("Shapeshift To"))
                                {
                                    if (IsInGame())
                                        State.rpcQueue.push(new CmdCheckShapeshift(*Game::pLocalPlayer, State.selectedPlayer, true));
                                    else if (IsInLobby())
                                        State.lobbyRpcQueue.push(new CmdCheckShapeshift(*Game::pLocalPlayer, State.selectedPlayer, true));
                                }
                                ImGui::SameLine();
                                if (AnimatedButton("Turn Into"))
                                {
                                    if (IsInGame())
                                        State.rpcQueue.push(new CmdCheckShapeshift(*Game::pLocalPlayer, State.selectedPlayer, false));
                                    else if (IsInLobby())
                                        State.lobbyRpcQueue.push(new CmdCheckShapeshift(*Game::pLocalPlayer, State.selectedPlayer, false));
                                }
                            }
                        }
                    }

                    if (State.RealRole == RoleTypes__Enum::GuardianAngel && role == RoleTypes__Enum::GuardianAngel) {
                        app::GuardianAngelRole* guardianAngelRole = (app::GuardianAngelRole*)playerRole;
                        if (selectedPlayers.size() == 1 && guardianAngelRole->fields.cooldownSecondsRemaining <= 0 && AnimatedButton("Protect")) {
                            if (IsInGame())
                                State.rpcQueue.push(new CmdCheckProtect(*Game::pLocalPlayer, State.selectedPlayer));
                            else if (IsInLobby())
                                State.lobbyRpcQueue.push(new CmdCheckProtect(*Game::pLocalPlayer, State.selectedPlayer));
                        }
                    }
                    else if ((IsHost() && IsInGame()) || !State.SafeMode) {
                        if (AnimatedButton("Protect")) {
                            for (auto p : selectedPlayers) {
                                app::NetworkedPlayerInfo_PlayerOutfit* outfit = GetPlayerOutfit(p.validate().get_PlayerData());
                                auto colorId = outfit->fields.ColorId;
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcProtectPlayer(*Game::pLocalPlayer, p, colorId));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcProtectPlayer(*Game::pLocalPlayer, p, colorId));
                            }
                        }
                    }

                    if (IsHost() && selectedPlayers.size() == 1) {
                        auto pid = selectedPlayer.get_PlayerData()->fields.PlayerId;
                        bool isVoteImmune = std::find(State.VoteImmunePlayers.begin(), State.VoteImmunePlayers.end(), pid) != State.VoteImmunePlayers.end();
                        if (AnimatedButton(isVoteImmune ? "Remove Vote Immunity" : "Give Vote Immunity")) {
                            if (isVoteImmune) {
                                State.VoteImmunePlayers.erase(std::remove(State.VoteImmunePlayers.begin(), State.VoteImmunePlayers.end(), pid), State.VoteImmunePlayers.end());
                                State.VoteRedirectTargets.erase(pid);
                            }
                            else
                                State.VoteImmunePlayers.push_back(pid);
                        }
                        if (isVoteImmune) {
                            // build candidate list: Skip (253) first, then other players
                            std::vector<uint8_t> candidates = { 253 };
                            std::vector<std::string> candidateNames = { "Skip" };
                            for (auto pc : GetAllPlayerControl()) {
                                if (pc == nullptr) continue;
                                auto pd = GetPlayerData(pc);
                                if (pd == nullptr || pd->fields.Disconnected) continue;
                                uint8_t otherPid = pd->fields.PlayerId;
                                if (otherPid == pid) continue; 
                                candidates.push_back(otherPid);
                                candidateNames.push_back(RemoveHtmlTags(convert_from_string(NetworkedPlayerInfo_get_PlayerName(pd, NULL))));
                            }

                            uint8_t currentTarget = State.VoteRedirectTargets.count(pid) ? State.VoteRedirectTargets[pid] : 253;
                            int curIndex = 0;
                            for (int i = 0; i < (int)candidates.size(); i++) {
                                if (candidates[i] == currentTarget) { curIndex = i; break; }
                            }
                            // if the stored target left the game, snap back to Skip
                            if (candidates[curIndex] != currentTarget) {
                                curIndex = 0;
                                State.VoteRedirectTargets[pid] = 253;
                            }

                            std::vector<const char*> candidateNamesRaw;
                            for (auto& n : candidateNames) candidateNamesRaw.push_back(n.c_str());
                            ImGui::Text("Redirect Votes To:");
                            if (CustomListBoxInt("Redirect Votes To", &curIndex, candidateNamesRaw))
                                State.VoteRedirectTargets[pid] = candidates[curIndex];
                        }
                    }

                    /*if ((IsInGame() || IsInLobby()) && selectedPlayer.get_PlayerData()->fields.IsDead) {
                        if (AnimatedButton("Revive"))
                        {
                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) continue;
                                if (IsInGame()) {
                                    State.rpcQueue.push(new RpcRevive(p.validate().get_PlayerControl()));
                                }
                                else if (IsInLobby()) {
                                    State.lobbyRpcQueue.push(new RpcRevive(p.validate().get_PlayerControl()));
                                }
                            }
                        }
                    }*/
                    if (selectedPlayers.size() == 1 && !selectedPlayer.is_LocalPlayer() && (IsInMultiplayerGame() || IsInLobby()) && State.AprilFoolsMode) {
                        if (State.ChatCooldown >= 3.5f) {
                            if (AnimatedButton("Mog Player [Sigma]")) {
                                std::vector<std::string> brainrotList = { "Crazy? I was crazy once. They locked me in a room. A rubber room with Fucksons, and Fucksons give me rats.",
                                    "I like my cheese drippy bruh", "Imagine if Ninja got a low taper fade", "I woke up in Ohio, feeling kinda fly", "What trollface are you?",
                                    "Skibidi dop dop dop yes yes", "From the gyatt to the sus to the rizz to the mew", "Yeah I'm edging in Ohio, fanum taxing as I goon",
                                    "You gotta give him that Hawk TUAH and spit on that thang", "Sticking out your gyatt for the rizzler", "I'm Baby Gronk from Ohio",
                                    "19 dollar fortnite card, who wants it?", "Erm, what the sigma?", "I'll take a double triple Grimace Shake on a gyatt",
                                    "I know I'm a SIGMA but that doesnt mean I can't have a GYATT too", "Just put the fries in the bag bro", "Stay on the sigma grindset",
                                    "Sigma Sigma on the wall, who is the skibidiest of them all?", "Duke Dennis did you pray today?", "What kinda bomboclat dawg are ya" };
                                if (IsInGame()) State.rpcQueue.push(new RpcSendChat(*Game::pLocalPlayer, brainrotList[randi(0, (int)brainrotList.size() - 1)], selectedPlayer.get_PlayerControl()));
                                if (IsInLobby()) State.lobbyRpcQueue.push(new RpcSendChat(*Game::pLocalPlayer, brainrotList[randi(0, (int)brainrotList.size() - 1)], selectedPlayer.get_PlayerControl()));
                                State.MessageSent = true;
                            }
                            if (State.DiddyPartyMode && AnimatedButton("Rizz Up Player [Skibidi]")) {
                                std::vector<std::string> rizzLinesList = { "Do you have some Ohio rizz? Because you just turned my brain into pure jelly!",
                                    "If beauty were a Skibidi Toilet, you'd be the one everyone’s trying to get next to!", "Is your name Ohio? Because you’re making my heart do the Skibidi!",
                                    "Is your aura made of coffee? Because you’re brewing up some strong feelings in me!", "I see dat gyatt and I wanna fanum tax some of dat",
                                    "Am I Baby Gronk? Because you can be my Livvy Dunne", "Sup shawty, are you skibidi, because I could use that to my sigma", "Hey shawty, are you skibidi rizz in ohio?",
                                    "Yer a rizzard Harry", "Remind me what a work of skibidi rizz looks like" };
                                if (IsInGame()) State.rpcQueue.push(new RpcSendChat(*Game::pLocalPlayer, rizzLinesList[randi(0, (int)rizzLinesList.size() - 1)], selectedPlayer.get_PlayerControl()));
                                if (IsInLobby()) State.lobbyRpcQueue.push(new RpcSendChat(*Game::pLocalPlayer, rizzLinesList[randi(0, (int)rizzLinesList.size() - 1)], selectedPlayer.get_PlayerControl()));
                                State.MessageSent = true;
                            }
                        }
                    }

                    static int ventId = 0;
                    if (/*(IsHost() || !State.SafeMode) && */IsInGame()) {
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
                        ventId = std::clamp(ventId, 0, (int)allVents.size() - 1);

                        CustomListBoxInt("Vent", &ventId, allVents);

                        if (AnimatedButton("Teleport to Vent")) {
                            for (auto p : selectedPlayers) {
                                if (IsHost() || !State.SafeMode)
                                    State.rpcQueue.push(new RpcBootFromVent(p.validate().get_PlayerControl(),
                                        (State.mapType == Settings::MapType::Hq) ? ventId + 1 : ventId)); //MiraHQ vents start from 1 instead of 0
                                else    
                                    State.rpcQueue.push(new RpcBootFromVentNonHost(p.validate().get_PlayerControl(),
                                        (State.mapType == Settings::MapType::Hq) ? ventId + 1 : ventId)); //MiraHQ vents start from 1 instead of 0
                            }
                        }

                        if (AnimatedButton("Teleport to Random Vent")) {
                            for (auto p : selectedPlayers) {
                                bool isHq = State.mapType == Settings::MapType::Hq;
                                int randomVentId = randi((int)isHq, (int)allVents.size() - (int)(!isHq));

                                if (IsHost() || !State.SafeMode)
                                    State.rpcQueue.push(new RpcBootFromVent(p.validate().get_PlayerControl(), randomVentId));
                                else    
                                    State.rpcQueue.push(new RpcBootFromVentNonHost(p.validate().get_PlayerControl(), randomVentId));
                            }
                        }

                        if (selectedPlayers.size() == 1) {
                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) break;
                                auto playerId = p.get_PlayerId();
                                auto it = std::find(State.spamRandomVentTpPlayers.begin(), State.spamRandomVentTpPlayers.end(), playerId);
                                bool isRandomTpSpammed = it != State.spamRandomVentTpPlayers.end();
                                bool isTpSpammed = State.spamVentTpPlayers.find(playerId) != State.spamVentTpPlayers.end();

                                if (!isRandomTpSpammed && (!State.IgnoreVentTpSelf || !p.validate().is_LocalPlayer()) && AnimatedButton("Spam Teleport to Random Vents")) {
                                    State.spamRandomVentTpPlayers.push_back(p.get_PlayerId());
                                    if (isTpSpammed) State.spamVentTpPlayers.erase(playerId);
                                }
                                else if (isRandomTpSpammed && AnimatedButton("Stop Spam Teleport to Random Vents")) {
                                    State.spamRandomVentTpPlayers.erase(it);
                                }

                                if (!isTpSpammed && (!State.IgnoreVentTpSelf || !p.validate().is_LocalPlayer()) && AnimatedButton("Spam Teleport to Vent")) {
                                    State.spamVentTpPlayers[p.get_PlayerId()] = ventId;
                                    if (isRandomTpSpammed) State.spamRandomVentTpPlayers.erase(it);

                                }
                                else if (isTpSpammed && AnimatedButton("Stop Spam Teleport to Vent")) {
                                    State.spamVentTpPlayers.erase(playerId);
                                }
                                break;
                            }
                        }

                        if (State.mapType == Settings::MapType::Fungle && !State.SafeMode) {
                            ImGui::Text("Force Climb Zipline from:");
                            if (AnimatedButton("Bottom to Top")) {
                                for (auto p : selectedPlayers) {
                                    if (!p.has_value()) break;
                                    State.rpcQueue.push(new RpcClimbZipline(p.validate().get_PlayerControl(), false));
                                }
                            }
                            ImGui::SameLine();
                            if (AnimatedButton("Top to Bottom")) {
                                for (auto p : selectedPlayers) {
                                    if (!p.has_value()) break;
                                    State.rpcQueue.push(new RpcClimbZipline(p.validate().get_PlayerControl(), true));
                                }
                            }

                            if (selectedPlayers.size() == 1) {
                                for (auto p : selectedPlayers) {
                                    if (!p.has_value()) break;
                                    auto playerId = p.get_PlayerId();
                                    auto it = std::find(State.spamZiplinePlayers.begin(), State.spamZiplinePlayers.end(), playerId);
                                    bool isZiplineSpammed = it != State.spamZiplinePlayers.end();

                                    if (!isZiplineSpammed && (!State.IgnoreZiplineSelf || !p.validate().is_LocalPlayer()) && AnimatedButton("Spam Climb Zipline")) {
                                        State.spamZiplinePlayers.push_back(p.get_PlayerId());
                                    }
                                    else if (isZiplineSpammed && AnimatedButton("Stop Spam Climbing Zipline")) {
                                        State.spamZiplinePlayers.erase(it);
                                    }
                                    break;
                                }
                            }
                        }
                    }

                    if (!State.KillImmunityForEveryone) {
                        if (AnimatedButton("Give Kill Immunity")) {
                            int killImmuneCount = 0;
                            std::string killImmunePlayerName = "";

                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) continue;

                                bool isKillImmune = (p.validate().is_LocalPlayer() && State.KillImmunity) ||
                                    std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p.get_PlayerId()) != State.KillImmunePlayers.end();

                                if (!isKillImmune) {
                                    if (!p.validate().is_LocalPlayer()) State.KillImmunePlayers.push_back(p.get_PlayerId());

                                    SendKillImmuneToggle(true, p.validate().get_PlayerControl());
                                    killImmuneCount++;
                                    if (killImmunePlayerName.empty())
                                        killImmunePlayerName = convert_from_string(GetPlayerOutfit(p.validate().get_PlayerData())->fields.PlayerName);
                                }
                            }

                            if (killImmuneCount != 0) {
                                Toasts::AddToast("Kill Immunity", std::format("Gave kill immunity to {}!",
                                    killImmuneCount == 1 ? killImmunePlayerName : std::format("{} players", killImmuneCount)), ImVec4(0.f, 1.f, 0.f, 1.f));
                            }
                        }
                        ImGui::SameLine();
                        if (AnimatedButton("Remove Kill Immunity")) {
                            int killImmuneCount = 0;
                            std::string killImmunePlayerName = "";

                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) continue;

                                bool isKillImmune = (p.validate().is_LocalPlayer() && State.KillImmunity) ||
                                    std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p.get_PlayerId()) != State.KillImmunePlayers.end();

                                if (isKillImmune) {
                                    if (!p.validate().is_LocalPlayer()) {
                                        auto killIt = std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p.get_PlayerId());
                                        if (killIt != State.KillImmunePlayers.end()) {
                                            State.KillImmunePlayers.erase(killIt);
                                        }
                                    }

                                    killImmuneCount++;
                                    if (killImmunePlayerName.empty())
                                        killImmunePlayerName = convert_from_string(GetPlayerOutfit(p.validate().get_PlayerData())->fields.PlayerName);

                                    SendKillImmuneToggle(false, p.validate().get_PlayerControl());
                                }

                                if (killImmuneCount != 0) {
                                    Toasts::AddToast("Kill Immunity", std::format("Removed kill immunity for {}!",
                                        killImmuneCount == 1 ? killImmunePlayerName : std::format("{} players", killImmuneCount)), ImVec4(1.f, 0.f, 0.f, 1.f));
                                }
                            }
                        }
                    }

                    if (IsInGame() && !selectedPlayer.is_Disconnected() && (IsInMultiplayerGame() || selectedPlayer.is_LocalPlayer()))
                    {
                        if ((!State.SafeMode || (selectedPlayer.is_LocalPlayer() && selectedPlayers.size() == 1)) && AnimatedButton("Complete all Tasks")) {
                            if (State.SafeMode) {
                                CompleteAllTasks();
                            }
                            else {
                                for (auto p : selectedPlayers) {
                                    CompleteAllTasks(p.validate().get_PlayerControl());
                                }
                            }
                        }

                        if (selectedPlayers.size() == 1) {
                            auto tasks = GetNormalPlayerTasks(selectedPlayer.get_PlayerControl());

                            if (State.RevealRoles && PlayerIsImpostor(selectedPlayer.get_PlayerData()))
                            {
                                ImGui::TextColored(ImVec4(0.8F, 0.2F, 0.0F, 1.0F), "Fake Tasks:");
                            }
                            else
                            {
                                ImGui::Text("Tasks:");
                            }

                            bool shouldEndListBox = ImGui::ListBoxHeader("###tasks#list"/*, ImVec2(181, 94) * State.dpiScale*/);

                            if (selectedPlayer.get_PlayerControl()->fields.myTasks == nullptr)
                            {
                                ImGui::Text("ERROR: Could not load tasks.");
                            }
                            else
                            {
                                for (auto task : tasks)
                                {
                                    if (task->fields.taskStep == task->fields.MaxStep)
                                        ImGui::TextColored(ImVec4(0.0F, 1.0F, 0.0F, 1.0F), (std::string(TranslateTaskTypes(task->fields._.TaskType))).c_str());
                                    else {
                                        if ((!State.SafeMode || selectedPlayer.is_LocalPlayer())) {
                                            if (AnimatedButton((std::string(TranslateTaskTypes(task->fields._.TaskType))).c_str()))
                                                State.taskRpcQueue.push(new RpcForceCompleteTask(selectedPlayer.get_PlayerControl(), task->fields._._Id_k__BackingField));
                                        }
                                        else ImGui::Text((std::string(TranslateTaskTypes(task->fields._.TaskType))).c_str());
                                    }
                                }
                            }
                            if (shouldEndListBox)
                                ImGui::ListBoxFooter();
                        }
                    }

                    std::string WarnedfriendCode = convert_from_string(selectedPlayer.get_PlayerData()->fields.FriendCode);
                    auto it = State.WarnedFriendCodes.find(WarnedfriendCode);
                    int warnCount = (it != State.WarnedFriendCodes.end()) ? it->second : 0;
                    static char warnReasonBuf[128] = "";

                    ImGui::NewLine();

                    if ((IsInLobby() || IsInMultiplayerGame()) && (!selectedPlayer.is_LocalPlayer() && selectedPlayers.size() == 1)) {

                        double currentTime = ImGui::GetTime();
                        bool cooldownActive = (State.NotifyWarned && (currentTime - State.LastWarnTime < 3.0));

                        ImVec2 buttonSize = ImVec2(0, 0);
                        buttonSize = ImGui::CalcTextSize("Add Warn");
                        buttonSize.x += ImGui::GetStyle().FramePadding.x * 2;
                        buttonSize.y += ImGui::GetStyle().FramePadding.y * 2;

                        if (!cooldownActive) {
                            if (ImGui::Button("Add Warn")) {
                                if (strlen(warnReasonBuf) > 0) {
                                    std::string reasonStr = warnReasonBuf;
                                    State.WarnedFriendCodes[WarnedfriendCode] = warnCount + 1;
                                    State.WarnReasons[WarnedfriendCode].push_back(reasonStr);
                                    warnReasonBuf[0] = '\0';
                                    State.Save();

                                    if (State.NotifyWarned) {
                                        State.LastWarnTime = currentTime;

                                        for (auto& player : GetAllPlayerControl()) {
                                            if (!player) continue;
                                            auto pdata = GetPlayerDataById(player->fields.PlayerId);
                                            if (!pdata) continue;

                                            std::string fc = convert_from_string(pdata->fields.FriendCode);
                                            if (fc == WarnedfriendCode) {
                                                SendPrivateWarnMessage(player, reasonStr.c_str(), warnCount + 1);
                                                break;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        else {
                            ImGui::Dummy(buttonSize);
                        }

                        ImGui::SameLine();
                        ImGui::Text("Total Warns: %d", warnCount);

                        ImGui::InputText("Warn Reason", warnReasonBuf, IM_ARRAYSIZE(warnReasonBuf));
                        ImGui::TextColored(ImVec4(1.f, 0.f, 0.f, 1.f), "Requirement: Enter Warn Reason.");

                        ImGui::NewLine();

                        auto& warnReasons = State.WarnReasons[WarnedfriendCode];
                        if (!warnReasons.empty()) {
                            ImGui::Text("Warn Reasons:");

                            static int selectedReason = 0;
                            selectedReason = std::clamp(selectedReason, 0, (int)warnReasons.size() - 1);

                            std::vector<std::string> numberedReasons;
                            numberedReasons.reserve(warnReasons.size());
                            for (size_t i = 0; i < warnReasons.size(); ++i) {
                                numberedReasons.push_back(std::format("[{}] {}", i + 1, warnReasons[i]));
                            }

                            std::vector<const char*> reasonCStrs;
                            for (const auto& str : numberedReasons) reasonCStrs.push_back(str.c_str());

                            ImGui::PushItemWidth(200);
                            ImGui::ListBox("##WarnReasonList", &selectedReason, reasonCStrs.data(), (int)reasonCStrs.size());
                            ImGui::PopItemWidth();

                            ImGui::SameLine();
                            if (ImGui::Button("Delete")) {
                                if (selectedReason >= 0 && selectedReason < (int)warnReasons.size()) {
                                    warnReasons.erase(warnReasons.begin() + selectedReason);
                                    selectedReason = 0;

                                    if (--State.WarnedFriendCodes[WarnedfriendCode] <= 0) {
                                        State.WarnedFriendCodes.erase(WarnedfriendCode);
                                        State.WarnReasons.erase(WarnedfriendCode);
                                    }

                                    State.Save();
                                }
                            }
                        }
                    }
                }

                if (openTrolling && selectedPlayer.has_value()) {
                    if ((IsHost() && IsInGame()) || !State.SafeMode) {
                        if (AnimatedButton("Send Blank Chat As")) {
                            for (auto p : selectedPlayers) {
                                if (IsInGame()) State.rpcQueue.push(new RpcSendChatNote(p.validate().get_PlayerControl(), 1));
                                if (IsInLobby()) State.lobbyRpcQueue.push(new RpcSendChatNote(p.validate().get_PlayerControl(), 1));
                            }
                        }
                        /*ImGui::SameLine();
                        if (AnimatedButton("Spam Blank Chat As")) {
                            for (auto p : selectedPlayers) {
                                if (IsInGame()) State.rpcQueue.push(new RpcSpamChatNote(p.validate().get_PlayerControl()));
                                if (IsInLobby()) State.lobbyRpcQueue.push(new RpcSpamChatNote(p.validate().get_PlayerControl()));
                            }
                        }*/
                    }

                    if ((IsHost() || !State.SafeMode) && IsInGame() && selectedPlayers.size() == 1) {
                        if (!State.InMeeting) {
                            if (AnimatedButton("Force Meeting By") && !GetPlayerData(selectedPlayer.get_PlayerControl())->fields.IsDead) {
                                if (IsHost() || !State.SafeMode) State.rpcQueue.push(new RpcForceReportBody(selectedPlayer.get_PlayerControl(), {}));
                                else {
                                    State.rpcQueue.push(new RpcReportBody(selectedPlayer));
                                    State.rpcQueue.push(new RpcForceMeeting(selectedPlayer.get_PlayerControl(), {}));
                                }
                            }
                        }
                        else {
                            if (AnimatedButton("Force Meeting By")) {
                                State.rpcQueue.push(new RpcForceMeeting(selectedPlayer.get_PlayerControl(), {}));
                            }
                        }
                    }

                    if ((IsHost() || !State.SafeMode) && selectedPlayer.has_value() && IsInGame() && selectedPlayers.size() == 1) {
                        ImGui::SameLine();
                        if (!State.InMeeting) {
                            if (!selectedPlayer.get_PlayerData()->fields.IsDead && AnimatedButton("Self-Report")) {
                                if (IsHost() || !State.SafeMode) State.rpcQueue.push(new RpcForceReportBody(selectedPlayer.get_PlayerControl(), selectedPlayer));
                                else {
                                    State.rpcQueue.push(new RpcReportBody(selectedPlayer));
                                    State.rpcQueue.push(new RpcForceMeeting(selectedPlayer.get_PlayerControl(), selectedPlayer));
                                }
                            }
                        }
                        else {
                            if (AnimatedButton("Self-Report")) {
                                State.rpcQueue.push(new RpcForceMeeting(selectedPlayer.get_PlayerControl(), State.selectedPlayer));
                            }
                        }
                    }

                    if (selectedPlayers.size() == 1) {
                        app::NetworkedPlayerInfo_PlayerOutfit* outfit = GetPlayerOutfit(selectedPlayer.get_PlayerData());
                        if (outfit != NULL) {
                            auto petId = outfit->fields.PetId;
                            auto skinId = outfit->fields.SkinId;
                            auto hatId = outfit->fields.HatId;
                            auto visorId = outfit->fields.VisorId;
                            auto colorId = outfit->fields.ColorId;
                            auto namePlateId = outfit->fields.NamePlateId;
                            std::queue<RPCInterface*>* queue = nullptr;
                            if (IsInGame())
                                queue = &State.rpcQueue;
                            else if (IsInLobby())
                                queue = &State.lobbyRpcQueue;

                            if (!selectedPlayer.is_LocalPlayer()) {
                                if (!State.activeImpersonation && AnimatedButton(!State.SafeMode ? "Impersonate" : "Copy Outfit")) {
                                    if (queue != nullptr) {
                                        if (IsHost() || !State.SafeMode)
                                            queue->push(new RpcForceColor(*Game::pLocalPlayer, colorId));
                                        else
                                            queue->push(new RpcSetColor(GetRandomColorId()));
                                        queue->push(new RpcSetPet(petId));
                                        queue->push(new RpcSetSkin(skinId));
                                        queue->push(new RpcSetVisor(visorId));
                                        queue->push(new RpcSetHat(hatId));
                                        queue->push(new RpcSetNamePlate(namePlateId));
                                        if (!State.SafeMode) ImpersonateName(selectedPlayer.get_PlayerData());
                                        queue->push(new RpcSetLevel(*Game::pLocalPlayer, selectedPlayer.get_PlayerData()->fields.PlayerLevel));
                                        State.activeImpersonation = true;
                                    }
                                }
                                ImGui::SetNextItemWidth(300 * State.dpiScale);
                                if (ImGui::CollapsingHeader("Cosmetics Stealer")) {
                                    if (!State.SafeMode) {
                                        if (AnimatedButton("Name"))
                                            ImpersonateName(selectedPlayer.get_PlayerData());
                                        ImGui::SameLine();
                                    }
                                    if (IsHost() || !State.SafeMode) {
                                        if (AnimatedButton("Color") && queue != nullptr)
                                            queue->push(new RpcForceColor(*Game::pLocalPlayer, colorId));
                                        ImGui::SameLine();
                                    }
                                    if (AnimatedButton("Hat") && queue != nullptr)
                                        queue->push(new RpcSetHat(hatId));
                                    ImGui::SameLine();
                                    if (AnimatedButton("Skin") && queue != nullptr)
                                        queue->push(new RpcSetSkin(skinId));

                                    if (AnimatedButton("Visor") && queue != nullptr)
                                        queue->push(new RpcSetVisor(visorId));
                                    ImGui::SameLine();
                                    if (AnimatedButton("Pet") && queue != nullptr)
                                        queue->push(new RpcSetPet(petId));
                                    ImGui::SameLine();
                                    if (AnimatedButton("Nameplate") && queue != nullptr)
                                        queue->push(new RpcSetNamePlate(namePlateId));
                                }
                            }

                            ImGui::SetNextItemWidth(300 * State.dpiScale);
                            if (ImGui::CollapsingHeader("Cosmetics Resetter")) {
                                if (!State.SafeMode) {
                                    if (AnimatedButton("Name ", true, ImVec2(0, 0)) && queue != nullptr)
                                        queue->push(new RpcSetName(State.originalName));
                                    ImGui::SameLine();
                                }
                                if (AnimatedButton("Color ", true, ImVec2(0, 0)) && queue != nullptr) {
                                    if (IsHost() || !State.SafeMode) queue->push(new RpcForceColor(*Game::pLocalPlayer, State.originalColor));
                                    else queue->push(new RpcSetColor(State.originalColor));
                                }
                                ImGui::SameLine();
                                if (AnimatedButton("Hat ", true, ImVec2(0, 0)) && queue != nullptr)
                                    queue->push(new RpcSetHat(State.originalHat));
                                ImGui::SameLine();
                                if (AnimatedButton("Skin ", true, ImVec2(0, 0)) && queue != nullptr)
                                    queue->push(new RpcSetSkin(State.originalSkin));

                                if (AnimatedButton("Visor ", true, ImVec2(0, 0)) && queue != nullptr)
                                    queue->push(new RpcSetVisor(State.originalVisor));
                                ImGui::SameLine();
                                if (AnimatedButton("Pet ", true, ImVec2(0, 0)) && queue != nullptr)
                                    queue->push(new RpcSetPet(State.originalNamePlate));
                                ImGui::SameLine();
                                if (AnimatedButton("Nameplate ", true, ImVec2(0, 0)) && queue != nullptr)
                                    queue->push(new RpcSetNamePlate(State.originalNamePlate));
                            }
                        }
                    }

                    if (!State.SafeMode && AnimatedButton("Impersonate Everyone To") && selectedPlayers.size() == 1) {
                        app::NetworkedPlayerInfo_PlayerOutfit* outfit = GetPlayerOutfit(selectedPlayer.get_PlayerData());
                        auto petId = outfit->fields.PetId;
                        auto skinId = outfit->fields.SkinId;
                        auto hatId = outfit->fields.HatId;
                        auto visorId = outfit->fields.VisorId;
                        auto colorId = outfit->fields.ColorId;
                        auto namePlateId = outfit->fields.NamePlateId;
                        std::queue<RPCInterface*>* queue = nullptr;
                        if (IsInGame())
                            queue = &State.rpcQueue;
                        else if (IsInLobby())
                            queue = &State.lobbyRpcQueue;
                        if (queue != nullptr) {
                            for (auto p : GetAllPlayerControl()) {
                                if (p == selectedPlayer.get_PlayerControl()) continue; //preserve the original player
                                std::string name = convert_from_string(NetworkedPlayerInfo_get_PlayerName(selectedPlayer.get_PlayerData(), NULL))
                                    + std::format("<size=0>{}</size>", p->fields.PlayerId);
                                queue->push(new RpcForceColor(p, GetRandomColorId()));
                                queue->push(new RpcForcePet(p, petId));
                                queue->push(new RpcForceSkin(p, skinId));
                                queue->push(new RpcForceVisor(p, visorId));
                                queue->push(new RpcForceHat(p, hatId));
                                queue->push(new RpcForceNamePlate(p, namePlateId));
                                queue->push(new RpcForceName(p, name));
                                queue->push(new RpcSetLevel(p, selectedPlayer.get_PlayerData()->fields.PlayerLevel));
                                State.activeImpersonation = true;
                            }
                        }
                    }

                    if (State.activeImpersonation)
                    {
                        if (AnimatedButton(!State.SafeMode ? "Reset Impersonation" : "Reset Original Outfit"))
                        {
                            ControlAppearance(false);
                        }
                    }

                    if (!State.SafeMode && IsInLobby() && AnimatedButton(selectedPlayers.size() == 1 ? "Allow Player to NoClip" : "Allow Players to NoClip")) {
                        for (auto p : selectedPlayers) {
                            if (!p.has_value()) continue;
                            if (p.validate().is_LocalPlayer()) State.NoClip = true;
                            else State.lobbyRpcQueue.push(new RpcMurderLoop(*Game::pLocalPlayer, p.validate().get_PlayerControl(), 1, true));
                        }
                        if (selectedPlayers.size() == 1) {
                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) continue;
                                Toasts::AddToast("Allow Player to NoClip", std::format("Allowed {} to NoClip!",
                                    convert_from_string(NetworkedPlayerInfo_get_PlayerName(p.validate().get_PlayerData(), NULL))), ImVec4(0.f, 1.f, 1.f, 1.f));
                                break;
                            }
                        }
                        else {
                            Toasts::AddToast("Allow Player to NoClip", std::format("Allowed {} players to NoClip!", selectedPlayers.size()),
                                ImVec4(0.f, 1.f, 1.f, 1.f));
                        }
                    }

                    if (!State.SafeMode) {
                        if (AnimatedButton("Suicide")) {
                            for (auto p : selectedPlayers) {
                                auto validPlayer = p.validate();
                                if (IsInGame()) {
                                    State.rpcQueue.push(new RpcMurderPlayer(validPlayer.get_PlayerControl(), validPlayer.get_PlayerControl(),
                                        validPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                }
                                else if (IsInLobby()) {
                                    State.lobbyRpcQueue.push(new RpcMurderPlayer(validPlayer.get_PlayerControl(), validPlayer.get_PlayerControl(),
                                        validPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                }
                            }
                        }
                        ImGui::SameLine();
                        if (AnimatedButton("Exile")) {
                            for (auto p : selectedPlayers) {
                                if (IsInGame()) State.rpcQueue.push(new RpcExiled(p.validate().get_PlayerControl(), true));
                                else State.lobbyRpcQueue.push(new RpcExiled(p.validate().get_PlayerControl(), true));
                            }
                        }
                    }

                    if ((IsHost() || !State.SafeMode) && selectedPlayers.size() == 1) {
                        if (IsInGame()) {
                            if (!State.murderLoop && AnimatedButton("Murder Loop")) {
                                State.murderCount = 200; //controls how many times the player is to be murdered
                                State.murderLoop = true;
                            }
                            if (State.murderLoop && AnimatedButton("Stop Murder Loop")) {
                                State.murderLoop = false;
                                State.murderCount = 0;
                            }
                            ImGui::SameLine();
                            ImGui::Text(std::format("({})", 200 - State.murderCount).c_str());
                        }
                    }

                    if (!State.SafeMode && IsInGame() && selectedPlayers.size() == 1) {
                        ImGui::SameLine();
                        if (!State.suicideLoop && AnimatedButton("Suicide Loop")) {
                            State.suicideCount = 200; //controls how many times the player is to be murdered
                            State.suicideLoop = true;
                        }
                        if (State.suicideLoop && AnimatedButton("Stop Suicide Loop")) {
                            State.suicideCount = 0;
                            State.suicideLoop = false;
                        }
                        ImGui::SameLine();
                        ImGui::Text(std::format("Stop Suicide Loop ({})", 800 - State.suicideCount * 4).c_str());
                    }

                    if (!State.SafeMode && selectedPlayers.size() == 1 && IsInGame()) {
                        if (AnimatedButton("Kill Crewmates By")) {
                            for (auto player : GetAllPlayerControl()) {
                                if (!PlayerIsImpostor(GetPlayerData(player))) {
                                    if (!State.SafeMode) {
                                        if (IsInGame()) {
                                            State.rpcQueue.push(new RpcMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                                selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                        }
                                        else if (IsInLobby()) {
                                            State.lobbyRpcQueue.push(new RpcMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                                selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                        }
                                    }
                                    else {
                                        if (IsInGame()) {
                                            State.rpcQueue.push(new FakeMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                                selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                        }
                                        else if (IsInLobby()) {
                                            State.lobbyRpcQueue.push(new FakeMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                                selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                        }
                                    }
                                }
                            }
                        }
                        if (AnimatedButton("Kill Impostors By") && IsInGame()) {
                            for (auto player : GetAllPlayerControl()) {
                                if (!State.SafeMode) {
                                    if (IsInGame()) {
                                        State.rpcQueue.push(new RpcMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                            selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                    }
                                    else if (IsInLobby()) {
                                        State.lobbyRpcQueue.push(new RpcMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                            selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                    }
                                }
                                else {
                                    if (IsInGame()) {
                                        State.rpcQueue.push(new FakeMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                            selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                    }
                                    else if (IsInLobby()) {
                                        State.lobbyRpcQueue.push(new FakeMurderPlayer(selectedPlayer.get_PlayerControl(), player,
                                            selectedPlayer.get_PlayerControl()->fields.protectedByGuardianId < 0 || State.BypassAngelProt));
                                    }
                                }
                            }
                        }
                    }

                    std::queue<RPCInterface*>* queue = nullptr;
                    if (IsInGame())
                        queue = &State.rpcQueue;
                    else if (IsInLobby())
                        queue = &State.lobbyRpcQueue;

                    if ((IsHost() && IsInGame()) || !State.SafeMode)
                    {
                        if (AnimatedButton(selectedPlayers.size() == 1 ? "Shapeshift Player To..." : "Shapeshift Players To...")) {
                            selectingShiftingToPlayer = true;
                            for (PlayerSelection ps : selectedPlayers) {
                                playersToShift.push_back(ps.get_PlayerId());

                                auto outfit = GetPlayerOutfit(ps.validate().get_PlayerData());
                                if (selectedPlayers.size() == 1 && outfit != nullptr)
                                    playerToShiftName = convert_from_string(outfit->fields.PlayerName);
                            }
                        }
                        ImGui::SameLine();
                        if (AnimatedButton(selectedPlayers.size() == 1 ? "Unshift Player" : "Unshift Players")) {
                            for (PlayerSelection ps : selectedPlayers) {
                                auto validPlayer = ps.validate();
                                if (IsHost()) {
                                    queue->push(new RpcShapeshiftAsHost(validPlayer.get_PlayerControl(), validPlayer, true));
                                }
                                else {
                                    queue->push(new RpcShapeshift(validPlayer.get_PlayerControl(), validPlayer, true));
                                }
                            }
                        }

                        if (AnimatedButton(selectedPlayers.size() == 1 ? "Turn Player Into..." : "Turn Players Into...")) {
                            selectingTurningToPlayer = true;
                            for (PlayerSelection ps : selectedPlayers) {
                                if (!ps.has_value()) continue;
                                playersToShift.push_back(ps.get_PlayerId());

                                auto outfit = GetPlayerOutfit(ps.validate().get_PlayerData());
                                if (selectedPlayers.size() == 1 && outfit != nullptr)
                                    playerToShiftName = convert_from_string(outfit->fields.PlayerName);
                            }
                        }
                        ImGui::SameLine();
                        if (AnimatedButton(selectedPlayers.size() == 1 ? "Reset Player" : "Reset Players")) {
                            for (PlayerSelection ps : selectedPlayers) {
                                auto validPlayer = ps.validate();
                                if (IsHost()) {
                                    queue->push(new RpcShapeshiftAsHost(validPlayer.get_PlayerControl(), validPlayer, false));
                                }
                                else {
                                    queue->push(new RpcShapeshift(validPlayer.get_PlayerControl(), validPlayer, false));
                                }
                            }
                        }

                        ImGui::NewLine();

                        if (selectedPlayers.size() == 1 && AnimatedButton("Shift Everyone To"))
                        {
                            for (auto player : GetAllPlayerControl()) {
                                if (IsHost()) {
                                    queue->push(new RpcShapeshiftAsHost(player, State.selectedPlayer, true));
                                }
                                else {
                                    queue->push(new RpcShapeshift(player, State.selectedPlayer, true));
                                }
                            }
                        }
                        if (selectedPlayers.size() == 1) ImGui::SameLine();
                        if (AnimatedButton("Unshift Everyone"))
                        {
                            for (auto player : GetAllPlayerControl()) {
                                if (IsHost()) {
                                    queue->push(new RpcShapeshiftAsHost(player, PlayerSelection(player), true));
                                }
                                else {
                                    queue->push(new RpcShapeshift(player, PlayerSelection(player), true));
                                }
                            }
                        }

                        if (selectedPlayers.size() == 1 && AnimatedButton("Turn Everyone Into"))
                        {
                            for (auto player : GetAllPlayerControl()) {
                                if (IsHost()) {
                                    queue->push(new RpcShapeshiftAsHost(player, State.selectedPlayer, false));
                                }
                                else {
                                    queue->push(new RpcShapeshift(player, State.selectedPlayer, false));
                                }
                            }
                        }
                        if (selectedPlayers.size() == 1) ImGui::SameLine();
                        if (AnimatedButton("Reset Everyone"))
                        {
                            for (auto player : GetAllPlayerControl()) {
                                if (IsHost()) {
                                    queue->push(new RpcShapeshiftAsHost(player, PlayerSelection(player), false));
                                }
                                else {
                                    queue->push(new RpcShapeshift(player, PlayerSelection(player), false));
                                }
                            }
                        }

                        if (!State.SafeMode && selectedPlayers.size() == 1 && selectedPlayer.has_value()) {
                            auto roleType = selectedPlayer.get_PlayerData()->fields.RoleType;
                            if (roleType == RoleTypes__Enum::Phantom) {
                                if (AnimatedButton("Force Vanish"))
                                {
                                    for (auto p : selectedPlayers) {
                                        auto validPlayer = p.validate();
                                        if (IsInGame()) {
                                            State.rpcQueue.push(new RpcVanish(validPlayer.get_PlayerControl()));
                                        }
                                        else if (IsInLobby()) {
                                            State.lobbyRpcQueue.push(new RpcVanish(validPlayer.get_PlayerControl()));
                                        }
                                    }
                                }
                                ImGui::SameLine();
                                if (AnimatedButton("Force Appear"))
                                {
                                    for (auto p : selectedPlayers) {
                                        auto validPlayer = p.validate();
                                        if (IsInGame()) {
                                            State.rpcQueue.push(new RpcVanish(validPlayer.get_PlayerControl(), true));
                                        }
                                        else if (IsInLobby()) {
                                            State.lobbyRpcQueue.push(new RpcVanish(validPlayer.get_PlayerControl(), true));
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if ((IsHost() || !State.SafeMode) && State.InMeeting && selectedPlayers.size() == 1) {
                        if (AnimatedButton("Vote Off")) {
                            State.VoteOffPlayerId = selectedPlayer.get_PlayerControl()->fields.PlayerId;
                            for (auto player : GetAllPlayerControl()) {
                                State.rpcQueue.push(new RpcVotePlayer(player, selectedPlayer.get_PlayerControl()));
                            }
                        }
                        /*ImGui::SameLine();
                        if (AnimatedButton("Force Overrule")) {
                            State.taskRpcQueue.push(new RpcOverrulePlayer(selectedPlayer.get_PlayerControl()));
                            State.taskRpcQueue.push(new RpcEndMeeting());
                        }*/
                    }

                    if (!selectedPlayer.is_LocalPlayer() && selectedPlayers.size() == 1) {
                        if (AnimatedButton("Teleport To")) {
                            if (IsInGame())
                                State.rpcQueue.push(new RpcSnapTo(GetTrueAdjustedPosition(selectedPlayer.get_PlayerControl())));
                            else if (IsInLobby())
                                State.lobbyRpcQueue.push(new RpcSnapTo(GetTrueAdjustedPosition(selectedPlayer.get_PlayerControl())));
                        }
                    }
                    if (!selectedPlayer.is_LocalPlayer() && !State.SafeMode) {
                        ImGui::SameLine();
                        if (AnimatedButton("Teleport To You")) {
                            for (auto p : selectedPlayers) {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcForceSnapTo(p.validate().get_PlayerControl(), GetTrueAdjustedPosition(*Game::pLocalPlayer)));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcForceSnapTo(p.validate().get_PlayerControl(), GetTrueAdjustedPosition(*Game::pLocalPlayer)));
                            }
                        }
                    }

                    if ((IsInGame() || IsInLobby()) && selectedPlayer.has_value() && selectedPlayers.size() == 1)
                    {
                        if (State.ActiveAttach && selectedPlayer.has_value() && (State.playerToAttach.equals(State.selectedPlayer) || selectedPlayer.is_LocalPlayer())) {
                            if (AnimatedButton(State.AprilFoolsMode ? "Stop Backshotting" : "Stop Attaching")) {
                                State.playerToAttach = {};
                                State.ActiveAttach = false;
                            }
                        }
                        else {
                            if (!selectedPlayer.is_LocalPlayer() && AnimatedButton(State.AprilFoolsMode ? "Backshot To" : "Attach To")) {
                                State.playerToAttach = State.selectedPlayer;
                                State.ActiveAttach = true;
                            }
                        }
                    }

                    if ((IsHost() || !State.SafeMode) && selectedPlayers.size() == 1 && !selectedPlayer.get_PlayerData()->fields.IsDead) {
                        if (AnimatedButton("Turn into Ghost"))
                        {
                            if (PlayerIsImpostor(selectedPlayer.get_PlayerData())) {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), RoleTypes__Enum::ImpostorGhost));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), RoleTypes__Enum::ImpostorGhost));
                            }
                            else {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), RoleTypes__Enum::CrewmateGhost));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), RoleTypes__Enum::CrewmateGhost));
                            }
                        }
                    }

                    if ((IsHost() || !State.SafeMode) && IsInGame() && selectedPlayers.size() > 0) {
                        if (AnimatedButton("Clear Task List")) {
                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) continue;
                                State.rpcQueue.push(new RpcClearTasks(p.validate().get_PlayerControl()));
                            }
                        }
                        ImGui::SameLine();
                        if (AnimatedButton("Spam Task List")) {
                            for (auto p : selectedPlayers) {
                                if (!p.has_value()) continue;
                                State.rpcQueue.push(new RpcSpamTasks(p.validate().get_PlayerControl()));
                            }
                        }
                    }

                    if ((IsHost() || !State.SafeMode) && (IsInGame() || IsInLobby()) && selectedPlayers.size() == 1) {
                        if (!IsInMultiplayerGame() || !selectedPlayer.get_PlayerControl()->fields.roleAssigned)
                        {
                        if (CustomListBoxIntColored("Select Role", &State.FakeRole, FAKEROLES, 100.0f * State.dpiScale, ImVec4(0.f, 0.f, 0.f, 0.f), 0, "", FAKEROLE_NAMES_COLOR, IM_ARRAYSIZE(FAKEROLE_NAMES_COLOR))) {
                                // for some reason, detective is 12 (0x0c) instead of 11, viper is 18 (0x12) instead of 12, and influencer (SpiritGuide) is 21 (0x15) instead of 20
                                if (State.FakeRole >= 14) State.FakeRoleId = State.FakeRole + 7;
                                else if (State.FakeRole >= 12) State.FakeRoleId = State.FakeRole + 6;
                                else if (State.FakeRole == 11) State.FakeRoleId = State.FakeRole + 1;
                                else State.FakeRoleId = State.FakeRole;
                                State.Save();
                            }
                            ImGui::SameLine();
                            if (AnimatedButton("Set Role"))
                            {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), RoleTypes__Enum(State.FakeRoleId)));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), RoleTypes__Enum(State.FakeRoleId)));
                            }
                        }
                        else {
                            static int ghostRole = 0;
                            if (CustomListBoxIntColored("Select Role", &ghostRole, GHOSTROLES, 100.0f * State.dpiScale, ImVec4(0.f, 0.f, 0.f, 0.f), 0, "", GHOSTROLE_NAMES_COLOR, IM_ARRAYSIZE(GHOSTROLE_NAMES_COLOR)))
                                State.Save();
                            ImGui::SameLine();
                            if (AnimatedButton("Set Role"))
                            {
                                auto roleType = RoleTypes__Enum::CrewmateGhost;
                                switch (ghostRole) {
                                case 0:
                                    roleType = RoleTypes__Enum::GuardianAngel;
                                    break;
                                case 1:
                                    roleType = RoleTypes__Enum::CrewmateGhost;
                                    break;
                                case 2:
                                    roleType = RoleTypes__Enum::ImpostorGhost;
                                    break;
                                case 3:
                                    roleType = RoleTypes__Enum::SpiritGuide;
                                    break;
                                }
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), roleType));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcSetRole(selectedPlayer.get_PlayerControl(), roleType));
                            }
                        }
                    }

                    if (GameOptions().GetBool(BoolOptionNames__Enum::VisualTasks)) {
                        if (!State.SafeMode && AnimatedButton("Set Scanner")) {
                            for (auto p : selectedPlayers) {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcForceScanner(p.validate().get_PlayerControl(), true));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcForceScanner(p.validate().get_PlayerControl(), true));
                            }
                        }
                        ImGui::SameLine();
                        if (!State.SafeMode && AnimatedButton("Stop Scanner")) {
                            for (auto p : selectedPlayers) {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcForceScanner(p.validate().get_PlayerControl(), false));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcForceScanner(p.validate().get_PlayerControl(), false));
                            }
                        }
                    }
                    ImGui::NewLine();
                    if (IsHost() && (IsInGame() || IsInLobby())) {
                        CustomListBoxIntColored(" ", &forcedColor, COLORS, 85.0f * State.dpiScale, ImVec4(0.f, 0.f, 0.f, 0.f), 0, "", COLOR_NAMES_COLOR, IM_ARRAYSIZE(COLOR_NAMES_COLOR));
                        ImGui::SameLine();
                        if (AnimatedButton("Force Color"))
                        {
                            if (IsInGame())
                                State.rpcQueue.push(new RpcForceColor(selectedPlayer.get_PlayerControl(), forcedColor));
                            else if (IsInLobby())
                                State.lobbyRpcQueue.push(new RpcForceColor(selectedPlayer.get_PlayerControl(), forcedColor));
                        }

                        if (AnimatedButton("Randomize Color"))
                        {
                            if (IsInGame())
                                State.rpcQueue.push(new RpcForceColor(selectedPlayer.get_PlayerControl(), GetRandomColorId()));
                            else if (IsInLobby())
                                State.lobbyRpcQueue.push(new RpcForceColor(selectedPlayer.get_PlayerControl(), GetRandomColorId()));
                        }

                        auto pid = selectedPlayer.get_PlayerData()->fields.PlayerId;
                        bool isColorCycling = std::find(State.ColorCycledPlayers.begin(), State.ColorCycledPlayers.end(), pid) != State.ColorCycledPlayers.end();
                        if (AnimatedButton(isColorCycling ? "Stop Cycling Colors" : "Cycle Colors")) {
                            if (isColorCycling) {
                                State.ColorCycledPlayers.erase(std::remove(State.ColorCycledPlayers.begin(), State.ColorCycledPlayers.end(), pid), State.ColorCycledPlayers.end());
                            }
                            else
                                State.ColorCycledPlayers.push_back(pid);
                        }

                        ImGui::Text("Change cycling interval in Self > Randomizers!");
                    }

                    if (IsHost() && (IsInGame() || IsInLobby()) && !selectedPlayer.is_LocalPlayer() && selectedPlayers.size() == 1) {
                        auto pid = selectedPlayer.get_PlayerData()->fields.PlayerId;
                    }

                    if (State.selectedPlayers.size() == 1) {
                        if ((IsInGame() || IsInLobby()) && !selectedPlayer.is_Disconnected() && !selectedPlayer.is_LocalPlayer())
                        {
                            if (State.playerToWhisper.equals(State.selectedPlayer) && State.activeWhisper) {
                                if (AnimatedButton("Stop Whispering To")) {
                                    State.playerToWhisper = {};
                                    State.activeWhisper = false;
                                }
                            }
                            else {
                                if (AnimatedButton("Whisper To")) {
                                    State.playerToWhisper = State.selectedPlayer;
                                    State.activeWhisper = true;
                                }
                            }
                        }
                        //we have to send these rpc messages as ourselves since anticheat only allows you to send rpcs with your own net id
                        /*if (AnimatedButton(!State.SafeMode ? "Force AUM Detection" : "Fake AUM Detection")) {
                            if (IsInGame()) State.rpcQueue.push(new RpcForceDetectAum(selectedPlayer, !State.SafeMode));
                            if (IsInLobby()) State.lobbyRpcQueue.push(new RpcForceDetectAum(selectedPlayer, !State.SafeMode));
                        }
                        ImGui::SameLine();*/
                        if (!State.SafeMode) {
                            static std::string scMessage = "";
                            if (AnimatedButton("Force SickoChat")) {
                                if (IsInGame()) State.rpcQueue.push(new RpcForceSickoChat(selectedPlayer, scMessage));
                                if (IsInLobby()) State.lobbyRpcQueue.push(new RpcForceSickoChat(selectedPlayer, scMessage));
                            }

                            InputString("SC Message", &scMessage);
                        }


                        if (!State.SafeMode && (IsInGame() || IsInLobby()) && !selectedPlayer.is_Disconnected() && !selectedPlayer.is_LocalPlayer())
                        {
                            if (State.playerToChatAs.equals(State.selectedPlayer) && State.activeChatSpoof) {
                                if (AnimatedButton("Stop Chatting As")) {
                                    State.playerToChatAs = {};
                                    State.activeChatSpoof = false;
                                }
                            }
                            else {
                                if (AnimatedButton("Chat As")) {
                                    State.playerToChatAs = State.selectedPlayer;
                                    State.activeChatSpoof = true;
                                }
                            }
                        }
                    }
                }
                if (openInfo && selectedPlayer.has_value() && selectedPlayers.size() == 1 && !selectedPlayer.get_PlayerControl()->fields.notRealPlayer) {
                    ImGui::Dummy(ImVec2(3, 3) * State.dpiScale);
                    if (AnimatedButton("Steal Data")) {
                        State.StealedPUID = convert_from_string(selectedPlayer.get_PlayerData()->fields.Puid);
                        State.StealedFC = convert_from_string(selectedPlayer.get_PlayerData()->fields.FriendCode);
                        State.Save();
                    }
                    ImGui::Dummy(ImVec2(15, 15) * State.dpiScale);
                    InputString("PUID", &State.StealedPUID);
                    ImGui::Dummy(ImVec2(2, 2) * State.dpiScale);
                    InputString("Friend Code", &State.StealedFC);
                    ImGui::Dummy(ImVec2(10, 10) * State.dpiScale);
                    {
                        if (convert_from_string(selectedPlayer.get_PlayerData()->fields.Puid) != "" && AnimatedButton("Copy PUID"))
                            ClipboardHelper_PutClipboardString(selectedPlayer.get_PlayerData()->fields.Puid, NULL);
                    }
                    ImGui::SameLine();
                    {
                        if (convert_from_string(selectedPlayer.get_PlayerData()->fields.FriendCode) != "" && AnimatedButton("Copy Friend Code"))
                            ClipboardHelper_PutClipboardString(selectedPlayer.get_PlayerData()->fields.FriendCode, NULL);
                    }

                    static int reportReason = 0;
                    if (AnimatedButton("Report Player")) {
                        if (IsInGame()) State.rpcQueue.push(new ReportPlayer(selectedPlayer.get_PlayerControl(), (ReportReasons__Enum)reportReason));
                        if (IsInLobby()) State.lobbyRpcQueue.push(new ReportPlayer(selectedPlayer.get_PlayerControl(), (ReportReasons__Enum)reportReason));
                    }

                    ImGui::Text("Reason");

                    const std::vector<const char*> REPORTREASONS = { "Inappropriate Name", "Inappropriate Chat", "Cheating/Hacking", "Harassment/Misconduct" };

                    CustomListBoxInt("  ", &reportReason, REPORTREASONS);

                    ImGui::Dummy(ImVec2(10, 10) * State.dpiScale);

                    if (State.TempBanEnabled && IsHost() && !selectedPlayer.is_LocalPlayer()) {
                        static int banDays = 0, banHours = 0, banMinutes = 0, banSeconds = 0;

                        ImGui::PushItemWidth(200);
                        ImGui::InputInt("Days", &banDays);     banDays = std::max<int>(0, banDays);
                        ImGui::InputInt("Hours", &banHours);   banHours = std::clamp(banHours, 0, 23);
                        ImGui::InputInt("Minutes", &banMinutes); banMinutes = std::clamp(banMinutes, 0, 59);
                        ImGui::InputInt("Seconds", &banSeconds); banSeconds = std::clamp(banSeconds, 0, 59);
                        ImGui::PopItemWidth();

                        if (ImGui::Button("Confirm TempBan")) {
                            std::string targetFC = convert_from_string(selectedPlayer.get_PlayerData()->fields.FriendCode);
                            std::string selfFC = convert_from_string((*Game::pLocalPlayer)->fields.FriendCode);
                            if (!targetFC.empty() && targetFC != selfFC) {
                                int64_t totalSeconds = 0;
                                totalSeconds += static_cast<int64_t>(banDays) * 86400;
                                totalSeconds += static_cast<int64_t>(banHours) * 3600;
                                totalSeconds += static_cast<int64_t>(banMinutes) * 60;
                                totalSeconds += static_cast<int64_t>(banSeconds);

                                if (totalSeconds > State.MAX_BAN_SECONDS) {
                                    totalSeconds = State.MAX_BAN_SECONDS;
                                }

                                if (totalSeconds > 0) {
                                    auto now = std::chrono::system_clock::now();
                                    auto banEnd = now + std::chrono::seconds(totalSeconds);

                                    State.TempBannedFCs[targetFC] = banEnd;
                                    State.Save();

                                    auto p = selectedPlayer.get_PlayerControl();
                                    // Main & first ban (new temp-banned user):
                                    if (IsInGame()) {
                                        State.rpcQueue.push(new PunishPlayer(p, false));
                                    }
                                    if (IsInLobby()) {
                                        State.lobbyRpcQueue.push(new PunishPlayer(p, false));
                                    }
                                }
                            }
                        }
                    }

                    if (IsHost() && !selectedPlayer.is_LocalPlayer()) {
                        ImGui::Dummy(ImVec2(0, 8) * State.dpiScale);
                        std::string targetFC = convert_from_string(selectedPlayer.get_PlayerData()->fields.FriendCode);
                        if (targetFC.empty()) {
                            ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "No friend code available for this player.");
                        }
                        else if (State.Mod_RoleNames.size() <= 1) { 
                            ImGui::TextDisabled("No roles created yet - add some in the Host tab.");
                        }
                        else {
                            static int addRoleIndex = 0; // index into the assignable roles only (excludes "Everyone")
                            int assignableCount = (int)State.Mod_RoleNames.size() - 1;
                            addRoleIndex = std::clamp(addRoleIndex, 0, assignableCount - 1);
                            std::vector<const char*> roleVector(assignableCount, nullptr);
                            for (int i = 0; i < assignableCount; i++) roleVector[i] = State.Mod_RoleNames[i + 1].c_str();

                            ImGui::Text("Add Role:");
                            ImGui::SameLine();
                            CustomListBoxInt("  ", &addRoleIndex, roleVector, 130.0f * State.dpiScale, ImVec4(0, 0, 0, 0), ImGuiComboFlags_None);
                            ImGui::SameLine();
                            if (AnimatedButton("Add##PlayerRole")) {
                                SetFriendCodeInRole(targetFC, addRoleIndex + 1, true);
                            }

                            auto currentRoles = GetFriendCodeRoleIndices(targetFC);
                            if (!currentRoles.empty()) {
                                ImGui::Text("Current Roles:");
                                ImVec4 themeCol = State.RgbMenuTheme ? State.RgbColor : (State.GradientMenuTheme ? State.MenuGradientColor : State.MenuThemeColor);
                                for (int roleIdx : currentRoles) {
                                    if (roleIdx < 0 || roleIdx >= (int)State.Mod_RoleNames.size()) continue;
                                    ImGui::PushStyleColor(ImGuiCol_Button, themeCol);
                                    if (AnimatedButton((State.Mod_RoleNames[roleIdx] + " x##playerrole" + std::to_string(roleIdx)).c_str())) {
                                        SetFriendCodeInRole(targetFC, roleIdx, false);
                                    }
                                    ImGui::PopStyleColor(1);
                                    ImGui::SameLine();
                                }
                                ImGui::NewLine();
                            }
                        }
                    }

                    if ((IsHost() || !State.SafeMode) && (IsInGame() || IsInLobby()) && selectedPlayers.size() == 1) {
                        ImGui::NewLine(); //force a new line

                        if (!State.SafeMode) {
                            if (InputString("Username", &forcedName)) {
                                State.Save();
                            }
                            if (AnimatedButton("Force Name"))
                            {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcForceName(selectedPlayer.get_PlayerControl(), forcedName));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcForceName(selectedPlayer.get_PlayerControl(), forcedName));
                            }
                        }

                        if (!State.SafeMode && (IsInGame() || IsInLobby())) {
                            static int level = 0;
                            ImGui::InputInt("Level", &level);
                            if (AnimatedButton("Force Level")) {
                                if (IsInGame())
                                    State.rpcQueue.push(new RpcSetLevel(selectedPlayer.get_PlayerControl(), level));
                                else if (IsInLobby())
                                    State.lobbyRpcQueue.push(new RpcSetLevel(selectedPlayer.get_PlayerControl(), level));
                            }
                        }
                    }
                }
                ImGui::EndChild();
                ImGui::EndChild();
            }
        }

        if (openPlayer || State.selectedPlayers.size() == 0 || IsInLobby()) { //clear murder/suicide loops
            State.murderLoop = false;
            State.suicideLoop = false;
            State.murderCount = 0;
            State.suicideCount = 0;
        }

#pragma region Blinking tab? No more!
        /*static int blinkDelay = 0;
        static bool isBlinking = false;
        if (State.BlinkPlayersTab && !isBlinking) {
            blinkDelay = 5;
            isBlinking = true;
        }
        if (isBlinking && State.BlinkPlayersTab) {
            if (blinkDelay >= 0) blinkDelay--;
            if (blinkDelay == 0) {
                State.BlinkPlayersTab = false;
                isBlinking = false;
            }
        }*/
#pragma endregion
    }
}

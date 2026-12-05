#include "pch-il2cpp.h"
#include "_hooks.h"
#include "state.hpp"
#include "toasts.hpp"
#include "console.hpp"
#include "game.h"
#include "logger.h"
#include <chrono>

static app::Type* voteSpreaderType = nullptr;
static bool calloutOver = false;

void RecolorVoteArea(PlayerVoteArea* voteArea, NetworkedPlayerInfo* pData = NULL) {
    if (voteArea == nullptr || pData == nullptr) return;

    auto outfit = pData == nullptr ?
        GetPlayerOutfit(GetPlayerDataById(voteArea->fields._PlayerId_k__BackingField.Value)) :
        GetPlayerOutfit(pData);
    if (outfit == nullptr) return;

    auto voteAreaSprite = SpriteRenderer_get_sprite(voteArea->fields.Background, NULL);
    std::string spriteName = voteAreaSprite == nullptr ? "" :
        convert_from_string(Object_1_get_name((Object_1*)voteAreaSprite, NULL));

    /*std::string namePlate = convert_from_string(outfit->fields.NamePlateId);
    std::unordered_set<std::string> noPlateSet = { "", "nameplate_NoPlate", "nameplate_Transparent" };
    if (!noPlateSet.contains(namePlate)) return;*/

    if (!spriteName.empty() && spriteName != "votePlayerBase") return;

    if (!State.PanicMode && State.CustomGameTheme) {
        auto bg = Color(State.GameBgColor.x, State.GameBgColor.y, State.GameBgColor.z, State.GameBgColor.w);
        SpriteRenderer_set_color(voteArea->fields.Background, bg, NULL);
    }
    else {
        auto col = (!State.PanicMode && State.DarkMode)
            ? Color(0.133f, 0.133f, 0.133f, 1.f) : Palette__TypeInfo->static_fields->White;
        SpriteRenderer_set_color(voteArea->fields.Background, col, NULL);
    }
}

void ChangeMeetingObjectColors(MeetingHud* meetingHud) {
    // https://github.com/xChipseq/VanillaEnhancements/blob/main/VanillaEnhancements/Patches/DarkModePatches.cs

    auto defaultColor = (!State.PanicMode && State.DarkMode) ? Color(0.5f, 0.5f, 0.5f, 1.f) : Palette__TypeInfo->static_fields->White;
    auto baseColor = (!State.PanicMode && State.DarkMode) ? Color(0.01f, 0.01f, 0.01f, 1.f) : Color(0.1792f, 0.1792f, 0.1792f, 1.f);
    auto glassColor = (!State.PanicMode && State.DarkMode) ? Color(0.7f, 0.7f, 0.7f, 0.4039f) : Color(1.f, 1.f, 1.f, 0.4039f);

    static std::string spriteRendererTypeName = translate_type_name("UnityEngine.SpriteRenderer, UnityEngine.CoreModule");
    Type* spriteRendererType = app::Type_GetType(convert_to_string(spriteRendererTypeName), NULL);

    auto meetingContents = meetingHud->fields.meetingContents;
    if (meetingContents != NULL) {
        auto phoneUi = Transform_FindChild(meetingContents, convert_to_string("PhoneUI"), NULL);
        auto baseColorChild = (Component_1*)Transform_FindChild(phoneUi, convert_to_string("baseColor"), NULL);

        auto baseColorSprite = (SpriteRenderer*)Component_GetComponent(baseColorChild, spriteRendererType, NULL);
        SpriteRenderer_set_color(baseColorSprite, baseColor, NULL);
    }

    auto glass = meetingHud->fields.Glass;
    if (glass != NULL) {
        SpriteRenderer_set_color(glass, glassColor, NULL);
    }

    auto skipVoteButton = (Component_1*)meetingHud->fields.SkipVoteButton;
    if (skipVoteButton != NULL) {
        auto skipVoteSprite = (SpriteRenderer*)Component_GetComponent(skipVoteButton, spriteRendererType, NULL);
        SpriteRenderer_set_color(skipVoteSprite, defaultColor, NULL);
    }

    il2cpp::Array playerColoredParts = meetingHud->fields.PlayerColoredParts;
    for (auto sprite : playerColoredParts) {
        if (sprite == NULL) continue;
        SpriteRenderer_set_color(sprite, defaultColor, NULL);
    }
}

void UpdateJudgeRoleAbilities() {
    auto localData = GetPlayerData(*Game::pLocalPlayer);
    if (localData == NULL) return;

    RoleBehaviour* playerRole = localData->fields.Role;

    if (playerRole == NULL || playerRole->fields.Role != RoleTypes__Enum::Judge) return;

    auto judgeRole = (JudgeRole*)playerRole;

    static FieldInfo* requirementField = il2cpp_class_get_field_from_name(((Il2CppObject*)judgeRole)->klass, "taskRequirementProportion");
    if (requirementField != nullptr) {
        float newTaskPercentage = (!State.PanicMode && State.Judge_NoTaskRequirement) ? 0.f : /* for bypassing task requirement */
            GameOptions().GetFloat(FloatOptionNames__Enum::JudgeTaskRequirementPercentage, 50.f) / 100.f;
        il2cpp_field_set_value((Il2CppObject*)judgeRole, requirementField, &newTaskPercentage);
    }

    if (!State.PanicMode && !State.SafeMode && State.Judge_InfiniteOverrules) {
        JudgeRole_set_HasAnOverruleUse(judgeRole, true, NULL);
    }
}

void dMeetingHud_Awake(MeetingHud* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_Awake executed", false);
    try {
        State.BlinkPlayersTab = true;
        State.voteMonitor.clear();
        State.judgedPlayerId = -1;
        State.validDeadBodyIds.clear(); // since dead bodies are cleared every meeting
        State.InMeeting = true;
        Camera_set_orthographicSize(State.FollowerCam, 3.f, NULL); // reset camera height to show the meeting caller/dead body
        Camera_set_orthographicSize(Game::HudManager.GetInstance()->fields.UICamera, 3.f, NULL);
        static std::string strVoteSpreaderType = translate_type_name("VoteSpreader, Assembly-CSharp");
        voteSpreaderType = app::Type_GetType(convert_to_string(strVoteSpreaderType), nullptr);
        if (State.confuser && State.confuseOnMeeting && !State.PanicMode) {
            ControlAppearance(true);
            Toasts::AddToast("Confuser", "Randomized your outfit as a meeting was called!", ImVec4(0.f, 1.f, 1.f, 1.f));
        }

        UpdateJudgeRoleAbilities();
    }
    catch (...) {
        LOG_ERROR("Exception occurred in MeetingHud_Awake (MeetingHud)");
    }
    MeetingHud_Awake(__this, method);
}

void dMeetingHud_Close(MeetingHud* __this, MethodInfo* method) {
    State.vanishedPlayers.clear();
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_Close executed", false);
    try {
        State.BlinkPlayersTab = true;
        State.InExileUI = true;
        State.InMeeting = false;
        calloutOver = false;
        if (IsHost() && State.TournamentMode && !State.tournamentFirstMeetingOver) State.tournamentFirstMeetingOver = true;
        if (State.Replay_ClearAfterMeeting) {
            Replay::Reset();
            synchronized(Replay::replayEventMutex) {
                State.liveReplayEvents.clear();
            }
            State.MatchStart = std::chrono::system_clock::now();
            State.MatchCurrent = State.MatchStart;
        }

        if (!State.PanicMode && State.RandomSpawns) {
            uint8_t ventCount = 1;
            switch (State.mapType) {
            case Settings::MapType::Ship:
                ventCount = 14;
                break;
            case Settings::MapType::Hq:
                ventCount = 11;
                break;
            case Settings::MapType::Pb:
            case Settings::MapType::Airship:
                ventCount = 12;
                break;
            case Settings::MapType::Fungle:
                ventCount = 10;
                break;
            }
            bool isHq = State.mapType == Settings::MapType::Hq;

            for (auto p : GetAllPlayerControl()) {
                int randomVentId = randi((int)isHq, ventCount - (int)(!isHq));

                if (IsHost() || !State.SafeMode) {
                    PlayerPhysics_RpcBootFromVent(p->fields.MyPhysics, randomVentId, NULL);
                }
                else {
                    if (p == *Game::pLocalPlayer) State.AntiExploit_IsTeleportingSelf = true;
                    SendBootVentNonHost(p, randomVentId);
                }
            }
        }

        if (!State.PanicMode) {
            for (auto p : GetAllPlayerControl()) {
                bool isKillImmune = (p == *Game::pLocalPlayer && State.KillImmunity) || State.KillImmunityForEveryone ||
                    std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p->fields.PlayerId) != State.KillImmunePlayers.end();

                if (!isKillImmune) continue;
                SendKillImmuneToggle(true, p);
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in MeetingHud_Close (MeetingHud)");
    }
    MeetingHud_Close(__this, method);
}

static void Transform_RemoveVotes(app::Transform* transform, size_t count) {
    auto voteSpreader = (VoteSpreader*)app::Component_GetComponent((app::Component_1*)transform, voteSpreaderType, nullptr);
    if (!voteSpreader) return;
    il2cpp::List votes(voteSpreader->fields.Votes);
    const auto length = votes.size();
    if (length == 0) return;
    if (count >= length) {
        for (auto spriteRenderer : votes) {
            app::Object_DestroyImmediate((app::Object_1*)spriteRenderer, nullptr);
        }
        votes.clear();
        return;
    }
    for (size_t pos = length - 1; pos >= length - count; pos--) {
        app::Object_DestroyImmediate((app::Object_1*)votes[pos], nullptr);
        votes.erase(pos);
    }
}

static void Transform_RemoveAllVotes(app::Transform* transform) {
    Transform_RemoveVotes(transform, SIZE_MAX);
}

static void Transform_RevealAnonymousVotes(app::Transform* transform, Game::VotedFor votedFor) {
    if (!transform) return;
    auto voteSpreader = (VoteSpreader*)app::Component_GetComponent((app::Component_1*)transform, voteSpreaderType, nullptr);
    if (!voteSpreader) return;
    auto votes = il2cpp::List(voteSpreader->fields.Votes);
    if (State.RevealAnonymousVotes) {
        size_t idx = 0;
        for (auto& pair : State.voteMonitor) {
            if (pair.second == votedFor) {
                if (idx >= votes.size()) {
                    STREAM_ERROR("votedFor " << ToString(votedFor) << ", index " << idx << ", expected less than " << votes.size());
                    break;
                }
                auto outfit = GetPlayerOutfit(GetPlayerDataById(pair.first));
                if (!outfit)
                    continue;
                auto ColorId = outfit->fields.ColorId;
                auto spriteRenderer = votes[idx++];
                app::PlayerMaterial_SetColors(ColorId, (app::Renderer*)spriteRenderer, nullptr);
            }
        }
    }
    else {
        for (auto spriteRenderer : votes) {
            app::PlayerMaterial_SetColors_1(
                app::Palette__TypeInfo->static_fields->DisabledGrey,
                (app::Renderer*)spriteRenderer, nullptr);
        }
    }
}

void ManageCallout(uint8_t playerId, uint8_t suspectIdx) {
    if (!(!State.PanicMode && IsHost() && State.TournamentMode)) return;
    /*for (auto p : GetAllPlayerControl()) {
        if (p != *Game::pLocalPlayer) {
            auto playerData = GetPlayerData(p);
            PlayerControl_CmdCheckName(p, GetPlayerOutfit(playerData)->fields.PlayerName, NULL);
        }
    }*/
    uint8_t alivePlayers = 0;
    for (auto p : GetAllPlayerData()) {
        if (!p->fields.IsDead) alivePlayers++;
    }
    if (alivePlayers < 7) return;
    if (suspectIdx == Game::DeadVote || suspectIdx == Game::SkippedVote || suspectIdx == Game::MissedVote || suspectIdx == Game::HasNotVoted)
        return LOG_DEBUG("Callout failed: suspectIdx == Game::DeadVote || suspectIdx == Game::SkippedVote || suspectIdx == Game::MissedVote || suspectIdx == Game::HasNotVoted");
    // Shadow voting
    auto voter = GetPlayerDataById(playerId), target = GetPlayerDataById(suspectIdx);
    if (voter == NULL || target == NULL || target->fields.IsDead)
        return LOG_DEBUG("Callout failed: voter == NULL || target == NULL || target->fields.IsDead");
    std::string voterFc = convert_from_string(voter->fields.FriendCode), targetFc = convert_from_string(target->fields.FriendCode);
    if (!PlayerIsImpostor(voter) &&
        std::find(State.tournamentCallers.begin(), State.tournamentCallers.end(), voterFc) == State.tournamentCallers.end() &&
        std::find(State.tournamentCalledOut.begin(), State.tournamentCalledOut.end(), targetFc) == State.tournamentCalledOut.end()) {
        if (PlayerIsImpostor(target)) {
            UpdatePoints(voter, 1.f); //CorrectCallout
            State.tournamentCalloutPoints[voterFc] += 1.f;
            LOG_DEBUG("Correct callout by " + ToString(target));
            State.tournamentCorrectCallers[voterFc] = target->fields.PlayerId;
        }
        else {
            UpdatePoints(voter, -1.f); //IncorrectCallout
            State.tournamentCalloutPoints[voterFc] -= 1.f;
            LOG_DEBUG("Incorrect callout by " + ToString(target));
        }
        State.tournamentCallers.push_back(voterFc);
        State.tournamentCalledOut.push_back(targetFc);
    }
    else if (PlayerIsImpostor(voter))
        LOG_DEBUG("Callout failed: " + ToString(target) + " is impostor");
    else if (std::find(State.tournamentCallers.begin(), State.tournamentCallers.end(), voterFc) != State.tournamentCallers.end())
        LOG_DEBUG("Callout failed: " + ToString(target) + " has already used callout before");
    else if (std::find(State.tournamentCalledOut.begin(), State.tournamentCalledOut.end(), targetFc) != State.tournamentCalledOut.end())
        LOG_DEBUG("Callout failed: " + ToString(target) + " has already been called out before");
}

void dMeetingHud_PopulateResults(MeetingHud* __this, Il2CppArraySize* states, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_PopulateResults executed", false);
    try {// remove all votes before populating results
        for (auto votedForArea : il2cpp::Array(__this->fields.playerStates)) {
            if (!votedForArea) {
                // oops: game bug
                continue;
            }
            auto transform = app::Component_get_transform((app::Component_1*)votedForArea, nullptr);
            Transform_RemoveAllVotes(transform);
        }
        if (__this->fields.SkippedVoting) {
            auto transform = app::GameObject_get_transform(__this->fields.SkippedVoting, nullptr);
            Transform_RemoveAllVotes(transform);
        }

        if (auto exiled = __this->fields.exiledPlayer; exiled != nullptr) {
            synchronized(Replay::replayEventMutex) {
                State.replayDeathTimePerPlayer[exiled->fields.PlayerId] = std::chrono::system_clock::now();
            }
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in MeetingHud_PopulateResults (MeetingHud)");
    }
    MeetingHud_PopulateResults(__this, states, method);
}

void RevealAnonymousVotes() {
    if (State.PanicMode || (!State.InMeeting
        || !app::MeetingHud__TypeInfo
        || !app::MeetingHud__TypeInfo->static_fields->Instance
        || !GameOptions().GetBool(app::BoolOptionNames__Enum::AnonymousVotes)))
        return;
    auto meetingHud = app::MeetingHud__TypeInfo->static_fields->Instance;
    for (auto votedForArea : il2cpp::Array(meetingHud->fields.playerStates)) {
        if (!votedForArea) continue;
        auto transform = app::Component_get_transform((app::Component_1*)votedForArea, nullptr);
        Transform_RevealAnonymousVotes(transform, votedForArea->fields._PlayerId_k__BackingField.Value);
    }
    if (meetingHud->fields.SkippedVoting) {
        auto transform = app::GameObject_get_transform(meetingHud->fields.SkippedVoting, nullptr);
        Transform_RevealAnonymousVotes(transform, Game::SkippedVote);
    }
}

void dMeetingHud_Update(MeetingHud* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_Update executed", false);
    try {
        ChangeMeetingObjectColors(__this);
        const bool isBeforeResultsState = __this->fields.state < app::MeetingHud_MeetingStates__Enum::Results;
        il2cpp::Array playerStates(__this->fields.playerStates);
        for (auto playerVoteArea : playerStates) {
            if (!playerVoteArea) {
                // oops: game bug
                continue;
            }
            auto playerData = GetPlayerDataById(playerVoteArea->fields._PlayerId_k__BackingField.Value);
            auto localData = GetPlayerData(*Game::pLocalPlayer);
            auto playerControl = GetPlayerControlById(playerVoteArea->fields._PlayerId_k__BackingField.Value);
            auto playerNameTMP = playerVoteArea->fields.NameText;
            auto outfit = GetPlayerOutfit(playerData);

            // if (playerData == NULL || playerControl == NULL || outfit == NULL) continue;

            std::string playerName = outfit == nullptr ? "" : convert_from_string(outfit->fields.PlayerName);
            static uint8_t offset = 0; // This should be unsigned or modulo will give unexpected negative results
            static int offsetCooldown = 0;
            if (!State.PanicMode && (playerData == GetPlayerData(*Game::pLocalPlayer) || State.CustomNameForEveryone) && State.CustomName && !State.ServerSideCustomName && !State.userName.empty()) {
                if (State.CustomName && !State.ServerSideCustomName) {
                    playerName = GetCustomName(playerName, false, 0, offset);
                    if (offsetCooldown <= 0) {
                        offset++;
                        offsetCooldown = int(0.2 * GetFps());
                    }
                    else offsetCooldown--;
                }
            }

            if (playerData && localData && outfit) {
                if (!State.PanicMode && State.PlayerColoredDots)
                {
                    Color32&& nameColor = GetPlayerColor(outfit->fields.ColorId);
                    std::string dot = std::format("<#{:02x}{:02x}{:02x}{:02x}> ●</color>",
                        nameColor.r, nameColor.g, nameColor.b,
                        nameColor.a);

                    playerName = "<#0000>● </color>" + playerName + dot;
                }
                if (!State.PanicMode && State.RevealRoles)
                {
                    std::string roleName = GetRoleName(playerData->fields.Role, State.AbbreviatedRoleNames);
                    if (playerControl != nullptr && !playerData->fields.Disconnected) {
                        int completedTasks = 0;
                        int totalTasks = 0;
                        auto tasks = GetNormalPlayerTasks(playerControl);
                        for (auto task : tasks)
                        {
                            if (task == nullptr) continue;
                            if (task->fields.taskStep == task->fields.MaxStep) {
                                completedTasks++;
                                totalTasks++;
                            }
                            else
                                totalTasks++;
                        }
                        std::string tasksText = std::format("({}/{})", completedTasks, totalTasks);
                        if (totalTasks == 0 || (PlayerIsImpostor(playerData) && completedTasks == 0))
                            playerName = "<size=1.2>" + roleName + "\n</size>" + playerName + "\n<size=1.2><#0000>0";
                        else
                            playerName = "<size=1.2>" + roleName + " " + tasksText + "\n</size>" + playerName + "\n<size=1.2><#0000>0";
                    }
                    else
                        playerName = "<size=1.2>" + roleName + " (D/C)\n</size>" + playerName + "\n<size=1.2><#0000>0";
                    Color32&& roleColor = app::Color32_op_Implicit(GetRoleColor(playerData->fields.Role), NULL);

                    playerName = std::format("<#{:02x}{:02x}{:02x}{:02x}>{}</color>",
                        roleColor.r, roleColor.g, roleColor.b,
                        roleColor.a, playerName);
                }

                String* playerNameStr = convert_to_string(playerName);
                TMP_Text_set_text((app::TMP_Text*)playerNameTMP, playerNameStr, NULL);
            }

            if (playerData)
            {
                bool didVote = (playerVoteArea->fields._VotedForId_k__BackingField.Value != Game::HasNotVoted);
                // We are going to check to see if they voted, then we are going to check to see who they voted for, finally we are going to check to see if we already recorded a vote for them
                // votedFor will either contain the id of the person they voted for, 254 if they missed, or 255 if they didn't vote. We don't want to record people who didn't vote
                if (didVote && playerVoteArea->fields._VotedForId_k__BackingField.Value != Game::MissedVote
                    && playerVoteArea->fields._VotedForId_k__BackingField.Value != Game::DeadVote
                    && State.voteMonitor.find(playerData->fields.PlayerId) == State.voteMonitor.end())
                {
                    synchronized(Replay::replayEventMutex) {
                        auto source = GetEventPlayer(playerData).value();
                        auto target = GetEventPlayer(GetPlayerDataById(playerVoteArea->fields._VotedForId_k__BackingField.Value));

                        State.liveReplayEvents.emplace_back(std::make_unique<CastVoteEvent>(source, target));
                        State.liveConsoleEvents.emplace_back(std::make_unique<CastVoteEvent>(source, target));

                        if (State.ShowConsoleEventsAsToasts &&
                            ConsoleGui::IsEventFiltered(EVENT_TYPES::EVENT_VOTE) &&
                            ConsoleGui::IsPlayerFiltered(playerData->fields.PlayerId)) {
                            std::string toastContent = std::format("{} ({}) {}!",
                                source.playerName, GetColorName(source.colorId),
                                target.has_value() ? "voted for " + target->playerName + " (" + GetColorName(target->colorId) + ")" :
                                "skipped the vote");
                            Toasts::AddToast(target.has_value() ? "Player Voted" : "Player Skipped Vote", toastContent, ImVec4(0.3f, 0.4f, 1.f, 1.f));
                        }
                    }
                    State.voteMonitor[playerData->fields.PlayerId] = playerVoteArea->fields._VotedForId_k__BackingField.Value;
                    STREAM_DEBUG(ToString(playerData) << " voted for " << ToString(playerVoteArea->fields._VotedForId_k__BackingField.Value));
                    ManageCallout(playerData->fields.PlayerId, playerVoteArea->fields._VotedForId_k__BackingField.Value);

                    // avoid duplicate votes

                    if (isBeforeResultsState) {
                        if (playerVoteArea->fields._VotedForId_k__BackingField.Value != Game::SkippedVote) {
                            for (auto votedForArea : playerStates) {
                                if (votedForArea->fields._PlayerId_k__BackingField.Value == playerVoteArea->fields._VotedForId_k__BackingField.Value) {
                                    auto transform = app::Component_get_transform((app::Component_1*)votedForArea, nullptr);
                                    MeetingHud_BloopAVoteIcon(__this, playerData, 0, transform, nullptr);
                                    break;
                                }
                            }
                        }
                        else if (__this->fields.SkippedVoting) {
                            auto transform = app::GameObject_get_transform(__this->fields.SkippedVoting, nullptr);
                            MeetingHud_BloopAVoteIcon(__this, playerData, 0, transform, nullptr);
                        }
                        RevealAnonymousVotes();
                    }
                }
                else if (!didVote && State.voteMonitor.find(playerData->fields.PlayerId) != State.voteMonitor.end())
                {
                    auto it = State.voteMonitor.find(playerData->fields.PlayerId);
                    auto dcPlayer = it->second;
                    State.voteMonitor.erase(it); //Likely disconnected player

                    // Remove all votes for disconnected player 
                    for (auto votedForArea : playerStates) {
                        if (votedForArea->fields._PlayerId_k__BackingField.Value == dcPlayer) {
                            auto transform = app::Component_get_transform((app::Component_1*)votedForArea, nullptr);
                            Transform_RemoveVotes(transform, 1); // remove a vote
                            break;
                        }
                    }
                }
            }
        }

        if (isBeforeResultsState) {
            for (auto votedForArea : playerStates) {
                if (!votedForArea) {
                    // oops: game bug
                    continue;
                }
                auto transform = app::Component_get_transform((app::Component_1*)votedForArea, nullptr);
                auto voteSpreader = (VoteSpreader*)app::Component_GetComponent((app::Component_1*)transform, voteSpreaderType, nullptr);
                if (!voteSpreader) continue;
                for (auto spriteRenderer : il2cpp::List(voteSpreader->fields.Votes)) {
                    auto gameObject = app::Component_get_gameObject((app::Component_1*)spriteRenderer, nullptr);
                    app::GameObject_SetActive(gameObject, !State.PanicMode && State.RevealVotes, nullptr);
                }
            }

            if (__this->fields.SkippedVoting) {
                bool showSkipped = false;
                for (const auto& pair : State.voteMonitor) {
                    if (pair.second == Game::SkippedVote) {
                        showSkipped = !State.PanicMode && State.RevealVotes;
                        break;
                    }
                }
                GameObject_SetActive(__this->fields.SkippedVoting, showSkipped, nullptr);
            }
        }
        il2cpp::Array playerStates2(__this->fields.playerStates);
        for (auto voteArea : playerStates2) {
            RecolorVoteArea(voteArea);
        }
    }
    catch (...) {
        LOG_ERROR("Exception occurred in MeetingHud_Update (MeetingHud)");
    }
    app::MeetingHud_Update(__this, method);
}

/*void dMeetingHud_RpcVotingComplete(MeetingHud* __this, MeetingHud_VoterState__Array* states, NetworkedPlayerInfo* exiled, bool tie, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_RpcVotingComplete executed", false);
    if (!State.PanicMode) {
        if (State.VoteOffPlayerId == Game::SkippedVote || (State.GodMode && exiled == GetPlayerData(*Game::pLocalPlayer))) {
            exiled = NULL;
        }
        else {
            auto toExileData = GetPlayerDataById(State.VoteOffPlayerId);
            if (toExileData != NULL) {
                exiled = toExileData;
                tie = false;
            }
        }
        State.VoteOffPlayerId = Game::HasNotVoted;
    }
    MeetingHud_RpcVotingComplete(__this, states, exiled, tie, method);
}*/ // this is an inlined function, so this hook won't execute, thanks https://allofus.dev/il2cpp/

void dMeetingHud_CheckForEndVoting(MeetingHud* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_CheckForEndVoting executed", false);
    if (State.PanicMode) return MeetingHud_CheckForEndVoting(__this, method);

    il2cpp::Array playerStates(__this->fields.playerStates);

    if (State.VoteOffPlayerId != Game::HasNotVoted) {
        for (auto playerState : playerStates) {
            playerState->fields._VotedForId_k__BackingField.Value = State.VoteOffPlayerId;
        }
    }
    
    if (State.GodMode) {
        for (auto playerState : playerStates) {
            if (GetPlayerDataById(playerState->fields._PlayerId_k__BackingField.Value)->fields.IsDead) {
                playerState->fields._VotedForId_k__BackingField.Value = Game::HasNotVoted;
                continue;
            }

            if (playerState->fields._VotedForId_k__BackingField.Value == (*Game::pLocalPlayer)->fields.PlayerId)
                playerState->fields._VotedForId_k__BackingField.Value = Game::SkippedVote;
        }
    }
    __this->fields.playerStates = playerStates.get();
    MeetingHud_CheckForEndVoting(__this, method);
}

bool dLogicOptionsNormal_GetAnonymousVotes(LogicOptionsNormal* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dLogicOptions_GetAnonymousVotes executed", false);
    if (!State.PanicMode && State.RevealAnonymousVotes && State.InMeeting) return false;
    return LogicOptionsNormal_GetAnonymousVotes(__this, method);
}

void dMeetingHud_CastVote(MeetingHud* __this, PlayerId playerId, PlayerId suspectIdx, MethodInfo* method) {
    Log.HookDebug("Hook dMeetingHud_CastVote executed", false);
    if (!State.PanicMode && IsHost() && !State.VoteImmunePlayers.empty()) {
        if (std::find(State.VoteImmunePlayers.begin(), State.VoteImmunePlayers.end(), suspectIdx.Value) != State.VoteImmunePlayers.end()) {
            auto it = State.VoteRedirectTargets.find(suspectIdx.Value);
            suspectIdx = (PlayerId)((it != State.VoteRedirectTargets.end()) ? it->second : 253);
        }
    }
    MeetingHud_CastVote(__this, playerId, suspectIdx, method);
}

void dNetworkedPlayerInfo_UpdateNamePlate(NetworkedPlayerInfo* __this, String* namePlate, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dNetworkedPlayerInfo_UpdateNamePlate executed", false);
    NetworkedPlayerInfo_UpdateNamePlate(__this, namePlate, method);

    if (*Game::pShipStatus != NULL &&
        (*Game::pShipStatus)->fields._CosmeticsCache_k__BackingField != NULL) {
        auto routine = CosmeticsCache_CoAddNameplate((CosmeticsCache*)((*Game::pShipStatus)->fields._CosmeticsCache_k__BackingField),
            namePlate, NULL);
        if (routine != NULL) MonoBehaviour_StartCoroutine((MonoBehaviour*)(*Game::pAmongUsClient), routine, NULL);

        // prevent CosmeticsCache not storing changed nameplates
    }
}

void dPlayerVoteArea_SetCosmetics(PlayerVoteArea* __this, NetworkedPlayerInfo* playerInfo, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerVoteArea_SetCosmetics executed", false);
    PlayerVoteArea_SetCosmetics(__this, playerInfo, method);

    RecolorVoteArea(__this, playerInfo);
}

bool dMeetingHud_Select(MeetingHud* __this, int32_t suspectStateIdx, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_Select executed", false);
    if (State.PanicMode || !State.NoVoteRestrictions) {
        return MeetingHud_Select(__this, suspectStateIdx, method);
    }
    
    // in freeplay, the discussion time is locked to 15 seconds
    int discussionTime = (State.CurrentScene == "Tutorial") ? 15 :
        GameOptions().GetInt(Int32OptionNames__Enum::DiscussionTime, 15);

    // set the discussion timer equal to the in-game discussion time to let you select the button
    float prevDiscussionTimer = __this->fields.discussionTimer;
    if (prevDiscussionTimer < discussionTime) __this->fields.discussionTimer = (float)discussionTime;

    // run the necessary button clearing
    MeetingHud_Select(__this, suspectStateIdx, method);
    
    if (prevDiscussionTimer < discussionTime) __this->fields.discussionTimer = prevDiscussionTimer;
    return true;
}

void dMeetingHud_Confirm(MeetingHud* __this, uint8_t suspectStateIdx, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMeetingHud_Confirm executed", false);
    if (State.PanicMode || !State.NoVoteRestrictions) {
        return MeetingHud_Confirm(__this, suspectStateIdx, method);
    }

    // replicate the original function but without the NotVoted check
    if (__this->fields.state != MeetingHud_MeetingStates__Enum::NotVoted) {
        MeetingHud_SetVoteComplete(__this, true, true, NULL);
        MeetingHud_CmdCastVote(__this, (*Game::pLocalPlayer)->fields.PlayerId, suspectStateIdx, NULL);
        return;
    }
    
    MeetingHud_Confirm(__this, suspectStateIdx, method);
}

void dPlayerVoteArea_Select(PlayerVoteArea* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerVoteArea_Select executed", false);
    auto meetingHud = MeetingHud__TypeInfo->static_fields->Instance;

    if (State.PanicMode || !State.NoVoteRestrictions || meetingHud == NULL) {
        return PlayerVoteArea_Select(__this, method);
    }

    bool wasDead = __this->fields._AmDead_k__BackingField;
    __this->fields._AmDead_k__BackingField = false;

    PlayerVoteArea_Select(__this, NULL);

    __this->fields._AmDead_k__BackingField = wasDead;
}

// the skip button is handled separately, so an unusable skip button doesn't show up when not needed
void updateSkipButton(PlayerVoteArea* skipArea) {
    auto go = Component_get_gameObject((Component_1*)skipArea, NULL);
    if (go != NULL) {
        GameObject_SetActive(go,
            !GetPlayerData(*Game::pLocalPlayer)->fields.IsDead &&
            (!State.voteMonitor.contains((*Game::pLocalPlayer)->fields.PlayerId) && State.judgedPlayerId == -1),
            NULL);
    }
}

// just to make the code look cleaner
bool shouldUseNormalVoteArea(PlayerVoteArea* voteArea) {
    auto parent = voteArea->fields._Parent_k__BackingField;
    return parent == NULL || parent->fields.SkipVoteButton == NULL ||
        voteArea != parent->fields.SkipVoteButton ||
        State.PanicMode || !State.NoVoteRestrictions;
}

void dPlayerVoteArea_SetDisabled(PlayerVoteArea* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerVoteArea_SetDisabled executed", false);
    if (shouldUseNormalVoteArea(__this)) {
        return PlayerVoteArea_SetDisabled(__this, method);
    }
    updateSkipButton(__this);
}

void dPlayerVoteArea_SetEnabled(PlayerVoteArea* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerVoteArea_SetEnabled executed", false);
    if (shouldUseNormalVoteArea(__this)) {
        return PlayerVoteArea_SetEnabled(__this, method);
    }
    updateSkipButton(__this);
}

void dPlayerVoteArea_JudgeOverruleVote(PlayerVoteArea* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dPlayerVoteArea_JudgeOverruleVote executed", false);

    auto role = GetPlayerData(*Game::pLocalPlayer)->fields.Role;
    if (role == NULL || (JudgeRole*)role == NULL ||
        (RoleBehaviour_get_CommsSabotaged(role, NULL) &&
        (State.PanicMode || !State.RolesBypassCommsSabotage) )) {
        return;
    }

    State.judgedPlayerId = __this->fields._PlayerId_k__BackingField.Value;
    PlayerVoteArea_JudgeOverruleVote(__this, method);
}
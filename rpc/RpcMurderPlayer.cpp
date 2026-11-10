#include "pch-il2cpp.h"
#include "_rpc.h"
#include "_hooks.h"
#include "game.h"
#include "utility.h"
#include "state.hpp"

extern void dChatController_AddChat(ChatController* __this, PlayerControl* sourcePlayer, String* chatText, bool censor, MethodInfo* method);

RpcMurderPlayer::RpcMurderPlayer(PlayerControl* Player, PlayerControl* target, bool success)
{
    this->Player = Player;
    this->target = target;
    this->success = success;
}

void RpcMurderPlayer::Process()
{
    if (!PlayerSelection(Player).has_value() || !PlayerSelection(target).has_value()) return;
    if (IsInGame() && !IsInMultiplayerGame()) {
        PlayerControl_RpcMurderPlayer(Player, target, success, NULL);
        return;
    }

    if (target->fields.protectedByGuardianId >= 0 && success) {
        // use a batched message for guaranteed killing

        uint8_t gameDataTag = 5, rpcFlag = 2;

        auto writer = MessageWriter_Get(SendOption__Enum::Reliable, NULL);
        MessageWriter_StartMessage(writer, gameDataTag, NULL);
        MessageWriter_WriteInt32(writer, (*Game::pAmongUsClient)->fields._.GameId, NULL);

        MessageWriter_StartMessage(writer, rpcFlag, NULL);
        MessageWriter_WritePacked(writer, Player->fields._.NetId, NULL);
        MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::MurderPlayer, NULL);
        MessageExtensions_WriteNetObject(writer, (InnerNetObject*)target, NULL);
        MessageWriter_WriteInt32(writer, (int32_t)MurderResultFlags__Enum::Succeeded, NULL);
        MessageWriter_EndMessage(writer, NULL);

        MessageWriter_EndMessage(writer, NULL);
        InnerNetClient_SendOrDisconnect((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
        MessageWriter_Recycle(writer, NULL);

        PlayerControl_MurderPlayer(*Game::pLocalPlayer, target, MurderResultFlags__Enum::Succeeded, NULL);
    }
    else if (IsInGame()) {
        PlayerControl_RpcMurderPlayer(Player, target, success, NULL);
    }
    else {
        auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), Player->fields._.NetId,
            uint8_t(RpcCalls__Enum::MurderPlayer), SendOption__Enum::Reliable, -1, NULL);
        MessageExtensions_WriteNetObject(writer, (InnerNetObject*)target, NULL);
        MessageWriter_WriteInt32(writer, int32_t(success ? MurderResultFlags__Enum::Succeeded : MurderResultFlags__Enum::FailedProtected), NULL);
        InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
        if (success) GetPlayerData(target)->fields.IsDead = true;
    }
}

FakeMurderPlayer::FakeMurderPlayer(PlayerControl* Player, PlayerControl* target, bool success)
{
    this->Player = Player;
    this->target = target;
    this->success = success;
}

void FakeMurderPlayer::Process()
{
    if (!PlayerSelection(Player).has_value() || !PlayerSelection(target).has_value()) return;
    if (target == *Game::pLocalPlayer) GetPlayerData(target)->fields.IsDead = true; // Prevent sending RpcSetScanner in lobby
    else PlayerControl_MurderPlayer(Player, target, MurderResultFlags__Enum::Succeeded, NULL);
}

RpcMurderLoop::RpcMurderLoop(PlayerControl* Player, PlayerControl* target, int count, bool onlyOnTarget)
{
    this->Player = Player;
    this->target = target;
    this->count = count;
    this->onlyOnTarget = onlyOnTarget;
}

void RpcMurderLoop::Process()
{
    if (onlyOnTarget && (IsInMultiplayerGame() || IsInLobby())) {
        for (size_t i = 1; i <= (size_t)count; ++i) {
            if (Player == NULL || target == NULL) break;
            auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), Player->fields._.NetId,
                uint8_t(RpcCalls__Enum::MurderPlayer), SendOption__Enum::Reliable, target->fields._.OwnerId, NULL);
            MessageExtensions_WriteNetObject(writer, (InnerNetObject*)target, NULL);
            MessageWriter_WriteInt32(writer, int32_t(MurderResultFlags__Enum::Succeeded), NULL);
            InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
        }
    }
    else if ((IsInLobby() && State.KillInLobbies) && target == *Game::pLocalPlayer) {
        for (size_t i = 1; i <= (size_t)count; ++i) {
            if (Player == NULL || target == NULL) break;
            for (auto p : GetAllPlayerControl()) {
                if (p != *Game::pLocalPlayer) {
                    auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), Player->fields._.NetId,
                        uint8_t(RpcCalls__Enum::MurderPlayer), SendOption__Enum::Reliable, p->fields._.OwnerId, NULL);
                    MessageWriter_WriteInt32(writer, int32_t(MurderResultFlags__Enum::Succeeded), NULL);
                    MessageExtensions_WriteNetObject(writer, (InnerNetObject*)target, NULL);
                    InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
                }
            }
        }
    }
    else {
        if (IsInLobby() && !State.KillInLobbies) return;
        for (size_t i = 1; i <= (size_t)count; ++i) {
            if (!PlayerSelection(Player).has_value() || !PlayerSelection(target).has_value()) break;
            PlayerControl_RpcMurderPlayer(Player, target, true, NULL);
        }
    }
}

RpcExiled::RpcExiled(PlayerControl* target, bool onlyOnTarget)
{
    this->target = target;
    this->onlyOnTarget = onlyOnTarget;
}

void RpcExiled::Process()
{
    for (auto p : GetAllPlayerControl()) {
        if (!PlayerSelection(target).has_value() || (onlyOnTarget && target != p)) break;
        auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), target->fields._.NetId,
            uint8_t(RpcCalls__Enum::Exiled), SendOption__Enum::Reliable, p->fields._.OwnerId, NULL);
        InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
    }
}

//damn im too lazy to add new files

RpcShapeshift::RpcShapeshift(PlayerControl* Player, const PlayerSelection& target, bool animate)
{
    this->Player = Player;
    this->target = target;
    this->animate = animate;
}

void RpcShapeshift::Process()
{
    if (!PlayerSelection(Player).has_value() || !target.has_value()) return;

    PlayerControl_RpcShapeshift(Player, target.get_PlayerControl().value_or(nullptr), animate, NULL);
}

CmdCheckShapeshift::CmdCheckShapeshift(PlayerControl* Player, const PlayerSelection& target, bool animate)
{
    this->Player = Player;
    this->target = target;
    this->animate = animate;
}

void CmdCheckShapeshift::Process()
{
    if (!PlayerSelection(Player).has_value() || !target.has_value()) return;

    PlayerControl_CmdCheckShapeshift(Player, target.get_PlayerControl().value_or(nullptr), animate, NULL);
}

RpcShapeshiftAsHost::RpcShapeshiftAsHost(PlayerControl* Player, const PlayerSelection& target, bool animate)
{
    this->Player = Player;
    this->target = target;
    this->animate = animate;
}

void RpcShapeshiftAsHost::Process()
{
    if (!PlayerSelection(Player).has_value() || !target.has_value() ||
        !GetPlayerData(Player) || !Game::RoleManager.IsInstanceExists()) return;

    // original code references:
    // https://github.com/MrDiamond64/Hydra/blob/main/src/Utilities.cs#L192
    // https://github.com/MrDiamond64/Hydra/blob/main/src/Network.cs#L81

    auto prevRole = GetPlayerData(Player)->fields.Role->fields.Role;
    uint8_t gameDataTag = 5, rpcFlag = 2;
    auto targetPc = target.get_PlayerControl().value_or(nullptr);

    auto writer = MessageWriter_Get(SendOption__Enum::Reliable, NULL);
    MessageWriter_StartMessage(writer, gameDataTag, NULL);
    MessageWriter_WriteInt32(writer, (*Game::pAmongUsClient)->fields._.GameId, NULL);

    if (prevRole != RoleTypes__Enum::Shapeshifter) {
        // set the player's role temporarily to shapeshifter to get around the vanilla anticheat
        MessageWriter_StartMessage(writer, rpcFlag, NULL);
        MessageWriter_WritePacked(writer, Player->fields._.NetId, NULL);
        MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::SetRole, NULL);
        MessageWriter_WriteUShort(writer, (uint16_t)RoleTypes__Enum::Shapeshifter, NULL);
        MessageWriter_WriteBoolean(writer, true, NULL); // the role should be able to be overridden
        MessageWriter_EndMessage(writer, NULL);
    }

    // actually shapeshift the player
    dPlayerControl_Shapeshift(Player, targetPc, animate, NULL); // use the hook to log shapeshift events
    MessageWriter_StartMessage(writer, rpcFlag, NULL);
    MessageWriter_WritePacked(writer, Player->fields._.NetId, NULL);
    MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::Shapeshift, NULL);
    MessageExtensions_WriteNetObject(writer, (InnerNetObject*)targetPc, NULL);
    MessageWriter_WriteBoolean(writer, animate, NULL);
    MessageWriter_EndMessage(writer, NULL);

    if (prevRole != RoleTypes__Enum::Shapeshifter) {
        // set the player's role back to their previous role
        MessageWriter_StartMessage(writer, rpcFlag, NULL);
        MessageWriter_WritePacked(writer, Player->fields._.NetId, NULL);
        MessageWriter_WriteByte(writer, (uint8_t)RpcCalls__Enum::SetRole, NULL);
        MessageWriter_WriteUShort(writer, (uint16_t)prevRole, NULL);
        MessageWriter_WriteBoolean(writer, true, NULL); // the role should be able to be overridden
        MessageWriter_EndMessage(writer, NULL);
    }

    MessageWriter_EndMessage(writer, NULL);
    InnerNetClient_SendOrDisconnect((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
    MessageWriter_Recycle(writer, NULL);

    // PlayerControl_CmdCheckShapeshift(Player, target.get_PlayerControl().value_or(nullptr), animate, NULL);
}

RpcVanish::RpcVanish(PlayerControl* Player, bool appear)
{
    this->Player = Player;
    this->appear = appear;
}

void RpcVanish::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    if (appear) PlayerControl_CmdCheckAppear(Player, true, NULL);
    else PlayerControl_CmdCheckVanish(Player, 1.f, NULL);
}

RpcSendChat::RpcSendChat(PlayerControl* Player, std::string_view msg, PlayerControl* target)
{
    this->Player = Player;
    this->msg = msg;
    this->target = target;
}

void RpcSendChat::Process()
{
    if (!PlayerSelection(Player).has_value()) return;
    if (State.ChatCooldown < 3.f) return;
    //PlayerControl_RpcSendChat(Player, convert_to_string(msg), NULL);
    //this allows us to do formatting in chat message
    if (target == NULL) {
        auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), Player->fields._.NetId,
            uint8_t(RpcCalls__Enum::SendChat), SendOption__Enum::Reliable, -1, NULL);
        MessageWriter_WriteString(writer, convert_to_string(msg), NULL);
        InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
    }
    else {
        auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), Player->fields._.NetId,
            uint8_t(RpcCalls__Enum::SendChat), SendOption__Enum::Reliable, target->fields._.OwnerId, NULL);
        MessageWriter_WriteString(writer, convert_to_string(msg), NULL);
        InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
    }
    dChatController_AddChat(Game::HudManager.GetInstance()->fields.Chat, Player, convert_to_string(msg), false, NULL);
}

RpcSendChatNote::RpcSendChatNote(PlayerControl* player, int32_t type)
{
    this->player = player;
    this->type = type;
}

void RpcSendChatNote::Process()
{
    if (!PlayerSelection(player).has_value()) return;

    PlayerControl_RpcSendChatNote(*Game::pLocalPlayer, player->fields.PlayerId, (ChatNoteTypes__Enum)type, NULL);
}

RpcVotePlayer::RpcVotePlayer(PlayerControl* Player, PlayerControl* target, bool skip)
{
    this->Player = Player;
    this->target = target;
    this->skip = skip;
}

void RpcVotePlayer::Process()
{
    if (!PlayerSelection(Player).has_value() || !PlayerSelection(target).has_value()) return;
    if (MeetingHud__TypeInfo->static_fields->Instance == nullptr) return;

    if (skip)
        MeetingHud_CmdCastVote(MeetingHud__TypeInfo->static_fields->Instance, Player->fields.PlayerId, 253, NULL);
    else
        MeetingHud_CmdCastVote(MeetingHud__TypeInfo->static_fields->Instance, Player->fields.PlayerId, target->fields.PlayerId, NULL);
}

RpcOverrulePlayer::RpcOverrulePlayer(PlayerControl* target)
{
    this->target = target;
}

void RpcOverrulePlayer::Process()
{
    if (!PlayerSelection(target).has_value()) return;

    auto meetingHud = MeetingHud__TypeInfo->static_fields->Instance;

    if (meetingHud == nullptr) return;

    MeetingHud_RpcVotingComplete(meetingHud, {}, GetPlayerData(target), false, true, 67, NULL);
}

RpcVoteKick::RpcVoteKick(PlayerControl* target, bool exploit)
{
    this->target = target;
    this->exploit = exploit;
}

void RpcVoteKick::Process()
{
    if (!PlayerSelection(target).has_value())
        return;

    if (!exploit) VoteBanSystem_CmdAddVote(VoteBanSystem__TypeInfo->static_fields->Instance, target->fields._.OwnerId, NULL);
    else {
        for (auto p : GetAllPlayerControl()) {
            auto writer = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient),
                VoteBanSystem__TypeInfo->static_fields->Instance->fields._.NetId, uint8_t(RpcCalls__Enum::AddVote),
                SendOption__Enum::Reliable, InnerNetClient_GetHost((InnerNetClient*)(*Game::pAmongUsClient), NULL)->fields.Id, NULL);
            MessageWriter_WriteInt32(writer, p->fields._.OwnerId, NULL);
            MessageWriter_WriteInt32(writer, target->fields._.OwnerId, NULL);
            InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
        }
    }
}

ReportPlayer::ReportPlayer(PlayerControl* target, ReportReasons__Enum reason)
{
    this->target = target;
    this->reason = reason;
}

void ReportPlayer::Process()
{
    if (!PlayerSelection(target).has_value())
        return;

    InnerNetClient_ReportPlayer((InnerNetClient*)(*Game::pAmongUsClient), target->fields._.OwnerId, reason, NULL);
}

RpcClearVote::RpcClearVote(PlayerControl* Player)
{
    this->Player = Player;
}

void RpcClearVote::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    MeetingHud_RpcClearVote(MeetingHud__TypeInfo->static_fields->Instance, (PlayerId)Player->fields.PlayerId, NULL);
}

RpcEndMeeting::RpcEndMeeting() {

}

void RpcEndMeeting::Process()
{
    MeetingHud_RpcClose(MeetingHud__TypeInfo->static_fields->Instance, NULL);
}

EndMeeting::EndMeeting() {

}

void EndMeeting::Process()
{
    // reference (CloseMeetingCheat): https://github.com/scp222thj/MalumMenu/blob/main/src/Cheats/MalumCheats.cs

    if (State.InMeeting && MeetingHud__TypeInfo->static_fields->Instance != NULL) {
        State.InMeeting = false;
        auto meetingHud = MeetingHud__TypeInfo->static_fields->Instance;
        // MeetingHud_Close(MeetingHud__TypeInfo->static_fields->Instance, NULL);
        ((InnerNetObject*)meetingHud)->fields.DespawnOnDestroy = false;

        auto meetingGameObj = Component_get_gameObject((Component_1*)meetingHud, NULL);
        Object_Destroy((Object_1*)meetingGameObj, NULL);

        auto hud = Game::HudManager.GetInstance();
        auto hudGameObj = Component_get_gameObject((Component_1*)hud->fields.FullScreen, NULL);
        GameObject_SetActive(hudGameObj, false, NULL);

        for (auto pc : GetAllPlayerControl()) {
            if (auto player = PlayerSelection(pc).validate();
                player.has_value() && !player.is_LocalPlayer() && !player.is_Disconnected()) {
                if (auto role = player.get_PlayerData()->fields.Role;
                    role != nullptr && role->fields.CanUseKillButton && !player.get_PlayerData()->fields.IsDead) {
                    pc->fields.killTimer = (std::max)(GameOptions().GetKillCooldown(), 0.f);
                    //STREAM_DEBUG("Player " << ToString(pc) << " KillTimer " << pc->fields.killTimer);
                }
            }
        }

        (*Game::pShipStatus)->fields.EmergencyCooldown = (float)GameOptions().GetInt(Int32OptionNames__Enum::EmergencyCooldown);

        static std::string followerCamTypeName = translate_type_name("FollowerCamera, Assembly-CSharp");
        Type* followerCamType = app::Type_GetType(convert_to_string(followerCamTypeName), NULL);
        auto followerCam = (FollowerCamera*)Component_GetComponent((Component_1*)State.FollowerCam, followerCamType, NULL);
        followerCam->fields.Locked = false;

        HudManager_SetMapAndInfoButtonsEnabled(hud, true, NULL);
        if (!State.DisableHud) HudManager_SetHudActive(hud, true, NULL);

        // ControllerManager_CloseAndResetAll(ControllerManager__TypeInfo->static_fields->Instance, NULL);
    }
}

DespawnLobby::DespawnLobby(bool all) {
    this->all = all;
}

void DespawnLobby::Process()
{
    static std::string lbTypeName = translate_type_name("LobbyBehaviour, Assembly-CSharp");
    Type* lbType = app::Type_GetType(convert_to_string(lbTypeName), NULL);

    il2cpp::Array lobbyArr = Object_1_FindObjectsOfType(lbType, NULL);

    for (size_t i = 0; i < lobbyArr.size(); ++i) {
        auto lobby = (InnerNetObject*)lobbyArr[i];
        if (lobby == NULL) continue;
        
        InnerNetObject_Despawn(lobby, NULL);
        if (!all) break;
    }
}

DespawnMap::DespawnMap(uint8_t mapId, bool all) {
    this->mapId = mapId;
    this->all = all;
}

void DespawnMap::Process()
{
    static std::string ssTypeName = translate_type_name("ShipStatus, Assembly-CSharp");
    Type* ssType = app::Type_GetType(convert_to_string(ssTypeName), NULL);

    il2cpp::Array shipArr = Object_1_FindObjectsOfType(ssType, NULL);

    for (size_t i = 0; i < shipArr.size(); ++i) {
        auto ship = (ShipStatus*)shipArr[i];
        if (ship == NULL) continue;

        // for airship (map ID 4), map scale = 8.1125
        // for dleks (map ID 3), the local scale's x value is less than zero (-1.2)
        // since both of these also use ShipStatus_MapType__Enum::Ship along with skeld (map ID 0),
        // we have to check them individually
        uint8_t shipMapId = 0;
        switch (ship->fields.Type) {
        case ShipStatus_MapType__Enum::Ship: {
            if (ship->fields.MapScale > 8) {
                shipMapId = 4;
                break;
            }

            auto transform = Component_get_transform((Component_1*)ship, NULL);
            auto localScale = transform == NULL ? Vector3(0.f, 0.f, 0.f) : Transform_get_localScale(transform, NULL);
            shipMapId = localScale.x < 0 ? 3 : 0;
            break;
        }
        case ShipStatus_MapType__Enum::Hq:
            shipMapId = 1;
            break;
        case ShipStatus_MapType__Enum::Pb:
            shipMapId = 2;
            break;
        case ShipStatus_MapType__Enum::Fungle:
            shipMapId = 5;
            break;
        }

        if (mapId != shipMapId) continue;

        InnerNetObject_Despawn((InnerNetObject*)ship, NULL);
        if (!all) break;
    }
}

SpawnLobby::SpawnLobby() {

}

void SpawnLobby::Process()
{
    auto inc = (InnerNetClient*)(*Game::pAmongUsClient);
    il2cpp::Array spawnableObjects = inc->fields.NonAddressableSpawnableObjects;

    InnerNetObject* lobbyPrefab = NULL;
    for (size_t i = 0; i < spawnableObjects.size(); ++i) {
        auto obj = spawnableObjects[i];
        if (obj->fields.SpawnId == 2) {
            lobbyPrefab = obj;
            break;
        }
    }

    if (lobbyPrefab == NULL) return;

    auto lobbyInstance = app::Object_1_Instantiate((app::Object*)lobbyPrefab, NULL);

    if (lobbyInstance != nullptr)
    {
        app::InnerNetClient_Spawn((app::InnerNetClient*)(*Game::pAmongUsClient),
            (app::InnerNetObject*)(app::LobbyBehaviour*)lobbyInstance, -2, app::SpawnFlags__Enum::None, NULL);
    }
}

void spawnMap(uint8_t mapId) {
    if (State.ShouldSendMapSpawn) return;
    State.ShouldSendMapSpawn = true;

    try {
        auto amongUsClient = *Game::pAmongUsClient;
        if (!amongUsClient || !amongUsClient->fields.ShipPrefabs) return;

        auto shipPrefabsList = amongUsClient->fields.ShipPrefabs;
        if (mapId < 0 || mapId >= shipPrefabsList->fields._size) return;

        auto assetRef = shipPrefabsList->fields._items->vector[mapId];
        if (!assetRef) return;

        AsyncOperationHandle_1_UnityEngine_GameObject_ asyncHandle =
            AssetReference_InstantiateAsync_1((AssetReference*)assetRef, nullptr, false, NULL);

        amongUsClient->fields.ShipLoadingAsyncHandle = asyncHandle;
    }
    catch (...) {
        LOG_ERROR(std::format("Failed to spawn map with ID {}", mapId));
        State.ShouldSendMapSpawn = false;
    }
}

SpawnMap::SpawnMap(uint8_t mapId) {
    this->mapId = mapId;
}

void SpawnMap::Process()
{
    spawnMap(mapId);
}

RpcRevive::RpcRevive(PlayerControl* Player)
{
    this->Player = Player;
}

void RpcRevive::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    PlayerControl_Revive(Player, NULL);
    //PlayerControl_RpcSetColor(Player, GetPlayerOutfit(GetPlayerData(Player))->fields.ColorId, NULL);
    if (PlayerIsImpostor(GetPlayerData(Player)))
        PlayerControl_RpcSetRole(Player, RoleTypes__Enum::Impostor, true, NULL);
    else
        PlayerControl_RpcSetRole(Player, RoleTypes__Enum::Crewmate, true, NULL);
}

RpcVent::RpcVent(PlayerControl* Player, int32_t ventId, bool exit)
{
    this->Player = Player;
    this->ventId = ventId;
    this->exit = exit;
}

void RpcVent::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    if (exit)
        PlayerPhysics_RpcExitVent(Player->fields.MyPhysics, ventId, NULL);
    else
        PlayerPhysics_RpcEnterVent(Player->fields.MyPhysics, ventId, NULL);
}

RpcBootAllVents::RpcBootAllVents()
{

}

void RpcBootAllVents::Process()
{
    il2cpp::Array<Vent__Array> allVents = (*Game::pShipStatus)->fields._AllVents_k__BackingField;
    for (auto vent : allVents) {
        //PlayerPhysics_RpcBootFromVent((*Game::pLocalPlayer)->fields.MyPhysics, vent->fields.Id, NULL);
        //anticheat will kick you if you do this
        VentilationSystem_Update(VentilationSystem_Operation__Enum::BootImpostors, vent->fields.Id, NULL);
    }
}

RpcSetLevel::RpcSetLevel(PlayerControl* Player, int level)
{
    this->Player = Player;
    this->level = level;
}

void RpcSetLevel::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    PlayerControl_RpcSetLevel(Player, level - 1, NULL);
}

RpcEndGame::RpcEndGame(GameOverReason__Enum reason)
{
    this->reason = reason;
}

void RpcEndGame::Process()
{
    GameManager_RpcEndGame(GameManager__TypeInfo->static_fields->_Instance_k__BackingField, reason, false, NULL);
}

RpcProtectPlayer::RpcProtectPlayer(PlayerControl* Player, PlayerSelection target, uint8_t color)
{
    this->Player = Player;
    this->target = target;
    this->color = color;
}

void RpcProtectPlayer::Process()
{
    if (!PlayerSelection(Player).has_value() || !target.has_value()) return;

    PlayerControl_RpcProtectPlayer(Player, target.get_PlayerControl().value_or(nullptr), color, NULL);
}

CmdCheckProtect::CmdCheckProtect(PlayerControl* Player, PlayerSelection target)
{
    this->Player = Player;
    this->target = target;
}

void CmdCheckProtect::Process()
{
    if (!PlayerSelection(Player).has_value() || !target.has_value()) return;

    PlayerControl_CmdCheckProtect(Player, target.get_PlayerControl().value_or(nullptr), NULL);
}

RpcForceDetectAum::RpcForceDetectAum(const PlayerSelection& target, bool completeForce)
{
    this->target = target;
    this->completeForce = completeForce;
}

void RpcForceDetectAum::Process()
{
    if (!target.has_value()) return;
    PlayerControl* player = target.validate().get_PlayerControl();
    MessageWriter* rpcMessage = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), (completeForce ? player : *Game::pLocalPlayer)->fields._.NetId, (uint8_t)42069, SendOption__Enum::Reliable, -1, NULL);
    MessageWriter_WriteByte(rpcMessage, player->fields.PlayerId, NULL);
    //we do a little trolling >:)
    //aum only checks for the player id thus making it, so we can send whoever we want to (even as ourselves)
    InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), rpcMessage, NULL);
}

RpcForceSickoChat::RpcForceSickoChat(const PlayerSelection& target, std::string_view msg, bool completeForce)
{
    this->target = target;
    this->msg = msg;
    this->completeForce = completeForce;
}

void RpcForceSickoChat::Process()
{
    PlayerControl* player = target.validate().get_PlayerControl();
    String* playerName = NetworkedPlayerInfo_get_PlayerName(target.validate().get_PlayerData(), NULL);
    MessageWriter* rpcMessage = InnerNetClient_StartRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), (completeForce ? player : *Game::pLocalPlayer)->fields._.NetId, 101, SendOption__Enum::Reliable, -1, NULL);
    auto outfit = GetPlayerOutfit(GetPlayerData(player));
    //aum only checks for the player name and color, so we can send in anything we want (even as ourselves)
    MessageWriter_WriteString(rpcMessage, playerName, NULL);
    MessageWriter_WriteString(rpcMessage, convert_to_string(msg), NULL);
    MessageWriter_WriteInt32(rpcMessage, outfit->fields.ColorId, NULL);
    InnerNetClient_FinishRpcImmediately((InnerNetClient*)(*Game::pAmongUsClient), rpcMessage, NULL);

    State.IsProcessingSickoChat = true;
    dChatController_AddChat(Game::HudManager.GetInstance()->fields.Chat, player, convert_to_string(msg), false, NULL);
    State.IsProcessingSickoChat = false;
}

void syncSettings() {
    if (!GameOptionsManager_get_Instance || !GameOptionsManager_get_CurrentGameOptions || !GameOptionsManager_set_GameHostOptions
        || !GameManager_get_Instance || !GameManager_get_LogicOptions || !LogicOptions_SyncOptions)
        return;
    auto gameOptionsManager = GameOptionsManager_get_Instance(NULL);
    GameManager* gameManager = GameManager_get_Instance(NULL);
    if (gameOptionsManager != nullptr) {
        auto currentOptions = GameOptionsManager_get_CurrentGameOptions(gameOptionsManager, NULL);
        if (currentOptions != nullptr)
            GameOptionsManager_set_GameHostOptions(gameOptionsManager, currentOptions, NULL);
    }
    if (gameManager != nullptr) {
        auto logicOptions = GameManager_get_LogicOptions(gameManager, NULL);
        if (logicOptions != nullptr)
            LogicOptions_SyncOptions(logicOptions, NULL);
    }
}

RpcSyncSettings::RpcSyncSettings() {
    //thanks Rabek009! https://github.com/Rabek009/MoreGamemodes/ <3
}

void RpcSyncSettings::Process()
{
    syncSettings();
}

RpcSpawnDummy::RpcSpawnDummy(uint8_t colorId, std::string_view name) {
    this->colorId = colorId;
    this->name = name;
}

void RpcSpawnDummy::Process()
{
    return; // Disable temporarily
    PlayerControl* dummyPc = (PlayerControl*)Object_1_Instantiate((Object*)(*Game::pAmongUsClient)->fields.PlayerPrefab, NULL);
    if (dummyPc != NULL) {
        try {
            GameData_AddDummy(*Game::pGameData, dummyPc, NULL);
            InnerNetClient_Spawn((InnerNetClient*)(*Game::pAmongUsClient), (InnerNetObject*)dummyPc, -2, SpawnFlags__Enum::None, NULL);
            if (colorId != -1) PlayerControl_RpcSetColor(dummyPc, colorId, NULL);
            if (name != "") PlayerControl_RpcSetName(dummyPc, convert_to_string(name), NULL);
        }
        catch (...) {
            LOG_DEBUG("Something wrong happened when spawning dummy");
        }
    }
    else LOG_DEBUG("dummyPc was null");
}

RpcBootFromVent::RpcBootFromVent(PlayerControl* Player, int ventId)
{
    this->Player = Player;
    this->ventId = ventId;
}

void RpcBootFromVent::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    if (Player == *Game::pLocalPlayer) State.AntiExploit_IsTeleportingSelf = true;
    PlayerPhysics_RpcBootFromVent(Player->fields.MyPhysics, ventId, NULL);
}

RpcBootFromVentNonHost::RpcBootFromVentNonHost(PlayerControl* Player, int ventId)
{
    this->Player = Player;
    this->ventId = ventId;
}

void RpcBootFromVentNonHost::Process()
{
    if (!PlayerSelection(Player).has_value()) return;

    SendBootVentNonHost(Player, ventId);
}

RpcClimbZipline::RpcClimbZipline(PlayerControl* Player, bool isTop)
{
    this->Player = Player;
    this->isTop = isTop;
}

void RpcClimbZipline::Process()
{
    if (!PlayerSelection(Player).has_value()) return;
    if (*Game::pShipStatus == NULL || State.mapType != Settings::MapType::Fungle) return;

    auto ziplineBehaviour = (ZiplineBehaviour*)((FungleShipStatus*)(*Game::pShipStatus))->fields._Zipline_k__BackingField;
    PlayerControl_RpcUseZipline(Player, Player, ziplineBehaviour, isTop, NULL);
}

AttemptToBan::AttemptToBan(PlayerControl* Player)
{
    this->Player = Player;
}

void AttemptToBan::Process()
{
    auto hostPc = InnerNetClient_GetHost((InnerNetClient*)(*Game::pAmongUsClient), NULL)->fields.Character;
    if (hostPc == NULL) return;

    if (Player == NULL) {
        SendBootVentNonHost(hostPc, 1, -1);
        return;
    }

    SendBootVentNonHost(hostPc, 1, Player->fields._.OwnerId);
}

SendKillImmunity::SendKillImmunity(bool enabled, int ventId)
{
    this->enabled = enabled;
    this->ventId = ventId;
}

void SendKillImmunity::Process()
{
    if (!IsInGame() || !PlayerSelection(*Game::pLocalPlayer).has_value()) return;
    auto myPhysics = (*Game::pLocalPlayer)->fields.MyPhysics;
    if (myPhysics == NULL) return;

    auto ventOp = enabled ? VentilationSystem_Operation__Enum::Enter : VentilationSystem_Operation__Enum::Exit;

    VentilationSystem_Update(ventOp, ventId, NULL);
}

PunishEveryone::PunishEveryone(bool isBan)
{
    this->isBan = isBan;
}

void PunishEveryone::Process() {
    auto allPlayers = GetAllPlayerControl();
    std::vector<app::PlayerControl*> playersToPunish;

    for (auto playerControl : allPlayers) {
        if (!playerControl || playerControl == *Game::pLocalPlayer) continue;

        auto playerData = GetPlayerDataById(playerControl->fields.PlayerId);
        if (!playerData) continue;

        if (State.Ban_IgnoreWhitelist &&
            std::find(State.WhitelistFriendCodes.begin(), State.WhitelistFriendCodes.end(),
                convert_from_string(playerData->fields.FriendCode)) != State.WhitelistFriendCodes.end()) {
            continue;
        }

        playersToPunish.push_back(playerControl);
    }

    if (playersToPunish.empty()) {
        const std::string emptyMsg = std::format("<#F00><size=-0.24><font=\"Barlow-Regular Outline\"><b>No players found!</b></font></color>");
        ChatController_AddChatWarning(Game::HudManager.GetInstance()->fields.Chat, convert_to_string(emptyMsg), NULL);
        return;
    }

    for (auto playerControl : playersToPunish) {
        app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), playerControl->fields._.OwnerId, isBan, NULL);
    }

    const std::string resultMsg = isBan
        ? std::format("<#ff033e><size=-0.24><font=\"Barlow-Regular Outline\"><b>Everyone Has Been Banned!</b></font></color>")
        : std::format("<#ff033e><size=-0.24><font=\"Barlow-Regular Outline\"><b>Everyone Has Been Kicked!</b></font></color>");
    ChatController_AddChatWarning(Game::HudManager.GetInstance()->fields.Chat, convert_to_string(resultMsg), NULL);
}

PunishPlayer::PunishPlayer(PlayerControl* player, bool isBan)
{
    this->Player = player;
    this->isBan = isBan;
}

void PunishPlayer::Process() {
    if (!Player) return;

    std::string selfFC;
    if (Game::pLocalPlayer && *Game::pLocalPlayer) {
        selfFC = convert_from_string((*Game::pLocalPlayer)->fields.FriendCode);
    }

    std::string targetFC = convert_from_string(Player->fields.FriendCode);
    if (!selfFC.empty() && targetFC == selfFC) {
        return;
    }

    app::InnerNetClient_KickPlayer((InnerNetClient*)(*Game::pAmongUsClient), Player->fields._.OwnerId, isBan, nullptr);
}

SpamBanMinutes::SpamBanMinutes(int minutesToBan)
{
    this->minutesToBan = minutesToBan;
}

void SpamBanMinutes::Process() {
    if (!IsHost()) return;

    int banPoints = (int)(minutesToBan / 5) + 2;
    // banMinutes are calculated as (banPoints - 2) * 5

    uint8_t startGameFlag = 2;

    State.IsGivingDisconnectPenalty = true;
    State.DisconnectPenaltyCount = banPoints;

    GameOptions options;
    auto prevMapId = options.GetMapId();
    if (options.HasOptions()) {
        // set the map ID to that of The Airship to give clients 15 seconds as opposed to 10 seconds to spawn in
        options.SetByte(ByteOptionNames__Enum::MapId, 4);
        syncSettings();
    }

    for (int i = 0; i < banPoints; ++i) {
        InnerNetClient_SendStartGame((InnerNetClient*)(*Game::pAmongUsClient), NULL);
    }

    if (*Game::pLobbyBehaviour != NULL) {
        InnerNetObject_Despawn((InnerNetObject*)(*Game::pLobbyBehaviour), NULL);
    }

    spawnMap(1); // spawn Mira HQ since it's a light map
    if (options.HasOptions()) {
        // reset the map ID
        options.SetByte(ByteOptionNames__Enum::MapId, prevMapId);
        syncSettings();
    }

    uint8_t* taskArr = new uint8_t[0];
    Byte__Array* emptyTasks = BitConverterLE_GetULongBytes(taskArr, NULL);

    for (auto pc : GetAllPlayerControl()) {
        if (GetPlayerData(pc) == NULL || pc == *Game::pLocalPlayer) continue;

        PlayerControl_RpcSetRole(pc, RoleTypes__Enum::Crewmate, true, NULL);

        NetworkedPlayerInfo_RpcSetTasks(GetPlayerData(pc), emptyTasks, NULL);
    }

    uint8_t gameDataTag = 5, clientReadyFlag = 7;

    auto writer = MessageWriter_Get(SendOption__Enum::Reliable, NULL);
    MessageWriter_StartMessage(writer, gameDataTag, NULL);
    MessageWriter_WriteInt32(writer, (*Game::pAmongUsClient)->fields._.GameId, NULL);

    MessageWriter_StartMessage(writer, clientReadyFlag, NULL);
    MessageWriter_WritePacked(writer, (*Game::pAmongUsClient)->fields._.ClientId, NULL);
    MessageWriter_EndMessage(writer, NULL);

    MessageWriter_EndMessage(writer, NULL);
    InnerNetClient_SendOrDisconnect((InnerNetClient*)(*Game::pAmongUsClient), writer, NULL);
    MessageWriter_Recycle(writer, NULL);
}

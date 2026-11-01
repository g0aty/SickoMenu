#include "pch-il2cpp.h"
#include "_hooks.h"
#include "state.hpp"

#define GET_VIRTUAL_INVOKE_IFACE(obj, method) \
    ((VirtualInvokeData*)(&obj->klass->vtable))[ \
        4 + offsetof(decltype(obj->klass->vtable), method) \
        / sizeof(VirtualInvokeData)]

float IGameOptions_TryGetSpeed(IGameOptions* options, float defaultValue = 1.f) {
    if (!options) return defaultValue;
    auto& func = GET_VIRTUAL_INVOKE_IFACE(options, TryGetFloat);
    float value;
    bool succ = ((bool(*)(void*, app::FloatOptionNames__Enum, float*, const void*))(func.methodPtr))
        (options, FloatOptionNames__Enum::PlayerSpeedMod, &value, func.method);
    if (!succ) value = defaultValue;
    return value;
}

GameModes__Enum IGameOptions_GetGameMode(IGameOptions* options) {
    if (!options) return app::GameModes__Enum::Normal;
    auto& func = GET_VIRTUAL_INVOKE_IFACE(options, get_GameMode);
    app::GameModes__Enum ret = ((app::GameModes__Enum(*)(void*, const void*))(func.methodPtr))(options, func.method);
    if (ret == GameModes__Enum::NormalFools) ret = GameModes__Enum::Normal;
    if (ret == GameModes__Enum::SeekFools) ret = GameModes__Enum::HideNSeek;
    return ret;
}

bool IGameOptions_TryGetRelevantBool(IGameOptions* options, bool defaultValue = false) {
    if (!options) return defaultValue;
    auto& func = GET_VIRTUAL_INVOKE_IFACE(options, TryGetBool);
    bool value;
    bool succ = ((bool(*)(void*, app::BoolOptionNames__Enum, bool*, const void*))(func.methodPtr))
        (options,
            IGameOptions_GetGameMode(options) == GameModes__Enum::HideNSeek && !State.PanicMode ?
            BoolOptionNames__Enum::UseFlashlight : BoolOptionNames__Enum::Roles,
            &value, func.method);
    if (!succ) value = defaultValue;
    return value;
}

struct Listing {
    uint32_t IP;
    uint16_t Port;
    int32_t GameId;
    std::string TrueHostName;
    std::string HostPlatformName;
    Platforms__Enum Platform;
    int32_t Age;
    uint8_t PlayerCount;
    int32_t MaxPlayers;
    uint8_t MapId;
    std::string PlayerSpeedText;
    std::string RelevantBoolText;
};

Listing convert_to_listing(GameListing gameL) {
    int MAX_MAPS = 5;
    Listing lst;

    lst.IP = gameL.IP;
    lst.Port = gameL.Port;
    lst.GameId = gameL.GameId;
    lst.TrueHostName = convert_from_string(gameL.TrueHostName);
    lst.HostPlatformName = convert_from_string(gameL.HostPlatformName);
    lst.Platform = gameL.Platform;
    lst.Age = gameL.Age;
    lst.PlayerCount = gameL.PlayerCount;
    lst.MaxPlayers = gameL.MaxPlayers;
    lst.MapId = std::clamp((int)gameL.MapId, 0, MAX_MAPS);

    float playerSpeed = IGameOptions_TryGetSpeed(gameL.Options);
    std::string formattedSpeed = std::format("{:.2f}", playerSpeed);

    formattedSpeed = formattedSpeed.substr(0, formattedSpeed.find_last_not_of('0') + 1);
    if (formattedSpeed.find('.') == formattedSpeed.size() - 1)
        formattedSpeed = formattedSpeed.substr(0, formattedSpeed.size() - 1);

    // unfortunately, implementing localized versions of these is a pain, so english it is
    lst.PlayerSpeedText = std::format("Player Speed {}x", formattedSpeed);
    lst.RelevantBoolText = IGameOptions_GetGameMode(gameL.Options) == GameModes__Enum::HideNSeek && !State.PanicMode ?
        std::format("Flashlights {}", IGameOptions_TryGetRelevantBool(gameL.Options) ? "On" : "Off") :
        std::format("Roles {}", IGameOptions_TryGetRelevantBool(gameL.Options) ? "On" : "Off");

    return lst;
}

static std::string getHexCodeFromImVec4(ImVec4 vec) {
    return std::format("<#{:02x}{:02x}{:02x}{:02x}>",
        int(vec.x * 255), int(vec.y * 255), int(vec.z * 255), int(vec.w * 255));
}

void SetupInfoFromListing(GameContainer* gameC, Listing listing) {
    uint8_t SKELD_ID = 0;
    uint8_t DLEKS_ID = 3;

    // set the necessary parameters to join the correct lobby
    gameC->fields.gameListing.IP = listing.IP;
    gameC->fields.gameListing.Port = listing.Port;
    gameC->fields.gameListing.GameId = listing.GameId;

    il2cpp::Array bgSprites = gameC->fields.mapBackgroundSprites;
    il2cpp::Array logoSprites = gameC->fields.mapLogoSprites;
    SpriteRenderer_set_flipX(gameC->fields.mapLogo, listing.MapId == DLEKS_ID, NULL);
    if (listing.MapId == DLEKS_ID) listing.MapId = SKELD_ID;

    SpriteRenderer_set_sprite(gameC->fields.mapLogo, logoSprites[listing.MapId], NULL);
    SpriteRenderer_set_sprite(gameC->fields.mapBackground, bgSprites[listing.MapId], NULL);

    TMP_Text_set_text((TMP_Text*)gameC->fields.tag1, convert_to_string(listing.PlayerSpeedText), NULL);
    TMP_Text_set_text((TMP_Text*)gameC->fields.tag2, convert_to_string(listing.RelevantBoolText), NULL);

    if (State.PanicMode || !State.ShowLobbyInfo) {
        TMP_Text_set_text((TMP_Text*)gameC->fields.capacity,
            convert_to_string(std::format("{}/{}</color>", listing.PlayerCount, listing.MaxPlayers)),
            NULL);
    }
    else {
        auto platform = listing.Platform;

        std::string platformId = "Unknown";
        switch (platform) {
        case Platforms__Enum::StandaloneEpicPC:
            platformId = "Epic Games";
            break;
        case Platforms__Enum::StandaloneSteamPC:
            platformId = "Steam";
            break;
        case Platforms__Enum::StandaloneMac:
            platformId = "Mac";
            break;
        case Platforms__Enum::StandaloneWin10:
            platformId = "Microsoft Store";
            break;
        case Platforms__Enum::StandaloneItch:
            platformId = "itch.io";
            break;
        case Platforms__Enum::IPhone:
            platformId = "iOS/iPadOS";
            break;
        case Platforms__Enum::Android:
            platformId = "Android";
            break;
        case Platforms__Enum::Switch:
            platformId = "Nintendo Switch";
            break;
        case Platforms__Enum::Xbox:
            platformId = "Xbox";
            break;
        case Platforms__Enum::Playstation:
            platformId = "Playstation";
            break;
        default:
            platformId = "Unknown";
            break;
        }

        std::string lobbyCode = IsStreamerMode() ? "******" : convert_from_string(InnerNet_GameCode_IntToGameName(listing.GameId, NULL));
        int lobbyTimeRaw = (std::max)(0, int(listing.Age));

        std::string ageCol = getHexCodeFromImVec4(State.AgeColor);
        std::string daterCol = getHexCodeFromImVec4(State.DaterNamesColor);
        std::string nameCheckerCol = getHexCodeFromImVec4(State.NameCheckerColor);
        std::string lobbyCodeCol = getHexCodeFromImVec4(State.LobbyCodeColor);
        std::string platformCol = getHexCodeFromImVec4(State.PlatformColor);
        std::string hostCol = getHexCodeFromImVec4(State.HostColor);
        std::string ipCol = getHexCodeFromImVec4(State.IpColor);

        uint32_t ip = listing.IP;
        std::string ipAddress = std::format("{}.{}.{}.{}",
            (ip & 0xFF),
            (ip >> 8) & 0xFF,
            (ip >> 16) & 0xFF,
            (ip >> 24) & 0xFF
        );
        uint16_t port = listing.Port;
        std::string ipPortDisplay = std::format("{}Server IP: {}:{}</color>", ipCol, ipAddress, port);

        int lobbyTimeSeconds = lobbyTimeRaw % 60;
        int lobbyTimeMinutesRaw = lobbyTimeRaw / 60;
        int lobbyTimeHours = lobbyTimeMinutesRaw / 60;
        int lobbyTimeMinutes = lobbyTimeMinutesRaw - lobbyTimeHours * 60;

        std::string lobbyTimeHoursDisplay = lobbyTimeHours < 1 ? "" :
            std::format("{}:{}", lobbyTimeHours, lobbyTimeMinutes < 10 ? "0" : "");
        // don't show a zero in the minutes for lobbies less than an hour old

        std::string lobbyTimeDisplay = std::format("{}(Age: {}{}:{}{})</color>", ageCol,
            lobbyTimeHoursDisplay, lobbyTimeMinutes, lobbyTimeSeconds < 10 ? "0" : "", lobbyTimeSeconds);
        std::string playerCountCol = "<#0f0>";
        if (listing.PlayerCount == 4) playerCountCol = "<#ff0>";
        if (listing.PlayerCount < 4) playerCountCol = "<#f00>";
        std::string playerCount = std::format("{}{}/{}</color>",
            playerCountCol, listing.PlayerCount, listing.MaxPlayers);
        std::string trueHostName = listing.TrueHostName;
        if (daterCol != hostCol && IsDater(trueHostName, listing.MaxPlayers)) trueHostName = daterCol + trueHostName + "</color>"; // Color for daters
        const std::unordered_set<std::string> BannedNamesSet(State.LockedNames.begin(), State.LockedNames.end());
        if (BannedNamesSet.find(trueHostName) != BannedNamesSet.end()) trueHostName = nameCheckerCol + trueHostName + "</color>"; // Yellow color for banned names
        std::string separator = "<#0000>\u2E3B\u2E3B\u2E3B\u2E3B\u2E3B\u2E3B\u2E3B\u2E3B\u2E3B\u2E3B</color>"; // The crewmate icon gets aligned properly with this

        std::string size = "<size=42%>";
        std::string lobbyInfoSize = "<size=52.5%>";
        std::string hostNameSize = "<size=63%>";

        std::string hostPlatformName = listing.HostPlatformName;
        if (hostPlatformName == "TESTNAME") hostPlatformName = "";

        std::string hostNameDisplay = std::format("{}{}{}</color></size>", hostNameSize, hostCol, trueHostName);
        std::string lobbyCodeDisplay = std::format("{}{}</color> {}", lobbyCodeCol, lobbyCode, playerCount);
        std::string platformDisplay = std::format("{}{}{}</color>", platformCol, platformId,
            hostPlatformName.empty() ? "" : " \u2022 " + hostPlatformName);
        std::string separatorDisplay = std::format("{}{}</size>", hostNameSize, separator);

        /*std::string playerCountDisplay = std::format("{}{}\n{}{}</color>\n{}\n{}{}</color>\n{}{}</color>{}{}\n{}</size>",
            size, separator, hostCol, trueHostName, playerCount, lobbyCodeCol, lobbyCode, platformCol, platformId, ipPortDisplay, lobbyTimeDisplay, separator);*/

        std::string playerCountDisplay = std::format("{}\n{}{}\n{}{} {}</size>\n{}{}\n{}</size>\n{}",
            separatorDisplay,
            hostNameSize, hostNameDisplay,
            lobbyInfoSize, lobbyCodeDisplay, lobbyTimeDisplay,
            size, ipPortDisplay,
            platformDisplay,
            separatorDisplay);

        TMP_Text_set_text((TMP_Text*)gameC->fields.capacity, convert_to_string(playerCountDisplay), NULL);
    }

    auto gcTransform = Component_get_transform((Component_1*)gameC, NULL);

    if (gcTransform != NULL) {
        auto verticalLayout = (Component_1*)Transform_FindChild(gcTransform, convert_to_string("Container/VerticalLayout"), NULL);
        auto container = (Component_1*)Transform_FindChild(gcTransform, convert_to_string("Container/Container"), NULL);

        static std::string aspectPositionTypeName = translate_type_name("AspectPosition, Assembly-CSharp");
        Type* aspectPositionType = app::Type_GetType(convert_to_string(aspectPositionTypeName), NULL);

        auto vlAspectPosition = (AspectPosition*)Component_GetComponent(verticalLayout, aspectPositionType, NULL);
        vlAspectPosition->fields.DistanceFromEdge.x = (State.PanicMode || !State.ShowLobbyInfo) ? 0.f : -1.35f;
        auto contAspectPosition = (AspectPosition*)Component_GetComponent(container, aspectPositionType, NULL);
        contAspectPosition->fields.DistanceFromEdge.x = (State.PanicMode || !State.ShowLobbyInfo) ? 0.f : -0.3f;

        auto crewIconComp = (Component_1*)Transform_FindChild(gcTransform, convert_to_string("Container/Container/CrewmateIcon"), NULL);
        auto crewIconObj = Component_get_gameObject(crewIconComp, NULL);
        GameObject_SetActive(crewIconObj, (State.PanicMode || !State.ShowLobbyInfo), NULL);
    }
}

void dGameContainer_SetupGameInfo(GameContainer* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dGameContainer_SetupGameInfo executed", false);

    // Cache code- host mapping for all visible lobbies
    {
        auto& gl = __this->fields.gameListing;
        std::string code = convert_from_string(InnerNet_GameCode_IntToGameName(gl.GameId, NULL));
        std::string host = convert_from_string(gl.TrueHostName);
        if (!code.empty() && !host.empty())
            State.LobbyHostCache[code] = host;
    }

    // GameContainer_SetupGameInfo(__this, method);
    SetupInfoFromListing(__this, convert_to_listing(__this->fields.gameListing));
}

static bool hasJustStartedFAGM = false; // yes ik this name sounds weird
static std::vector<Listing> gameListings = {};
static int gameListingOffset = 0;

void dFindAGameManager_Start(FindAGameManager* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dFindAGameManager_Start executed", false);
    FindAGameManager_Start(__this, method);

    hasJustStartedFAGM = true;
    // for some reason, FindAGameManager_RefreshList runs after FindAGameManager_Start
    // this leads to the GameContainers we stored in dFindAGameManager_HandleList getting cleared
    // to prevent that, this flag is set to true in this hook

    // -- Credit to https://github.com/Pietrodjaowjao for this idea --
    // the lobby prefab has a starfield, which can be instantiated separately
    // this allows us to show a starry background in FindAGameManager
    il2cpp::Array spawnableObjects = ((InnerNetClient*)(*Game::pAmongUsClient))->fields.NonAddressableSpawnableObjects;
    InnerNetObject* lobbyPrefab = NULL;
    for (size_t i = 0; i < spawnableObjects.size(); ++i) {
        auto obj = spawnableObjects[i];
        if (obj->fields.SpawnId == 2) {
            lobbyPrefab = obj;
            break;
        }
    }

    if (lobbyPrefab != NULL) {
        auto trans = Component_get_transform((Component_1*)lobbyPrefab, NULL);
        auto starfieldComp = (Component_1*)Transform_FindChild(trans, convert_to_string("starfield"), NULL);
        auto starfieldPrefab = Component_get_gameObject(starfieldComp, NULL);

        auto starfield = (GameObject*)Object_1_Instantiate((Object*)starfieldPrefab, NULL);

        auto starfieldTrans = GameObject_get_transform(starfield, NULL);
        Vector3 starScale = !State.PanicMode && State.StarryFindGame ?
            Vector3(0.5f, 0.5f, 1.f) : Vector3(0.f, 0.f, 1.f);
        Transform_set_localScale(starfieldTrans, starScale, NULL);

        static std::string starGenTypeName = translate_type_name("StarGen, Assembly-CSharp");
        Type* starGenType = app::Type_GetType(convert_to_string(starGenTypeName), NULL);
        auto starGenComp = (StarGen*)GameObject_GetComponent(starfield, starGenType, NULL);

        // match the direction of this starfield to the one on the main menu
        starGenComp->fields.Direction = Vector2(1, 0);

        // match the length and width as well
        starGenComp->fields.Length = 14.f;
        starGenComp->fields.Width = 14.f;
    }
}

void dFindAGameManager_Update(FindAGameManager* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dFindAGameManager_Update executed", false);
    FindAGameManager_Update(__this, method);

    static FieldInfo* modeTextFieldInfo = il2cpp_class_get_field_from_name(((Il2CppObject*)__this)->klass, "modeText");
    auto modeTextField = (TMP_Text*)il2cpp_field_get_value_object(modeTextFieldInfo, (Il2CppObject*)__this);
    
    std::string gameModeText = convert_from_string(TMP_Text_get_text(modeTextField, NULL));
    gameModeText = RemoveHtmlTags(gameModeText.substr(0, gameModeText.find("\n")));
    // clear the text we have added at the end, and prevent spamming allcaps tags as well

    gameModeText = "<allcaps>" + gameModeText + "</allcaps>";
    // since we force the font style to be normal, we force all caps for the gamemode text to match vanilla behaviour

    size_t MAX_DISPLAYED_LOBBIES = 5;

    if (gameListings.size() != 0) {
        if (!State.PanicMode && State.ScrollLobbyList) {
            if (gameListings.size() <= MAX_DISPLAYED_LOBBIES) {
                gameModeText += std::format("<size=70%>\n<#aaa>Showing {} {}</color></size>",
                    gameListings.size(), gameListings.size() == 1 ? "lobby" : "lobbies");
            }
            else {
                gameModeText += std::format("<size=70%>\n<#aaa>Showing lobbies {} - {} of {} lobbies</color></size>",
                    gameListingOffset + 1, (std::min)(gameListingOffset + 5, (int)gameListings.size()), gameListings.size());
            }
        }

        if (gameListings.size() > MAX_DISPLAYED_LOBBIES) {
            uint8_t prevGameListingOffset = gameListingOffset;
            if (!State.PanicMode && State.ScrollLobbyList) {
                float mouseWheel = Input_GetAxis(convert_to_string("Mouse ScrollWheel"), NULL);
                if (State.HoveringOverAnyWindowButRadar) mouseWheel = 0.f;
                if (mouseWheel < 0.f) gameListingOffset++;
                if (mouseWheel > 0.f) gameListingOffset--;
                gameListingOffset = std::clamp(gameListingOffset, 0, (int)gameListings.size() - (int)MAX_DISPLAYED_LOBBIES);
            }
            else gameListingOffset = 0;

            if (prevGameListingOffset != gameListingOffset) {
                // only update the GameContainers when gameListingOffset is changed
                static FieldInfo* gcFieldInfo = il2cpp_class_get_field_from_name(((Il2CppObject*)__this)->klass, "gameContainers");
                auto gcField = (GameContainer__Array*)il2cpp_field_get_value_object(gcFieldInfo, (Il2CppObject*)__this);
                il2cpp::Array gcArray = gcField;
                for (size_t i = 0; i < MAX_DISPLAYED_LOBBIES; ++i) {
                    GameContainer* gc = gcArray[i];
                    if (gc == NULL) continue;
                    SetupInfoFromListing(gc, gameListings[i + gameListingOffset]);
                }
            }
        }
    }

    TMP_Text_set_text(modeTextField, convert_to_string(gameModeText), NULL);
    TMP_Text_set_fontStyle(modeTextField, FontStyles__Enum::Normal, NULL);

    auto starfieldGO = GameObject_Find(convert_to_string("starfield(Clone)"), NULL);
    if (starfieldGO == nullptr) starfieldGO = GameObject_Find(convert_to_string("starfield"), NULL);
    if (starfieldGO != nullptr) {
        auto starfieldTrans = GameObject_get_transform(starfieldGO, NULL);
        Vector3 starScale = !State.PanicMode && State.StarryFindGame ?
            Vector3(0.5f, 0.5f, 1.f) : Vector3(0.f, 0.f, 1.f);
        Transform_set_localScale(starfieldTrans, starScale, NULL);
    }

    std::vector<std::string> bgObjects = { "Container/Background", "Container/Background/Line" };
    static std::string spriteRendererTypeName = translate_type_name("UnityEngine.SpriteRenderer, UnityEngine.CoreModule");
    Type* spriteRendererType = app::Type_GetType(convert_to_string(spriteRendererTypeName), NULL);

    for (std::string objName : bgObjects) {
        auto obj = GameObject_Find(convert_to_string(objName), NULL);
        auto sprite = (SpriteRenderer*)GameObject_GetComponent(obj, spriteRendererType, NULL);
        Color prevCol = SpriteRenderer_get_color(sprite, NULL);
        prevCol.a = !State.PanicMode && State.StarryFindGame ? 0.f : 1.f;
        SpriteRenderer_set_color(sprite, prevCol, NULL);
    }
}

void dFindAGameManager_RefreshList(FindAGameManager* __this, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dFindAGameManager_RefreshList executed", false);
    FindAGameManager_RefreshList(__this, method);

    if (hasJustStartedFAGM) {
        hasJustStartedFAGM = false;
        return;
    }

    // reset the scroll offset to 0 and clear the stored GameListings
    gameListings.clear();
    gameListingOffset = 0;
}

void dFindAGameManager_HandleList(FindAGameManager* __this, InnerNetClient_TotalGameData* totalGames, HttpMatchmakerManager_FindGamesListFilteredResponse* response, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dFindAGameManager_HandleList executed", false);
    FindAGameManager_HandleList(__this, totalGames, response, method);

    // reset the scroll offset to 0 and clear the stored GameListings
    gameListings.clear();
    gameListingOffset = 0;

    if (State.ShowLobbyInfo) {
        // https://github.com/AstralKitsune/AUnlocker/blob/main/src/Patches/OtherPatches.cs#L161
        static FieldInfo* totalTextFieldInfo = il2cpp_class_get_field_from_name(((Il2CppObject*)__this)->klass, "TotalText");
        auto totalTextField = (TMP_Text*)il2cpp_field_get_value_object(totalTextFieldInfo, (Il2CppObject*)__this);
        TMP_Text_set_text(totalTextField,
            convert_to_string(std::format("{}", response->fields.Metadata->fields.AllGamesCount)),
            NULL);
    }

    il2cpp::List responseGameListings(response->fields.Games);
    for (size_t i = 0; i < responseGameListings.size(); ++i) {
        gameListings.push_back(convert_to_listing(responseGameListings[i]));
    }
}

void dMatchMakerGameButton_SetGame(MatchMakerGameButton* __this, GameListing gameListing, MethodInfo* method) {
    if (State.ShowHookLogs) Log.HookDebug("Hook dMatchMakerGameButton_SetGame executed", false);
    MatchMakerGameButton_SetGame(__this, gameListing, method);
}
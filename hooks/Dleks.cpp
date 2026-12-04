#include "pch-il2cpp.h"
#include "_hooks.h"
#include "state.hpp"

constexpr int32_t AnticheatPenalty = 25;

void LogIfEnabled(const std::string& message) {
    if (State.ShowHookLogs) {
        Log.HookDebug(message.c_str());
    }
}

bool ShouldDisableHostAnticheat() {
    return State.DisableHostAnticheat && State.CurrentScene != "MatchMaking" && State.CurrentScene != "FindAGame" && !State.IsFreePlay;
}

int32_t dConstants_1_GetBroadcastVersion(MethodInfo* method) {
    LogIfEnabled("Hook dConstants_1_GetBroadcastVersion executed");
    if (State.CurrentScene != "MainMenu" || State.ShouldIgnoreBroadcastVersionHook) {
        // This should not lead to unexpected behavior with unexpected disconnections
        return Constants_1_GetBroadcastVersion(method);
    }
    int32_t baseVersion;
    if (State.SpoofAUVersion) {
        switch (State.FakeAUVersion) {
            case 0: // AU v16.0.0 / v16.0.2
                baseVersion = 50614950;
                break;
            case 1: // AU v16.0.5 / v16.1.0
            default:
                baseVersion = 50632950;
                break;
        }
    }
    else baseVersion = Constants_1_GetBroadcastVersion(method);
    return baseVersion + (ShouldDisableHostAnticheat() ? AnticheatPenalty : 0);
}

bool dConstants_1_IsVersionModded(MethodInfo* method) {
    LogIfEnabled("Hook dConstants_1_IsVersionModded executed");
    return ShouldDisableHostAnticheat() || Constants_1_IsVersionModded(method);
}

AsyncOperationHandle_1_UnityEngine_GameObject_ InstantiateAssetAsync(
    AssetReference* assetRef,
    Transform* parent,
    bool instantiateInWorldSpace,
    MethodInfo* method)
{
    // LOG_DEBUG(std::format("AssetReference_InstantiateAsync executed with scene {}", State.CurrentScene).c_str());

    if (!assetRef) {
        LOG_ERROR("AssetReference is null!");
        return {};
    }

    auto amongUsClient = *Game::pAmongUsClient;
    if (!amongUsClient) {
        LOG_ERROR("AmongUsClient is null!");
        return {};
    }

    if (IsHost() && !IsInGame() && parent == nullptr && !instantiateInWorldSpace) {
        il2cpp::List shipPrefabs = amongUsClient->fields.ShipPrefabs;
        if (shipPrefabs.size() > 3 && assetRef == shipPrefabs[0] && State.FlipSkeld) {
            auto asyncHandle = AssetReference_InstantiateAsync_1(shipPrefabs[3], parent, instantiateInWorldSpace, method);
            amongUsClient->fields.ShipLoadingAsyncHandle = asyncHandle;
            return asyncHandle;
        }
    }

    try {
        return AssetReference_InstantiateAsync_1(assetRef, parent, instantiateInWorldSpace, method);
    }
    catch (const std::exception& e) {
        LOG_ERROR(std::format("Exception caught in AssetReference_InstantiateAsync: {}", e.what()).c_str());
    }
    catch (...) {
        LOG_ERROR("Unknown exception caught in AssetReference_InstantiateAsync");
    }

    return {};
}

AsyncOperationHandle_1_UnityEngine_GameObject_ dAssetReference_InstantiateAsync_1(
    AssetReference* __this,
    Transform* parent,
    bool instantiateInWorldSpace,
    MethodInfo* method)
{
    if (!__this) {
        LOG_ERROR("AssetReference is null in dAssetReference_InstantiateAsync_1!");
        return {};
    }

    return InstantiateAssetAsync(__this, parent, instantiateInWorldSpace, method);
}

bool dAprilFoolsMode_ShouldFlipSkeld(MethodInfo* method) {
    /*if (IsHost()) return State.FlipSkeld;
    State.FlipSkeld = AprilFoolsMode_ShouldFlipSkeld(method);
    return State.FlipSkeld;*/
    return AprilFoolsMode_ShouldFlipSkeld(method); // the previous method leads to unexpected crashing
}

GameObject* findChildObjFromParent(GameObject* obj, std::string childName) {
    auto transform = GameObject_get_transform(obj, NULL);
    auto childComp = (Component_1*)Transform_FindChild(transform, convert_to_string(childName), NULL);
    return Component_get_gameObject(childComp, NULL);
}

GameObject* findSpriteRendererFromParent(GameObject* obj, std::string childName) {
    auto transform = GameObject_get_transform(obj, NULL);
    auto childComp = (Component_1*)Transform_FindChild(transform, convert_to_string(childName), NULL);
    return Component_get_gameObject(childComp, NULL);
}

void dMainMenuManager_LateUpdate(MainMenuManager* __this, MethodInfo* method) {
    LogIfEnabled("Hook dMainMenuManager_OpenOnlineMenu executed");
    MainMenuManager_LateUpdate(__this, method);
    State.ShouldIgnoreBroadcastVersionHook = GameObject_GetActive(__this->fields.gameModeButtons, NULL);

    // this is to clean up the main menu to get a completely starry background,
    // reminiscent of AU in 2020
    // (yes this code is adapted from GNC, everything apart from the DATING US logo has been added)

    bool shouldShow = State.PanicMode || !State.CleanMainMenu;
    auto cgs = Component_get_gameObject((Component_1*)__this->fields.createGameScreen, NULL);
    bool isCgsActive = GameObject_GetActive(cgs, NULL);

    bool shouldNotCleanCreateGame = State.PanicMode || !State.StarryCreateGame;

    auto screenTintGO = Component_get_gameObject((Component_1*)__this->fields.screenTint, NULL);
    GameObject_SetActive(screenTintGO, shouldShow && (!isCgsActive || shouldNotCleanCreateGame), NULL);

    auto mainMenuGO = Component_get_gameObject((Component_1*)__this, NULL);

    std::vector<std::string> cleanUpGameObjects = { "BackgroundTexture", "RightPanel/WindowShine", "RightPanel/ScreenCover", "LeftPanel/Main Buttons/Divider" };
    for (std::string objName : cleanUpGameObjects) {
        auto obj = findChildObjFromParent(mainMenuGO, "MainUI/AspectScaler/" + objName);
        if (objName != "LeftPanel/Main Buttons/Divider") {
            GameObject_SetActive(obj, shouldShow && (!isCgsActive || shouldNotCleanCreateGame), NULL);
            continue;
        }
        GameObject_SetActive(obj, shouldShow, NULL);
    }

    auto leftPanel = findChildObjFromParent(mainMenuGO, "MainUI/AspectScaler/LeftPanel");
    auto rightPanel = findChildObjFromParent(mainMenuGO, "MainUI/AspectScaler/RightPanel");
    auto leftPanelTrans = GameObject_get_transform(leftPanel, NULL);
    auto rightPanelTrans = GameObject_get_transform(rightPanel, NULL);
    auto maskedBlackScreen = (Component_1*)Transform_FindChild(rightPanelTrans, convert_to_string("MaskedBlackScreen"), NULL);

    static std::string spriteRendererTypeName = translate_type_name("UnityEngine.SpriteRenderer, UnityEngine.CoreModule");
    Type* spriteRendererType = app::Type_GetType(convert_to_string(spriteRendererTypeName), NULL);

    auto leftPanelComp = GameObject_GetComponent(leftPanel, spriteRendererType, NULL);
    auto rightPanelComp = GameObject_GetComponent(rightPanel, spriteRendererType, NULL);
    auto mbsComp = Component_GetComponent(maskedBlackScreen, spriteRendererType, NULL);

    Behaviour_set_enabled((Behaviour*)leftPanelComp, shouldShow, NULL);
    Behaviour_set_enabled((Behaviour*)rightPanelComp, shouldShow && (!isCgsActive || shouldNotCleanCreateGame), NULL);
    Behaviour_set_enabled((Behaviour*)mbsComp, shouldShow && (!isCgsActive || shouldNotCleanCreateGame), NULL);

    GameObject_SetActive(findChildObjFromParent(__this->fields.gameModeButtons, "Divider"), shouldShow, NULL);
    GameObject_SetActive(findChildObjFromParent(__this->fields.enterCodeButtons, "Divider"), shouldShow, NULL);
    GameObject_SetActive(findChildObjFromParent(__this->fields.accountButtons, "Divider"), shouldShow, NULL);
    GameObject_SetActive(findChildObjFromParent(__this->fields.onlineButtons, "Divider"), shouldShow, NULL);
    GameObject_SetActive(findChildObjFromParent(__this->fields.onlineButtons, "AspectSize/Scaler/Line"), shouldShow, NULL);

    auto redeemDivider = (Component_1*)Transform_FindChild(__this->fields.redeemCodeContainer, convert_to_string("Divider"), NULL);
    auto redeemDividerSprite = (SpriteRenderer*)Component_GetComponent(redeemDivider, spriteRendererType, NULL);
    Color prevDividerCol = SpriteRenderer_get_color(redeemDividerSprite, NULL);
    SpriteRenderer_set_color(redeemDividerSprite, Color(prevDividerCol.r, prevDividerCol.g, prevDividerCol.b, shouldShow ? 1.f : 0.f), NULL);

    auto barSpriteGO = GameObject_Find(convert_to_string("BarSprite"), NULL);
    auto barSprite = (SpriteRenderer*)GameObject_GetComponent(barSpriteGO, spriteRendererType, NULL);
    SpriteRenderer_set_color(barSprite, Color(1.f, 1.f, 1.f, shouldShow ? 1.f : 0.5f), NULL);

    auto sizerGO = findChildObjFromParent(leftPanel, "Sizer");
    auto sizer = GameObject_get_transform(sizerGO, NULL);
    Transform_set_localPosition(sizer, Vector3(0.f, shouldShow ? 3.1f : 3.f, 0.f), NULL);
    // center the Among Us logo accordingly, these are fixed y-values

    // clean up the create game screen as well for a starry background
    auto mainBgGO = findChildObjFromParent(cgs, "ParentContent/Background");
    auto mainBgSprite = (SpriteRenderer*)GameObject_GetComponent(mainBgGO, spriteRendererType, NULL);
    SpriteRenderer_set_color(mainBgSprite, Color(0.f, 0.f, 0.f, shouldNotCleanCreateGame ? 1.f : 0.f), NULL);

    auto buttonBgGO = findChildObjFromParent(cgs, "ParentContent/Content/Header/Background");
    GameObject_SetActive(buttonBgGO, shouldNotCleanCreateGame, NULL);

    auto bgGradient = findChildObjFromParent(cgs, "ParentContent/Content/ChatTab/BG_Gradient");
    GameObject_SetActive(bgGradient, shouldNotCleanCreateGame, NULL);

    auto scrollBgGO = findChildObjFromParent(cgs, "ParentContent/Content/ChatTab/UI_ScrollbarTrack");
    auto scrollBgSprite = (SpriteRenderer*)GameObject_GetComponent(scrollBgGO, spriteRendererType, NULL);
    SpriteRenderer_set_color(scrollBgSprite, Color(1.f, 1.f, 1.f, shouldNotCleanCreateGame ? 0.5255f : 0.1f), NULL);

    Transform_set_localScale(leftPanelTrans, isCgsActive && !shouldNotCleanCreateGame ? Vector3(0.f, 0.f, 1.f) : Vector3(1.f, 1.f, 1.f), NULL);

    auto accountManagerGO = GameObject_Find(convert_to_string("AccountManager"), NULL);
    auto accountManager = GameObject_get_transform(accountManagerGO, NULL);
    Transform_set_localPosition(accountManager, Vector3(0.f, isCgsActive && !shouldNotCleanCreateGame ? 67.f : 0.f, 0.f), NULL);
    // localPosition is changed since localScale messes up the "x NEW REQUESTS!" text's position
}

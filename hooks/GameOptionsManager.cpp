#include "pch-il2cpp.h"
#include "_hooks.h"
#include "state.hpp"

int32_t dLogicOptionsHnS_GetCrewmateLeadTime(LogicOptionsHnS* __this, MethodInfo* method) {
	if (State.ShowHookLogs) Log.HookDebug("Hook dLogicOptionsHnS_GetCrewmateLeadTime executed", false);
	auto localData = *Game::pLocalPlayer == NULL ? NULL : GetPlayerData(*Game::pLocalPlayer);
	int32_t defaultTime = LogicOptionsHnS_GetCrewmateLeadTime(__this, method);
	return (!State.PanicMode && State.NoSeekerAnim &&
		localData != NULL && PlayerIsImpostor(localData)) ? 0 : defaultTime;
}

bool dLogicOptionsNormal_GetAnonymousVotes(LogicOptionsNormal* __this, MethodInfo* method) {
	if (State.ShowHookLogs) Log.HookDebug("Hook dLogicOptionsNormal_GetAnonymousVotes executed", false);
	return (!State.PanicMode && State.BypassVisualTasks &&
		GameOptions().HasOptions() && GameOptions().GetGameMode() == GameModes__Enum::HideNSeek) ||
		LogicOptionsNormal_GetAnonymousVotes(__this, method);
}
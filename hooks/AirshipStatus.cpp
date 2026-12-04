#include "pch-il2cpp.h"
#include "_hooks.h"
#include "state.hpp"
#include "toasts.hpp"
#include "logger.h"
#include "utility.h"

void dAirshipStatus_OnEnable(AirshipStatus* __this, MethodInfo* method)
{
	if (State.ShowHookLogs) Log.HookDebug("Hook dAirshipStatus_OnEnable executed", false);
	AirshipStatus_OnEnable(__this, method);
	State.mapType = Settings::MapType::Airship;
	if (IsHost() && State.TaskSpeedrun && State.GameLoaded)
		State.SpeedrunTimer += Time_get_deltaTime(NULL);
	try {
		State.BlinkPlayersTab = false;
		State.SpamZiplineEveryone = false;

		Replay::Reset();

		State.MatchStart = std::chrono::system_clock::now();
		State.MatchCurrent = State.MatchStart;

		State.selectedDoors.clear();
		State.mapDoors.clear();
		State.pinnedDoors.clear();

		il2cpp::Array allDoors = __this->fields._.AllDoors;

		for (auto door : allDoors) {
			if (std::find(State.mapDoors.begin(), State.mapDoors.end(), door->fields.Room) == State.mapDoors.end())
				State.mapDoors.push_back(door->fields.Room);
		}

		std::sort(State.mapDoors.begin(), State.mapDoors.end());

		if (State.AutoFakeRole) {
			if (!State.SafeMode) State.rpcQueue.push(new RpcSetRole(*Game::pLocalPlayer, (RoleTypes__Enum)State.FakeRole));
		}

		for (auto p : GetAllPlayerControl()) {
			bool isKillImmune = (p == *Game::pLocalPlayer && State.KillImmunity) || State.KillImmunityForEveryone ||
				std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p->fields.PlayerId) != State.KillImmunePlayers.end();

			if (!isKillImmune) continue;
			SendKillImmuneToggle(true, p);
		}
	}
	catch (...) {
		LOG_ERROR("Exception occurred in AirshipStatus_OnEnable (AirshipStatus)");
	}
}

float dAirshipStatus_CalculateLightRadius(AirshipStatus* __this, NetworkedPlayerInfo* player, MethodInfo* method) {
	if (State.ShowHookLogs) Log.HookDebug("Hook dAirshipStatus_CalculateLightRadius executed", false);
	if (!State.PanicMode && State.MaxVision)
		return 420.F;
	return AirshipStatus_CalculateLightRadius(__this, player, method);
}
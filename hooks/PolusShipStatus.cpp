#include "pch-il2cpp.h"
#include "_hooks.h"
#include "state.hpp"
#include "toasts.hpp"
#include "logger.h"
#include "utility.h"
#include "replay.hpp"
#include "profiler.h"

void dPolusShipStatus_OnEnable(PolusShipStatus* __this, MethodInfo* method)
{
	if (State.ShowHookLogs) Log.HookDebug("Hook dPolusShipStatus_OnEnable executed", false);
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

		for (auto p : GetAllPlayerControl()) {
			bool isKillImmune = (p == *Game::pLocalPlayer && State.KillImmunity) || State.KillImmunityForEveryone ||
				std::find(State.KillImmunePlayers.begin(), State.KillImmunePlayers.end(), p->fields.PlayerId) != State.KillImmunePlayers.end();

			if (!isKillImmune) continue;
			SendKillImmuneToggle(true, p);
		}
	}
	catch (...) {
		LOG_ERROR("Exception occurred in PolusShipStatus_OnEnable (PolusShipStatus)");
	}
	PolusShipStatus_OnEnable(__this, method);
}
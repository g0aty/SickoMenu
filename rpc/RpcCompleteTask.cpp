#include "pch-il2cpp.h"
#include "_rpc.h"
#include "game.h"
#include "state.hpp"

RpcCompleteTask::RpcCompleteTask(uint32_t taskId)
{
	this->taskId = taskId;
}

void RpcCompleteTask::Process()
{
	PlayerControl_RpcCompleteTask(*Game::pLocalPlayer, taskId, NULL);
	PlayerControl_CompleteTask(*Game::pLocalPlayer, taskId, NULL);
}

RpcDrainHideTimer::RpcDrainHideTimer(float timeToSubtract)
{
	this->timeToSubtract = timeToSubtract;
}

void RpcDrainHideTimer::Process()
{
	auto gameMgr = GameManager_get_Instance(NULL);
	auto gameFlowHns = (LogicGameFlowHnS*)gameMgr->fields._LogicFlow_k__BackingField;

	if (gameFlowHns == NULL) return;

	LogicGameFlowHnS_AdjustEscapeTimer(gameFlowHns, timeToSubtract, true, NULL);
}

RpcForceCompleteTask::RpcForceCompleteTask(PlayerControl* Player, uint32_t taskId)
{
	this->Player = Player;
	this->taskId = taskId;
}

void RpcForceCompleteTask::Process()
{
	if (Player == nullptr) return;
	
	auto tasks = GetNormalPlayerTasks(Player);

	for (auto task : tasks) {
		if (task->fields._._Id_k__BackingField == taskId && !NormalPlayerTask_get_IsComplete(task, NULL)) {
			PlayerControl_RpcCompleteTask(Player, task->fields._._Id_k__BackingField, NULL);
		}
	}
}

RpcClearTasks::RpcClearTasks(PlayerControl* Player)
{
	this->Player = Player;
}

void RpcClearTasks::Process()
{
	auto pData = GetPlayerData(Player);
	if (pData == NULL) return;

	uint8_t* initArr = new uint8_t[0];

	Byte__Array* taskArr = BitConverterLE_GetULongBytes(initArr, NULL);

	NetworkedPlayerInfo_RpcSetTasks(pData, taskArr, NULL);
}

RpcSpamTasks::RpcSpamTasks(PlayerControl* Player)
{
	this->Player = Player;
}

void RpcSpamTasks::Process()
{
	auto pData = GetPlayerData(Player);
	if (pData == NULL) return;

	uint8_t* initArr = new uint8_t[8];
	for (uint8_t i = 0; i < 8; ++i) {
		initArr[i] = i;
	}

	Byte__Array* taskArr = BitConverterLE_GetULongBytes(initArr, NULL);
	// combine 31 more arrays of size 8, since BitConverterLE_GetULongBytes only gives us a maximum size of 8 bytes
	// this is one method i've found of reliably doing this, yes i know it's stupid
	for (uint8_t i = 1; i < 32; ++i) {
		uint8_t* initNewUintArr = new uint8_t[8];
		for (uint8_t j = 0; j < 8; ++j) {
			initNewUintArr[j] = i * 8 + j;
		}
		Byte__Array* initNewArr = BitConverterLE_GetULongBytes(initNewUintArr, NULL);
		taskArr = ArrayTools_Combine(taskArr, initNewArr, NULL);
	}
	NetworkedPlayerInfo_RpcSetTasks(pData, taskArr, NULL);
}
#include "pch-il2cpp.h"
#include "Renderer.hpp"
#include "RenderCmd.hpp"
#include "DirectX.h"
#include "logger.h"
#include "il2cpp-helpers.h"

static RenderCmdQueue s_CmdQueue;

void ImGuiRenderer::ExecuteQueue()
{
	WaitForSingleObject(DirectX::hRenderSemaphore, INFINITE);
	{
		// This runs on a std::async worker that IL2CPP doesn't know about, but the queued
		// menu code calls game methods. When one of those blocks on a managed lock the main
		// thread is holding (e.g. InnerNetClient.GetClientFromCharacter's lock(allClients)
		// while a player joins/leaves), IL2CPP dereferences the null current-thread object
		// and the game crashes. Attach the worker for the duration of the frame.
		ScopedThreadAttacher managedThreadAttached;
		s_CmdQueue.Execute();
	}
	ReleaseSemaphore(DirectX::hRenderSemaphore, 1, NULL);
}

RenderCmdQueue& ImGuiRenderer::GetCmdQueue()
{
	return s_CmdQueue;
}
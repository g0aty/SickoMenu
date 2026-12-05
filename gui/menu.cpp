#include "pch-il2cpp.h"
#include "menu.hpp"
#include "imgui/imgui.h"
#include "tabs/about_tab.h"
#include "tabs/doors_tab.h"
#include "tabs/game_tab.h"
#include "tabs/host_tab.h"
#include "tabs/players_tab.h"
#include "tabs/radar_tab.h"
#include "tabs/replay_tab.h"
#include "tabs/esp_tab.h"
#include "tabs/sabotage_tab.h"
#include "tabs/self_tab.h"
#include "tabs/settings_tab.h"
#include "tabs/tasks_tab.h"
#ifdef _DEBUG
#include "tabs/debug_tab.h"
#endif
#include "state.hpp"
#include "gui-helpers.hpp"

namespace Menu {
	static bool openAbout = false;
	static bool openSettings = false;
	static bool openGame = false;
	static bool openSelf = false;
	static bool openRadar = false;
	static bool openReplay = false;
	static bool openEsp = false;
	static bool openPlayers = false;
	static bool openTasks = false;
	static bool openSabotage = false;
	static bool openDoors = false;
	static bool openHost = false;
#ifdef _DEBUG
	static bool openDebug = false;
#endif
	// static std::string searchQuery = (std::string)"";

	struct SearchEntry {
		std::string Name;
		std::string SubGroup; // empty if the tab has no sub-groups or setting isn't mapped
	};

	std::map<std::string, std::vector<SearchEntry>> categories = {
		{"Settings", {
			{"Allow Activating Keybinds while Chatting", "General"},
			{"Allow Clicking Through Menu UIs", "General"}, {"Extra Commands", "General"},
			{"Always Show Menu on Startup", "General"}, {"Panic Warning", "General"},
			{"Config", "General"}, {"Auto-Exit Due To Low FPS", "General"}, {"Minimum FPS", "General"}, 
			{"Set As Account Name", "General"}, {"Set Name", "General"}, {"Automatically Set Name", "General"}, 
			{"Custom Code", "General"}, {"Replace Streamer Mode Lobby Code", "General"}, {"RGB Lobby Code", "General"},  
			{"Unlock Cosmetics", "General"}, {"Unlock All Achievements", "General"}, {"Allow other mod users to see you're using SickoMenu", "General"}, 
			{"Spoof Guest Account (Quick Chat ONLY)", "Spoofing"}, {"Use Custom Friend Code (For New/Guest Account ONLY)", "Spoofing"}, {"Spoof Level", "Spoofing"},
			{"Spoof Platform", "Spoofing"}, {"Spoof PSN Platform ID", "Spoofing"},
			{"Spoof Platform Name", "Spoofing"}, {"Custom Server Settings", "Spoofing"}, {"Force DTLS", "Spoofing"},
			{"Spoof Xbox Platform ID", "Spoofing"}, {"Reduce Anticheat While Hosting (+25 Mode)", "Spoofing"},
			{"Hide Watermark", "Customization"}, {"Hide Mod Stamp", "Customization"},
			{"Menu Theme Color", "Customization"}, {"Gradient Theme", "Customization"},
			{"Gradient Theme", "Customization"}, {"Match Background with Theme", "Customization"},
			{"RGB Menu Theme", "Customization"}, {"Reset Menu Theme", "Customization"},
			{"Opacity", "Customization"}, {"Clean Main Menu", "Customization"},
			{"Show More Stars", "Customization"}, {"Starry Create Game Menu", "Customization"},
			{"Starry Find Game Menu", "Customization"}, {"In-Game Darkness", "Customization"},
			{"Dark Game Theme", "Customization"},
			{"Custom Game Theme", "Customization"}, {"Change Chat Font", "Customization"},
			{"Show FPS", "Customization"}, {"Show Time", "Customization"},
			{"Light Mode", "Customization"}, {"Show UI Borders", "Customization"},
			{"Menu Scale", "Customization"}, {"Disable Animations", "Customization"},
			{"Animation Speed", "Customization"}, {"Rounding Radius Multiplier", "Customization"},
			{"Toast Notification Alignment", "Customization"}, {"Max Toasts to Show at Once", "Customization"},
			{"Role Colors", "Customization"}, {"Other Colors", "Customization"},
			{"Show/Hide Menu", "Keybinds"}, {"Show/Hide Console", "Keybinds"},
			{"Show/Hide Radar", "Keybinds"}, {"Show/Hide Replay", "Keybinds"},
			{"Toggle Always Show Chat Button", "Keybinds"}, {"Read Ghost Messages", "Keybinds"},
			{"Panic Mode", "Keybinds"}, {"Leave Game", "Keybinds"},
			{"Enable/Disable HUD", "Keybinds"}, {"Freecam", "Keybinds"},
			{"Zoom", "Keybinds"}, {"NoClip", "Keybinds"},
			{"Autokill", "Keybinds"}, {"Reset Appearance", "Keybinds"},
			{"Confuse Now", "Keybinds"}, {"Repair All Sabotages", "Keybinds"},
			{"Close All Doors", "Keybinds"}, {"Close Current Room Door", "Keybinds"},
			{"Complete All Tasks", "Keybinds"}, {"Cancel Start Game", "Keybinds"}
		}},
		{"Game", {
			{"Player Speed Multiplier", "General"}, {"Kill Distance", "General"},
			{"Multiply Speed", "General"}, {"Modify Kill Distance", "General"}, {"Random Color", "General"},
			{"Set Color", "General"}, {"Snipe Color", "General"}, {"Console", "General"},
			{"Reset Appearance", "General"}, {"Kill Everyone", "General"}, {"Protect Everyone", "General"},
			{"Disable Venting", "General"}, {"Pause Vent Blocking While Venting", "General"},
			{"Spam Report", "General"}, {"Teleport All to Vent", "General"}, {"Teleport All to Random Vents", "General"},
			{"Make All Climb Zipline (Bottom to Top)", "General"}, {"Make All Climb Zipline (Top to Bottom)", "General"},
			{"Spam Climb Zipline for Everyone", "General"}, {"Ignore Self (Vent TP)", "General"}, {"Ignore Self (Zipline)", "General"},
			{"Spam TP All to Vent", "General"}, {"Spam TP All to Random Vents", "General"},
			{"Attempt to Ban Everyone", "General"}, {"Give Kill Immunity to Everyone", "General"}, {"Kill All Crewmates", "General"},
			{"Kill All Impostors", "General"}, {"Kick Everyone From Vents", "General"},
			{"End Meeting", "General"},
			{"Chat Message", "Chat"}, {"Send", "Chat"}, {"Send SickoChat", "Chat"}, {"Spam", "Chat"},
			{"Chat Presets", "Chat"}, {"Ignore Whitelisted Players [Ban/Kick]", "Utils"},
			{"Attempt to Crash Lobby", "Utils"}, {"Make Players Spawn at Random Vents", "Utils"},
			{"Enable Anticheat (SMAC)", "Anticheat"},
			{"Whitelist", "Anticheat"}, {"Blacklist", "Anticheat"},
			{"Remove Lobby", "Utils"}, {"Remove Map", "Utils"},
			{"Ban Everyone", "Utils"}, {"Kick Everyone", "Utils"},
			{"Kick AFK Players", "Utils"}, {"Enable AFK Notifications", "Utils"},
			{"Whitelisted Players Only", "Utils"}, {"Enable WL Notifications", "Utils"},
			{"Ban Repeatedly Rejoining Players", "Utils"}, {"Warn/Kick By Name-Checker", "Utils"},
			{"Show Player Data Notifications", "Utils"}, {"Kick Warned Players", "Utils"},
			{"Ban Warned Players", "Utils"}, {"Notify Warned Players", "Utils"},
			{"Enable Temp-Ban System", "Utils"}, {"Notify Warned Players", "Utils"},
			{"Player History", "History"}, {"Lobby History", "History"}
		}},
		{"Self", {
			{"Max Vision", "Visuals"}, {"Wallhack", "Visuals"}, {"Disable HUD", "Visuals"}, {"Freecam", "Visuals"},
			{"Zoom", "Visuals"},
			{"Scroll to Zoom / Shift + Scroll to Change Freecam Speed", "Visuals"}, {"Smooth Zoom", "Visuals"}, {"Show Shadows While Zoomed", "Visuals"},
			{"Always show Chat Button", "Visuals"}, {"Allow Ctrl+(C/V) in Chat", "Visuals"},
			{"Read Messages by Ghosts", "Visuals"}, {"Read and Send SickoChat", "Visuals"},
			{"Move Match Info Guide HUD Button", "Visuals"}, {"Custom Name", "Visuals"},
			{"Custom Name for Everyone", "Visuals"}, {"Reveal Roles", "Visuals"},
			{"Localize Role Names", "Visuals"}, {"Abbreviate Role Names", "Visuals"},
			{"Player Colored Dots Next To Names", "Visuals"}, {"Show Player Info in Lobby", "Visuals"},
			{"Show Lobby Info", "Visuals"}, {"Hide Whitelisted Players' Info", "Visuals"},
			{"Reveal Votes", "Visuals"}, {"Reveal Anonymous Votes", "Visuals"},
			{"See Ghosts", "Visuals"}, {"See Phantoms", "Visuals"},
			{"See Players In Vents", "Visuals"}, {"See Protections", "Visuals"},
			{"See Kill Cooldown", "Visuals"}, {"See Through Disguises", "Visuals"},
			{"Disable Kill Animation", "Visuals"}, {"Disable Lobby Music", "Visuals"},
			{"Old Ping Text", "Visuals"}, {"Show Host", "Visuals"},
			{"Show Vote Kicks", "Visuals"}, {"Show Chat Cooldown", "Visuals"}, {"Extend Chat Character Limit", "Visuals"}, {"Exit Meeting", "Visuals"},
			{"Unlock Vents", "Utils"}, {"Move While in Vent & Shapeshifting", "Utils"}, {"Always Move", "Utils"},
			{"Make Role Abilities Bypass Comms Sabotages", "Utils"}, {"No Vote Restrictions While Alive", "Utils"},
			{"Copy Lobby Code on Disconnect", "Utils"}, {"NoClip", "Utils"},
			{"No Seeker Animation", "Utils"}, {"Better Chat Notifications", "Utils"}, {"Better Lobby Code Input", "Utils"}, {"Extended Notifications", "Utils"},
			{"Better Message Sounds", "Utils"}, {"Auto Rejoin After Game Ending", "Utils"},
			{"Disable Shush Animation", "Utils"}, {"Control Pet", "Utils"},
			/*{"Autokill", "Utils"}, */{"Report Body on Murder", "Utils"}, {"Prevent Self-Report", "Utils"},
			{"Fake Alive", "Utils"}, {"God Mode", "Utils"}, {"Teleport", "Utils"}, {"Rotate Everyone", "Utils"},
			{"Select Role", "Utils"}, {"Set Role", "Utils"}, {"Set Fake Role", "Utils"}, {"Automatically Set Fake Role", "Utils"},
			{"Infinite Emergency Meetings", "Roles"}, {"No Ladder/Zipline Cooldown", "Roles"},
			{"No Vent Cooldown", "Roles"}, {"Infinite Vent Time", "Roles"},
			{"No Vitals Cooldown", "Roles"}, {"Infinite Battery", "Roles"},
			{"No Tracking Cooldown", "Roles"}, {"Infinite Tracking", "Roles"},
			{"No Interrogate Cooldown", "Roles"}, {"No Task Requirement", "Roles"},
			{"No Protect Cooldown", "Roles"}, {"No Refresh Cooldown", "Roles"}, {"No Kill Cooldown", "Roles"},
			{"Kill Other Impostors", "Roles"}, {"Kill Reach", "Roles"},
			{"Do Tasks as Impostor", "Roles"}, {"No Shapeshift Animation", "Roles"}, {"Infinite Shapeshift Duration", "Roles"},
			{"Cycler", "Randomizers"}, {"Cycle in Meeting", "Randomizers"},
			{"Cycle Between Players", "Randomizers"}, {"Cycle for Everyone", "Randomizers"},
			{"Confuser (Randomize Appearance at Will)", "Randomizers"},
			{"Cosmetic Presets", "Randomizers"}, {"No Disconnect Penalties", "Anti-Exploit"},
			{"Resist Targeted Sabotages (Non-Host)", "Anti-Exploit"}, {"Resist Unauthorized Teleports", "Anti-Exploit"},
			{"Resist Unauthorized Ziplines", "Anti-Exploit"}, {"Resist Attempt to Ban", "Anti-Exploit"},
			{"Ignore Unauthorized Despawns", "Anti-Exploit"}, {"Resist Votekicks Against Self", "Anti-Exploit"},
			{"Prevent Attempt to Crash Lobby", "Anti-Exploit"}, {"Prevent Vent TP Exploit Against Anyone", "Anti-Exploit"},
			{"Text Editor", "Text Editor"}
		}},
		{"Radar", {
			{"Show Radar", ""}, {"Show Dead Bodies", ""}, {"Show Ghosts", ""},
			{"Right Click to Teleport", ""}, {"(Shift + Left Click) to Close Room Door", ""},
			{"Hide Radar During Meetings", ""}, {"Draw Player Icons", ""}, {"Lock Radar Position", ""}, {"Show Border", ""},
			{"Radar Color", ""}
		}},
		{"Replay", {
			{"Show Replay", ""}, {"Show Only last Seconds", ""}, {"Clear After Meeting", ""},
			{"Draw Player Icons", ""}, {"Replay Map Color", ""}
		}},
		{"ESP", {
			{"Show ESP", ""}, {"Show Players", ""},
			{"Show Ghosts", ""}, {"Show Dead Bodies", ""},
			{"Show Tracer & Text Shadows", ""}, {"Tracer Thickness", ""}, {"Text Size", ""},
			{"Hide During Meetings", ""}, {"Show Boxes", ""},
			{"Show Tracers", ""}, {"Show Distances", ""},
			{"Use Role Colors Instead of Player Colors", ""},
			{"Show Crewmates", ""}, {"Show Impostors", ""},
		}},
		{"Players", {
			{"Call Meeting", "Player"}, {"Skip Vote by All", "Player"},
			{"Report Body", "Player"}, {"Spectate", "Player"},
			{"Kill", "Player"}, {"Telekill", "Player"},
			{"Kick", "Player"}, {"Votekick", "Player"},
			{"Attempt to Ban", "Player"}, {"Ban", "Player"},
			{"Blacklist", "Player"}, {"Whitelist", "Player"},
			{"Shift", "Player"}, {"Protect", "Player"},
			{"Vote Immunity", "Player"}, {"Teleport to Vent", "Player"}, {"Teleport to Random Vent", "Player"},
			{"Force Climb Zipline", "Player"}, {"Spam Climb Zipline", "Player"},
			{"Spam Teleport to Vent", "Player"}, {"Spam Teleport to Random Vents", "Player"},
			{"Give Kill Immunity", "Player"}, {"Remove Kill Immunity", "Player"},
			{"Warn", "Player"},
			{"Send Blank Chat As", "Trolling"}, {"Force Meeting By", "Trolling"},
			{"Self-Report", "Trolling"}, {"Copy Outfit", "Trolling"},
			{"Cosmetics Stealer", "Trolling"}, {"Cosmetics Resetter", "Trolling"},
			{"Murder Loop", "Trolling"}, {"Shapeshift Player To", "Trolling"},
			{"Unshift Player", "Trolling"}, {"Turn Player Into", "Trolling"},
			{"Reset Player", "Trolling"}, {"Shift Everyone To", "Trolling"},
			{"Unshift Everyone", "Trolling"}, {"Turn Everyone Into", "Trolling"},
			{"Reset Everyone", "Trolling"}, {"Vote Off", "Trolling"},
			{"Teleport To", "Trolling"}, {"Attach To", "Trolling"},
			{"Turn into Ghost", "Trolling"}, {"Set Role", "Trolling"},
			{"Clear Task List", "Trolling"}, {"Spam Task List", "Trolling"},
			{"Force Color", "Trolling"}, {"Randomize Color", "Trolling"}, {"Cycle Color", "Trolling"},
			{"Whisper To", "Trolling"}, {"Cycle Color", "Trolling"},
			{"Steal Data", "Info"}, {"Copy PUID", "Info"},
			{"Copy Friend Code", "Info"}, {"Report Player", "Info"},
			{"TempBan", "Info"}, {"Roles", "Info"},
		}},
		{"Tasks", {
			{"Drain Hide Timer", ""}, {"Complete All Tasks", ""},
			{"Clear Everyone's Task List", ""}, {"Spam Everyone's Task List", ""},
			{"Bypass Visual Tasks Being Off", ""}, {"Play Medbay Scan Animation", ""},
			{"Play Shields Animation", ""}, {"Play Trash Animation", ""},
			{"Play Weapons Animation", ""}, {"Fake Cameras In Use", ""},
			{"Task Enforcer", ""}, {"Disable Tasks", ""}
		}},
		{"Sabotage", {
			{"Disable Sabotages", ""}, {"Auto Repair Sabotages", ""}, {"Repair Sabotage", ""}, {"Sabotage All", ""},
			{"Random Sabotage", ""}, {"Sabotage Lights", ""}, {"Sabotage Reactor", ""}, {"Sabotage Seismic Stabilizers", ""},
			{"Sabotage Crash Course", ""}, {"Sabotage Oxygen", ""}, {"Activate Mushroom Mixup", ""},
			{"Sabotage Comms", ""}, {"Disable Lights", ""}, {"Disable Lights [Auto Moving Switches]", ""},
			{"Disable Fix Comms", ""}, {"Spam Sabotage Reactor", ""}, {"Spam Sabotage Oxygen", ""}, {"Infinite Mushroom Mixup", ""}
		}},
		{"Doors", {
			{"Close All Doors", ""}, {"Close Room Door", ""}, {"Pin All Doors", ""}, {"Unpin All Doors", ""}, {"Auto Open Doors on Use", ""}
		}},
		{"Host", {
			{"Choose Roles", "Utils"}, {"Disable Role Selection", "Utils"}, {"Randomize Roles", "Utils"}, {"Hide Roles List", "Utils"},
			{"Custom Impostor Amount", "Utils"}, {"Impostor Count", "Utils"}, {"Always Role", "Utils"}, {"Force Start of Game", "Utils"},
			{"Cancel Start of Game", "Utils"}, {"Always Allow Start Button", "Utils"},
			{"Modify Start Countdown", "Utils"}, {"Don't Reset Start State on Player Joins", "Utils"},
			{"Disable Meetings", "Utils"}, {"Disable Sabotages", "Utils"}, {"Disable All Votekicks", "Utils"}, {"Disable Game Ending", "Utils"}, {"End Game", "Utils"},
			{"Spam Moving Platform", "Utils"}, {"End Meeting", "Utils"}, {"Disable Game Ending", "Utils"}, {"End Game", "Utils"},
			{"Firework", "Utils"}, {"Allow Players Joining with Preferred Colors", "Utils"}, {"Force Color for Everyone", "Utils"},
			{"Set Color for Everyone", "Utils"}, {"Randomize Colors for Everyone", "Utils"}, {"Unlock Kill Button", "Utils"},
			{"Game Mode", "Utils"}, {"Game Duration", "Utils"}, {"Spectator Mode", "Utils"}, {"Show Lobby Timer", "Utils"}, {"Auto Start Game", "Utils"},
			{"Show Lobby Timer", "Utils"}, {"Auto Start Game", "Utils"}, {"Spectator Mode", "Utils"},
			{"Kill While Vanished", "Utils"}, {"Bypass Guardian Angel Protections", "Utils"}, {"Level Farm", "Utils"},
			{"Unlock Kill Button", "Utils"}, {"Allow Killing in Lobbies", "Utils"}, {"Kill While Vanished", "Utils"},
			{"Disable Sabotages", "Settings"}, {"Host Presets", "Settings"}, {"Kill While Vanished", "Settings"},
			{"Game Options", "Settings"},
			{"Spawn Lobby", "Spawn/Despawn"}, {"Despawn Lobby", "Spawn/Despawn"},
			{"Spawn Map", "Spawn/Despawn"}, {"Despawn Map", "Spawn/Despawn"}, {"Despawn All of Map", "Spawn/Despawn"},
			{"Despawn All Lobbies", "Spawn/Despawn"}, {"Despawn All Maps", "Spawn/Despawn"},
			{"Roles", "Moderation"}, {"Ranks", "Moderation"},
		}},
#ifdef _DEBUG
		{"Debug", {
			{"Enable Occlusion Culling", ""}, {"Force Load Settings", ""}, {"Force Save Settings", ""}, {"Clear RPC Queues", ""},
			{"Log Unity Debug Messages", ""}, {"Log Hook Debug Messages", ""},
			{"Show Example Toast", ""}, {"Show Example Toast (Long Message)", ""},
			{"Replay", ""}, {"Colors", ""}, {"Profiler", ""},
			{"Experiments", ""}, {"Enable Anticheat (SMAC)", ""}, {"Point System (Only for Hosting)", ""}
		}},
#endif
		// Add more settings here as needed
	};

	void CloseAllOtherTabs(Tabs openTab) {
		openAbout = openTab == Tabs::About;
		openSettings = openTab == Tabs::Settings;
		openGame = openTab == Tabs::Game;
		openSelf = openTab == Tabs::Self;
		openRadar = openTab == Tabs::Radar;
		openReplay = openTab == Tabs::Replay;
		openEsp = openTab == Tabs::Esp;
		openPlayers = openTab == Tabs::Players;
		openTasks = openTab == Tabs::Tasks;
		openSabotage = openTab == Tabs::Sabotage;
		openDoors = openTab == Tabs::Doors;
		openHost = openTab == Tabs::Host;
#ifdef _DEBUG
		openDebug = openTab == Tabs::Debug;
#endif
	}

	int DEFAULT_MENU_WIDTH = 600;
	int DEFAULT_MENU_HEIGHT = 450;

	void Init() {
		ImGui::SetNextWindowSize(ImVec2((float)DEFAULT_MENU_WIDTH, (float)DEFAULT_MENU_HEIGHT) * State.dpiScale, ImGuiCond_None);
		ImGui::SetNextWindowBgAlpha(State.MenuThemeColor.w);
	}

	bool init = false;
	bool firstRender = true;
	bool isPanicWarning = false;

	std::string ToLower(const std::string& str) {
		std::string lowerStr = str;
		std::transform(lowerStr.begin(), lowerStr.end(), lowerStr.begin(), ::tolower);
		return lowerStr;
	}

	static std::string StrRev(std::string str) {
		std::string new_str = str;
		std::reverse(new_str.begin(), new_str.end());
		return new_str;
	}

	Tabs CategoryNameToTab(const std::string& name) {
		if (name == "Settings") return Tabs::Settings;
		if (name == "Game") return Tabs::Game;
		if (name == "Self") return Tabs::Self;
		if (name == "Radar") return Tabs::Radar;
		if (name == "Replay") return Tabs::Replay;
		if (name == "ESP") return Tabs::Esp;
		if (name == "Players") return Tabs::Players;
		if (name == "Tasks") return Tabs::Tasks;
		if (name == "Sabotage") return Tabs::Sabotage;
		if (name == "Doors") return Tabs::Doors;
		if (name == "Host") return Tabs::Host;
#ifdef _DEBUG
		if (name == "Debug") return Tabs::Debug;
#endif
		return Tabs::About;
	}

	bool IsTabUsable(Tabs tab) {
		if (tab == Tabs::About || tab == Tabs::Settings || tab == Tabs::Game || tab == Tabs::Self ||
			tab == Tabs::Radar || tab == Tabs::Replay || tab == Tabs::Esp) return true;

		if ((IsInGame() || IsInLobby()) && tab == Tabs::Players) return true;

		if (((IsInGame() && GetPlayerData(*Game::pLocalPlayer)->fields.Tasks != NULL) || (IsInLobby() && IsHost())) &&
			tab == Tabs::Tasks) return true;

		if ((IsInGame() && ShipStatus__TypeInfo->static_fields->Instance != NULL) &&
			tab == Tabs::Sabotage) return true;

		if ((IsInGame() && !State.mapDoors.empty()) && tab == Tabs::Doors) return true;

		if (IsHost() && tab == Tabs::Host) return true;

#ifdef _DEBUG
		if (tab == Tabs::Debug) return true;
#endif

		return false;
	}

	void OpenTabSubGroup(const std::string& tabName, const std::string& subGroup) {
		if (subGroup.empty()) return;
		if (tabName == "Settings") SettingsTab::OpenSubGroup(subGroup);
		else if (tabName == "Game") GameTab::OpenSubGroup(subGroup);
		else if (tabName == "Self") SelfTab::OpenSubGroup(subGroup);
		else if (tabName == "Players") PlayersTab::OpenSubGroup(subGroup);
		else if (tabName == "Host") HostTab::OpenSubGroup(subGroup);
	}

	void RenderSearchResults() {
		if (State.searchQuery.size() == 0) return;

		std::string lowerQuery = ToLower(State.searchQuery);

		// category name -> first matching sub-group found for it
		std::vector<std::pair<std::string, std::string>> searchResults = {};

		for (const auto& category : categories) {
			for (const auto& entry : category.second) {
#ifdef _DEBUG
				if (category.first == "Debug" && !State.showDebugTab) continue;
#endif
				if (ToLower(entry.Name).find(lowerQuery) != std::string::npos) {
					searchResults.push_back({ category.first, entry.SubGroup });
					break;
				}
			}
		}
		ImGui::TextColored(ImVec4(0.f, 0.f, 0.f, 0.f), "space");
		if (searchResults.size() == 0) BoldText("No results.");
		else {
			BoldText(("Search Result" + std::string(searchResults.size() == 1 ? "" : "s")).c_str());
			for (auto& [tabName, subGroup] : searchResults) {
				std::string label = /*subGroup.empty() ? */tabName/* : (tabName + " > " + subGroup)*/;
				if (ImGui::Selectable((label + "##searchresult").c_str())) {
					Tabs selectedTab = CategoryNameToTab(tabName);
					if (IsTabUsable(selectedTab)) {
						CloseAllOtherTabs(selectedTab);
						OpenTabSubGroup(tabName, subGroup);
					}
				}
			}
		}
	}

	struct Snowflake {
		ImVec2 pos = ImVec2(0.f, 0.f);
		int radius = 2;
		int hSpeed = 0;
		int vSpeed = 45;
		float opacity = 0.5;
	};

	void RandomizeSnowflakeParameters(Snowflake* flake) {
		flake->pos.x = (float)randi(0, DEFAULT_MENU_WIDTH);
		flake->pos.y = (float)randi(0, DEFAULT_MENU_HEIGHT / 5); // force the snowflakes to "respawn" near the top of the window, since the top looks empty otherwise
		flake->radius = randi(2, 4);
		flake->hSpeed = randi(-3, 3);
		flake->vSpeed = randi(30, 60);
		flake->opacity = randi(25, 75) / 100.f;
	}

	bool snowInit = false;
	std::vector<Snowflake> snowflakes;
	static int MAX_SNOWFLAKES = 100;

	void RenderMenuSnow(ImGuiWindow* window) {
		// OMG THOSE WHO SNOW MANGO MANGO 67 PHONK
		if (!State.WinterMode || !State.MenuSnowAnimations) return;

		ImVec2 winSize = ImGui::GetWindowSize();
		ImVec2 winMin = window->InnerRect.Min;
		ImVec2 winMax = window->InnerRect.Max;

		if (!snowInit) {
			snowInit = true;

			for (size_t i = 0; i < MAX_SNOWFLAKES; ++i) {
				Snowflake flake;

				flake.pos = ImVec2((float)randi(0, DEFAULT_MENU_WIDTH), (float)randi(0, DEFAULT_MENU_HEIGHT));
				flake.radius = randi(2, 4);
				flake.hSpeed = randi(-3, 3);
				flake.vSpeed = randi(30, 60);
				flake.opacity = randi(25, 75) / 100.f;

				snowflakes.push_back(flake);
			}
		}

		auto drawList = window->DrawList;

		float dt = ImGui::GetIO().DeltaTime;

		for (size_t i = 0; i < MAX_SNOWFLAKES; ++i) {
			Snowflake flake = snowflakes[i];
			flake.pos.x += flake.hSpeed * dt;
			flake.pos.y += flake.vSpeed * dt;

			// randomize the parameters, so it doesn't feel like the same snowflakes are getting repeated over and over again

			if (flake.pos.x < 0 || flake.pos.x > DEFAULT_MENU_WIDTH || flake.pos.y > DEFAULT_MENU_HEIGHT)
				RandomizeSnowflakeParameters(&flake);

			snowflakes[i] = flake;

			drawList->AddCircleFilled(winMin + flake.pos * State.dpiScale, flake.radius * State.dpiScale, ImGui::ColorConvertFloat4ToU32(ImVec4(1.f, 1.f, 1.f, flake.opacity)));
		}
	}

	void Render() {
		try {
			if (!init)
				Menu::Init();
			std::string modText = std::format("SickoMenu {}", State.SickoVersion);
			ImGui::Begin("SickoMenu", &State.ShowMenu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollWithMouse);

			RenderMenuSnow(ImGui::GetCurrentWindow());

			static ImVec4 titleCol = State.MenuThemeColor;
			if (State.RgbMenuTheme)
				titleCol = State.RgbColor;
			else
				titleCol = State.GradientMenuTheme ? State.MenuGradientColor : State.MenuThemeColor;
			titleCol.w = 1.f;
			ImGui::TextColored(titleCol, modText.c_str());
			ImVec4 DiddyCol = ImVec4(0.79f, 0.03f, 1.f, 1.f);
			/*if (State.AprilFoolsMode) {
				ImGui::SameLine(0.f, 0.f);
				if (State.DiddyPartyMode) ImGui::TextColored(DiddyCol, " [Diddy Party Mode]");
				else ImGui::TextColored(DiddyCol, IsChatCensored() || IsStreamerMode() ? " [F***son Mode]" : " [Fuckson Mode]");
			}*/
			ImGui::SameLine(ImGui::GetWindowWidth() - 19 * State.dpiScale);
			if (ImGui::Button("-")) State.ShowMenu = false; //minimize button
			//ImGui::BeginTabBar("AmongUs#TopBar", ImGuiTabBarFlags_NoTabListScrollingButtons);
			ImGui::BeginChild("###SickoMenu", ImVec2(90 * State.dpiScale, 0), true, ImGuiWindowFlags_NoBackground);
			// Search field
			ImGui::SetNextItemWidth(70 * State.dpiScale); // Adjust the width of the input box
			if (InputStringWithHint("##Search", "Search...", &State.searchQuery)/* && State.AprilFoolsMode*/) {
				/*if (ToLower(searchQuery) == StrRev("nosduh")) {
					State.AprilFoolsMode = !State.AprilFoolsMode;
					if (!State.AprilFoolsMode) State.DiddyPartyMode = false;
				}
				if (ToLower(searchQuery) == StrRev("yddid")) {
					State.DiddyPartyMode = !State.DiddyPartyMode;
				}*/
			}
			ImGui::SameLine(0.f, 2.f);
			if (ColoredButton(ImVec4(1.f, 0.f, 0.f, 1.f), "\u00D7")) {
				State.searchQuery = "";
			}

			if (ImGui::Selectable("About", openAbout)) {
				CloseAllOtherTabs(Tabs::About);
			}
			if (ImGui::Selectable("Settings", openSettings)) {
				CloseAllOtherTabs(Tabs::Settings);
			}
			if (ImGui::Selectable("Game", openGame)) {
				CloseAllOtherTabs(Tabs::Game);
			}
			if (ImGui::Selectable("Self", openSelf)) {
				CloseAllOtherTabs(Tabs::Self);
			}
			if (ImGui::Selectable("Radar", openRadar)) {
				CloseAllOtherTabs(Tabs::Radar);
			}
			if (ImGui::Selectable("Replay", openReplay)) {
				CloseAllOtherTabs(Tabs::Replay);
			}
			if (ImGui::Selectable("ESP", openEsp)) {
				CloseAllOtherTabs(Tabs::Esp);
			}
			if ((IsInGame() || IsInLobby()) && ImGui::Selectable("Players", openPlayers)) {
				CloseAllOtherTabs(Tabs::Players);
			}
			if (((IsInGame() && GetPlayerData(*Game::pLocalPlayer)->fields.Tasks != NULL) || (IsInLobby() && IsHost())) && ImGui::Selectable("Tasks", openTasks)) {
				CloseAllOtherTabs(Tabs::Tasks);
			}
			if (IsInGame() && ShipStatus__TypeInfo->static_fields->Instance != NULL && ImGui::Selectable("Sabotage", openSabotage)) {
				CloseAllOtherTabs(Tabs::Sabotage);
			}
			if ((IsInGame() && !State.mapDoors.empty()) && ImGui::Selectable("Doors", openDoors)) {
				CloseAllOtherTabs(Tabs::Doors);
			}
			if (IsHost() && ImGui::Selectable("Host", openHost)) {
				CloseAllOtherTabs(Tabs::Host);
			}
#ifdef _DEBUG
			if (State.showDebugTab && ImGui::Selectable("Debug", openDebug)) {
				CloseAllOtherTabs(Tabs::Debug);
			}
#endif
			RenderSearchResults();

			ImVec4 PanicCol = ImVec4(1.f, 0.f, 0.f, 1.f);
			ImVec4 GreenCol = ImVec4(0.f, 1.f, 0.f, 1.f);
			if (!isPanicWarning) {
				ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - 90 * State.dpiScale, ImGui::GetWindowHeight() - 20 * State.dpiScale));
				if (/*!State.AprilFoolsMode && */ColoredButton(PanicCol, "Disable Menu")) {
					isPanicWarning = State.PanicWarning;
					if (!State.PanicWarning) {
						State.PanicMode = true;
						State.MIG_ThemeChanged = true;
						if (State.NoDisguises) State.noDisguisesUpdateFlag = true;
						if (State.ControlPet) State.DisableControlPetHand = true;
					}
				}
				/*if (State.AprilFoolsMode && ColoredButton(DiddyCol,State.DiddyPartyMode ? "Rizz Up Diddy" : 
						StrRev(std::format("nosduH {}F", IsChatCensored() || IsStreamerMode() ? "***" : "kcu")).c_str())) {
					isPanicWarning = State.PanicWarning;
					if (!State.PanicWarning) State.PanicMode = true;
				}*/
			}
			else {
				bool panicKeybind = State.KeyBinds.Toggle_Sicko != 0x00;
				ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - 90 * State.dpiScale,
					ImGui::GetWindowHeight() - 65 * State.dpiScale));
				if (!panicKeybind) {
					ImGui::TextColored(PanicCol, "No Panic");
					ImGui::TextColored(PanicCol, "Keybind!");
				}
				else {
					ImGui::TextColored(PanicCol, ("Press " + (std::string)KeyBinds::ToString(State.KeyBinds.Toggle_Sicko)).c_str());
					ImGui::TextColored(PanicCol, ("to re-enable!"));
				}
				ImGui::TextColored(PanicCol, "Continue?");
				if (ColoredButton(PanicCol, "Yes")) {
					isPanicWarning = false;
					State.PanicMode = true;
					State.MIG_ThemeChanged = true;
					if (State.ControlPet) State.DisableControlPetHand = true;
				}
				ImGui::SameLine();
				if (ColoredButton(GreenCol, "No")) {
					isPanicWarning = false;
				}
			}

			if (firstRender) {
				firstRender = false;
				CloseAllOtherTabs(Tabs::About); //welcome the user on startup
			}
			//ImGui::EndTabBar();
			ImGui::EndChild();

			//open respective tabs
			if (openAbout) AboutTab::Render();
			else {
				if (!State.HasOpenedMenuBefore) State.HasOpenedMenuBefore = true;
			}
			if (openSettings) SettingsTab::Render();
			if (openGame) GameTab::Render();
			if (openSelf) SelfTab::Render();
			if (openRadar) RadarTab::Render();
			if (openReplay) ReplayTab::Render();
			if (openEsp) EspTab::Render();
			if (openPlayers) {
				if (IsInGame() || IsInLobby()) PlayersTab::Render();
				else {
					CloseAllOtherTabs(Tabs::Game);
					GameTab::Render();
				}
			}
			if (openTasks) {
				if ((IsInGame() && GetPlayerData(*Game::pLocalPlayer)->fields.Tasks != NULL) || (IsInLobby() && IsHost())) TasksTab::Render();
				else {
					CloseAllOtherTabs(Tabs::Game);
					GameTab::Render();
				}
			}
			if (openSabotage) {
				if (IsInGame()) SabotageTab::Render();
				else {
					CloseAllOtherTabs(Tabs::Game);
					GameTab::Render();
				}
			}
			if (openDoors) {
				if (IsInGame() && !State.mapDoors.empty()) DoorsTab::Render();
				else {
					CloseAllOtherTabs(Tabs::Game);
					GameTab::Render();
				}
			}
			if (openHost) {
				if (IsHost()) HostTab::Render();
				else {
					CloseAllOtherTabs(Tabs::Game);
					GameTab::Render();
				}
			}
#ifdef _DEBUG
			if (openDebug) {
				if (State.showDebugTab) DebugTab::Render();
				else {
					CloseAllOtherTabs(Tabs::Game);
					GameTab::Render();
				}
			}
#endif

			ImGui::End();
		}
		catch (...) {
			LOG_ERROR("Exception occurred when rendering menu");
		}
	}
}

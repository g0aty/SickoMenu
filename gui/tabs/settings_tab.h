#pragma once
#include "utility.h"

namespace SettingsTab {
	const std::vector<const char*> PLATFORMS = { "Epic Games", "Steam", "Mac", "Microsoft Store", "itch.io", "iOS/iPadOS", "Android", "Nintendo Switch", "XBOX", "PlayStation", "Unknown", "Starlight" };
	const std::vector<const char*> MODS = { "SickoMenu", "AmongUsMenu", "KillNetwork" };
	const std::vector<const char*> AUVERSIONS = { "v16.0.0 / v16.0.2", "v16.0.5 / v16.1.0" };
	const std::vector<const char*> FONTS = { "Barlow-Italic", "Barlow-Medium", "Barlow-Bold", "Barlow-SemiBold", "Barlow-SemiBold (Masked)", "Barlow-ExtraBold", "Barlow-BoldItalic", "Barlow-BoldItalic (Masked)", "Barlow-Black", "Barlow-Light", "Barlow-Regular", "Barlow-Regular (Masked)", "Barlow-Regular (Outline)", "Brook", "LiberationSans", "NotoSans", "VCR", "CONSOLA", "digital-7", "OCRAEXT", "DIN_Pro_Bold_700" };
	const std::vector<const char*> TIME_OFFSETS = { "+", "-" };
	const ColorMapping PLATFORM_NAMES_COLOR[] = {
		{"Epic Games",		ImColor::ImColor(0xFF19E1FF)}, // 0xAABBGGRR
		{"Steam",			ImColor::ImColor(0xFF909946)},
		{"Mac",				ImColor::ImColor(0xFFFFBEDC)},
		{"Microsoft Store",	ImColor::ImColor(0xFF3182F5)},
		{"itch.io",			ImColor::ImColor(0xFF000080)},
		{"iOS/iPadOS",		ImColor::ImColor(0xFFD86343)},
		{"Android",			ImColor::ImColor(0xFF4BB43C)},
		{"Nintendo Switch",	ImColor::ImColor(0xFF4B19E6)},
		{"XBOX",			ImColor::ImColor(0xFFC3FFAA)},
		{"PlayStation",		ImColor::ImColor(0xFFF4D442)},
		{"Unknown",			ImColor::ImColor(0xFFA9A9A9)},
		{"Starlight",		ImColor::ImColor(0xFF87DEFF)},
	};
	void Render();
	void OpenSubGroup(const std::string& name);
}
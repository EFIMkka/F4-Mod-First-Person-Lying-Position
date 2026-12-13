#include "McmKeybindDefaults.h"

#include <nlohmann/json.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace
{
	using Json = nlohmann::json;

	constexpr int kDefaultKeycode = 0x2C;  // DirectInput scan code for Z.
	constexpr auto kModName = "FirstPersonLyingPosition";
	constexpr auto kKeybindId = "ToggleLyingPosition";

	[[nodiscard]] bool EqualsIgnoreCase(std::string_view a_left, std::string_view a_right)
	{
		if (a_left.size() != a_right.size()) {
			return false;
		}

		for (std::size_t i = 0; i < a_left.size(); ++i) {
			const auto left = static_cast<unsigned char>(a_left[i]);
			const auto right = static_cast<unsigned char>(a_right[i]);
			if (std::tolower(left) != std::tolower(right)) {
				return false;
			}
		}
		return true;
	}

	void WarnPreservingExistingSettings(const std::filesystem::path& a_path)
	{
		F4SE::log::warn(
			"Could not initialize the default MCM hotkey from {}; existing keybind settings were left untouched",
			a_path.string());
	}
}

void McmKeybindDefaults::EnsureDefaultLyingHotkey()
{
	try {
		const auto dataPath = std::filesystem::current_path() / "Data";
		const auto definitionPath =
			dataPath / "MCM" / "Config" / kModName / "keybinds.json";
		if (!std::filesystem::exists(definitionPath)) {
			F4SE::log::warn(
				"MCM keybind definition is missing at {}; default Z binding was not seeded",
				definitionPath.string());
			return;
		}

		const auto settingsPath = dataPath / "MCM" / "Settings" / "Keybinds.json";
		Json settings = {
			{ "version", 1 },
			{ "keybinds", Json::array() }
		};

		if (std::filesystem::exists(settingsPath)) {
			std::ifstream input(settingsPath, std::ios::binary);
			if (!input) {
				WarnPreservingExistingSettings(settingsPath);
				return;
			}
			input >> settings;
		}

		if (!settings.is_object() ||
			!settings.contains("version") ||
			!settings["version"].is_number_integer() ||
			settings["version"].get<int>() < 1 ||
			!settings.contains("keybinds") ||
			!settings["keybinds"].is_array()) {
			WarnPreservingExistingSettings(settingsPath);
			return;
		}

		for (const auto& keybind : settings["keybinds"]) {
			if (keybind.is_object() &&
				EqualsIgnoreCase(keybind.value("modName", std::string{}), kModName) &&
				EqualsIgnoreCase(keybind.value("id", std::string{}), kKeybindId)) {
				F4SE::log::info("Existing MCM lying-position key binding was preserved");
				return;
			}
		}

		settings["keybinds"].push_back({
			{ "keycode", kDefaultKeycode },
			{ "modifiers", 0 },
			{ "modName", kModName },
			{ "id", kKeybindId }
		});

		std::filesystem::create_directories(settingsPath.parent_path());
		auto temporaryPath = settingsPath;
		temporaryPath += ".FirstPersonLyingPosition.tmp";

		{
			std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
			if (!output) {
				WarnPreservingExistingSettings(settingsPath);
				return;
			}
			output << settings.dump(2) << '\n';
			output.flush();
			if (!output) {
				WarnPreservingExistingSettings(settingsPath);
				output.close();
				std::error_code error;
				std::filesystem::remove(temporaryPath, error);
				return;
			}
		}

		if (!MoveFileExW(
				temporaryPath.c_str(),
				settingsPath.c_str(),
				MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
			F4SE::log::error(
				"Could not write default MCM hotkey settings (Win32 error {})",
				GetLastError());
			std::error_code error;
			std::filesystem::remove(temporaryPath, error);
			return;
		}

		F4SE::log::info("Seeded the default MCM lying-position hotkey as Z");
	} catch (const nlohmann::json::exception& a_error) {
		F4SE::log::error("Could not parse MCM keybind settings: {}", a_error.what());
	} catch (const std::filesystem::filesystem_error& a_error) {
		F4SE::log::error("Could not access MCM keybind settings: {}", a_error.what());
	}
}

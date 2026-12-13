#include "Plugin.h"
#include "LyingPosition.h"
#include "McmKeybindDefaults.h"
#include "Version.h"

namespace
{
	constexpr auto kSuccessMessage = "[First Person Lying Position] Plugin loaded successfully.";

	bool InitializeLogger()
	{
		auto path = F4SE::log::log_directory();
		if (!path) {
			return false;
		}

		*path /= "FirstPersonLyingPosition.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("FirstPersonLyingPosition", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		return true;
	}

	void F4SEAPI OnF4SEMessage(F4SE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}

		if (a_message->type == F4SE::MessagingInterface::kPreLoadGame ||
			a_message->type == F4SE::MessagingInterface::kPreSaveGame ||
			a_message->type == F4SE::MessagingInterface::kNewGame) {
			LyingPosition::Reset();
			return;
		}

		if (a_message->type != F4SE::MessagingInterface::kGameDataReady) {
			return;
		}

		if (auto* console = RE::ConsoleLog::GetSingleton()) {
			console->AddString(kSuccessMessage);
			F4SE::log::info("Success message sent to the in-game console");
		} else {
			F4SE::log::warn("The game console was unavailable; check this log for plugin status");
		}
	}
}

bool Plugin::Initialize(const F4SE::LoadInterface* a_f4se)
{
	if (!a_f4se || !InitializeLogger()) {
		return false;
	}

	if (a_f4se->IsEditor()) {
		F4SE::log::critical("Plugin loaded in the Creation Kit instead of the game");
		return false;
	}

	F4SE::Init(a_f4se);
	McmKeybindDefaults::EnsureDefaultLyingHotkey();

	const auto* papyrus = F4SE::GetPapyrusInterface();
	if (!papyrus || !papyrus->Register(LyingPosition::RegisterPapyrusFunctions)) {
		F4SE::log::critical("Failed to register native Papyrus functions");
		return false;
	}

	if (!LyingPosition::InstallHooks()) {
		F4SE::log::critical("Failed to install camera hooks");
		return false;
	}

	const auto* messaging = F4SE::GetMessagingInterface();
	if (!messaging) {
		F4SE::log::critical("F4SE messaging interface is unavailable");
		return false;
	}

	if (!messaging->RegisterListener(OnF4SEMessage)) {
		F4SE::log::critical("Failed to register the F4SE game-data-ready listener");
		return false;
	}

	F4SE::log::info(
		"First Person Lying Position v{} loaded on runtime {}",
		PluginVersion::kString,
		a_f4se->RuntimeVersion().string());
	return true;
}

#include "Plugin.h"

namespace
{
	[[nodiscard]] constexpr F4SE::PluginVersionData MakePluginVersionData() noexcept
	{
		F4SE::PluginVersionData data{};
		data.pluginVersion = 0x00010000;

		constexpr std::string_view name = "First Person Lying Position";
		for (std::size_t i = 0; i < name.size(); ++i) {
			data.name[i] = name[i];
		}

		data.addressIndependence = F4SE::PluginVersionData::kAddressIndependence_Signatures;
		data.structureIndependence = F4SE::PluginVersionData::kStructureIndependence_NoStructs;
		return data;
	}
}

extern "C" DLLEXPORT constinit F4SE::PluginVersionData F4SEPlugin_Version = MakePluginVersionData();

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
	return Plugin::Initialize(a_f4se);
}

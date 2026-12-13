#pragma once

namespace RE::BSScript
{
	class IVirtualMachine;
}

namespace LyingPosition
{
	[[nodiscard]] bool InstallHooks();
	[[nodiscard]] bool RegisterPapyrusFunctions(RE::BSScript::IVirtualMachine* a_vm);
	void Reset();
}

#include "LyingPosition.h"

#include <atomic>
#include <variant>

namespace
{
	constexpr float kCrouchedCameraDrop = 42.0F;
	constexpr float kAimStabilityBonus = 25.0F;
	constexpr float kSpeedMultiplierPenalty = 60.0F;

	using GetTranslationFn = void (*)(const RE::TESCameraState*, RE::NiPoint3&);
	using BeginFn = void (*)(RE::TESCameraState*);
	using UpdateDownwardPassFn = void (*)(RE::NiAVObject*, RE::NiUpdateData&, std::uint32_t);
	using SetSneakingFn = bool (*)(RE::Actor*, bool);

	GetTranslationFn g_originalGetTranslation{};
	BeginFn g_originalThirdPersonBegin{};
	UpdateDownwardPassFn g_originalUpdateDownwardPass{};
	SetSneakingFn g_originalSetSneaking{};
	std::atomic_bool g_isLying{ false };
	bool g_wasSneakingOnActivation{};
	RE::NiPointer<RE::NiNode> g_firstPersonModelRoot;
	float g_firstPersonModelOriginalZ{};
	float g_firstPersonModelShiftedZ{};
	bool g_warnedMissingModelRoot{};

	[[nodiscard]] float GetActiveCameraDrop()
	{
		return g_wasSneakingOnActivation ? kCrouchedCameraDrop : kCrouchedCameraDrop * 2.0F;
	}

	[[nodiscard]] bool IsFirstPerson()
	{
		const auto* camera = RE::PlayerCamera::GetSingleton();
		return camera && camera->currentState &&
		       camera->currentState->id.get() == RE::CameraStates::kFirstPerson;
	}

	void RestoreFirstPersonModelOffset()
	{
		if (g_firstPersonModelRoot) {
			if (g_firstPersonModelRoot->local.translate.z == g_firstPersonModelShiftedZ) {
				g_firstPersonModelRoot->local.translate.z = g_firstPersonModelOriginalZ;
			}
			g_firstPersonModelRoot.reset();
		}
		g_warnedMissingModelRoot = false;
	}

	[[nodiscard]] bool TrackFirstPersonModelRoot(RE::PlayerCharacter* a_player)
	{
		auto* bipedAnim = a_player->firstPersonBipedAnim.get();
		auto* modelRoot = bipedAnim ? bipedAnim->root : nullptr;
		if (!modelRoot) {
			modelRoot = a_player->firstPerson3D.get();
		}
		if (!modelRoot) {
			return false;
		}

		if (g_firstPersonModelRoot.get() != modelRoot) {
			RestoreFirstPersonModelOffset();
			g_firstPersonModelRoot.reset(modelRoot);
			g_firstPersonModelOriginalZ = modelRoot->local.translate.z;
			g_firstPersonModelShiftedZ = g_firstPersonModelOriginalZ;
		} else if (modelRoot->local.translate.z != g_firstPersonModelShiftedZ) {
			g_firstPersonModelOriginalZ = modelRoot->local.translate.z;
		}
		return true;
	}

	void UpdateFirstPersonModel(RE::NiAVObject* a_object, RE::NiUpdateData& a_data, std::uint32_t a_flags)
	{
		if (g_isLying.load(std::memory_order_relaxed) &&
			g_firstPersonModelRoot.get() == a_object) {
			if (a_object->local.translate.z != g_firstPersonModelShiftedZ) {
				g_firstPersonModelOriginalZ = a_object->local.translate.z;
			}
			g_firstPersonModelShiftedZ = g_firstPersonModelOriginalZ - GetActiveCameraDrop();
			a_object->local.translate.z = g_firstPersonModelShiftedZ;
		}

		g_originalUpdateDownwardPass(a_object, a_data, a_flags);
	}

	void Deactivate();

	bool SetSneaking(RE::Actor* a_actor, bool a_sneaking)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (player &&
			a_actor == player &&
			g_isLying.load(std::memory_order_relaxed) &&
			player->IsSneaking() != a_sneaking) {
			Deactivate();
		}

		return g_originalSetSneaking(a_actor, a_sneaking);
	}

	void Deactivate()
	{
		if (!g_isLying.exchange(false, std::memory_order_relaxed)) {
			return;
		}

		RestoreFirstPersonModelOffset();
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* actorValues = RE::ActorValue::GetSingleton();
		if (player && actorValues && actorValues->aimStability && actorValues->speedMult) {
			player->ModActorValue(
				RE::ACTOR_VALUE_MODIFIER::Temp,
				*actorValues->aimStability,
				-kAimStabilityBonus);
			player->ModActorValue(
				RE::ACTOR_VALUE_MODIFIER::Temp,
				*actorValues->speedMult,
				kSpeedMultiplierPenalty);
		} else {
			F4SE::log::error("Could not restore lying-position effects: player or actor values unavailable");
		}

		F4SE::log::info("Lying position deactivated");
	}

	void Toggle()
	{
		if (g_isLying.load(std::memory_order_relaxed)) {
			Deactivate();
			return;
		}

		if (!IsFirstPerson()) {
			F4SE::log::info("Lying position can only be activated in first-person view");
			return;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* actorValues = RE::ActorValue::GetSingleton();
		if (!player || !actorValues || !actorValues->aimStability || !actorValues->speedMult) {
			F4SE::log::error("Could not activate lying position: player or actor values unavailable");
			return;
		}

		g_wasSneakingOnActivation = player->IsSneaking();
		if (!TrackFirstPersonModelRoot(player)) {
			RestoreFirstPersonModelOffset();
			F4SE::log::error("Could not activate lying position: first-person model is unavailable");
			return;
		}

		player->ModActorValue(
			RE::ACTOR_VALUE_MODIFIER::Temp,
			*actorValues->aimStability,
			kAimStabilityBonus);
		player->ModActorValue(
			RE::ACTOR_VALUE_MODIFIER::Temp,
			*actorValues->speedMult,
			-kSpeedMultiplierPenalty);
		g_isLying.store(true, std::memory_order_relaxed);
		F4SE::log::info("Lying position activated");
	}

	void TogglePapyrus(std::monostate)
	{
		Toggle();
	}

	void GetFirstPersonTranslation(const RE::TESCameraState* a_state, RE::NiPoint3& a_translation)
	{
		g_originalGetTranslation(a_state, a_translation);
		if (g_isLying.load(std::memory_order_relaxed)) {
			a_translation.z -= GetActiveCameraDrop();
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				if (TrackFirstPersonModelRoot(player)) {
					g_warnedMissingModelRoot = false;
				} else if (!g_warnedMissingModelRoot) {
					F4SE::log::error("First-person model became unavailable while lying position was active");
					g_warnedMissingModelRoot = true;
				}
			}
		}
	}

	void BeginThirdPerson(RE::TESCameraState* a_state)
	{
		g_originalThirdPersonBegin(a_state);
		Deactivate();
	}

	bool F4SEAPI RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm)
	{
		if (!a_vm) {
			F4SE::log::error("Papyrus VM was unavailable while registering native functions");
			return false;
		}

		a_vm->BindNativeMethod(
			"FirstPersonLyingPosition",
			"Toggle",
			TogglePapyrus);
		return true;
	}
}

bool LyingPosition::InstallHooks()
{
	REL::Relocation<std::uintptr_t> firstPersonVTable{ RE::VTABLE::FirstPersonState[0] };
	g_originalGetTranslation = reinterpret_cast<GetTranslationFn>(
		firstPersonVTable.write_vfunc(0x0D, GetFirstPersonTranslation));

	REL::Relocation<std::uintptr_t> thirdPersonVTable{ RE::VTABLE::ThirdPersonState[0] };
	g_originalThirdPersonBegin = reinterpret_cast<BeginFn>(
		thirdPersonVTable.write_vfunc(0x0A, BeginThirdPerson));

	REL::Relocation<std::uintptr_t> niNodeVTable{ RE::VTABLE::NiNode[0] };
	g_originalUpdateDownwardPass = reinterpret_cast<UpdateDownwardPassFn>(
		niNodeVTable.write_vfunc(0x30, UpdateFirstPersonModel));

	REL::Relocation<std::uintptr_t> playerVTable{ RE::VTABLE::PlayerCharacter[0] };
	g_originalSetSneaking = reinterpret_cast<SetSneakingFn>(
		playerVTable.write_vfunc(0x120, SetSneaking));

	F4SE::log::info("First-person camera, model-transform, stance, and third-person hooks installed");
	return true;
}

bool LyingPosition::RegisterPapyrusFunctions(RE::BSScript::IVirtualMachine* a_vm)
{
	return RegisterPapyrus(a_vm);
}

void LyingPosition::Reset()
{
	Deactivate();
}

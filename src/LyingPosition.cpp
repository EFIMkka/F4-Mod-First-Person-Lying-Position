#include "LyingPosition.h"

#include <atomic>
#include <cmath>
#include <variant>
#include <vector>

namespace
{
	constexpr float kCrouchedCameraDrop = 42.0F;
	constexpr float kAimStabilityBonus = 25.0F;
	constexpr float kSpeedMultiplierPenalty = 60.0F;
	constexpr char kViewmodelOffsetNodeName[] = "FLP_LyingPositionOffset";

	using GetTranslationFn = void (*)(const RE::TESCameraState*, RE::NiPoint3&);
	using BeginFn = void (*)(RE::TESCameraState*);
	using SetSneakingFn = bool (*)(RE::Actor*, bool);

	GetTranslationFn g_originalGetTranslation{};
	BeginFn g_originalThirdPersonBegin{};
	SetSneakingFn g_originalSetSneaking{};
	std::atomic_bool g_isLying{ false };
	bool g_wasSneakingOnActivation{};
	bool g_warnedMissingModelRoot{};
	bool g_loggedModelOffset{};
	RE::NiPointer<RE::NiNode> g_firstPersonModelRoot;
	RE::NiPointer<RE::NiNode> g_viewmodelAnchor;
	RE::NiPointer<RE::NiNode> g_viewmodelOffsetNode;

	[[nodiscard]] std::vector<RE::NiPointer<RE::NiNode>>& GetPersistentInsertedNodes()
	{
		static auto* nodes = new std::vector<RE::NiPointer<RE::NiNode>>;
		return *nodes;
	}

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

	[[nodiscard]] RE::NiNode* FindNode(RE::NiAVObject* a_root, const char* a_name)
	{
		auto* object = a_root ? a_root->GetObjectByName(RE::BSFixedString(a_name)) : nullptr;
		return object ? object->IsNode() : nullptr;
	}

	void ResetViewmodelOffset()
	{
		if (!g_viewmodelOffsetNode) {
			return;
		}

		g_viewmodelOffsetNode->local.MakeIdentity();
		if (g_firstPersonModelRoot) {
			g_firstPersonModelRoot->UpdateWorldData(nullptr);
		}
		g_loggedModelOffset = false;
	}

	bool DetachViewmodelOffsetNode()
	{
		if (!g_viewmodelOffsetNode) {
			return true;
		}

		g_viewmodelOffsetNode->local.MakeIdentity();
		auto* anchor = g_viewmodelAnchor.get();
		auto* parent = g_viewmodelOffsetNode->parent;
		if (!anchor || !parent || anchor->parent != g_viewmodelOffsetNode.get()) {
			return false;
		}

		RE::NiPointer<RE::NiAVObject> anchorRef;
		g_viewmodelOffsetNode->DetachChild(anchor, anchorRef);
		anchor->parent = nullptr;

		RE::NiPointer<RE::NiAVObject> offsetNodeRef;
		parent->DetachChild(g_viewmodelOffsetNode.get(), offsetNodeRef);
		g_viewmodelOffsetNode->parent = nullptr;

		parent->AttachChild(anchor, true);
		anchor->parent = parent;
		if (g_firstPersonModelRoot) {
			g_firstPersonModelRoot->UpdateWorldData(nullptr);
		}
		return true;
	}

	[[nodiscard]] bool EnsureViewmodelOffsetNode(RE::PlayerCharacter* a_player)
	{
		auto* rootObject = a_player ? a_player->Get3D(true) : nullptr;
		auto* root = rootObject ? rootObject->IsNode() : nullptr;
		if (!root) {
			return false;
		}

		if (g_firstPersonModelRoot.get() != root) {
			if (g_viewmodelOffsetNode && !DetachViewmodelOffsetNode()) {
				F4SE::log::error("Could not safely detach the old first-person viewmodel offset node");
				return false;
			}
			g_viewmodelOffsetNode.reset();
			g_viewmodelAnchor.reset();
			g_firstPersonModelRoot.reset(root);
			g_loggedModelOffset = false;
		}

		if (g_viewmodelOffsetNode &&
			root->GetObjectByName(RE::BSFixedString(kViewmodelOffsetNodeName)) == g_viewmodelOffsetNode.get() &&
			g_viewmodelAnchor &&
			g_viewmodelAnchor->parent == g_viewmodelOffsetNode.get()) {
			return true;
		}

		if (g_viewmodelOffsetNode) {
			if (!DetachViewmodelOffsetNode()) {
				F4SE::log::error("Could not safely replace the first-person viewmodel offset node");
				return false;
			}
			g_viewmodelOffsetNode.reset();
			g_viewmodelAnchor.reset();
		}

		auto* anchor = FindNode(root, "Chest");
		if (!anchor) {
			anchor = FindNode(root, "SPINE2");
		}
		if (!anchor || !anchor->parent) {
			return false;
		}

		if (auto* existingObject = root->GetObjectByName(RE::BSFixedString(kViewmodelOffsetNodeName))) {
			auto* existing = existingObject->IsNode();
			if (existing && existing->GetObjectByName(anchor->name) == anchor &&
				anchor->parent == existing) {
				g_viewmodelAnchor.reset(anchor);
				g_viewmodelOffsetNode.reset(existing);
				return true;
			}
			F4SE::log::error("A first-person node named '{}' already exists in an incompatible position",
				kViewmodelOffsetNodeName);
			return false;
		}

		auto* parent = anchor->parent;
		auto* inserted = new RE::NiNode(1);
		inserted->name = RE::BSFixedString(kViewmodelOffsetNodeName);
		inserted->local.MakeIdentity();
		inserted->world = parent->world;
		GetPersistentInsertedNodes().emplace_back(inserted);

		RE::NiPointer<RE::NiAVObject> anchorRef;
		parent->DetachChild(anchor, anchorRef);
		anchor->parent = nullptr;

		parent->AttachChild(inserted, true);
		inserted->parent = parent;
		inserted->AttachChild(anchor, true);

		g_viewmodelAnchor.reset(anchor);
		g_viewmodelOffsetNode.reset(inserted);
		root->UpdateWorldData(nullptr);

		F4SE::log::info("Inserted first-person viewmodel offset above '{}'", anchor->name.c_str());
		return true;
	}

	[[nodiscard]] bool ApplyViewmodelOffset(RE::PlayerCharacter* a_player, float a_cameraDrop)
	{
		if (!EnsureViewmodelOffsetNode(a_player) || !g_firstPersonModelRoot ||
			!g_viewmodelOffsetNode || !g_viewmodelOffsetNode->parent) {
			return false;
		}

		g_firstPersonModelRoot->UpdateWorldData(nullptr);
		auto* parent = g_viewmodelOffsetNode->parent;
		const float parentScale = parent->world.scale;
		if (!std::isfinite(parentScale) || parentScale <= 0.0001F) {
			F4SE::log::error("Could not apply viewmodel offset: invalid parent scale");
			return false;
		}

		auto* camera = g_firstPersonModelRoot->GetObjectByName(RE::BSFixedString("Camera"));
		if (!camera) {
			F4SE::log::error("Could not apply viewmodel offset: first-person camera node is unavailable");
			return false;
		}

		const float cameraScale = camera->world.scale;
		if (!std::isfinite(cameraScale) || cameraScale <= 0.0001F) {
			F4SE::log::error("Could not apply viewmodel offset: invalid first-person camera scale");
			return false;
		}

		const auto& cameraUp = camera->world.rotate.entry[1];
		const float scaleRatio = cameraScale / parentScale;
		// Project camera-up into the insertion parent's basis before applying the downward offset.
		const RE::NiPoint3 localOffset{
			-(parent->world.rotate.entry[0].pt[0] * cameraUp.pt[0] +
			  parent->world.rotate.entry[0].pt[1] * cameraUp.pt[1] +
			  parent->world.rotate.entry[0].pt[2] * cameraUp.pt[2]) *
				scaleRatio * a_cameraDrop,
			-(parent->world.rotate.entry[1].pt[0] * cameraUp.pt[0] +
			  parent->world.rotate.entry[1].pt[1] * cameraUp.pt[1] +
			  parent->world.rotate.entry[1].pt[2] * cameraUp.pt[2]) *
				scaleRatio * a_cameraDrop,
			-(parent->world.rotate.entry[2].pt[0] * cameraUp.pt[0] +
			  parent->world.rotate.entry[2].pt[1] * cameraUp.pt[1] +
			  parent->world.rotate.entry[2].pt[2] * cameraUp.pt[2]) *
				scaleRatio * a_cameraDrop
		};
		if (!std::isfinite(localOffset.x) ||
			!std::isfinite(localOffset.y) ||
			!std::isfinite(localOffset.z)) {
			F4SE::log::error("Could not apply viewmodel offset: transform produced a non-finite value");
			return false;
		}

		g_viewmodelOffsetNode->local.MakeIdentity();
		g_viewmodelOffsetNode->local.translate = localOffset;
		g_firstPersonModelRoot->UpdateWorldData(nullptr);

		if (!g_loggedModelOffset) {
			F4SE::log::info(
				"Applied camera-aligned first-person viewmodel offset: camera-up=({:.3f}, {:.3f}, {:.3f}), parent-local=({:.2f}, {:.2f}, {:.2f})",
				cameraUp.pt[0], cameraUp.pt[1], cameraUp.pt[2],
				localOffset.x, localOffset.y, localOffset.z);
			g_loggedModelOffset = true;
		}
		return true;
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

		ResetViewmodelOffset();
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
		if (!ApplyViewmodelOffset(player, GetActiveCameraDrop())) {
			ResetViewmodelOffset();
			F4SE::log::error("Could not activate lying position: first-person viewmodel is unavailable");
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
		if (!g_isLying.load(std::memory_order_relaxed)) {
			return;
		}

		const auto cameraDrop = GetActiveCameraDrop();
		a_translation.z -= cameraDrop;
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			if (ApplyViewmodelOffset(player, cameraDrop)) {
				g_warnedMissingModelRoot = false;
			} else if (!g_warnedMissingModelRoot) {
				F4SE::log::error("First-person viewmodel became unavailable while lying position was active");
				g_warnedMissingModelRoot = true;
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

	REL::Relocation<std::uintptr_t> playerVTable{ RE::VTABLE::PlayerCharacter[0] };
	g_originalSetSneaking = reinterpret_cast<SetSneakingFn>(
		playerVTable.write_vfunc(0x120, SetSneaking));

	F4SE::log::info("First-person camera, viewmodel, stance, and third-person hooks installed");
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

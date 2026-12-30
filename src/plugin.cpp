// Native port of AIWidgetScript.updateStatus (SKSE, Skyrim SE/AE, CommonLibSSE-NG)
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
 
#include <algorithm>
#include <mutex>
#include <string>
 
namespace
{
	std::mutex  g_lock;
	std::string g_root;  // WidgetRoot
	bool        g_visible = false;
 
	// Last values sent, so the HUD is only touched when something changes
	struct Stat
	{
		const char*    name;
		RE::ActorValue av;
		float          current{ 0.0f };
		float          buffed{ -1.0f };  // -1 forces a resend
	};
 
	Stat g_stats[] = {
		{ "Health", RE::ActorValue::kHealth },
		{ "Magicka", RE::ActorValue::kMagicka },
		{ "Stamina", RE::ActorValue::kStamina }
	};
 
	// GetBuffedActorValue() from the script: total value after buffs.
	// Read directly instead of dividing by the percentage.
	float GetBuffedActorValue(RE::Actor* a_actor, RE::ActorValue a_av)
	{
		return a_actor->AsActorValueOwner()->GetPermanentActorValue(a_av) +
		       a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, a_av);
	}
 
	// updateStatus() from the script. Call with g_lock held.
	void UpdateStatus(RE::PlayerCharacter* a_player)
	{
		if (!g_visible || g_root.empty()) {
			return;
		}
 
		const auto ui = RE::UI::GetSingleton();
		const auto hud = ui ? ui->GetMenu(RE::HUDMenu::MENU_NAME) : nullptr;
		if (!hud || !hud->uiMovie) {
			return;
		}
 
		for (auto& stat : g_stats) {
			const float current = a_player->AsActorValueOwner()->GetActorValue(stat.av);
			const float buffed = GetBuffedActorValue(a_player, stat.av);
			if (current == stat.current && buffed == stat.buffed) {
				continue;
			}
			stat.current = current;
			stat.buffed = buffed;
 
			// Same as GetActorValuePercentage()
			const float percentage = buffed > 0.0f ? std::clamp(current / buffed, 0.0f, 1.0f) : 0.0f;
			const auto  path = g_root + ".update" + stat.name;
 
			// .update<Stat>Color(percentage)
			const RE::GFxValue color{ static_cast<double>(percentage) };
			hud->uiMovie->Invoke((path + "Color").c_str(), nullptr, &color, 1);
 
			// .update<Stat>Text(percent, buffed, current)
			const auto percentText = std::to_string(static_cast<int>(percentage * 100.0f));
			const auto buffedText = std::to_string(static_cast<int>(buffed + 0.5f));
			const auto currentText = std::to_string(static_cast<int>(current));
			const RE::GFxValue args[3]{ percentText.c_str(), buffedText.c_str(), currentText.c_str() };
			hud->uiMovie->Invoke((path + "Text").c_str(), nullptr, args, 3);
		}
	}
 
	// AIWNative.SetWidget(): called by OnWidgetReset and the property setters.
	// Icon and number visibility are handled by the SWF itself.
	void SetWidget(RE::StaticFunctionTag*, RE::BSFixedString a_root, bool a_visible, bool, bool)
	{
		std::scoped_lock lock(g_lock);
		g_root = a_root.c_str();
		g_visible = a_visible;
		for (auto& stat : g_stats) {
			stat.buffed = -1.0f;
		}
	}
 
	struct PlayerUpdate
	{
		static void thunk(RE::PlayerCharacter* a_this, float a_delta)
		{
			func(a_this, a_delta);
 
			static float elapsed = 0.0f;
			elapsed += a_delta;
			if (elapsed >= 0.1f) {
				elapsed = 0.0f;
				std::scoped_lock lock(g_lock);
				UpdateStatus(a_this);
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
 
		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
			func = vtbl.write_vfunc(0xAD, thunk);
		}
	};
 
	bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm)
	{
		a_vm->RegisterFunction("SetWidget", "AIWNative", SetWidget);
		return true;
	}
}
 
SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SKSE::GetPapyrusInterface()->Register(RegisterPapyrus);
	PlayerUpdate::Install();
	return true;
}
 

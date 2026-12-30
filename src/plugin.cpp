// AIWidget native updater (SKSE, Skyrim SE/AE, CommonLibSSE-NG)
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <mutex>
#include <string>

namespace
{
	struct Stat
	{
		const char*   name;
		RE::ActorValue av;
		float         cur{ 0.0f };
		float         max{ -1.0f };  // -1 forces a resend
	};

	std::mutex  g_lock;
	std::string g_root;
	bool        g_visible = false;
	bool        g_icons = true;
	bool        g_numbers = false;
	Stat        g_stats[] = {
		{ "Health", RE::ActorValue::kHealth },
		{ "Magicka", RE::ActorValue::kMagicka },
		{ "Stamina", RE::ActorValue::kStamina }
	};

	// Called from Papyrus: AIWNative.SetWidget(...)
	void SetWidget(RE::StaticFunctionTag*, RE::BSFixedString a_root, bool a_visible, bool a_icons, bool a_numbers)
	{
		std::scoped_lock lock(g_lock);
		g_root = a_root.c_str();
		g_visible = a_visible;
		g_icons = a_icons;
		g_numbers = a_numbers;
		for (auto& s : g_stats) {
			s.max = -1.0f;
		}
	}

	void UpdateWidget(RE::PlayerCharacter* a_player)
	{
		std::scoped_lock lock(g_lock);
		if (!g_visible || g_root.empty()) {
			return;
		}

		const auto ui = RE::UI::GetSingleton();
		const auto hud = ui ? ui->GetMenu(RE::HUDMenu::MENU_NAME) : nullptr;
		if (!hud || !hud->uiMovie) {
			return;
		}

		for (auto& s : g_stats) {
			const auto  owner = a_player->AsActorValueOwner();
			const float cur = owner->GetActorValue(s.av);
			const float max = owner->GetPermanentActorValue(s.av) +
			                  a_player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, s.av);
			if (cur == s.cur && max == s.max) {
				continue;
			}
			s.cur = cur;
			s.max = max;

			const float pct = max > 0.0f ? std::clamp(cur / max, 0.0f, 1.0f) : 0.0f;
			const auto  base = g_root + ".update" + s.name;

			if (g_icons) {
				const RE::GFxValue arg{ static_cast<double>(pct) };
				hud->uiMovie->Invoke((base + "Color").c_str(), nullptr, &arg, 1);
			}
			if (g_numbers) {
				const auto percent = std::to_string(static_cast<int>(pct * 100.0f));
				const auto maximum = std::to_string(static_cast<int>(max + 0.5f));
				const auto current = std::to_string(static_cast<int>(cur));
				const RE::GFxValue args[3]{ percent.c_str(), maximum.c_str(), current.c_str() };
				hud->uiMovie->Invoke((base + "Text").c_str(), nullptr, args, 3);
			}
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
				UpdateWidget(a_this);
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

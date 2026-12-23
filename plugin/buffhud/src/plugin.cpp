#include "image_gate.h"
#include "systems/blood_aura/blood_aura_policy.hpp"
#include <Windows.h>
#include <D2RLPlugin/api.h>
#include "core/services.hpp"
#include "core/hook_registry.hpp"
#include "core/stat_read_bus.hpp"
#include "core/stat_list_post_bus.hpp"
#include "core/buff_display_bus.hpp"
#include "native/native_contract.hpp"
#include "native/signatures.hpp"
#include "systems/blood_aura/blood_aura.hpp"
#include "systems/buff_hud/buff_hud.hpp"
#include "systems/buff_tracker/buff_tracker.hpp"


namespace BuffPanel {
namespace {

static_assert(D2RL_PLUGIN_ABI_VERSION == 5,
    "Buff HUD 1.3.2-pd2r.1 requires D2RLoader PluginSDK 0.4.0 / plugin ABI 5.");

constexpr D2RL::PluginInfo Info{
    .infoSize = D2RL::PluginInfoSize,
    .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = "buffhud",
    .name = "PD2R Buff HUD",
    .version = "1.3.2-pd2r.1",
    .author = "MindH1ve / PD2R",
    .description = "PD2R D2RLoader buff HUD and countdown timers.",
    .flags = D2RL::PluginFlags::Shared | D2RL::PluginFlags::NativeHooks,
};

void ShutdownRuntime() noexcept {
    Systems::BloodAura::Shutdown();
    Systems::BuffTracker::Shutdown();
    Systems::BuffHud::Shutdown();
    Core::StatListPosts().Reset();
    Core::StatReads().Reset();
    Core::Hooks().Reset();
    Core::BuffDisplays().EndSession();
    Core::ShutdownServices();
}

} // namespace
} // namespace BuffPanel

D2RL_PLUGIN_EXPORT const D2RL::PluginInfo* __cdecl D2RLoaderGetPluginInfo() noexcept {
    return &BuffPanel::Info;
}

D2RL_PLUGIN_EXPORT bool __cdecl D2RLoaderLoadPlugin(
    const D2RL::PluginContext* context) noexcept {
    using namespace BuffPanel;
    if (!D2RL::HasContext(context)) return false;
    off_switch::Read(context->pluginConfigPath);
    if (!Systems::BloodAura::Policy::VerifiedBuild(context->buildVersion)) {
        context->LogWarn("Buff HUD: requires D2R 3.4.0, disabled.");
        return true;
    }
    if (!image_gate::Bind(context->exeBase)) {
        context->LogWarn("Buff HUD: unsupported image or loader, disabled.");
        return true;
    }
    sigscan::Resolve(Native::Sig::All, std::size(Native::Sig::All), context->exeBase, nullptr, 0);
    if (!Core::InitializeServices(context)) return false;
    if (!Systems::BuffHud::Initialize(context)) {
        ShutdownRuntime();
        return false;
    }
    // Buff HUD only needs to read live stat values. Resolve the loader-owned,
    // already-qualified bridge without installing a global stat-read hook.
    if (!Core::StatReads().ResolveRawGetter(
            d2r::sig::UnitStat.rva,
            Native::Contract::GetUnitStatExpected,
            Native::Contract::GetUnitStatBridgeSlotRva)) {
        context->LogError("Buff HUD: cannot resolve D2RLoader's qualified GetUnitStat bridge; refusing to load.");
        ShutdownRuntime();
        return false;
    }
    if (!Systems::BuffTracker::Initialize(context)) {
        ShutdownRuntime();
        return false;
    }
    // Optional: logs and stays off when this game cannot honour it.
    Systems::BloodAura::Initialize(context);
    context->LogInfo("Buff HUD 1.3.2-pd2r.1 loaded (PD2R LAN; PluginSDK 0.4.0/ABI 5).");
    return true;
}

D2RL_PLUGIN_EXPORT void __cdecl D2RLoaderUnloadPlugin() noexcept {
    BuffPanel::ShutdownRuntime();
}

// The one image gate of every PD2R plugin (ADR 0004, #2614, #2679). plugin-common's parts::InstallAll still installs a part
// on a refused image when it is marked engine=false; ours read fixed RVAs or 93847's layouts too (the fault at 0x34b440 on
// loader 1.4.0), so on an image the configured guard refuses every part stays off and none is called. The guard accepts
// one game image and one D2RCore identity (both observed on loader 1.4.0-beta); any other loads, logs and stays off.
#pragma once

#include "build_guard.h"
#include "pd2_engine.h"
#include "log.h"
#include "off_switch.h"
#include "parts.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/core_exports.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

namespace image_gate {

inline constexpr uint32_t GameStamp = 0x69a774a9;
// The game image is pinned; D2RCore is accepted by its version text (any loader 1.4.x, see LoaderVersionOk), so the policy
// lists no core stamp. The generated cache is keyed to the one D2RCore build it was captured from (a speed-up only): on any
// other D2RCore, sigscan::Resolve skips it and every entry resolves by signature scan.
inline constexpr uint32_t CacheCoreStamp = 0x6b0f6e5b;
inline const build_guard::Policy Policy {GameStamp, {}};

// The paired build cache of the 1.4.0 image (tools/loader140_cache.py, generated from the clean dump): a row with expected
// bytes per shared entry, so a configured consumer resolves from the cache (sigscan ignores rows without expected bytes
// under a coreStamp). RecordOffsets has no code to check (toolkit #395: the record offsets hold), so its row has none.
inline const sigscan::CacheRow Rows[] = {
#define R(name, rva, bytes) {&d2r::sig::name, rva, bytes},
#include "loader140_cache.inc"
#undef R
	{&d2r::sig::RecordOffsets, 0},
};
inline const sigscan::Cache Caches[] = {{GameStamp, Rows, std::size(Rows), CacheCoreStamp}};

// The rows whose cached bytes did not differ. A function another plugin hooked first fails its row's byte check, and Resolve does
// not scan such an entry: without its row the entry's own signature decides.
inline auto UnchangedRows() -> std::vector<sigscan::CacheRow> {
	std::vector<sigscan::CacheRow> rows;
	for (const sigscan::CacheRow& row : Rows) {
		if (row.entry->state != sigscan::State::BytesChanged) {
			rows.push_back(row);
		}
	}
	return rows;
}

// D2RCore's version text (its `Version` export, as plugin-common logs it), null when unavailable.
inline auto LoaderVersion() noexcept -> const char* {
	using namespace D2RL::CoreExports;
	const HMODULE core = GetModuleHandleA(CoreDllName);
	const FARPROC proc = core != nullptr ? GetProcAddress(core, VersionInfo.name) : nullptr;
	return proc != nullptr ? reinterpret_cast<VersionFn>(proc)() : nullptr;
}

// Owner decision: any loader 1.x.y with major 1 and minor 4, whatever follows ("1.4.0-beta", "1.4.2"); not "1.40", "1.5.0",
// "1.3.1", empty or missing.
inline auto LoaderVersionOk(const char* text) noexcept -> bool {
	if (text == nullptr) {
		return false;
	}
	if (text[0] == 'v' || text[0] == 'V') {
		++text;
	}
	return text[0] == '1' && text[1] == '.' && text[2] == '4' && (text[3] == '\0' || text[3] == '.' || text[3] == '-' || text[3] == '+' || text[3] == ' ');
}

inline constexpr const char* DefaultRefusal = "off: game image differs from the one this plugin was built for";
// Why the last Bind refused the image (what InstallAll reports on every part).
inline char g_refusal[160] = "off: game image differs from the one this plugin was built for";

// True after Bind() when the configured guard accepted the image and the off list does not refuse it.
inline bool g_accepted = false;

// A refused image leaves no engine state bound: d2r::Bind already resolved the shared entries and filled d2r::api.
inline void Unbind() noexcept {
	d2r::imageBase = 0;
	sigscan::Resolve(d2r::sig::Shared, std::size(d2r::sig::Shared), 0, nullptr, 0);
	sigscan::Resolve(d2r::sig::Pd2r, std::size(d2r::sig::Pd2r), 0, nullptr, 0);
	d2r::api = {};
}

// d2r::Bind(exeBase, Policy) and PD2R's own entries: true when the image is accepted. The word `image` in the off list refuses even an accepted image (a
// test-slot fixture for the wrong-identity control). Call after off_switch::Read.
inline auto Bind(uint64_t exeBase, const build_guard::Policy& policy = Policy,
                 const char* loaderVersion = LoaderVersion()) noexcept -> bool {
	std::snprintf(g_refusal, sizeof(g_refusal), "%s", DefaultRefusal);
	d2r::Bind(exeBase, policy, Caches);
	if (d2r::ImageGuardFailure() == nullptr) {
		const std::vector<sigscan::CacheRow> rows = UnchangedRows();
		if (rows.size() != std::size(Rows)) {
			const sigscan::Cache unchanged[] = {{GameStamp, rows.data(), rows.size(), CacheCoreStamp}};
			d2r::Bind(exeBase, policy, unchanged);
		}
		sigscan::Resolve(d2r::sig::Pd2r, std::size(d2r::sig::Pd2r), exeBase, nullptr, 0);
	}
	g_accepted = d2r::ImageGuardFailure() == nullptr;
	if (g_accepted) {
		plog::Info("loader version %s, D2RCore image 0x%08x", loaderVersion != nullptr ? loaderVersion : "unavailable",
		           d2r::BoundCoreStamp().value_or(0));
		if (!LoaderVersionOk(loaderVersion)) {
			g_accepted = false;
			std::snprintf(g_refusal, sizeof(g_refusal), "off: loader version %s is not 1.4.x",
			              loaderVersion != nullptr ? loaderVersion : "unavailable");
			plog::Info("%s", g_refusal);
		}
	}
	if (g_accepted && off_switch::Off("image")) {
		g_accepted = false;
		plog::Info("image refused by the off list (test fixture)");
	}
	if (!g_accepted) {
		Unbind();
	} else {
		// RecordOffsets holds on the pinned game image whatever D2RCore build is loaded (the cache row is keyed to one core
		// stamp, so on another core build it would stay CacheOnly and switch off every part that lists it).
		d2r::sig::RecordOffsets.state = sigscan::State::Ok;
		d2r::sig::RecordOffsets.cached = true;
		d2r::imageBase = exeBase;  // the policy Bind leaves it 0
		return true;
	}
	return false;
}

// `offFile` names the plugin's off list without "-off.txt" (core-events reads core-maps-off.txt). An accepted part installs
// (a `uses` list still gates it); a refused image keeps every part off. `entriesOk` (pd2r::EntriesOk, entry_uses.h) is the
// plugin's gate on every signature entry a part reaches.
using EntriesOkFn = bool (*)(const char* kind, const char* name, char* report, size_t size) noexcept;
inline void InstallAll(parts::Part* list, size_t count, const D2RL::PluginContext* context, const char* offFile,
                       bool /*accepted*/, EntriesOkFn entriesOk = nullptr) noexcept {
	if (!g_accepted) {
		for (size_t i = 0; i < count; ++i) {
			std::snprintf(list[i].report, sizeof(list[i].report), "%s", g_refusal);
			plog::Info("%s %s", list[i].word, list[i].report);
		}
		return;
	}
	for (size_t i = 0; i < count; ++i) {
		parts::Part& p = list[i];
		p.engine = true;
		p.report[0] = '\0';
		if (!parts::SkipReason(p, true, offFile, p.report, sizeof(p.report)) &&
		    (entriesOk == nullptr || entriesOk("part", p.word, p.report, sizeof(p.report)))) {
			if (p.install != nullptr) {
				p.install(context, p.report, sizeof(p.report));
			}
		}
		plog::Info("%s %s", p.word, p.report);
	}
}

}  // namespace image_gate

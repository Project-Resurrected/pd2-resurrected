// The image gate (#2614): on a wrong-identity image (base 0, or a PE whose stamp is not 93847's) d2r::Bind() refuses it
// and image_gate::InstallAll keeps every part off and calls none of them, even one whose `uses` resolved or that is
// marked engine=false; the off-list word `image` refuses the expected image too (the control fixture). On the expected image it installs as plugin-common does, and the off list is named core-maps-off.txt.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "build_guard.h"
#include "d2r.h"
#include "image_gate.h"
#include "require_entries.h"
#include "off_switch.h"
#include "part_registry.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int g_failures = 0;
int g_installs = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void InstallProbe(const D2RL::PluginContext*, char* report, size_t size) noexcept {
	++g_installs;
	std::snprintf(report, size, "on");
}

void Log(const D2RL::PluginContext*, const char*) noexcept {}

sigscan::Entry g_resolved {"ProbeResolved", "test", sigscan::Kind::Code, 0, 0, ""};
sigscan::Entry g_unresolved {"ProbeUnresolved", "test", sigscan::Kind::Code, 0, 0, ""};
sigscan::Entry* const ResolvedUses[] = {&g_resolved};

// One of each kind that installs on a refused image without the gate, plus a plain engine part.
parts::PartReg g_uses(1, "usesprobe", InstallProbe, ResolvedUses);
parts::PartReg g_engine(2, "engineprobe", InstallProbe);
parts::PartReg g_listed(3, "offprobe", InstallProbe, ResolvedUses);
// The settings-host form: the gate's RecordOffsets alone, so a missing native signature cannot turn the part off.
sigscan::Entry* const GateUses[] = {&d2r::sig::RecordOffsets};
parts::PartReg g_gate(5, "gateprobe", InstallProbe, GateUses);
parts::Part g_ui[] = {{"uiprobe", false, InstallProbe}};

struct WrongImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
};

auto AllOff(const parts::Part* list, size_t count) -> bool {
	for (size_t i = 0; i < count; ++i) {
		if (std::strcmp(list[i].report, "off: game image differs from the one this plugin was built for") != 0) {
			return false;
		}
	}
	return true;
}

void RefusedImage(const D2RL::PluginContext& context, uint64_t base, const char* name) {
	std::printf("%s\n", name);
	g_installs = 0;
	g_resolved.state = sigscan::State::Ok;  // the signatures resolved: the gate must still refuse
	const bool known = image_gate::Bind(base);
	size_t count = 0;
	parts::Part* list = parts::Parts(&count);
	image_gate::InstallAll(list, count, &context, "core-maps", known);
	image_gate::InstallAll(g_ui, std::size(g_ui), &context, "core-ui", known);
	Check(!known && d2r::imageBase == 0, "Bind refuses the image");
	Check(d2r::Engine<void (*)()>(uint64_t {0x1000}) == nullptr, "a fixed RVA gives no address");
	Check(g_installs == 0, "no part is called");
	Check(count == 4 && AllOff(list, count) && AllOff(g_ui, std::size(g_ui)), "every part is reported off for the image");
}

}  // namespace

int main() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	plog::Init(&context, "image gate check");

	// The off list beside a core-maps.toml config: core-events reads core-maps-off.txt.
	wchar_t dir[MAX_PATH];
	GetTempPathW(MAX_PATH, dir);
	const std::wstring config = std::wstring(dir) + L"image_gate_check_core-maps.toml";
	const std::wstring offFile = std::wstring(dir) + L"image_gate_check_core-maps-off.txt";
	const auto writeOff = [&](const char* words) {
		FILE* f = nullptr;
		if (_wfopen_s(&f, offFile.c_str(), L"wb") == 0 && f != nullptr) {
			std::fputs(words, f);
			std::fclose(f);
		}
		off_switch::Read(config.c_str());
		_wremove(offFile.c_str());
	};
	writeOff("offprobe\n");

	RefusedImage(context, 0, "image base 0");
	WrongImage image;
	image.dos.e_magic = IMAGE_DOS_SIGNATURE;
	image.dos.e_lfanew = offsetof(WrongImage, nt);
	image.nt.Signature = IMAGE_NT_SIGNATURE;
	image.nt.FileHeader.TimeDateStamp = image_gate::GameStamp + 1;
	image.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
	image.nt.OptionalHeader.SizeOfImage = sizeof(WrongImage);
	RefusedImage(context, reinterpret_cast<uint64_t>(&image), "wrong image stamp");

	// An accepted image (empty coreStamps accept any D2RCore): a part installs with or without `uses`.
	const uint64_t base = reinterpret_cast<uint64_t>(&image);
	image.nt.FileHeader.TimeDateStamp = image_gate::GameStamp;
	const build_guard::Policy accept {image_gate::GameStamp, {}};
	std::printf("accepted image\n");
	g_installs = 0;
	g_resolved.state = sigscan::State::Ok;
	const bool known = image_gate::Bind(base, accept, "1.4.0-beta");
	size_t count = 0;
	parts::Part* list = parts::Parts(&count);
	image_gate::InstallAll(list, count, &context, "core-maps", known);
	image_gate::InstallAll(g_ui, std::size(g_ui), &context, "core-ui", known);
	Check(image_gate::g_accepted && known && d2r::imageBase == base && d2r::ImageGuardFailure() == nullptr, "the guard accepts the image and binds imageBase to exeBase");
	Check(g_installs == 4 && std::strcmp(list[0].report, "on") == 0, "the part whose uses resolved installs");
	Check(std::strcmp(list[3].report, "on") == 0 && d2r::sig::RecordOffsets.state == sigscan::State::Ok,
	      "RecordOffsets is Ok on the pinned game image with a D2RCore other than the cache's");
	Check(std::strcmp(list[1].report, "on") == 0, "a part without uses installs");
	Check(std::strcmp(g_ui[0].report, "on") == 0, "an engine=false part without uses installs too");
	Check(std::strcmp(list[2].report, "off: left out by core-maps-off.txt") == 0, "the off list is named core-maps-off.txt");
	// pd2r::Require reports the first entry that is not Ok
	char why[128] = "";
	Check(!pd2r::Require(why, sizeof(why), {&g_resolved, &g_unresolved}) && std::strstr(why, "ProbeUnresolved") != nullptr, "Require names the failing entry");
	Check(pd2r::Require(why, sizeof(why), {&g_resolved}), "Require passes when every entry resolved");

	// `entriesOk` keeps a part off when an entry it reaches is missing, and leaves the others alone.
	g_installs = 0;
	image_gate::InstallAll(list, count, &context, "core-maps", known, [](const char* kind, const char* name, char* report, size_t size) noexcept {
		return std::strcmp(kind, "part") != 0 || std::strcmp(name, "engineprobe") != 0 || pd2r::Require(report, size, {&g_unresolved});
	});
	Check(g_installs == 2 && std::strstr(list[1].report, "off: entry ProbeUnresolved") != nullptr && std::strcmp(list[0].report, "on") == 0,
	      "a part whose reached entry is missing stays off alone");

	// A cached row whose function another plugin hooked first is left out of the second Bind, so its signature is scanned.
	Check(image_gate::UnchangedRows().size() == std::size(image_gate::Rows), "every row stays while no cached bytes differ");
	d2r::sig::UnitHasState.state = sigscan::State::BytesChanged;
	const auto rows = image_gate::UnchangedRows();
	Check(rows.size() == std::size(image_gate::Rows) - 1 &&
	          std::none_of(rows.begin(), rows.end(), [](const sigscan::CacheRow& r) { return r.entry == &d2r::sig::UnitHasState; }),
	      "a row with different bytes is dropped");
	d2r::sig::UnitHasState.state = sigscan::State::NotFound;

	// Any loader 1.4.x is accepted by its version text; anything else refuses every part with the reason.
	std::printf("loader versions\n");
	for (const char* ok : {"1.4.0-beta", "1.4.2", "1.4", "v1.4.1"}) {
		image_gate::Bind(base, accept, ok);
		Check(image_gate::g_accepted, ok);
	}
	for (const char* bad : {"1.5.0", "1.3.1", "1.40.0", "", "2.4.0"}) {
		image_gate::Bind(base, accept, bad);
		image_gate::InstallAll(list, count, &context, "core-maps", false);
		bool unbound = d2r::api.getSkillRecord == nullptr;
		for (const sigscan::Entry* e : d2r::sig::Shared) {
			unbound = unbound && e->state != sigscan::State::Ok;
		}
		for (const sigscan::Entry* e : d2r::sig::Pd2r) {
			unbound = unbound && e->state != sigscan::State::Ok;
		}
		Check(unbound, "a refused loader version leaves no engine entry or api bound");
		Check(!image_gate::g_accepted && d2r::imageBase == 0 && std::strstr(list[0].report, "is not 1.4.x") != nullptr &&
		          std::strstr(list[0].report, bad) != nullptr,
		      bad[0] != 0 ? bad : "(empty)");
	}
	image_gate::Bind(base, accept, nullptr);
	Check(!image_gate::g_accepted, "an unavailable version is refused");

	std::printf("accepted image with the word image in the off list\n");
	writeOff("offprobe image\n");
	Check(!image_gate::Bind(base, accept, "1.4.0-beta") && !image_gate::g_accepted && d2r::imageBase == 0, "the word refuses an accepted image");
	g_installs = 0;
	image_gate::InstallAll(list, count, &context, "core-maps", false);
	Check(g_installs == 0 && AllOff(list, count), "every part is reported off for the image");

	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}

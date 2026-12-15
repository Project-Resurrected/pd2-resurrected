// Stopgap for D2RLoader 1.4's model-prep step (#2732): it prepares every mod model without a saved record and hangs once
// their textures pass about 3 GiB, which the 2.5D maps' do. An upstream request is pending; this part comes out once the
// loader fixes it. At plugin load (Phase 10, before the loader reads the records in Phase 11) it adds the mod's shipped
// records (tools/model_lod_records.py) to <game>/d2rloader/data/model_lod_records.json and refreshes stale ones (#2736).
// No hooks and no D2RCore writes; on any error it changes nothing and says why once.
#include "lod_records.h"
#include "part_registry.h"
#include "mod_resources.h"

#include "../common/lod_records.h"

#include <windows.h>
#include <io.h>

#include <cstdio>
#include <string>

namespace {

auto ReadAll(const std::wstring& path, std::string* text) -> bool {
	FILE* f = nullptr;
	if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || f == nullptr) {
		return false;
	}
	text->clear();
	char buf[65536];
	for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) {
		text->append(buf, n);
	}
	const bool ok = std::ferror(f) == 0;
	std::fclose(f);
	return ok;
}

}  // namespace

void InstallLodRecords(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	try {
		std::string shipped;
		if (!pd2::resources::Read(context, "data/hd/pd2r_model_lod_records.json", &shipped)) {
			std::snprintf(report, size, "off: no shipped LOD records");
			return;
		}
		wchar_t exe[MAX_PATH];
		const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
		std::wstring game(exe, n);
		if (n == 0 || n >= MAX_PATH || game.find_last_of(L'\\') == std::wstring::npos) {
			std::snprintf(report, size, "off: game folder unknown");
			return;
		}
		game.resize(game.find_last_of(L'\\'));
		const std::wstring path = game + L"\\d2rloader\\data\\model_lod_records.json";
		std::string root;
		if (!ReadAll(path, &root) && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
			std::snprintf(report, size, "off: %ls unreadable", path.c_str());
			return;
		}
		std::string merged;
		pd2::lod_records::Changes changes;
		switch (pd2::lod_records::Merge(root, shipped, &merged, &changes)) {
		case pd2::lod_records::Result::Current:
			std::snprintf(report, size, "records current (%ls)", path.c_str());
			return;
		case pd2::lod_records::Result::BadRoot:
			std::snprintf(report, size, "off: %ls has a format this does not read; left as is", path.c_str());
			return;
		case pd2::lod_records::Result::BadShipped:
			std::snprintf(report, size, "off: the shipped records have a format this does not read");
			return;
		case pd2::lod_records::Result::Merged:
			break;
		}
		CreateDirectoryW((game + L"\\d2rloader\\data").c_str(), nullptr);   // the loader makes it too; exists: no-op
		const std::wstring temp = path + L".pd2r.tmp";
		FILE* out = nullptr;
		if (_wfopen_s(&out, temp.c_str(), L"wb") != 0 || out == nullptr) {
			std::snprintf(report, size, "off: cannot write %ls", temp.c_str());
			return;
		}
		// on disk before the rename, so a crash never leaves a renamed but empty file
		const bool wrote = std::fwrite(merged.data(), 1, merged.size(), out) == merged.size() && std::fflush(out) == 0 &&
		                   FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(out)))) != 0;
		if (std::fclose(out) != 0 || !wrote ||
		    !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
			DeleteFileW(temp.c_str());
			std::snprintf(report, size, "off: write failed (%lu); %ls left as is", GetLastError(), path.c_str());
			return;
		}
		std::snprintf(report, size, "%zu records added, %zu replaced in %ls", changes.added, changes.replaced, path.c_str());
	} catch (...) {
		std::snprintf(report, size, "off: out of memory; records left as is");
	}
}

namespace {

parts::PartReg g_part(10, "lodrecords", InstallLodRecords);  // first: no game code, only a file the loader reads in Phase 11 (#2732)

}  // namespace

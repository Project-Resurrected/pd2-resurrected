#include "mod_resources.h"

#include <StormLib.h>

#include <chrono>
#include <cstdio>
#include <fstream>

namespace fs = std::filesystem;
namespace resources = pd2::resources;

int main() {
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const auto root = fs::temp_directory_path() / (L"pd2r-resources-\u03bb-" + std::to_wstring(stamp));
	const auto loose = root / L"mod";
	const auto content = loose / L"mod.mpq";
	const auto archive = root / L"mod.mpq";
	constexpr char Table[] = "data/global/excel/states.txt";
	constexpr char Art[] = "data/hd/global/ui/panel/pd2r/cosmetics_backdrop.sprite";
	constexpr char Tile[] = "data/global/tiles/pd2r25d/map.ds1";
	const std::string bytes = "state\r\n" + std::string(4096, 'x') + "\r\n";
	fs::create_directories((content / Table).parent_path());
	fs::create_directories((content / Art).parent_path());
	std::ofstream(content / Art) << "sprite";
	fs::create_directories((content / Tile).parent_path());
	fs::create_directories((loose / Table).parent_path());
	std::ofstream(content / Table, std::ios::binary) << bytes;
	std::ofstream(loose / Table) << "wrong";
	std::ofstream(content / Tile, std::ios::binary) << std::string_view("\0ds1", 4);
	std::ofstream(content / "modinfo.json") << "packed profile";
	std::ofstream(loose / "modinfo.json") << "loose profile";
	std::ofstream(root / "pd2r-lan-host.txt") << "external config";

	int failures = 0;
	const auto check = [&](const char* label, bool ok) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
		failures += !ok;
	};
	HANDLE mpq = nullptr;
	check("create v1 archive", SFileCreateArchive(archive.c_str(), MPQ_CREATE_LISTFILE | MPQ_CREATE_ATTRIBUTES, 16, &mpq));
	if (mpq != nullptr) {
		const auto add = [&](const char* name, const char* entry) {
			return SFileAddFileEx(mpq, (content / name).c_str(), entry, MPQ_FILE_COMPRESS, MPQ_COMPRESSION_ZLIB, 0);
		};
		check("add zlib inputs", add(Table, "data\\global\\excel\\states.txt") &&
		      add(Art, "data\\hd\\global\\ui\\panel\\pd2r\\cosmetics_backdrop.sprite") &&
		      add(Tile, "data\\global\\tiles\\pd2r25d\\map.ds1") && add("modinfo.json", "modinfo.json"));
		check("close archive", SFileCloseArchive(mpq));
	}

	D2RL::PluginContext context {};
	context.activeMod = "mod";
	std::string text;
	for (const auto& source : {loose, content, archive}) {
		context.modDirectory = source.c_str();
		const resources::Reader reader(&context);
		check("table bytes match", reader.Read(Table, &text) && text == bytes);
		check("size limit enforced", !reader.Read(Table, &text, 16));
		check("Cosmetics art is available", reader.Contains(Art));
		check("DS1 exists without reading its payload", reader.Contains(Tile));
		check("missing paths fail", !reader.Contains("missing") && !reader.Read("missing", &text));
		check("correct save profile metadata", reader.Read("modinfo.json", &text) &&
		      text == (source == loose ? "loose profile" : "packed profile"));
		check("user config directory is on disk", resources::SidecarDirectory(&context) == (source == archive ? root : source));
		check("user config stays outside the resource source", !reader.Contains("pd2r-lan-host.txt"));
	}
	fs::remove_all(root);
	return failures != 0;
}

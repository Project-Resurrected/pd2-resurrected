// core-rules, core-events, core-ui: these plugins and d2rl-buffhud read the active mod from its loose folder or MPQ.
#include "mod_resources.h"

#include "log.h"

#include <StormLib.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <utility>

namespace pd2::resources {
namespace {

auto Source(const D2RL::PluginContext* context) -> std::filesystem::path {
	return context->modDirectory != nullptr ? context->modDirectory : L"";
}

auto IsPacked(const std::filesystem::path& source) -> bool {
	std::error_code error;
	return std::filesystem::is_regular_file(source, error);
}

auto ArchiveName(std::string_view name) -> std::string {
	std::string path(name);
	std::ranges::replace(path, '/', '\\');
	return path;
}

auto ReadLoose(std::ifstream& file, std::string* text, size_t limit) -> bool {
	const auto size = file.tellg();
	if (size < 0 || static_cast<size_t>(size) > limit) {
		return false;
	}
	std::string content(static_cast<size_t>(size), '\0');
	if (!file.seekg(0) || !file.read(content.data(), static_cast<std::streamsize>(content.size()))) {
		return false;
	}
	*text = std::move(content);
	return true;
}

}  // namespace

Reader::Reader(const D2RL::PluginContext* context) : source_(Source(context)), packed_(IsPacked(source_)) {
	if (packed_) {
		SFileOpenArchive(source_.c_str(), 0, MPQ_OPEN_READ_ONLY | MPQ_OPEN_NO_LISTFILE | MPQ_OPEN_NO_ATTRIBUTES, &archive_);
	} else if (!source_.empty() && context->activeMod != nullptr && context->activeMod[0] != '\0') {
		nested_ = source_ / (std::string(context->activeMod) + ".mpq");
	}
}

Reader::~Reader() {
	if (archive_ != nullptr) {
		SFileCloseArchive(archive_);
	}
}

auto Reader::Read(std::string_view name, std::string* text, size_t limit) const -> bool {
	if (!packed_) {
		if (source_.empty()) {
			return false;
		}
		const auto primary = source_ / name;
		// The loose install's top-level metadata lives beside the .mpq folder.
		const bool rootFirst = name == "modinfo.json";
		const auto mode = std::ios::binary | std::ios::ate;
		std::ifstream file;
		if (rootFirst || nested_.empty()) {
			file.open(primary, mode);
		} else {
			file.open(nested_ / name, mode);
		}
		if (!file.is_open() && !nested_.empty()) {
			file.open(rootFirst ? nested_ / name : primary, mode);
		}
		return ReadLoose(file, text, limit);
	}

	HANDLE raw = nullptr;
	if (archive_ == nullptr || !SFileOpenFileEx(archive_, ArchiveName(name).c_str(), SFILE_OPEN_FROM_MPQ, &raw)) {
		return false;
	}
	const std::unique_ptr<void, decltype(&SFileCloseFile)> file(raw, SFileCloseFile);
	DWORD high = 0;
	const DWORD size = SFileGetFileSize(file.get(), &high);
	if (high != 0 || size == SFILE_INVALID_SIZE || size > limit) {
		return false;
	}
	std::string content(size, '\0');
	DWORD read = 0;
	if (size != 0 && (!SFileReadFile(file.get(), content.data(), size, &read, nullptr) || read != size)) {
		return false;
	}
	*text = std::move(content);
	return true;
}

auto Reader::Contains(std::string_view name) const -> bool {
	if (packed_) {
		return archive_ != nullptr && SFileHasFile(archive_, ArchiveName(name).c_str());
	}
	return (!nested_.empty() && std::ifstream(nested_ / name, std::ios::binary).is_open()) ||
	       (!source_.empty() && std::ifstream(source_ / name, std::ios::binary).is_open());
}

auto SidecarDirectory(const D2RL::PluginContext* context) -> std::filesystem::path {
	const auto source = Source(context);
	return IsPacked(source) ? source.parent_path() : source;
}

auto Read(const D2RL::PluginContext* context, std::string_view name, std::string* text, size_t limit) noexcept -> bool {
	try {
		if (!name.empty() && Reader(context).Read(name, text, limit)) {
			return true;
		}
	} catch (...) {
	}
	plog::Warn("mod resource: missing or unreadable %.*s in %ls", static_cast<int>(name.size()), name.data(),
	           context->modDirectory != nullptr ? context->modDirectory : L"(no active mod)");
	return false;
}

}  // namespace pd2::resources

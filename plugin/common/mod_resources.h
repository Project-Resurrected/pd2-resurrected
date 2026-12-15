// core-rules, core-events, core-ui: these plugins and d2rl-buffhud read the active mod from its loose folder or MPQ.
#pragma once

#include <D2RLPlugin/context.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace pd2::resources {

inline constexpr size_t MetadataLimit = 64 * 1024 * 1024;

// Names are relative to the mod's content root, with the same spelling as in the MPQ.
class Reader {
public:
	explicit Reader(const D2RL::PluginContext* context);
	~Reader();
	Reader(const Reader&) = delete;
	auto operator=(const Reader&) -> Reader& = delete;

	auto Read(std::string_view name, std::string* text, size_t limit = MetadataLimit) const -> bool;
	auto Contains(std::string_view name) const -> bool;

private:
	std::filesystem::path source_;
	std::filesystem::path nested_;
	void* archive_ = nullptr;
	bool packed_ = false;
};

// User files live in the mod folder, or beside its archive in a packed install.
auto SidecarDirectory(const D2RL::PluginContext* context) -> std::filesystem::path;

// Reads shipped metadata and logs the missing or unreadable path once per call.
auto Read(const D2RL::PluginContext* context, std::string_view name, std::string* text,
          size_t limit = MetadataLimit) noexcept -> bool;

}  // namespace pd2::resources

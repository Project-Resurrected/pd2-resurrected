// core-ui: when the banner of an important notice (#3597) shows and hides. whisper.cpp applies it to the PD2RBanner group
// of hudmessagepanelhd.json.
#pragma once

#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace pd2::whisper {

class Banner {
public:
	using Time = std::chrono::steady_clock::time_point;
	static constexpr std::chrono::seconds Shows {6};

	struct Notice {
		std::string text;  // empty: hide the banner
		bool urgent = false;
	};

	void Push(Notice notice) {
		std::lock_guard lock(lock_);
		if (waiting_.size() >= 4) waiting_.pop_front();
		waiting_.push_back(std::move(notice));
	}
	void Clear() {  // left the game: one still on screen is hidden at the next chance
		std::lock_guard lock(lock_);
		waiting_.clear();
		until_ = {};
	}
	auto Due(Time now) -> bool {
		std::lock_guard lock(lock_);
		return DueLocked(now);
	}
	// What to show from now on. Nothing: leave the banner as it is.
	auto Next(Time now) -> std::optional<Notice> {
		std::lock_guard lock(lock_);
		if (!DueLocked(now)) return {};
		Notice notice;
		if (!waiting_.empty()) {
			notice = std::move(waiting_.front());
			waiting_.pop_front();
			until_ = now + Shows;
		}
		shown_ = !notice.text.empty();
		return notice;
	}

private:
	auto DueLocked(Time now) const -> bool { return shown_ ? now >= until_ : !waiting_.empty(); }
	std::mutex lock_;
	std::deque<Notice> waiting_;
	Time until_ {};
	bool shown_ = false;
};

}  // namespace pd2::whisper

// core-ui: the small line an important notice (#3597) shows at the top of the screen (#3599): its text and its fade.
// whisper.cpp applies it to the PD2RToast text boxes of hudlevelnameshd.json.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace pd2::whisper {

constexpr size_t ToastChars = 56;  // ordinary letters fit the box with room to spare; it cuts wider ones itself

// One short line: a longer text ends at a word, with an ellipsis. The chat line has all of it.
inline auto Short(std::string_view text) -> std::string {
	size_t chars = 0, room = 0;
	for (size_t i = 0; i < text.size(); ++i) {
		if ((static_cast<uint8_t>(text[i]) & 0xc0) == 0x80) continue;
		if (chars++ == ToastChars - 3) room = i;
	}
	if (chars <= ToastChars) return std::string(text);
	const size_t space = text.rfind(' ', room);
	std::string out(text.substr(0, space == std::string_view::npos || space < room / 2 ? room : space));
	while (!out.empty() && std::string_view(" .,;:").find(out.back()) != std::string_view::npos) out.pop_back();
	return out + "...";
}

class Toast {
public:
	using Time = std::chrono::steady_clock::time_point;
	static constexpr float In = 0.35f, Out = 0.65f, Total = 4.0f;  // seconds

	struct Frame {
		std::string text;  // only on a toast's first frame
		bool urgent = false, last = false;
		float alpha = 0;
	};

	void Push(std::string_view text, bool urgent) {
		std::lock_guard lock(lock_);
		if (waiting_.size() >= 4) waiting_.pop_front();
		waiting_.emplace_back(Short(text), urgent);
	}
	void Clear() {  // left the game: the next frame is the last one
		std::lock_guard lock(lock_);
		waiting_.clear();
		start_ = {};
	}
	// What to draw now. Nothing: no toast.
	auto Tick(Time now) -> std::optional<Frame> {
		std::lock_guard lock(lock_);
		Frame frame;
		if (!shown_) {
			if (waiting_.empty()) return {};
			std::tie(frame.text, urgent_) = std::move(waiting_.front());
			waiting_.pop_front();
			start_ = now;
			shown_ = true;
		}
		const float age = std::chrono::duration<float>(now - start_).count();
		const float t = std::clamp(std::min(age / In, (Total - age) / Out), 0.0f, 1.0f);
		frame.alpha = t * t * (3 - 2 * t);
		frame.urgent = urgent_;
		frame.last = age >= Total;
		shown_ = !frame.last;
		return frame;
	}

private:
	std::mutex lock_;
	std::deque<std::pair<std::string, bool>> waiting_;
	Time start_ {};
	bool shown_ = false, urgent_ = false;
};

}  // namespace pd2::whisper

// core-rules, core-ui: the client end of the launcher's per-launch local pipes, for verified presentation (#3540) and
// account whispers (#3567). Blocking, so only a plugin's own worker thread calls it, never the game or UI thread.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cwchar>
#include <iterator>
#include <string_view>

namespace pd2::pipe {

constexpr DWORD Timeout = 2000;  // per read or write: a stuck launcher delays only the worker

// "<prefix><16 to 64 of [A-Za-z0-9_-]>" as \\.\pipe\...; false for any other name.
inline auto Path(std::string_view name, std::string_view prefix, wchar_t (&out)[128]) noexcept -> bool {
	if (!name.starts_with(prefix)) return false;
	const std::string_view token = name.substr(prefix.size());
	if (token.size() < 16 || token.size() > 64) return false;
	for (const char c : token)
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
	return std::swprintf(out, std::size(out), L"\\\\.\\pipe\\%.*hs", static_cast<int>(name.size()), name.data()) > 0;
}

// One request, one reply, then close; the reply's size, 0 when it failed. *gone: the pipe no longer exists, and a
// per-launch name never comes back. Identification-level impersonation only: the launcher learns who calls.
inline auto Call(const wchar_t* path, const char* request, DWORD size, char* reply, DWORD cap, bool* gone = nullptr) noexcept
    -> DWORD {
	if (gone) *gone = false;
	HANDLE pipe = INVALID_HANDLE_VALUE;
	for (int attempt = 0; attempt < 2 && pipe == INVALID_HANDLE_VALUE; ++attempt) {
		pipe = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
		                   FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
		if (pipe != INVALID_HANDLE_VALUE) break;
		const DWORD error = GetLastError();
		if (gone) *gone = error == ERROR_FILE_NOT_FOUND;
		if (error != ERROR_PIPE_BUSY || !WaitNamedPipeW(path, 500)) return 0;
	}
	if (pipe == INVALID_HANDLE_VALUE) return 0;
	DWORD got = 0, sent = 0;
	OVERLAPPED io {};
	io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	DWORD mode = PIPE_READMODE_MESSAGE;
	const auto finish = [&](BOOL started, DWORD& n) {
		if (!started && GetLastError() != ERROR_IO_PENDING) return false;
		if (WaitForSingleObject(io.hEvent, Timeout) != WAIT_OBJECT_0) {
			CancelIoEx(pipe, &io);
			GetOverlappedResult(pipe, &io, &n, TRUE);
			return false;
		}
		return GetOverlappedResult(pipe, &io, &n, FALSE) != FALSE;  // ERROR_MORE_DATA (an oversized reply) fails here
	};
	if (io.hEvent && SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) &&
	    finish(WriteFile(pipe, request, size, nullptr, &io), sent) && sent == size) {
		ResetEvent(io.hEvent);
		if (!finish(ReadFile(pipe, reply, cap, nullptr, &io), got)) got = 0;
	}
	if (io.hEvent) CloseHandle(io.hEvent);
	CloseHandle(pipe);
	return got;
}

}  // namespace pd2::pipe

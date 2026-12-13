#include "bb_diagnostics.hpp"
#include "bb_ios.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <unistd.h>

namespace bb::diag {
namespace {
#ifdef BB_IOS_WINDOW
constexpr auto platform = "iOS";
#else
constexpr auto platform = "Linux";
#endif
#ifndef BB_DIAG_BUILD
#define BB_DIAG_BUILD 0
#endif

constexpr const char *events[] = {
	"app_start", "data_ready", "data_failed", "match_requested", "load_requested", "session_ready",
	"session_failed", "players_ready", "read_start", "read_ok", "read_failed", "first_hud", "game_entered",
	"first_camera", "camera_missing", "load_timeout", "load_aborted", "simulation_error",
	"simulation_range_error", "server_stopped", "connection_stopped", "save_start", "save_ok", "save_failed",
	"app_error"
};
static_assert(std::size(events) == count);
enum Mode : uint8_t { app, offline, online };
constexpr const char *modes[] = {"app", "offline", "online"};

// The private rolling history is at most 2 KiB, including before a restart.
// Export always regenerates text from these fixed fields, never from log.txt.
struct Entry {
	int64_t time_ms;
	uint32_t build;
	uint8_t mode, slot, event, tag;
};
static_assert(sizeof(Entry) == 16);
constexpr uint8_t format_tag = 0xd1;
std::array<Entry, capacity> history{};
size_t used = 0;
std::mutex mutex;
std::string journal, report;
Mode mode = app;
uint8_t active_slot = 0;
bool first_move = false;

// One small, closed write per milestone, never a per-frame stream. A partial
// write must not clobber a previous usable journal or exported report.
bool publish(const std::string &path, const void *data, size_t length) {
	std::string temp = path + ".XXXXXX";
	int fd = ::mkstemp(temp.data());
	if (fd < 0) return false;
	bool ok = ::write(fd, data, length) == ssize_t(length);
	if (::close(fd) != 0) ok = false;
	if (ok && ::rename(temp.c_str(), path.c_str()) == 0) return true;
	::unlink(temp.c_str());
	return false;
}

void append(Event event, int slot) {
	using namespace std::chrono;
	if (report.empty() || event >= count || slot < 0 || slot > max_save_slots) return;
	if (used == capacity) {
		std::move(history.begin()+1, history.end(), history.begin());
		--used;
	}
	history[used++] = {duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count(),
	                    BB_DIAG_BUILD, mode, uint8_t(slot), event, format_tag};
	publish(journal, history.data(), used * sizeof(Entry));
}
} // namespace

// Diagnostics are best effort: storage failure must never prevent app startup,
// loading a match or saving one.
void open(const std::string &history_dir, const std::string &documents) noexcept try {
	std::lock_guard<std::mutex> lock(mutex);
	used = active_slot = 0;
	mode = app;
	first_move = false;
	report.clear();
	if (history_dir.empty() || documents.empty()) return;
	journal = history_dir + "/.deche-history-v1";
	report = documents + "/DeChe-diagnostics.txt";
	std::ifstream in(journal, std::ios::binary);
	Entry entry{};
	while (used < capacity && in.read(reinterpret_cast<char *>(&entry), sizeof entry)) {
		if (entry.tag == format_tag && entry.time_ms > 0 && entry.time_ms < 4102444800000LL &&
		    entry.mode <= online && entry.slot <= max_save_slots && entry.event < count)
			history[used++] = entry;
	}
	append(app_start, 0);
} catch (...) {}

void begin(bool is_online, int slot) noexcept try {
	std::lock_guard<std::mutex> lock(mutex);
	mode = is_online ? online : offline;
	active_slot = slot >= 1 && slot <= max_save_slots ? uint8_t(slot) : 0;
	first_move = true;
	append(active_slot ? load_requested : match_requested, active_slot);
} catch (...) {}

void record(Event event, int slot) noexcept try {
	std::lock_guard<std::mutex> lock(mutex);
	if (event == first_camera || event == camera_missing) {
		if (!first_move) return;
		first_move = false;
	}
	append(event, slot ? slot : active_slot);
} catch (...) {}

bool export_log() noexcept try {
	std::lock_guard<std::mutex> lock(mutex);
	if (report.empty() || !used) return false;
	std::string text = std::string("DeChe diagnostics v1 | UTC | platform=") + platform + "\n";
	for (size_t i = 0; i < used; ++i) {
		const auto &e = history[i];
		const time_t seconds = e.time_ms / 1000;
		std::tm stamp{};
		if (!gmtime_r(&seconds, &stamp)) return false;
		char line[144];
		int n = std::snprintf(line, sizeof line,
		    "%04d-%02d-%02dT%02d:%02d:%02d.%03uZ build=%u mode=%s slot=%u event=%s\n",
		    stamp.tm_year+1900, stamp.tm_mon+1, stamp.tm_mday, stamp.tm_hour, stamp.tm_min,
		    stamp.tm_sec, unsigned(e.time_ms % 1000), unsigned(e.build), modes[e.mode],
		    unsigned(e.slot), events[e.event]);
		if (n < 0 || size_t(n) >= sizeof line) return false;
		text.append(line, size_t(n));
	}
	return publish(report, text.data(), text.size());
} catch (...) { return false; }

} // namespace bb::diag

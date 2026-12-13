#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace bb::diag {

// Closed event vocabulary. Never pass chat, exceptions, filenames, identifiers,
// addresses or other user-controlled text into the diagnostic stream.
enum Event : uint8_t {
	app_start, data_ready, data_failed, match_requested, load_requested, session_ready,
	session_failed, players_ready, read_start, read_ok, read_failed, first_hud, game_entered,
	first_camera, camera_missing, load_timeout, load_aborted, simulation_error,
	simulation_range_error, server_stopped, connection_stopped, save_start, save_ok, save_failed,
	app_error, count
};
constexpr std::size_t capacity = 128;

// Only paths used to access our own journal/export; never stored in a record.
void open(const std::string &history_dir, const std::string &documents) noexcept;
void begin(bool online, int load_slot) noexcept;
void record(Event event, int save_slot = 0) noexcept;
bool export_log() noexcept;

} // namespace bb::diag

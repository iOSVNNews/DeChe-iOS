#pragma once

#include <functional>
#include <string>
#include <sys/stat.h>

namespace bb {

enum class SaveResult {
	cancelled, ready, imported, deleted, invalid, online, too_large,
	read_error, write_error, same_file, confirm, changed
};

// Captures precisely the displayed offline slot, including the legacy filename.
// Never delete or replace a different file if the slot changed during a dialog.
class SaveTarget {
	friend class ImportedSave;
	int slot;
	std::string path;
	struct stat file{};
	bool current() const;
public:
	explicit SaveTarget(int number);
	bool occupied() const { return S_ISREG(file.st_mode); }
	SaveResult remove(bool confirmed) const;
};

class ImportedSave {
	std::string bytes;
	struct stat source{};
public:
	static constexpr size_t max_size = 16 * 1024 * 1024;
	SaveResult result = SaveResult::cancelled;
	ImportedSave() = default;
	explicit ImportedSave(SaveResult status) : result(status) {}
	static ImportedSave read(const std::string &path);
	SaveResult install(const SaveTarget &target, bool confirmed = false) const;
};

// The callback is delivered on the main thread; no file is installed here.
using PickCompletion = std::function<void(ImportedSave)>;
void choose_offline_save(PickCompletion finished);

} // namespace bb

#include "bb_save_files.hpp"
#include "bb_ios.h"
#include "../../engine/game/src/server.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <strings.h>
#include <unistd.h>

namespace bb {
namespace {

bool same_file(const struct stat &a, const struct stat &b) {
	return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

bool same_revision(const struct stat &a, const struct stat &b) {
#ifdef __APPLE__
	const auto at = a.st_mtimespec, bt = b.st_mtimespec;
#else
	const auto at = a.st_mtim, bt = b.st_mtim;
#endif
	return same_file(a, b) && a.st_size == b.st_size &&
	       at.tv_sec == bt.tv_sec && at.tv_nsec == bt.tv_nsec;
}

bool online_file(const std::string &path) {
	char magic[4]{};
	std::ifstream in(path, std::ios::binary);
	return in.read(magic, 4) && std::memcmp(magic, "DCO1", 4) == 0;
}

} // namespace

SaveTarget::SaveTarget(int number) : slot(number) {
	if (number < 1 || number > max_save_slots) return;
	path = save_game_path(number, true);
	if (::lstat(path.c_str(), &file) == 0) {
		if (!S_ISREG(file.st_mode)) path.clear();
	} else if (errno != ENOENT) path.clear();
}

bool SaveTarget::current() const {
	if (path.empty() || path != save_game_path(slot, true)) return false;
	struct stat now{};
	if (::lstat(path.c_str(), &now) != 0) return !occupied() && errno == ENOENT;
	return occupied() && S_ISREG(now.st_mode) && same_revision(file, now);
}

SaveResult SaveTarget::remove(bool confirmed) const {
	if (!confirmed) return SaveResult::confirm;
	if (!occupied() || !current()) return SaveResult::changed;
	if (online_file(path)) return SaveResult::online;
	return ::unlink(path.c_str()) == 0 ? SaveResult::deleted : SaveResult::write_error;
}

ImportedSave ImportedSave::read(const std::string &path) {
	if (path.size() < 6 || ::strcasecmp(path.c_str() + path.size() - 6, ".deche"))
		return ImportedSave(SaveResult::invalid);
	ImportedSave save;
	if (::stat(path.c_str(), &save.source) != 0 || !S_ISREG(save.source.st_mode))
		return ImportedSave(SaveResult::read_error);
	if (save.source.st_size > off_t(max_size)) return ImportedSave(SaveResult::too_large);
	if (save.source.st_size < 8) return ImportedSave(SaveResult::invalid);
	try {
		std::ifstream in(path, std::ios::binary);
		save.bytes.resize(size_t(save.source.st_size));
		if (!in.read(save.bytes.data(), save.source.st_size) || in.peek() != std::char_traits<char>::eof() || in.bad())
			return ImportedSave(SaveResult::read_error);
		if (!save.bytes.compare(0, 4, "DCO1")) return ImportedSave(SaveResult::online);
		if (save.bytes.compare(0, 4, "DCH1") || !aoe::World::valid_offline_save(save.bytes))
			return ImportedSave(SaveResult::invalid);
	} catch (const std::exception &) { return ImportedSave(SaveResult::invalid); }
	save.result = SaveResult::ready;
	return save;
}

SaveResult ImportedSave::install(const SaveTarget &target, bool confirmed) const {
	if (result != SaveResult::ready || bytes.empty()) return SaveResult::invalid;
	if (!target.current()) return SaveResult::changed;
	if (target.occupied()) {
		if (same_file(source, target.file)) return SaveResult::same_file;
		if (online_file(target.path)) return SaveResult::online;
		if (!confirmed) return SaveResult::confirm;
	}
	// Stage in the destination directory. Publish an empty slot with a
	// no-replace link; only an explicit overwrite can use atomic rename.
	std::string tmp = target.path + ".import-XXXXXX";
	int fd = ::mkstemp(tmp.data());
	if (fd < 0) return SaveResult::write_error;
	size_t written = 0;
	while (written < bytes.size()) {
		ssize_t n = ::write(fd, bytes.data() + written, bytes.size() - written);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		written += size_t(n);
	}
	bool ok = written == bytes.size() && ::fsync(fd) == 0;
	if (::close(fd) != 0) ok = false;
	SaveResult status = SaveResult::write_error;
	if (ok) {
		if (!target.current()) status = SaveResult::changed;
		else if (target.occupied()) {
			if (::rename(tmp.c_str(), target.path.c_str()) == 0) return SaveResult::imported;
		} else if (::link(tmp.c_str(), target.path.c_str()) == 0) status = SaveResult::imported;
		else if (errno == EEXIST) status = SaveResult::changed;
	}
	::unlink(tmp.c_str()); // Only our temporary name, never the selected original.
	return status;
}

#ifndef BB_IOS_WINDOW
void choose_offline_save(PickCompletion finished) {
	// The Linux test harness has no UIKit. Only read this explicit staging
	// name after the Import button has been pressed; do not scan Documents.
	finished(ImportedSave::read(documents() + "/Import.deche"));
}
#endif

} // namespace bb

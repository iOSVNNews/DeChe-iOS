#include "bb_ios.h"

#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <stdexcept>
#include <vector>

namespace bb {
#ifndef BB_DATA_VERSION
#define BB_DATA_VERSION "local-development"
#endif
namespace fs = std::filesystem;
namespace {
bool imported = false;
std::string status;

bool has_file(const fs::path &dir, const std::string &wanted) {
	if (!fs::is_directory(dir)) return false;
	for (const auto &entry : fs::directory_iterator(dir)) {
		std::string name = entry.path().filename().string();
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		if (name == wanted) return true;
	}
	return false;
}

bool game_folder(const fs::path &dir) {
	return has_file(dir, "language.dll") && has_file(dir / "data", "interfac.drs") &&
	       (has_file(dir / "data", "graphics.drs") || has_file(dir / "data", "graphic.drs"));
}

bool contains_game(const fs::path &dir, int depth) {
	if (game_folder(dir)) return true;
	if (!depth || !fs::is_directory(dir)) return false;
	for (const auto &entry : fs::directory_iterator(dir)) {
		if (!entry.is_directory() || entry.is_symlink() || entry.path().filename().string()[0] == '.') continue;
		if (contains_game(entry.path(), depth - 1)) return true;
	}
	return false;
}
} // namespace

const std::string &data_import_status() { return status; }

bool extract_game_zip(const std::string &input, const std::string &output, std::string &error) {
	fs::path destination(output), stage(output + ".importing"), backup(output + ".previous");
	mz_zip_archive zip{};
	if (!mz_zip_reader_init_file(&zip, input.c_str(), 0)) { error = "Cannot open game data ZIP"; return false; }
	bool success = false;
	try {
		fs::remove_all(stage);
		fs::create_directories(stage);
		if (fs::is_symlink(destination)) throw std::runtime_error("Game data destination must not be a symbolic link");
		// Retain custom scenarios and other files that are not replaced by a pack upgrade.
		if (fs::is_directory(destination)) fs::copy(destination, stage,
			fs::copy_options::recursive | fs::copy_options::overwrite_existing | fs::copy_options::skip_symlinks);
		unsigned count = mz_zip_reader_get_num_files(&zip);
		if (!count || count > 20000) throw std::runtime_error("Invalid ZIP file count");
		uint64_t total = 0;
		for (unsigned i = 0; i < count; ++i) {
			mz_zip_archive_file_stat entry{};
			if (!mz_zip_reader_file_stat(&zip, i, &entry)) throw std::runtime_error("Invalid ZIP entry");
			std::string name(entry.m_filename);
			std::replace(name.begin(), name.end(), '\\', '/');
			if (name.empty() || name[0] == '/' || name.find(':') != std::string::npos)
				throw std::runtime_error("Unsafe ZIP path");
			for (const auto &part : fs::path(name)) {
				if (part == ".." || part == ".") throw std::runtime_error("Unsafe ZIP path");
			}
			fs::path target = stage / name;
			if (mz_zip_reader_is_file_a_directory(&zip, i)) { fs::create_directories(target); continue; }
			total += entry.m_uncomp_size;
			if (entry.m_uncomp_size > 128ull * 1024 * 1024 || total > 512ull * 1024 * 1024)
				throw std::runtime_error("Game data ZIP is too large");
			std::vector<unsigned char> bytes((size_t)entry.m_uncomp_size);
			bool extracted = mz_zip_reader_extract_to_mem(&zip, i, bytes.data(), bytes.size(), 0);
			if (!extracted || mz_crc32(MZ_CRC32_INIT, bytes.data(), bytes.size()) != entry.m_crc32)
				throw std::runtime_error("Game data ZIP failed its CRC check");
			fs::create_directories(target.parent_path());
			FILE *file = fopen(target.string().c_str(), "wb");
			if (!file) throw std::runtime_error("Cannot write game data; check free storage");
			size_t written = fwrite(bytes.data(), 1, bytes.size(), file);
			int closed = fclose(file);
			if (written != bytes.size() || closed) throw std::runtime_error("Cannot finish writing game data");
		}
		if (!contains_game(stage, 1)) throw std::runtime_error("ZIP is missing language.dll or data/Interfac.drs and graphics.drs");
		fs::remove_all(backup);
		bool old = fs::exists(destination);
		if (old) fs::rename(destination, backup);
		try { fs::rename(stage, destination); }
		catch (...) { if (old) fs::rename(backup, destination); throw; }
		fs::remove_all(backup);
		success = true;
	} catch (const std::exception &e) { error = e.what(); }
	mz_zip_reader_end(&zip);
	std::error_code ignored;
	fs::remove_all(stage, ignored);
	return success;
}

void import_game_data(bool force) {
	if (imported && !force) return;
	imported = true;
	try {
		fs::path docs(documents());
		fs::create_directories(docs);
		fs::path bundled_dir = docs / "DeChe-data";
		std::string installed_version;
		std::ifstream(bundled_dir / ".bundle-version") >> installed_version;
		bool upgrade = fs::is_directory(bundled_dir) && installed_version != BB_DATA_VERSION;
		char *base = SDL_GetBasePath();
		fs::path bundled = fs::path(base ? base : ".") / "DeChe-data.zip";
		SDL_free(base);
		bool install_bundle = fs::is_regular_file(bundled) && (upgrade || !contains_game(docs, 2));
		if (install_bundle) fs::copy_file(bundled, docs / "DeChe-data.zip", fs::copy_options::overwrite_existing);
		std::vector<fs::path> archives;
		for (const auto &entry : fs::directory_iterator(docs)) {
			std::string ext = entry.path().extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
			if (entry.is_regular_file() && ext == ".zip") archives.push_back(entry.path());
		}
		for (const fs::path &archive : archives) {
			std::string error;
			fs::path output = docs / archive.stem();
			if (!extract_game_zip(archive.string(), output.string(), error)) {
				status = archive.filename().string() + ": " + error;
				printf("[data] %s\n", status.c_str());
				continue;
			}
			fs::remove(archive);
			if (install_bundle && archive.filename() == "DeChe-data.zip") {
				std::ofstream marker(output / ".bundle-version");
				marker << BB_DATA_VERSION;
			}
			status = "Game data is ready";
			printf("[data] installed %s\n", output.string().c_str());
		}
	} catch (const std::exception &e) { status = e.what(); printf("[data] %s\n", status.c_str()); }
}

} // namespace bb

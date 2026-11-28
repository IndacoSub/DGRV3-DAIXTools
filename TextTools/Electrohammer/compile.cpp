// Team DAIX, 2026
// ELECTROHAMMER — STX/SPC COMPILER
//
// The majority of this code was written between 2020 and 2022
//
// This module converts selected script files to STX data and inserts the
// compiled entries into their target SPC archives, using bounded worker
// threads and the configured STX/SPC tools.

#include "compile.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstddef>
#include <exception>
#include <thread>
#include <unordered_map>

namespace Compiler {
	constexpr std::size_t max_workers = 4;

	namespace {
		std::string Lowercase(std::string value) {
			std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return value;
		}

		std::optional<std::filesystem::path> FindSpcArchive(std::filesystem::path const& directory, std::string const& filename) {
			std::filesystem::path const requested = directory / filename;
			if (std::filesystem::is_regular_file(requested)) return requested;

			std::error_code error;
			std::filesystem::directory_iterator current(directory, error);
			if (error) {
				LOG("ERROR: Cannot inspect SPC directory: " + directory.string() + ": " + error.message(), HERE, "Electrohammer");
				return std::nullopt;
			}

			std::string const folded_filename = Lowercase(std::filesystem::path(filename).filename().string());
			std::optional<std::filesystem::path> match;
			for (std::filesystem::directory_iterator end; current != end; current.increment(error)) {
				if (error) {
					LOG("ERROR: Cannot enumerate SPC directory: " + directory.string() + ": " + error.message(), HERE, "Electrohammer");
					return std::nullopt;
				}
				if (!current->is_regular_file(error)) {
					if (error) {
						LOG("ERROR: Cannot inspect file in SPC directory: " + error.message(), HERE, "Electrohammer");
						return std::nullopt;
				}
					continue;
				}
				if (Lowercase(current->path().filename().string()) != folded_filename) continue;
				if (match) {
					LOG("ERROR: Multiple SPC files match the target name, ignoring letter case: " + filename, HERE, "Electrohammer");
					return std::nullopt;
				}
				match = current->path();
			}
			if (error) {
				LOG("ERROR: Cannot enumerate SPC directory: " + directory.string() + ": " + error.message(), HERE, "Electrohammer");
				return std::nullopt;
			}
			if (!match) LOG("ERROR: Target SPC file is missing: " + requested.string(), HERE, "Electrohammer");
			return match;
		}
	}

	std::size_t WorkerCount(std::size_t const item_count) {
		if (item_count == 0) return 0;
		unsigned int const available = std::thread::hardware_concurrency();
		std::size_t const requested = available == 0 ? 1 : static_cast<std::size_t>(available);
		return std::min({ item_count, requested, max_workers });
	}

	template<typename Work>
	bool RunBounded(std::size_t const item_count, Work work) {
		std::atomic<std::size_t> next{ 0 };
		std::atomic_bool succeeded{ true };
		std::vector<std::jthread> workers;
		std::size_t const worker_count = WorkerCount(item_count);
		workers.reserve(worker_count);
		for (std::size_t worker = 0; worker < worker_count; ++worker) {
			workers.emplace_back([&]() {
				while (succeeded.load()) {
					std::size_t const index = next.fetch_add(1);
					if (index >= item_count) break;
					try {
						if (!work(index)) succeeded.store(false);
					}
					catch (std::exception const& error) {
						LOG(std::string("ERROR: Compilation worker failed: ") + error.what(), HERE, "Electrohammer");
						succeeded.store(false);
					}
					catch (...) {
						LOG("ERROR: Compilation worker failed with an unknown error.", HERE, "Electrohammer");
						succeeded.store(false);
					}
				}
			});
		}
		for (auto& worker : workers) worker.join();
		return succeeded.load();
	}

	std::optional<std::string> CalculateStx(std::string const& txt, std::filesystem::path const& where) {
#ifdef _WIN32
		std::string const ext = ".exe";
#else
		std::string const ext = "";
#endif
		std::filesystem::path const input(txt);
		if (!std::filesystem::is_regular_file(input)) {
			LOG("ERROR: STX input is missing: " + input.string(), HERE, "Electrohammer");
			return std::nullopt;
		}
		std::filesystem::path const tool = where / ("StxTool" + ext);
		if (!std::filesystem::is_regular_file(tool)) {
			LOG("ERROR: StxTool is missing: " + tool.string(), HERE, "Electrohammer");
			return std::nullopt;
		}
		std::filesystem::path output = input;
		output.replace_extension(".stx");
		std::error_code remove_error;
		std::filesystem::remove(output, remove_error);
		std::string const command = "\"" + tool.string() + "\" \"" + input.string() + "\"";
		if (Common::executeBatch(command.c_str(), tool.parent_path()) != 0 || !std::filesystem::is_regular_file(output)) {
			LOG("ERROR: StxTool failed to produce " + output.string(), HERE, "Electrohammer");
			return std::nullopt;
		}
		return output.string();
	}

	bool CalculateSpc(std::string const& stx, std::filesystem::path const& program, std::filesystem::path const& where, std::string const& file_to_insert) {
#ifdef _WIN32
		std::string const ext = ".exe";
#else
		std::string const ext = "";
#endif
		std::filesystem::path const tool = program / ("SpcTool" + ext);
		std::filesystem::path const stx_path(stx);
		if (!std::filesystem::is_regular_file(tool) || !std::filesystem::is_regular_file(stx_path)) {
			LOG("ERROR: SpcTool or input STX/SRDV is missing for " + file_to_insert + ".", HERE, "Electrohammer");
			return false;
		}
		auto const spc_path = FindSpcArchive(where, file_to_insert);
		if (!spc_path) return false;
		std::string const command = "\"" + tool.string() + "\" \"" + spc_path->string() + "\" insert \"" + stx_path.string() + "\"";
		if (Common::executeBatch(command.c_str(), program) != 0 || !std::filesystem::is_regular_file(*spc_path)) {
			LOG("ERROR: SpcTool failed while inserting " + stx_path.filename().string() + " into " + spc_path->filename().string() + ".", HERE, "Electrohammer");
			return false;
		}
		return true;
	}

	template<bool COMPILE_STX, bool COMPILE_SPC>
	bool CalculateAllOld(EntryMG::Entry const& entry) {
		std::string stx = entry.STXFileToInsert;
		if constexpr (COMPILE_STX) {
			if (!std::filesystem::is_regular_file(stx)) {
				auto const generated = CalculateStx(entry.Filename, entry.CurrentDir);
				if (!generated) return false;
				stx = *generated;
			}
		}
		if constexpr (COMPILE_SPC) return CalculateSpc(stx, entry.CurrentDir, entry.WhereTo, entry.SPCFileToInsert);
		return true;
	}

	template<bool COMPILE_STX, bool COMPILE_SPC>
	bool CalculateAllNew(std::vector<EntryMG::Entry> const& entries) {
		if (entries.empty()) return true;
		if constexpr (COMPILE_STX) {
			auto const current_dir = entries.front().CurrentDir;
			std::unordered_map<std::string, std::string> source_by_output_name;
			for (auto const& entry : entries) {
				std::filesystem::path const source(entry.Filename);
				if (!std::filesystem::is_regular_file(source)) {
					LOG("ERROR: Text input is missing: " + source.string(), HERE, "Electrohammer");
					return false;
				}
				std::string output_name = source.filename().string();
				std::string source_name = source.lexically_normal().generic_string();
#ifdef _WIN32
				std::transform(output_name.begin(), output_name.end(), output_name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				std::transform(source_name.begin(), source_name.end(), source_name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
				auto const [position, inserted] = source_by_output_name.emplace(output_name, source_name);
				if (!inserted && position->second != source_name) {
					LOG("ERROR: Flattened STX input filename collision: " + source.filename().string(), HERE, "Electrohammer");
					return false;
				}
			}
			for (auto const& entry : entries) {
				if (MoveTXTForSTXTool(entry.Filename, entry.CurrentDir).empty()) return false;
				std::error_code remove_error;
				std::filesystem::remove(entry.STXFileToInsert, remove_error);
			}
#ifdef _WIN32
			std::string const ext = ".exe";
#else
			std::string const ext = "";
#endif
			std::filesystem::path const tool = current_dir / ("DRV3_STX_TOOL" + ext);
			if (!std::filesystem::is_regular_file(tool)) {
				LOG("ERROR: DRV3_STX_TOOL is missing: " + tool.string(), HERE, "Electrohammer");
				return false;
			}
			std::string const command = "\"" + tool.string() + "\"";
			if (Common::executeBatch(command.c_str(), current_dir) != 0) {
				LOG("ERROR: DRV3_STX_TOOL returned a failure status.", HERE, "Electrohammer");
				return false;
			}
			for (auto const& entry : entries) {
				if (!std::filesystem::is_regular_file(entry.STXFileToInsert) || std::filesystem::file_size(entry.STXFileToInsert) == 0) {
					LOG("ERROR: STX output is missing: " + entry.STXFileToInsert, HERE, "Electrohammer");
					return false;
				}
			}
		}
		if constexpr (COMPILE_SPC) {
			for (auto const& entry : entries) {
				if (!CalculateSpc(entry.STXFileToInsert, entry.CurrentDir, entry.WhereTo, entry.SPCFileToInsert)) return false;
			}
		}
		return true;
	}

	std::string MoveTXTForSTXTool(std::string const& filename, std::filesystem::path const& whereto, bool const& actually_copy) {
		std::filesystem::path const source(filename);
		std::string const basename = source.filename().string();
		if (basename.empty() || source.extension() != ".txt") {
			LOG("ERROR: STX input must be a .txt file: " + source.string(), HERE, "Electrohammer");
			return {};
		}
		std::filesystem::path const extracted_dir = whereto / "EXTRACTED_FILES";
		std::filesystem::path const repacked_dir = whereto / "REPACKED_FILES";
		std::filesystem::path const extracted_file = extracted_dir / basename;
		std::filesystem::path stx_output = repacked_dir / basename;
		stx_output.replace_extension(".stx");
		if (actually_copy) {
			if (!std::filesystem::is_regular_file(source)) {
				LOG("ERROR: Text input is missing: " + source.string(), HERE, "Electrohammer");
				return {};
			}
			std::filesystem::create_directories(extracted_dir);
			std::filesystem::create_directories(repacked_dir);
			if (source.lexically_normal() != extracted_file.lexically_normal()) {
				try {
					std::filesystem::copy_file(source, extracted_file, std::filesystem::copy_options::overwrite_existing);
				}
				catch (std::filesystem::filesystem_error const& error) {
					LOG(std::string("ERROR copying text input for STXTool: ") + error.what(), HERE, "Electrohammer");
					return {};
				}
			}
		}
		return stx_output.string();
	}

	bool Compile(std::filesystem::path const& where, std::vector<EntryMG::Entry>& entries) {
		if (entries.empty()) {
			LOG("ERROR: No entries found when compiling!", HERE, "Electrohammer");
			return false;
		}
		for (auto& entry : entries) {
			if constexpr (UseNewSTXTool) {
				entry.STXFileToInsert = MoveTXTForSTXTool(entry.Filename, entry.CurrentDir, false);
			}
			else {
				std::filesystem::path stx_path(entry.Filename);
				stx_path.replace_extension(".stx");
				entry.STXFileToInsert = stx_path.string();
			}
			if (entry.STXFileToInsert.empty()) return false;
			if constexpr (!UseNewSTXTool) {
				std::error_code remove_error;
				std::filesystem::remove(entry.STXFileToInsert, remove_error);
			}
		}

		LOG("Compiling STX files with at most " + std::to_string(max_workers) + " workers.", HERE, "Electrohammer");
		bool stx_succeeded = false;
		if constexpr (UseNewSTXTool) stx_succeeded = CalculateAllNew<true, false>(entries);
		else stx_succeeded = RunBounded(entries.size(), [&](std::size_t index) { return CalculateAllOld<true, false>(entries[index]); });
		if (!stx_succeeded) return false;
		LOG("All STX files compiled.", HERE, "Electrohammer");

		EntryMG::SplitType split{};
		EntryMG::SortEntriesBySPC(entries, split);
		std::vector<std::vector<EntryMG::Entry>> groups;
		std::size_t grouped_entry_count = 0;
		for (auto const& group : split) {
			if (!group.empty()) groups.push_back(group);
			grouped_entry_count += group.size();
		}
		if (grouped_entry_count != entries.size()) {
			LOG("ERROR: One or more entries could not be assigned to an SPC file.", HERE, "Electrohammer");
			return false;
		}
		LOG("Compiling " + std::to_string(groups.size()) + " SPC files with bounded workers.", HERE, "Electrohammer");
		if (!RunBounded(groups.size(), [&](std::size_t index) {
			for (auto const& entry : groups[index]) {
				if (!CalculateSpc(entry.STXFileToInsert, entry.CurrentDir, entry.WhereTo, entry.SPCFileToInsert)) return false;
			}
			return true;
		})) return false;

		LOG("All SPC files compiled.", HERE, "Electrohammer");
		LOG("Injecting font(s) manually...", HERE, "Electrohammer");
		EntryMG::Entry const& first = entries.front();
		if (!CalculateSpc((where / "v3_font00.stx").string(), first.CurrentDir, first.WhereTo, "game_resident_US.spc") ||
			!CalculateSpc((where / "v3_font00.srdv").string(), first.CurrentDir, first.WhereTo, "game_resident_US.spc")) return false;
		LOG("Font(s) injected!", HERE, "Electrohammer");
		return true;
	}
}

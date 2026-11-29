// Team DAIX, 2026
// Boolean configuration shared by the tool readers and DAILY preflight.
#pragma once

#include "Strings.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <istream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace SharedConfig {
	inline std::string_view Trim(std::string_view text) {
		constexpr std::string_view whitespace = " \t\r\n\v\f";
		auto const first = text.find_first_not_of(whitespace);
		if (first == std::string_view::npos) return {};
		return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
	}

	using DAIXStrings::LowerAscii;

	inline std::optional<bool> ParseBoolean(std::string_view text) {
		auto const value = LowerAscii(Trim(text));
		if (value == "true") return true;
		if (value == "false") return false;
		return std::nullopt;
	}

	struct BooleanOption {
		std::optional<bool> value;
		std::size_t line;
	};

	struct ParsedConfig {
		std::map<std::string, BooleanOption> options;
		std::vector<std::size_t> malformed_lines;

		std::optional<bool> GetBoolean(std::string_view name) const {
			auto const option = options.find(LowerAscii(name));
			return option == options.end() ? std::nullopt : option->second.value;
		}
	};

	inline ParsedConfig ReadOptions(std::istream& input) {
		ParsedConfig parsed;
		std::string line;
		std::size_t line_number = 0;
		while (std::getline(input, line)) {
			++line_number;
			std::string_view text(line);
			if (line_number == 1 && text.substr(0, 3) == "\xef\xbb\xbf") text.remove_prefix(3);
			text = Trim(text);
			if (text.empty() || text.front() == '{' || text.front() == '[' || text.front() == '/') continue;

			auto const equals = text.find('=');
			auto const key = Trim(text.substr(0, equals));
			if (equals == std::string_view::npos || key.empty()) {
				parsed.malformed_lines.push_back(line_number);
				continue;
			}

			auto const value = ParseBoolean(text.substr(equals + 1));
			auto const [entry, inserted] = parsed.options.try_emplace(LowerAscii(key), BooleanOption{value, line_number});
			// Identical declarations agree. A malformed or conflicting one invalidates the option.
			if (!inserted && entry->second.value.has_value() && entry->second.value != value) {
				entry->second = {std::nullopt, line_number};
			}
		}
		return parsed;
	}

	template <typename Log>
	void ReadToolConfig(std::filesystem::path const& file, std::map<std::string, bool>& options, Log log) {
		log("Reading configuration file: " + file.string());
		std::ifstream input(file);
		if (!input) {
			log("WARNING: Could not open the configuration file.");
			return;
		}
		auto const parsed = ReadOptions(input);
		if (input.bad() || !input.eof()) {
			log("WARNING: Could not read the configuration file completely.");
			return;
		}
		for (auto const line : parsed.malformed_lines) {
			log("WARNING: Expected a configuration assignment on line " + std::to_string(line) + ".");
		}
		for (auto const& [name, option] : parsed.options) {
			auto const target = std::find_if(options.begin(), options.end(), [&](auto const& entry) {
				return LowerAscii(entry.first) == name;
			});
			if (target == options.end()) {
				log("WARNING: Unrecognized option " + name + " on line " + std::to_string(option.line) + ".");
			}
			else if (!option.value.has_value()) {
				log("WARNING: Invalid or conflicting value for " + target->first + " on line " +
					std::to_string(option.line) + ".");
			}
			else {
				target->second = *option.value;
			}
		}
		log("Configuration file read.");
	}

	template <typename Log>
	void ViewOptions(std::map<std::string, bool> const& options, Log log) {
		log("\n");
		log("------------ CURRENT CONFIGURATION ------------");
		log("\n");
		for (auto const& [name, value] : options) {
			log(name + ": " + (value ? "true" : "false"));
		}
		log("\n");
		log("-----------------------------------------------");
		log("\n");
	}
}

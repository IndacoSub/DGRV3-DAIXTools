// Team DAIX, 2026
// SHARED COMMON UTILITIES
//
// This header supplies shared logging, command execution, time, string, and
// filesystem helpers, together with common tool macros and types.

#pragma once

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <thread>
#include <mutex>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#if defined(_WIN32) && defined(_MSVC_LANG) && _MSVC_LANG >= 202002L
#ifndef CPP20
#define CPP20
#endif
#elif __cplusplus >= 202002L
#ifndef CPP20
#define CPP20
#endif
#endif

#ifdef CPP20
#include <source_location>
#define HERE std::source_location::current()
#else
#define HERE std::string{__FILE__}
#endif

#ifndef MV
#define MV(x, y) std::make_pair(x, y)
#endif
#ifndef EncryptString
#define EncryptString(x) x
#endif
#ifndef LOG
#define LOG(x, y, z) Common::DoLog(x, y, z)
#endif

#ifndef DAIX_COMMON_TOOL_NAME
#define DAIX_COMMON_TOOL_NAME "DAIXTools"
#endif
#ifndef DAIX_COMMON_LOG_FILE
#define DAIX_COMMON_LOG_FILE "daix_tools_log.txt"
#endif

using VarEntry = std::pair<std::string, std::string>;

namespace Common {
	inline int NormalizeStatus(int status) {
#ifdef _WIN32
		return status;
#else
		if (status == -1) return -1;
		if (WIFEXITED(status)) return WEXITSTATUS(status);
		if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
		return status;
#endif
	}

	inline int RunShellCommand(std::string command) {
#ifdef _WIN32
		// cmd.exe /c can strip the first and last quotes from a command. Give
		// it an outer pair so the executable and its arguments stay quoted.
		if (!command.empty() && command.front() == '"' && command.compare(0, 2, "\"\"") != 0) {
			command = '"' + command + '"';
		}
#endif
		return NormalizeStatus(std::system(command.c_str()));
	}

#ifdef CPP20
	inline void DoLog(std::string const& message, std::source_location const& where, std::string const& project) {
#else
	inline void DoLog(std::string const& message, std::string const& where, std::string const& project) {
#endif
		static std::mutex log_mutex;
		std::lock_guard<std::mutex> lock(log_mutex);
		std::stringstream entry;
		if (message.empty() || message == "\n") {
			entry << message << std::endl;
		}
		else {
#ifdef CPP20
			entry << project << " | " << where.file_name() << " | " << where.line() << " | "
				<< where.column() << " | " << where.function_name() << " | " << message << std::endl;
#else
			entry << project << " | " << where << " | " << message << std::endl;
#endif
		}
		std::cout << message << std::endl;
		std::ofstream logout(DAIX_COMMON_LOG_FILE, std::ios::out | std::ios::app);
		if (logout) logout << entry.str();
	}

	inline int executeBatch(const char* full_batch_file_name, std::vector<std::string> const& arguments = {}, bool silent = false) {
		if (full_batch_file_name == nullptr || *full_batch_file_name == '\0') return -1;
		std::string command(full_batch_file_name);
		if (!arguments.empty()) {
			command = '"' + command + '"';
			for (auto const& argument : arguments) {
				if (!argument.empty()) command += " " + argument;
			}
		}
		if (!silent) LOG(("[" DAIX_COMMON_TOOL_NAME "] Running external command.") + command, HERE, "Common");
		return RunShellCommand(std::move(command));
	}

	inline int executeBatch(const char* full_batch_file_name, std::filesystem::path const& working_directory) {
		if (full_batch_file_name == nullptr || *full_batch_file_name == '\0') return -1;
		std::string command(full_batch_file_name);
		if (!working_directory.empty()) {
#ifdef _WIN32
			command = "cd /d \"" + working_directory.string() + "\" && " + command;
#else
			command = "cd \"" + working_directory.string() + "\" && " + command;
#endif
		}
		std::cout << "[" DAIX_COMMON_TOOL_NAME "] Running external command " << command << std::endl;
		return RunShellCommand(std::move(command));
	}

	inline std::pair<std::string, std::string> GetTime(void) {
		auto const now = std::chrono::system_clock::now();
		auto const value = std::chrono::system_clock::to_time_t(now);
		std::tm local_time{};
#ifdef _WIN32
		if (localtime_s(&local_time, &value) != 0) return {};
#else
		if (localtime_r(&value, &local_time) == nullptr) return {};
#endif
		std::ostringstream formatted;
		std::ostringstream version;
		formatted << std::put_time(&local_time, "%Y/%m/%d %X");
		version << std::put_time(&local_time, "%Y.%m.%d");
		return { formatted.str(), version.str() };
	}

	inline bool StringContains(std::string const& value, std::string const& substring) {
		return value.find(substring) != std::string::npos;
	}

	inline bool StringStartsWith(std::string const& value, std::string const& prefix) {
		return value.rfind(prefix, 0) == 0;
	}

	inline std::string ShortenFilename(std::string const& filename, int slashes) {
		std::filesystem::path path(filename);
		std::vector<std::string> components{ path.filename().string() };
		for (int index = 0; index < (std::max)(slashes, 0); ++index) {
			path = path.parent_path();
			components.push_back(path.filename().string());
		}
		std::reverse(components.begin(), components.end());
		std::string result;
		for (auto const& component : components) {
			if (!result.empty()) result += "/";
			result += component;
		}
		return result;
	}

	inline void WaitExit(void) {
		static constexpr int wait_seconds = 3;
		LOG("Exiting in " + std::to_string(wait_seconds) + " seconds...", HERE, "Common");
		std::this_thread::sleep_for(std::chrono::seconds(wait_seconds));
	}
}
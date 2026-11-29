// Team DAIX, 2026
#pragma once

#include "Process.h"

#include <filesystem>
#include <string>
#include <vector>

namespace DAIXArchive {
	inline std::filesystem::path SevenZipExecutable(std::filesystem::path const& bundled_directory) {
#ifdef _WIN32
		return bundled_directory / "7za.exe";
#else
		(void)bundled_directory;
		return "7za";
#endif
	}

	inline std::string PlatformArchiveName(std::string const& stem) {
#ifdef _WIN32
		return stem + ".7z";
#else
		return stem + "_Linux.7z";
#endif
	}

	inline int Extract(std::filesystem::path const& executable, std::filesystem::path const& archive,
		std::filesystem::path const& destination, std::vector<std::string> const& flags = { "-aoa" },
		DAIXProcess::Options const& options = {}) {
		std::vector<std::string> arguments{ "x" };
		arguments.insert(arguments.end(), flags.begin(), flags.end());
		arguments.push_back("-o" + DAIXProcess::PathArgument(destination));
		arguments.push_back("--");
		arguments.push_back(DAIXProcess::PathArgument(archive));
		return DAIXProcess::RunProgram(executable, arguments, options);
	}
}

#pragma once

#include "Common.h"

#include <stdexcept>

namespace DAIXPipeline {
	namespace fs = std::filesystem;

	struct Step {
		std::string executable;
		std::vector<std::string> arguments;
	};

	struct Options {
		std::vector<fs::path> failure_markers;
		bool check_after_step = false;
		bool forward_exit_code = true;
		bool append_report = false;
		int missing_executable_status = EXIT_FAILURE;
	};

	inline void DisplayTime(std::string const& project) {
#if defined(CPP20) && defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
		using namespace std::chrono;
		try {
			zoned_time const clock{"Europe/Amsterdam", floor<seconds>(system_clock::now())};
			auto const local = clock.get_local_time();
			std::ostringstream output;
			output << hh_mm_ss{local - floor<days>(local)};
			LOG("\n", HERE, project);
			LOG(output.str(), HERE, project);
			LOG("\n", HERE, project);
		}
		catch (std::runtime_error const& error) {
			LOG(std::string("Could not display local time: ") + error.what(), HERE, project);
		}
#else
		(void)project;
#endif
	}

	inline bool CheckDependencies(std::string const& project, bool required) {
		LOG("Checking dependencies:", HERE, project);
		if (DAIXProcess::RunProgram("git", {"--version"}) != 0 && required) {
			LOG("ERROR: Git is required.", HERE, project);
			return false;
		}
		if (DAIXProcess::RunProgram("dotnet", {"--info"}) != 0 && required) {
			LOG("ERROR: .NET is required.", HERE, project);
			return false;
		}
		LOG("\n", HERE, project);
		return true;
	}

	inline int RunSteps(std::vector<Step> const& steps, Options const& options, std::string const& project) {
		if (steps.empty()) {
			LOG("ERROR: Couldn't find any program to run!", HERE, project);
			return EXIT_FAILURE;
		}

		DAIXProcess::Options child;
		child.working_directory = fs::current_path();
		if (options.append_report) {
			child.output = "report.txt";
			child.append_output = true;
		}

		auto const clone_failed = [&] {
			for (auto const& file : options.failure_markers) {
				if (fs::exists(child.working_directory / file)) {
					LOG("ERROR: A tool reported a repository clone failure (" + file.string() + ").", HERE, project);
					return true;
				}
			}
			return false;
		};

		for (auto const& step : steps) {
			auto const executable = child.working_directory / DAIXProcess::ExecutableName(step.executable);
			if (!fs::is_regular_file(executable)) {
				LOG("ERROR: Could not find " + executable.string(), HERE, project);
				return options.missing_executable_status;
			}
			if (clone_failed()) return EXIT_FAILURE;
			LOG("[" DAIX_COMMON_TOOL_NAME "] Running " + step.executable + ".", HERE, project);
			int const status = DAIXProcess::RunProgram(executable, step.arguments, child);
			if (status != 0) {
				LOG("ERROR: " + step.executable + " exited with status " + std::to_string(status) + ".", HERE, project);
				return options.forward_exit_code ? status : EXIT_FAILURE;
			}
			if (options.check_after_step && clone_failed()) return EXIT_FAILURE;
		}
		return EXIT_SUCCESS;
	}
}

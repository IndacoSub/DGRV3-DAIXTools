#pragma once

#include "Files.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <cerrno>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace DAIXProcess {
	namespace fs = std::filesystem;
	using Deadline = std::optional<std::chrono::steady_clock::time_point>;
	inline constexpr int timed_out = 124;

	struct Options {
		fs::path working_directory;
		std::vector<std::pair<std::string, std::optional<std::string>>> environment;
		std::optional<std::string> input;
		std::optional<fs::path> output;
		std::optional<fs::path> error;
		Deadline deadline;
		bool append_output = false;
		bool merge_error = false;
	};

	struct CapturedOutput {
		int status = -1;
		std::string output;
	};

	inline fs::path ExecutableName(std::string name) {
#ifdef _WIN32
		name += ".exe";
#endif
		return name;
	}

	inline std::string PathArgument(fs::path const& path) {
#ifdef _WIN32
		auto const bytes = path.u8string();
		return {reinterpret_cast<char const*>(bytes.data()), bytes.size()};
#else
		return path.native();
#endif
	}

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

	namespace Detail {
#ifdef _WIN32
		inline std::optional<std::wstring> ToWide(std::string_view argument, UINT code_page = CP_UTF8) {
			if (argument.empty()) return std::wstring{};
			if (argument.size() > INT_MAX || argument.find('\0') != std::string_view::npos) return std::nullopt;
			int const length = static_cast<int>(argument.size());
			DWORD const flags = code_page == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
			int const count = MultiByteToWideChar(code_page, flags, argument.data(), length, nullptr, 0);
			if (count == 0) return std::nullopt;
			std::wstring wide(count, L'\0');
			if (!MultiByteToWideChar(code_page, flags, argument.data(), length, wide.data(), count)) return std::nullopt;
			return wide;
		}

		inline std::wstring Quote(std::wstring_view argument) {
			std::wstring quoted = L"\"";
			std::size_t slashes = 0;
			for (wchar_t c : argument) {
				if (c == L'\\') {
					++slashes;
					continue;
				}
				quoted.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
				quoted.push_back(c);
				slashes = 0;
			}
			quoted.append(slashes * 2, L'\\');
			quoted.push_back(L'"');
			return quoted;
		}

		struct Handle {
			HANDLE value = INVALID_HANDLE_VALUE;
			Handle() = default;
			Handle(Handle const&) = delete;
			Handle& operator=(Handle const&) = delete;
			~Handle() { Reset(); }
			bool Valid() const { return value && value != INVALID_HANDLE_VALUE; }
			void Reset() {
				if (Valid()) CloseHandle(value);
				value = INVALID_HANDLE_VALUE;
			}
		};

		inline int Compare(std::wstring_view left, std::wstring_view right) {
			return CompareStringOrdinal(left.data(), static_cast<int>(left.size()), right.data(),
				static_cast<int>(right.size()), TRUE);
		}

		inline std::wstring_view EnvironmentKey(std::wstring const& entry) {
			return std::wstring_view(entry).substr(0, entry.find(L'=', 1));
		}

		inline std::vector<wchar_t> MakeEnvironment(Options const& options) {
			std::vector<std::wstring> entries;
			auto* const inherited = GetEnvironmentStringsW();
			if (!inherited) return {};
			struct EnvironmentBlock {
				wchar_t* block;
				~EnvironmentBlock() { FreeEnvironmentStringsW(block); }
			} const cleanup{inherited};

			for (auto* entry = inherited; *entry; entry += std::char_traits<wchar_t>::length(entry) + 1) {
				entries.emplace_back(entry);
			}
			for (auto const& [name, value] : options.environment) {
				auto const key = ToWide(name);
				if (!key || key->empty() || key->find(L'=') != std::wstring::npos) return {};
				entries.erase(std::remove_if(entries.begin(), entries.end(), [&](std::wstring const& entry) {
					return Compare(EnvironmentKey(entry), *key) == CSTR_EQUAL;
				}), entries.end());
				if (value) {
					auto const wide = ToWide(*value);
					if (!wide) return {};
					entries.push_back(*key + L"=" + *wide);
				}
			}
			std::sort(entries.begin(), entries.end(), [](std::wstring const& a, std::wstring const& b) {
				return Compare(EnvironmentKey(a), EnvironmentKey(b)) == CSTR_LESS_THAN;
			});
			std::vector<wchar_t> block;
			for (auto const& entry : entries) {
				block.insert(block.end(), entry.begin(), entry.end());
				block.push_back(L'\0');
			}
			if (block.empty()) block.push_back(L'\0');
			block.push_back(L'\0');
			return block;
		}

		inline bool StandardHandle(Handle& handle, DWORD standard, DWORD access, SECURITY_ATTRIBUTES& security) {
			auto const inherited = GetStdHandle(standard);
			if (inherited != INVALID_HANDLE_VALUE && inherited) {
				return DuplicateHandle(GetCurrentProcess(), inherited, GetCurrentProcess(), &handle.value,
					0, TRUE, DUPLICATE_SAME_ACCESS) != FALSE;
			}
			handle.value = CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
				OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			return handle.Valid();
		}

		inline int RunWindows(std::wstring command, Options const& options) {
			Handle input, input_writer, output, error, job;
			SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
			if (options.input) {
				if (!CreatePipe(&input.value, &input_writer.value, &security, 0) ||
					!SetHandleInformation(input_writer.value, HANDLE_FLAG_INHERIT, 0)) return -1;
			}
			else if (!StandardHandle(input, STD_INPUT_HANDLE, GENERIC_READ, security)) return -1;

			auto const open_output = [&](Handle& handle, fs::path const& path, bool append) {
				auto const destination = path.is_relative() ? options.working_directory / path : path;
				handle.value = CreateFileW(destination.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE,
					FILE_SHARE_READ | FILE_SHARE_WRITE, &security, append ? OPEN_ALWAYS : CREATE_ALWAYS,
					FILE_ATTRIBUTE_NORMAL, nullptr);
				return handle.Valid();
			};
			if (options.output) {
				if (!open_output(output, *options.output, options.append_output)) return -1;
			}
			else if (!StandardHandle(output, STD_OUTPUT_HANDLE, GENERIC_WRITE, security)) return -1;

			if (!options.merge_error) {
				if (options.error) {
					if (!open_output(error, *options.error, false)) return -1;
				}
				else if (!StandardHandle(error, STD_ERROR_HANDLE, GENERIC_WRITE, security)) return -1;
			}

			auto environment = options.environment.empty() ? std::vector<wchar_t>{} : MakeEnvironment(options);
			if (!options.environment.empty() && environment.empty()) return -1;

			std::array<HANDLE, 3> const inherited{input.value, output.value, error.value};
			SIZE_T size = 0;
			InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
			if (!size) return -1;
			// The list is allocated at pointer alignment for the Windows API.
			std::vector<void*> storage((size + sizeof(void*) - 1) / sizeof(void*));
			auto const attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
			if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size)) return -1;
			struct AttributeList {
				LPPROC_THREAD_ATTRIBUTE_LIST list;
				~AttributeList() { DeleteProcThreadAttributeList(list); }
			} const cleanup{attributes};
			if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
				const_cast<HANDLE*>(inherited.data()), (options.merge_error ? 2 : 3) * sizeof(HANDLE), nullptr, nullptr)) return -1;

			STARTUPINFOEXW startup{};
			startup.StartupInfo.cb = sizeof(startup);
			startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
			startup.StartupInfo.hStdInput = input.value;
			startup.StartupInfo.hStdOutput = output.value;
			startup.StartupInfo.hStdError = options.merge_error ? output.value : error.value;
			startup.lpAttributeList = attributes;
			DWORD creation_flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT;
			if (options.deadline) {
				job.value = CreateJobObjectW(nullptr, nullptr);
				JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
				limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
				if (!job.Valid() || !SetInformationJobObject(job.value, JobObjectExtendedLimitInformation,
					&limits, sizeof(limits))) return -1;
				creation_flags |= CREATE_SUSPENDED;
			}
			PROCESS_INFORMATION child{};
			if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, creation_flags,
				environment.empty() ? nullptr : environment.data(),
				options.working_directory.empty() ? nullptr : options.working_directory.c_str(),
				&startup.StartupInfo, &child)) return -1;

			Handle process, thread;
			process.value = child.hProcess;
			thread.value = child.hThread;
			if (job.Valid() && (!AssignProcessToJobObject(job.value, process.value) || ResumeThread(thread.value) == DWORD(-1))) {
				TerminateProcess(process.value, 1);
				WaitForSingleObject(process.value, INFINITE);
				return -1;
			}
			thread.Reset();
			input.Reset();
			bool written_all = true;
			if (options.input) {
				auto const& bytes = *options.input;
				std::size_t offset = 0;
				while (offset < bytes.size()) {
					DWORD written = 0;
					auto const length = static_cast<DWORD>((std::min)(bytes.size() - offset, std::size_t{64 * 1024}));
					if (!WriteFile(input_writer.value, bytes.data() + offset, length, &written, nullptr) || written == 0) {
						written_all = false;
						break;
					}
					offset += written;
				}
				input_writer.Reset();
			}
			DWORD status = 0;
			DWORD wait_result;
			do {
				DWORD wait_ms = INFINITE;
				if (options.deadline) {
					auto const remaining = std::chrono::ceil<std::chrono::milliseconds>(*options.deadline - std::chrono::steady_clock::now());
					wait_ms = static_cast<DWORD>(std::clamp(remaining, std::chrono::milliseconds(0),
						std::chrono::milliseconds(INFINITE - 1)).count());
				}
				wait_result = WaitForSingleObject(process.value, wait_ms);
			} while (wait_result == WAIT_TIMEOUT && options.deadline && std::chrono::steady_clock::now() < *options.deadline);
			if (wait_result == WAIT_TIMEOUT) {
				if (!TerminateJobObject(job.value, timed_out)) return -1;
				WaitForSingleObject(process.value, INFINITE);
				return timed_out;
			}
			if (wait_result != WAIT_OBJECT_0 || !GetExitCodeProcess(process.value, &status)) return -1;
			return written_all || status != 0 ? static_cast<int>(status) : -1;
		}
#else
		struct FileDescriptor {
			int value = -1;
			FileDescriptor() = default;
			FileDescriptor(FileDescriptor const&) = delete;
			FileDescriptor& operator=(FileDescriptor const&) = delete;
			~FileDescriptor() { Reset(); }
			void Reset() {
				if (value >= 0) close(value);
				value = -1;
			}
		};

		inline bool WriteInput(int descriptor, std::string const& bytes) {
			sigset_t signals, old_mask, pending;
			sigemptyset(&signals);
			sigaddset(&signals, SIGPIPE);
			if (pthread_sigmask(SIG_BLOCK, &signals, &old_mask) != 0) return false;
			sigpending(&pending);
			bool const already_pending = sigismember(&pending, SIGPIPE) == 1;

			std::size_t offset = 0;
			while (offset < bytes.size()) {
				auto const length = (std::min)(bytes.size() - offset, std::size_t{64 * 1024});
				auto const written = write(descriptor, bytes.data() + offset, length);
				if (written < 0 && errno == EINTR) continue;
				if (written < 0 && errno == EPIPE && !already_pending) {
					timespec const no_wait{};
					while (sigtimedwait(&signals, nullptr, &no_wait) < 0 && errno == EINTR) {}
				}
				if (written <= 0) break;
				offset += static_cast<std::size_t>(written);
			}
			pthread_sigmask(SIG_SETMASK, &old_mask, nullptr);
			return offset == bytes.size();
		}

		inline int RunPosix(fs::path const& executable, std::vector<std::string> const& arguments, Options const& options) {
			std::string const program = executable.native();
			std::vector<char*> argv;
			argv.reserve(arguments.size() + 2);
			argv.push_back(const_cast<char*>(program.c_str()));
			for (auto const& argument : arguments) {
				if (argument.find('\0') != std::string::npos) return -1;
				argv.push_back(const_cast<char*>(argument.c_str()));
			}
			argv.push_back(nullptr);

			std::vector<std::string> entries;
			std::vector<char*> environment;
			if (!options.environment.empty()) {
				for (auto** entry = environ; entry && *entry; ++entry) entries.emplace_back(*entry);
				for (auto const& [key, value] : options.environment) {
					if (key.empty() || key.find('=') != std::string::npos || key.find('\0') != std::string::npos) return -1;
					auto const prefix = key + "=";
					entries.erase(std::remove_if(entries.begin(), entries.end(), [&](std::string const& entry) {
						return entry.compare(0, prefix.size(), prefix) == 0;
					}), entries.end());
					if (value) {
						if (value->find('\0') != std::string::npos) return -1;
						entries.push_back(prefix + *value);
					}
				}
				for (auto& entry : entries) environment.push_back(entry.data());
				environment.push_back(nullptr);
			}

			struct Actions {
				posix_spawn_file_actions_t value;
				bool initialized = posix_spawn_file_actions_init(&value) == 0;
				~Actions() { if (initialized) posix_spawn_file_actions_destroy(&value); }
			} actions;
			if (!actions.initialized) return -1;
			if (!options.working_directory.empty() &&
				posix_spawn_file_actions_addchdir_np(&actions.value, options.working_directory.c_str()) != 0) return -1;

			FileDescriptor input, input_writer;
			if (options.input) {
				int descriptors[2];
				if (pipe2(descriptors, O_CLOEXEC) != 0) return -1;
				input.value = descriptors[0];
				input_writer.value = descriptors[1];
				if (posix_spawn_file_actions_adddup2(&actions.value, input.value, STDIN_FILENO) != 0) return -1;
			}
			if (options.output && posix_spawn_file_actions_addopen(&actions.value, STDOUT_FILENO, options.output->c_str(),
				O_WRONLY | O_CREAT | (options.append_output ? O_APPEND : O_TRUNC), 0666) != 0) return -1;
			if (options.merge_error) {
				if (posix_spawn_file_actions_adddup2(&actions.value, STDOUT_FILENO, STDERR_FILENO) != 0) return -1;
			}
			else if (options.error && posix_spawn_file_actions_addopen(&actions.value, STDERR_FILENO, options.error->c_str(),
				O_WRONLY | O_CREAT | O_TRUNC, 0666) != 0) return -1;

			struct SpawnAttributes {
				posix_spawnattr_t value;
				bool initialized = false;
				~SpawnAttributes() { if (initialized) posix_spawnattr_destroy(&value); }
			} attributes;
			if (options.deadline) {
				attributes.initialized = posix_spawnattr_init(&attributes.value) == 0;
				if (!attributes.initialized || posix_spawnattr_setflags(&attributes.value, POSIX_SPAWN_SETPGROUP) != 0 ||
					posix_spawnattr_setpgroup(&attributes.value, 0) != 0) return -1;
			}
			pid_t child{};
			if (posix_spawnp(&child, program.c_str(), &actions.value, attributes.initialized ? &attributes.value : nullptr, argv.data(),
				environment.empty() ? environ : environment.data()) != 0) return -1;
			input.Reset();
			bool written_all = true;
			if (options.input) {
				written_all = WriteInput(input_writer.value, *options.input);
				input_writer.Reset();
			}

			int status = 0;
			for (;;) {
				auto const waited = waitpid(child, &status, options.deadline ? WNOHANG : 0);
				if (waited == child) break;
				if (waited < 0 && errno != EINTR) return -1;
				if (waited != 0) continue;
				auto const now = std::chrono::steady_clock::now();
				if (now >= *options.deadline) {
					if (kill(-child, SIGKILL) != 0 && errno != ESRCH) return -1;
					while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
					return timed_out;
				}
				std::this_thread::sleep_until((std::min)(*options.deadline, now + std::chrono::milliseconds(10)));
			}
			int const exit_code = NormalizeStatus(status);
			return written_all || exit_code != 0 ? exit_code : -1;
		}
#endif
	}

	inline int RunProgram(fs::path const& executable, std::vector<std::string> const& arguments, Options const& options = {}) {
		if (executable.empty()) return -1;
		if (options.deadline && std::chrono::steady_clock::now() >= *options.deadline) return timed_out;
#ifdef _WIN32
		fs::path program = executable;
		if (program.is_relative() && program.has_parent_path()) {
			std::error_code error;
			program = fs::absolute(options.working_directory / program, error);
			if (error) return -1;
		}
		std::wstring command = Detail::Quote(program.native());
		for (auto const& argument : arguments) {
			auto const wide = Detail::ToWide(argument);
			if (!wide) return -1;
			command.push_back(L' ');
			command += Detail::Quote(*wide);
		}
		return Detail::RunWindows(std::move(command), options);
#else
		return Detail::RunPosix(executable, arguments, options);
#endif
	}

	inline int RunShell(std::string const& command, fs::path const& working_directory = {}) {
		if (command.empty()) return -1;
		Options options;
		options.working_directory = working_directory;
#ifdef _WIN32
		auto const wide = Detail::ToWide(command, CP_ACP);
		if (!wide) return -1;
		std::wstring shell = L"cmd.exe";
		DWORD const length = GetEnvironmentVariableW(L"ComSpec", nullptr, 0);
		if (length > 1) {
			std::wstring configured(length, L'\0');
			DWORD const written = GetEnvironmentVariableW(L"ComSpec", configured.data(), length);
			if (written && written < length) {
				configured.resize(written);
				shell = std::move(configured);
			}
		}
		// /s /c removes the outer pair of quotes before parsing shell syntax.
		auto const inner = wide->compare(0, 2, L"\"\"") == 0 && wide->back() == L'"'
			? *wide : L"\"" + *wide + L"\"";
		return Detail::RunWindows(Detail::Quote(shell) + L" /d /s /c " + inner, options);
#else
		return RunProgram("/bin/sh", {"-c", command}, options);
#endif
	}

	inline CapturedOutput CaptureProgram(fs::path const& executable, std::vector<std::string> const& arguments, Options options = {}) {
		std::error_code error;
		auto const parent = fs::temp_directory_path(error);
		if (error) return {};
		DAIXFiles::TemporaryDirectory directory(parent, error);
		if (error) return {};
		options.output = directory.path() / "stdout";
		options.append_output = false;
		int const status = RunProgram(executable, arguments, options);
		std::ifstream stream(*options.output, std::ios::binary);
		if (!stream) return {status != 0 ? status : -1, {}};
		std::string output((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
		return {status, std::move(output)};
	}
}

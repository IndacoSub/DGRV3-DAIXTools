// Team DAIX, 2026
// SHARED GIT AUTHENTICATION
//
// This header supplies cross-platform helpers for passing configured GitHub
// credentials to Git and for running authenticated remote download commands.

#pragma once

#include <cstdlib>
#include <cstdio>
#include <cctype>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace GitAuth {
	inline std::string username{};
	inline std::string token{};

	inline void SetCredentials(std::string const& configured_username, std::string const& personal_access_token) {
		username = configured_username;
		token = personal_access_token;
	}

	inline std::string Base64(std::string const& input) {
		static constexpr char alphabet[] =
			"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string encoded;
		unsigned int buffer = 0;
		int bits = -6;
		for (unsigned char byte : input) {
			buffer = (buffer << 8) | byte;
			bits += 8;
			while (bits >= 0) {
				encoded.push_back(alphabet[(buffer >> bits) & 0x3f]);
				bits -= 6;
			}
		}
		if (bits > -6) encoded.push_back(alphabet[((buffer << 8) >> (bits + 8)) & 0x3f]);
		while (encoded.size() % 4) encoded.push_back('=');
		return encoded;
	}

	inline std::optional<std::string> GetEnvironment(std::string const& name) {
#ifdef _WIN32
		char* value = nullptr;
		std::size_t value_size = 0;
		if (_dupenv_s(&value, &value_size, name.c_str()) != 0 || value == nullptr) {
			std::free(value);
			return std::nullopt;
		}
		std::string result(value);
		std::free(value);
		return result;
#else
		char const* const value = std::getenv(name.c_str());
		if (value == nullptr) return std::nullopt;
		return std::string(value);
#endif
	}

	inline bool SetEnvironment(std::string const& name, std::optional<std::string> const& value) noexcept {
#ifdef _WIN32
		return _putenv_s(name.c_str(), value ? value->c_str() : "") == 0;
#else
		if (value) return setenv(name.c_str(), value->c_str(), 1) == 0;
		return unsetenv(name.c_str()) == 0;
#endif
	}

	class EnvironmentScope {
	public:
		void Set(std::string const& name, std::string value) {
			for (auto const& entry : original_) {
				if (entry.first == name) {
					if (!SetEnvironment(name, value)) throw std::runtime_error("Could not set Git authentication environment.");
					return;
				}
			}
			original_.emplace_back(name, GetEnvironment(name));
			if (!SetEnvironment(name, value)) {
				original_.pop_back();
				throw std::runtime_error("Could not set Git authentication environment.");
			}
		}

		~EnvironmentScope() {
			for (auto item = original_.rbegin(); item != original_.rend(); ++item) {
				SetEnvironment(item->first, item->second);
			}
		}

	private:
		std::vector<std::pair<std::string, std::optional<std::string>>> original_;
	};

	inline std::string QuoteShellArgument(std::string const& argument) {
#ifdef _WIN32
		std::string quoted{"\""};
		std::size_t backslashes = 0;
		for (char const character : argument) {
			if (character == '\\') {
				++backslashes;
				continue;
			}
			if (character == '\"') {
				quoted.append(backslashes * 2 + 1, '\\');
				quoted.push_back('\"');
				backslashes = 0;
				continue;
			}
			quoted.append(backslashes, '\\');
			backslashes = 0;
			quoted.push_back(character);
		}
		quoted.append(backslashes * 2, '\\');
		quoted.push_back('\"');
		return quoted;
#else
		std::string quoted{"'"};
		for (char const character : argument) {
			if (character == '\'') quoted += "'\\''";
			else quoted.push_back(character);
		}
		quoted.push_back('\'');
		return quoted;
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

	inline std::size_t FindGitCommand(std::string const& command) {
		bool in_quotes = false;
		char quote = '\0';
		for (std::size_t index = 0; index + 4 <= command.size(); ++index) {
			char const character = command[index];
			if ((character == '\"' || character == '\'') && (!in_quotes || character == quote)) {
				if (in_quotes) {
					in_quotes = false;
					quote = '\0';
				}
				else {
					in_quotes = true;
					quote = character;
				}
				continue;
			}
			if (in_quotes || command.compare(index, 4, "git ") != 0) continue;
			if (index == 0 || std::isspace(static_cast<unsigned char>(command[index - 1])) || command[index - 1] == '&' || command[index - 1] == '|') {
				return index;
			}
		}
		return std::string::npos;
	}

	// Feed the private-repository authorization header to curl through stdin so
	// the token never appears in curl's command line or the application's logs.
	inline int RunCurl(std::vector<std::string> const& arguments) {
		if (username.empty() || token.empty()) return -1;

		std::string command = "curl --config -";
		for (auto const& argument : arguments) command += " " + QuoteShellArgument(argument);

#ifdef _WIN32
		FILE* const pipe = _popen(command.c_str(), "w");
#else
		FILE* const pipe = popen(command.c_str(), "w");
#endif
		if (pipe == nullptr) return -1;

		std::string const config = "header = \"Authorization: Basic " + Base64(username + ":" + token) + "\"\n";
		std::size_t const written = std::fwrite(config.data(), 1, config.size(), pipe);
		int const close_status =
#ifdef _WIN32
			_pclose(pipe);
#else
			pclose(pipe);
#endif
		if (written != config.size()) return -1;
		return NormalizeStatus(close_status);
	}

	inline int Run(std::string const& command) {
		auto const git_command = FindGitCommand(command);
		if (git_command == std::string::npos) {
			int const status = std::system(command.c_str());
			return NormalizeStatus(status);
		}

		EnvironmentScope environment{};
		environment.Set("GIT_TERMINAL_PROMPT", "0");
		if (!username.empty() && !token.empty()) {
			std::string const configured_count = GetEnvironment("GIT_CONFIG_COUNT").value_or("0");
			std::size_t consumed = 0;
			unsigned long long const existing_count = std::stoull(configured_count, &consumed);
			if (consumed != configured_count.size() || existing_count > 10000) {
				throw std::runtime_error("Invalid Git configuration environment; cannot authenticate safely.");
			}

			std::string const first_index = std::to_string(existing_count);
			std::string const auth_header = "AUTHORIZATION: basic " + Base64(username + ":" + token);
			environment.Set("GIT_CONFIG_KEY_" + first_index, "http.https://github.com/.extraheader");
			environment.Set("GIT_CONFIG_VALUE_" + first_index, auth_header);
			environment.Set("GIT_CONFIG_COUNT", std::to_string(existing_count + 1));
		}

		// Clear machine/user credential helpers on the command line. This avoids
		// requiring Git Credential Manager and works even on Windows, where an
		// empty environment variable is represented as an unset variable.
		std::string authenticated_command = command;
		authenticated_command.insert(git_command + 3, " -c credential.helper=");
		int const status = std::system(authenticated_command.c_str());
		return NormalizeStatus(status);
	}
}

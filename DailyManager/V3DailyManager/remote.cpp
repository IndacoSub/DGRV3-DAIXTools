// Team DAIX, 2026
// V3DAILYMANAGER — REMOTE OPERATIONS
//
// The majority of this code was written between 2020 and 2022
//
// This file contains all remote‑repository operations used by the DAILY
// automation pipeline. DAILY is completely separate from DAIXTOOLS and acts
// as a CI/CD system for Danganronpa V3 modding.
//
// These functions handle:
//   • Cloning repositories (main + beta branches)
//   • Updating .gitignore rules based on repository type
//   • Updating README files (IT + EN) with progress and timestamps
//   • Committing, tagging, and pushing changes to GitHub
//
// DAILY uses these helpers to publish:
//   • Patch repositories
//   • Text repositories
//   • Log repositories
//   • SPC repositories
//
// All Git operations are performed through VGit and VGitUtils.

#include "remote.h"

#include <iostream>
#include <fstream>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "files.h"
#include "common.h"

#include "vgit.h"
#include "vgit_utils.h"

namespace Remote {
	namespace {
		bool WriteTextAtomically(fsys::path const& target, std::string const& content) {
			fsys::path temporary = target;
			temporary += ".daily-tmp";
			{
				std::ofstream output(temporary, std::ios::out | std::ios::trunc);
				if (!output) return false;
				output << content;
				output.close();
				if (!output) {
					std::error_code cleanup_error;
					fsys::remove(temporary, cleanup_error);
					return false;
				}
			}
#ifdef _WIN32
			if (!MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				std::error_code cleanup_error;
				fsys::remove(temporary, cleanup_error);
				return false;
			}
#else
			std::error_code replace_error;
			fsys::rename(temporary, target, replace_error);
			if (replace_error) {
				std::error_code cleanup_error;
				fsys::remove(temporary, cleanup_error);
				return false;
			}
#endif
			return true;
		}
	}

	// Clone()
	// DAILY uses this to clone each tool, source, or publication repository
	// selected through the shared repository configuration.
	//
	// Steps:
	//   1. Check Git version
	//   2. Clone main branch
	//   3. Optionally clone beta branches (if beta == true)
	//   4. If beta cloning fails, write vgit_failed.txt so DAILY can abort early

	bool Clone(std::string const& repo, std::string const& repo_url, fsys::path const& current_dir, bool const& beta, std::vector<std::string> const& taken_branches) {

		// Get the current git version
		if (!VGit::GetGitVersion()) {
			std::cerr << "Git is not available in PATH." << std::endl;
			return false;
		}

		// Clones the main branch
		if (!VGit::CloneRepositoryMain(repo_url) || !fsys::is_directory(current_dir / repo)) {
			std::cerr << "Could not clone repository " << repo << "." << std::endl;
			VGitUtils::SaveToFile((current_dir / "vgit_failed.txt").string(), "main clone failed: " + repo);
			return false;
		}

		// If we want to use beta stuff
		if (beta) {
			// If beta failed
			if (!VGitUtils::CloneBeta(true, repo, repo_url, taken_branches)) {
				std::cout << std::endl;
				std::cout << "The repository couldn't be cloned successfully!" << std::endl;
				std::cout << std::endl;

				// Save to file that it failed, so that we may exit early
				VGitUtils::SaveToFile((current_dir / "vgit_failed.txt").string(), "branch preparation failed: " + repo);

				return false;
			}
		}
		if (!fsys::is_directory(current_dir / repo)) return false;
		return true;
	}

	// UploadToCloud()
	// DAILY uses this to upload build results to GitHub.
	//
	// It performs:
	//   • Detect repository type (patch/text/log/SPC)
	//   • Update .gitignore rules based on repo type
	//   • Update README.md and README_EN.md with progress + timestamp
	//   • Stage all changes
	//   • Commit with timestamp + metadata
	//   • Create a tag (YYYY.MM.DD)
	//   • Push commit and tag to the repository's detected default branch
	//
	// This is the final step of DAILY before reporting build completion.


	bool UploadToCloud(fsys::path const& current_dir, std::string const& upload_repo_name, std::string const& info,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo) {

		bool const is_private = Common::StringContains(upload_repo_name, "-Private");
		bool const is_text_repo = Common::StringContains(upload_repo_name, "-Text");
		bool const is_log_repo = Common::StringContains(upload_repo_name, "-Log");
		bool const is_spc_repo = Common::StringContains(upload_repo_name, "-SPC");

		std::string const repo_path = (current_dir / upload_repo_name).string();
		if (!fsys::is_directory(repo_path)) {
			throw std::runtime_error("Publication failed: repository checkout is missing: " + repo_path);
		}

		std::cout << "Upload repo name: " << upload_repo_name << " in " << current_dir << std::endl;

		std::cout << "Updating gitignore!" << std::endl;

		if (!Remote::UpdateGitignore(repo_path, is_text_repo || is_log_repo, !is_text_repo && !is_log_repo && !is_spc_repo, is_spc_repo)) {
			throw std::runtime_error("Publication failed before staging: could not write .gitignore for " + upload_repo_name);
		}

		std::cout << "gitignore updated!" << std::endl;

		std::cout << "Updating README!" << std::endl;

		std::pair<std::string, std::string> const update_time = Common::GetTime();

		if (!Remote::UpdateReadme(repo_path, current_dir, update_time.first, repo_owner, patches_repo, text_repo, log_repo)) {
			throw std::runtime_error("Publication failed before staging: could not update README files for " + upload_repo_name);
		}

		std::cout << "README updated!" << std::endl;

		if (!VGit::AddAll(repo_path)) {
			throw std::runtime_error("Publication failed before commit: git add failed for " + upload_repo_name);
		}
		int const staged_status = System::ExecuteCD(repo_path, "git diff --cached --quiet", true);
		if (staged_status == 0) {
			std::cout << "No changes to publish for " << upload_repo_name << "." << std::endl;
			return true;
		}
		if (staged_status != 1) {
			throw std::runtime_error("Publication failed: could not inspect staged changes for " + upload_repo_name);
		}
		if (!VGit::CommitWithMessage(repo_path, "Update: " + update_time.first + info)) {
			throw std::runtime_error("Publication failed: could not create a commit for " + upload_repo_name);
		}
		if (!VGit::Tag(repo_path, update_time.second, update_time.first)) {
			throw std::runtime_error("Partial publication: commit was created locally, but tag creation failed for " + upload_repo_name);
		}
		std::string default_branch = VGitUtils::GetDefaultBranch(repo_path);
		if (default_branch.empty()) {
			default_branch = VGitUtils::GetRemoteDefaultBranch(VGitUtils::GetActualRepoURL(repo_owner, upload_repo_name));
		}
		if (default_branch.empty()) {
			throw std::runtime_error("Could not determine the repository's default branch for " + repo_path);
		}
		if (!VGit::Push(repo_path, "origin", default_branch)) {
			throw std::runtime_error("Partial publication: local commit and tag exist, but branch push failed for " + upload_repo_name);
		}
		if (!VGit::PushTag(repo_path, update_time.second)) {
			throw std::runtime_error("Partial publication: branch push succeeded, but tag push failed for " + upload_repo_name);
		}
		std::cout << "Published " << upload_repo_name << " successfully." << std::endl;
		return true;
	}

	// UpdateGitignore()
	// DAILY regenerates .gitignore for each repository before upload.
	//
	// Rules depend on repository type:
	//   • Text repo: allow .txt, block patches
	//   • Patch repo: allow .ups, block .txt
	//   • SPC repo: allow .spc, block .ups and .txt
	//
	// All repos block heavy binary formats (.7z, .cpk, .assets, .arc, etc.).
	//
	// The old .gitignore is deleted and replaced with a freshly generated one.


	bool UpdateGitignore(fsys::path const& file_location, bool const& allow_txt, bool const& allow_patches, bool const& allow_spc) {

		auto const gitignore_file = file_location / ".gitignore";

		std::cout << "Current gitignore: " << gitignore_file << std::endl;

		std::stringstream ss{};
		
		ss << "" << std::endl;
		ss << "*.7z" << std::endl;
		ss << "*.cpk" << std::endl;
		ss << "*.srd" << std::endl;
		ss << "*.sfl" << std::endl;
		ss << "*.stx" << std::endl;
		ss << "*.ab" << std::endl;
		ss << "*.pb" << std::endl;
		ss << "*.assets" << std::endl;
		ss << "*.arc" << std::endl;
		ss << "*_url.txt" << std::endl;
		ss << "*license.txt" << std::endl;
		ss << "autov3.txt" << std::endl;
		//ss << "../../../V3DailyManager/*" << std::endl;

		if (!allow_spc) {
			ss << "*.spc" << std::endl;
		}

		if (!allow_txt) {
			// Add .txt?
			ss << "*.txt" << std::endl;
		}

		if (!allow_patches) {
			// Add .ups patches?
			ss << "*.ups" << std::endl;
		}

		ss << "" << std::endl;

		return WriteTextAtomically(gitignore_file, ss.str());
	}

	// UpdateReadme()
	// DAILY updates both README.md (Italian) and README_EN.md (English).
	//
	// Steps:
	//   • Check if the files exist
	//   • Retrieve translation progress percentages via Files::GetPercentages()
	//   • Call UpdateReadmeIT() and UpdateReadmeEN() to regenerate content
	//
	// These READMEs are displayed publicly on the Daily repositories.


	bool UpdateReadme(fsys::path const& readme_location, fsys::path const& current_dir, std::string const& time,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo) {

		auto const readme_file_it = readme_location / "README.md";
		if (!fsys::is_regular_file(readme_file_it)) {
			std::cerr << "README file not found: " << readme_file_it << std::endl;
			return false;
		}

		auto const readme_file_en = readme_location / "README_EN.md";
		if (!fsys::is_regular_file(readme_file_en)) {
			std::cerr << "README file not found: " << readme_file_en << std::endl;
			return false;
		}

		std::vector<std::string> const percentages = Files::GetPercentages(current_dir);
		if (percentages.empty()) {
			std::cout << "Percentage report is missing or incomplete; existing README files are preserved." << std::endl;
			return true;
		}

		return UpdateReadmeIT(percentages, readme_file_it, time, repo_owner, patches_repo, text_repo, log_repo) &&
			UpdateReadmeEN(percentages, readme_file_en, time, repo_owner, patches_repo, text_repo, log_repo);
	}

	bool UpdateReadmeIT(std::vector<std::string> const& percentages, fsys::path const& readme_file_it, std::string const& update_time,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo) {

		std::stringstream ss{};
		ss << "## Info ##" << std::endl;
		ss << std::endl;
		ss << "Traduzione italiana del gioco \"Danganronpa V3: Killing Harmony\" (repository Daily del testo)." << std::endl;
		ss << std::endl;
		ss << "Se la repository non è stata aggiornata per settimane, per favore apri una \"issue\" su questa repository" << std::endl;
		ss << "o entra nel nostro server Discord per segnalare direttamente il problema (https://discord.gg/EZ4X3hxKYh)." << std::endl;
		ss << std::endl;
		ss << "Se non ti piace/convince come abbiamo tradotto qualcosa, facci sapere." << std::endl;
		ss << std::endl;
		ss << "I nostri canali Telegram sono @IndacoSub e @V3TraduzioneIta, unisciti se vuoi!" << std::endl;
		ss << std::endl;
		ss << "## Progressi ##" << std::endl;
		ss << std::endl;
		ss << "Ultimo aggiornamento (approssimativamente): " << update_time << std::endl;
		ss << std::endl;
		if (!percentages.empty()) {
			for (auto const& percent : percentages) {
				ss << percent << std::flush << std::endl << std::endl;
			}
		}
		else {
			ss << "Dati non disponibili. Per favore contattaci per segnalare il problema." << std::endl;
		}
		ss << std::endl;
		ss << "## Altri link ##" << std::endl;
		ss << std::endl;
		ss << "[Repo patch](" << VGitUtils::GetActualRepoURL(repo_owner, patches_repo) << ")" << std::endl << std::endl;
		ss << "[Repo testo](" << VGitUtils::GetActualRepoURL(repo_owner, text_repo) << ")" << std::endl << std::endl;
		ss << "[Repo logs](" << VGitUtils::GetActualRepoURL(repo_owner, log_repo) << ")" << std::endl << std::endl;

		return WriteTextAtomically(readme_file_it, ss.str());
	}

	bool UpdateReadmeEN(std::vector<std::string> const& percentages, fsys::path const& readme_file_en, std::string const& update_time,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo) {

		std::stringstream ss{};
		ss << "## Info ##" << std::endl;
		ss << std::endl;
		ss << "Italian translation for the game \"Danganronpa V3: Killing Harmony\" (Daily text repository)." << std::endl;
		ss << std::endl;
		ss << "If the repository hasn't been updated in some weeks, please open an issue on this repository" << std::endl;
		ss << "or join our Discord server to report the issue directly (https://discord.gg/EZ4X3hxKYh)." << std::endl;
		ss << std::endl;
		ss << "If you don't like how we translated something, please let us know." << std::endl;
		ss << std::endl;
		ss << "Our Telegram channels are @IndacoSub and @V3TraduzioneIta, join them if you want!" << std::endl;
		ss << std::endl;
		ss << "## Progress ##" << std::endl;
		ss << std::endl;
		ss << "Updated (approximatively): " << update_time << std::endl;
		ss << std::endl;
		if (!percentages.empty()) {
			for (auto const& percent : percentages) {
				ss << percent << std::flush << std::endl << std::endl;
			}
		}
		else {
			ss << "Unavailable data. Please contact us and report this problem." << std::endl;
		}
		ss << std::endl;
		ss << "## More links ##" << std::endl;
		ss << std::endl;
		ss << "[Patch repo](" << VGitUtils::GetActualRepoURL(repo_owner, patches_repo) << ")" << std::endl << std::endl;
		ss << "[Text repo](" << VGitUtils::GetActualRepoURL(repo_owner, text_repo) << ")" << std::endl << std::endl;
		ss << "[Logs repo](" << VGitUtils::GetActualRepoURL(repo_owner, log_repo) << ")" << std::endl << std::endl;

		return WriteTextAtomically(readme_file_en, ss.str());
	}
}

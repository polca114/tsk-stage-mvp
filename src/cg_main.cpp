
#include <winsdkver.h>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN 
#include <Windows.h>

#include <locale.h>
#include <filesystem>
#include <fstream>

/* SFML */
#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "winmm.lib")

#ifdef  _DEBUG
#pragma comment(lib, "sfml-system-d.lib")
#pragma comment(lib, "sfml-graphics-d.lib")
#pragma comment(lib, "sfml-window-d.lib")
#else
#pragma comment(lib, "sfml-system.lib")
#pragma comment(lib, "sfml-graphics.lib")
#pragma comment(lib, "sfml-window.lib")
#endif

#include "win_dialogue.h"
#include "win_filesystem.h"
#include "clst.h"
#include "sfml_main_window.h"
#include "daily_stage.h"

static bool IsStageId(const std::filesystem::path& selected) {
    std::error_code ec;
    if (std::filesystem::is_regular_file(selected / L"stage_story.flag", ec)) return true;
    const std::wstring leaf = selected.filename().wstring();
    static const wchar_t* ids[] = {
        L"st_1133001",
        L"st_1020001", L"st_1020002", L"st_1020004", L"st_1020005",
        L"st_1077001", L"st_1077002", L"st_1077003", L"st_1077004"
    };
    for (const auto* id : ids) if (leaf == id) return true;
    return false;
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ LPWSTR    lpCmdLine,
	_In_ int       nCmdShow)
{
	::setlocale(LC_ALL, ".utf8");

	bool bRet = clst::InitialiseSetting();
	if (!bRet)return 0;

	std::wstring selectedFolderPath = win_dialogue::SelectFolder(L"Select Stills/st_XXXXXXXX folder", nullptr);
	if (selectedFolderPath.empty())return 0;

	int startTextHandoff = 0;
	bool leafHandoff = false;

	// 283 has downloaded stage assets: play its daily story and CG through the
	// stage player. Other forms keep the original CG player.
	{
		std::filesystem::path selected = std::filesystem::path(selectedFolderPath);
		const std::wstring leaf = selected.filename().wstring();
		if (IsStageId(selected)) {
			std::filesystem::path assets = selected.parent_path().parent_path();
			std::filesystem::path game = assets.parent_path();
			const std::wstring id = leaf.substr(3);
			std::filesystem::path scenario = game / L"Adventure" / L"ImportChara" /
				(L"CharaScenario" + id + L".book.json");
			int grids = 0;
			int startText = 0;
			bool hasCg = false;
			try {
				std::ifstream f(scenario);
				daily::Json j = daily::Json::parse(f);
				grids = static_cast<int>(j.at("importGridList").size());
				if (grids >= 5) {
					const auto& rows = j.at("importGridList").at(4).at("rows");
					for (const auto& row : rows) {
						const auto& cells = row.at("strings");
						if (!cells.is_array() || cells.empty()) continue;
						const auto cmd = cells.at(0).get<std::string>();
						if (cmd == "BgEvent") { hasCg = true; break; }
						if (cells.size() > 13 && cells.at(13).is_string() && !cells.at(13).get<std::string>().empty()) ++startText;
					}
				}
			} catch (...) { grids = 0; }
			if (grids > 0) {
				try {
					daily::g_cgHandoff = false;
					{
						daily::Stage stage(selectedFolderPath, grids >= 5 ? 4 : 0);
						stage.run();
					}
					if (!daily::g_cgHandoff) return 0;
					// Stage stopped at BgEvent; continue into the normal CG player.
					// The H-scene is the first text entry after that BgEvent.
					if (hasCg) {
						startTextHandoff = startText;
						leafHandoff = true;
					}
				} catch (...) { /* fall back to CG player */ }
			}
		}
	}

	std::vector<std::wstring> folderPaths;
	size_t nFolderPathIndex = 0;
	if (size_t nPos = selectedFolderPath.find_last_of(L"\\/"); nPos != std::wstring::npos)
	{
		std::wstring_view parentFolderPath(&selectedFolderPath[0], nPos);
		win_filesystem::CreateFilePathList(parentFolderPath, {}, folderPaths);
		if (const auto& iter = std::find(folderPaths.begin(), folderPaths.end(), selectedFolderPath); iter != folderPaths.cend())
		{
			nFolderPathIndex = std::distance(folderPaths.begin(), iter);
		}
	}
	if (folderPaths.empty())return 0;

	CSfmlMainWindow sfmlMainWindow(U"TwinkleStar Player");
	sfmlMainWindow.setFont(clst::GetFontFilePath(), true, true);

	for (;;)
	{
		const std::wstring& folderPath = folderPaths[nFolderPathIndex];

		std::vector<std::string> atlasFilePaths;
		std::vector<std::string> skelFilePaths;
		clst::GetSpineList(folderPath, atlasFilePaths, skelFilePaths);
		if (skelFilePaths.empty())break;

		bool bRet = sfmlMainWindow.setSpineFromFile(atlasFilePaths, skelFilePaths, clst::IsSkelBinary());
		if (!bRet)break;

		std::vector<adv::TextDatum> textData;
		std::vector<std::string> animationNames;
		clst::SearchAndLoadScenarioFile(folderPath, textData, animationNames);
		sfmlMainWindow.setScenarioData(textData, animationNames);
		if (leafHandoff && folderPath == selectedFolderPath) sfmlMainWindow.setTextIndex(startTextHandoff);

		int iRet = sfmlMainWindow.display();
		if (iRet == 1)
		{
			++nFolderPathIndex;
			if (nFolderPathIndex > folderPaths.size() - 1)nFolderPathIndex = 0;
		}
		else if (iRet == 2)
		{
			--nFolderPathIndex;
			if (nFolderPathIndex > folderPaths.size() - 1)nFolderPathIndex = folderPaths.size() - 1;
		}
		else
		{
			break;
		}
	}

	return 0;
}
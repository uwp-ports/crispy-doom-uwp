// Basic Crispy Doom launcher with gamepad nav (SDL_Renderer)
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

// From Crispy's m_argv.c (C linkage)
extern "C" {
extern int myargc;
extern char **myargv;
int M_CheckParm(const char *check);
}

namespace fs = std::filesystem;
using List = std::vector<std::string>;

// Crispy expects UTF-8 paths (requires C++20 here)
static std::string ToUtf8(const fs::path &p)
{
	const auto u = p.u8string();
	return std::string(u.begin(), u.end());
}

static fs::path FromUtf8(const std::string &s)
{
	return fs::path(std::u8string(s.begin(), s.end()));
}

static std::string Lower(std::string s)
{
	for (auto &c : s) c = (char)std::tolower((unsigned char)c);
	return s;
}

static bool IsDeh(const std::string &p)
{
	const std::string l = Lower(p);
	return l.ends_with(".deh") || l.ends_with(".bex");
}

static void Scan(const fs::path &root, List &iwads, List &mods)
{
	std::error_code ec;
	fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
	for (; !ec && it != end; it.increment(ec))
	{
		std::error_code fileError;
		if (!it->is_regular_file(fileError)) continue;

		const std::string path = ToUtf8(it->path());
		const std::string ext = Lower(ToUtf8(it->path().extension()));

		if (ext == ".wad")
		{
			char magic[4] = {};
			std::ifstream(it->path(), std::ios::binary).read(magic, 4);
			(std::string(magic, 4) == "IWAD" ? iwads : mods).push_back(path);
		}
		else if (ext == ".deh" || ext == ".bex") mods.push_back(path);
	}
	std::sort(iwads.begin(), iwads.end());
	std::sort(mods.begin(), mods.end());
}

static void AppendArgs(const List &extra)
{
	char **argv = (char **)std::malloc((myargc + extra.size() + 1) * sizeof(char *));
	if (!argv) return;

	int argc = 0;
	for (; argc < myargc; ++argc) argv[argc] = myargv[argc];
	for (auto &a : extra) argv[argc++] = SDL_strdup(a.c_str());
	argv[argc] = nullptr;

	// The old array is left alone, since we don't know how it was allocated.
	myargv = argv;
	myargc = argc;
}

extern "C" void RunLauncher(const char *dataDir)
{
	// Respect an explicit command line.
	if (!dataDir || M_CheckParm("-iwad")) return;

	const fs::path root = FromUtf8(dataDir);

	// Keep the save file in app storage, which is always writable.
	std::string saveDir;
	if (char *pref = SDL_GetPrefPath("crispy", "launcher"))
	{
		saveDir = pref;
		SDL_free(pref);
	}
	const fs::path saveFile = FromUtf8(saveDir + "launcher_last.txt");

	List iwads, mods, picked; // picked is in load order
	Scan(root, iwads, mods);

	std::string iwad, line;
	std::ifstream in(saveFile);
	std::getline(in, iwad);
	while (std::getline(in, line))
		if (std::find(mods.begin(), mods.end(), line) != mods.end()) picked.push_back(line);
	in.close();
	if (std::find(iwads.begin(), iwads.end(), iwad) == iwads.end())
		iwad = iwads.empty() ? "" : iwads[0];

	if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) return;
	SDL_Window *win = SDL_CreateWindow("Launcher", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN_DESKTOP);
	SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : nullptr;
	if (!ren)
	{
		SDL_Log("Launcher: %s", SDL_GetError());
		if (win) SDL_DestroyWindow(win);
		SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
		return;
	}

	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

	ImGui_ImplSDL2_InitForSDLRenderer(win, ren);
	ImGui_ImplSDLRenderer2_Init(ren);

	auto label = [&](const std::string &p) { return ToUtf8(FromUtf8(p).lexically_relative(root)); };
	bool launch = false, first = true;

	while (!launch)
	{
		SDL_Event e;
		while (SDL_PollEvent(&e))
		{
			ImGui_ImplSDL2_ProcessEvent(&e);
			if (e.type == SDL_QUIT) std::exit(0);
		}
		ImGui_ImplSDLRenderer2_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		ImGui::NewFrame();

		const ImVec2 size = io.DisplaySize;
		io.FontGlobalScale = size.y / 540.0f;
		// inset 5% for TV overscan
		ImGui::SetNextWindowPos(ImVec2(size.x * .05f, size.y * .05f));
		ImGui::SetNextWindowSize(ImVec2(size.x * .9f, size.y * .9f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::Begin("Crispy Doom 7.2", nullptr, ImGuiWindowFlags_NoDecoration);
		ImGui::PopStyleVar();
		ImGui::TextUnformatted("Crispy Doom    Start: Launch current config   Y: Clear selected mods");

		ImGui::BeginChild("iwads", ImVec2(size.x * .3f, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
		ImGui::TextUnformatted("Game");
		for (auto &p : iwads)
		{
			const std::string text = label(p) + "###" + p;
			if (ImGui::Selectable(text.c_str(), p == iwad)) iwad = p;
			if (first && p == iwad) ImGui::SetItemDefaultFocus();
		}
		if (iwads.empty()) ImGui::TextWrapped("No IWADs found in %s", dataDir);
		ImGui::EndChild();
		ImGui::SameLine();

		ImGui::BeginChild("mods", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
		ImGui::TextUnformatted("Mods");
		for (auto &p : mods)
		{
			auto at = std::find(picked.begin(), picked.end(), p);
			const bool on = at != picked.end();
			std::string text = (on ? "[" + std::to_string(at - picked.begin() + 1) + "] " : "[ ] ")
				+ label(p) + "###" + p;
			if (ImGui::Selectable(text.c_str(), on))
			{
				if (on) picked.erase(at);
				else picked.push_back(p);
			}
		}
		ImGui::EndChild();

		if (!iwads.empty() && ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false)) launch = true;
		else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false)) picked.clear();
		ImGui::End();
		first = false;

		ImGui::Render();
		SDL_RenderSetScale(ren, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
		SDL_RenderClear(ren);
		ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), ren);
		SDL_RenderPresent(ren);
	}

	std::ofstream out(saveFile, std::ios::trunc);
	out << iwad << '\n';
	for (auto &p : picked) out << p << '\n';
	out.close();

	// WADs go after -file and patches after -deh, each in selection order.
	List args = { "-iwad", iwad }, wads, patches;
	for (auto &p : picked) (IsDeh(p) ? patches : wads).push_back(p);
	if (!wads.empty())
	{
		args.push_back("-file");
		args.insert(args.end(), wads.begin(), wads.end());
	}
	if (!patches.empty())
	{
		args.push_back("-deh");
		args.insert(args.end(), patches.begin(), patches.end());
	}
	AppendArgs(args);

	// Release everything so the engine can create its own window.
	ImGui_ImplSDLRenderer2_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	ImGui::DestroyContext();
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
}

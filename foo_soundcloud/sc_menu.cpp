#include "stdafx.h"
#include "sc_helpers.h"

static const GUID guid_mainmenu_group_sc = { 0xa1b7d940, 0x0c2e, 0x4f5a, { 0x8d, 0x33, 0x7b, 0x02, 0xe6, 0x5f, 0x91, 0x20 } };
static const GUID guid_cmd_search       = { 0xa1b7d940, 0x0c2e, 0x4f5a, { 0x8d, 0x33, 0x7b, 0x02, 0xe6, 0x5f, 0x91, 0x21 } };
static const GUID guid_cmd_open_url     = { 0xa1b7d940, 0x0c2e, 0x4f5a, { 0x8d, 0x33, 0x7b, 0x02, 0xe6, 0x5f, 0x91, 0x22 } };
static const GUID guid_cmd_likes        = { 0xa1b7d940, 0x0c2e, 0x4f5a, { 0x8d, 0x33, 0x7b, 0x02, 0xe6, 0x5f, 0x91, 0x23 } };
static const GUID guid_cmd_playlists    = { 0xa1b7d940, 0x0c2e, 0x4f5a, { 0x8d, 0x33, 0x7b, 0x02, 0xe6, 0x5f, 0x91, 0x24 } };
static const GUID guid_cmd_mytracks     = { 0xa1b7d940, 0x0c2e, 0x4f5a, { 0x8d, 0x33, 0x7b, 0x02, 0xe6, 0x5f, 0x91, 0x25 } };

// Grupa "SoundCloud" w menu Library
static mainmenu_group_popup_factory g_mainmenu_group(
	guid_mainmenu_group_sc, mainmenu_groups::library, mainmenu_commands::sort_priority_dontcare, "SoundCloud");

class mainmenu_commands_sc : public mainmenu_commands {
public:
	enum {
		cmd_search = 0,
		cmd_open_url,
		cmd_likes,
		cmd_playlists,
		cmd_mytracks,
		cmd_total
	};

	t_uint32 get_command_count() override { return cmd_total; }

	GUID get_command(t_uint32 p_index) override {
		switch (p_index) {
			case cmd_search:    return guid_cmd_search;
			case cmd_open_url:  return guid_cmd_open_url;
			case cmd_likes:     return guid_cmd_likes;
			case cmd_playlists: return guid_cmd_playlists;
			case cmd_mytracks:  return guid_cmd_mytracks;
			default: uBugCheck();
		}
	}

	void get_name(t_uint32 p_index, pfc::string_base& p_out) override {
		switch (p_index) {
			case cmd_search:    p_out = "Search tracks..."; break;
			case cmd_open_url:  p_out = "Open URL..."; break;
			case cmd_likes:     p_out = "My likes"; break;
			case cmd_playlists: p_out = "My playlists and albums..."; break;
			case cmd_mytracks:  p_out = "My tracks"; break;
			default: uBugCheck();
		}
	}

	bool get_description(t_uint32 p_index, pfc::string_base& p_out) override {
		switch (p_index) {
			case cmd_search:    p_out = "Searches for tracks on SoundCloud"; return true;
			case cmd_open_url:  p_out = "Adds a track, playlist or album from a soundcloud.com URL"; return true;
			case cmd_likes:     p_out = "Loads liked tracks from your SoundCloud account"; return true;
			case cmd_playlists: p_out = "Shows playlists and albums from your SoundCloud account"; return true;
			case cmd_mytracks:  p_out = "Loads tracks published on your SoundCloud account"; return true;
			default: return false;
		}
	}

	GUID get_parent() override { return guid_mainmenu_group_sc; }

	void execute(t_uint32 p_index, service_ptr_t<service_base>) override {
		switch (p_index) {
			case cmd_search:
				sc::showSearchDialog();
				break;
			case cmd_open_url:
				sc::showUrlDialog();
				break;
			case cmd_likes:
				sc::runAsync(
					[](abort_callback& abort) {
						uint64_t uid = sc::getMyUserId(abort);
						auto tracks = sc::getUserLikes(uid, abort);
						std::vector<uint64_t> ids;
						for (auto& t : tracks) ids.push_back(t.id);
						return ids;
					},
					[](std::vector<uint64_t> ids) {
						sc::addTracksToNamedPlaylist(ids, "SoundCloud: Likes", true, true, false);
					});
				break;
			case cmd_playlists:
				sc::showMyPlaylistsDialog();
				break;
			case cmd_mytracks:
				sc::runAsync(
					[](abort_callback& abort) {
						uint64_t uid = sc::getMyUserId(abort);
						auto tracks = sc::getUserTracks(uid, abort);
						std::vector<uint64_t> ids;
						for (auto& t : tracks) ids.push_back(t.id);
						return ids;
					},
					[](std::vector<uint64_t> ids) {
						sc::addTracksToNamedPlaylist(ids, "SoundCloud: My tracks", true, true, false);
					});
				break;
		}
	}
};

static mainmenu_commands_factory_t<mainmenu_commands_sc> g_mainmenu_commands_sc_factory;

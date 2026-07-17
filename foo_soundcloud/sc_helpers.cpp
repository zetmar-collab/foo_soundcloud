#include "stdafx.h"
#include "sc_helpers.h"

namespace sc {

void reportError(const std::string& msg) {
	fb2k::inMainThread([msg] {
		console::formatter() << "[SoundCloud] Error: " << msg.c_str();
		popup_message::g_show(msg.c_str(), "SoundCloud");
	});
}

void runAsync(std::function<std::vector<uint64_t>(abort_callback&)> work,
              std::function<void(std::vector<uint64_t>)> onDoneMainThread) {
	std::thread([work, onDoneMainThread] {
		try {
			abort_callback_dummy abort;
			std::vector<uint64_t> ids = work(abort);
			fb2k::inMainThread([onDoneMainThread, ids] { onDoneMainThread(ids); });
		} catch (std::exception& e) {
			reportError(e.what());
		}
	}).detach();
}

static std::vector<std::string> makeUrls(const std::vector<uint64_t>& ids) {
	std::vector<std::string> urls;
	urls.reserve(ids.size());
	for (uint64_t id : ids) urls.push_back("soundcloud://track/" + std::to_string(id));
	return urls;
}

static void processAndThen(const std::vector<uint64_t>& ids, std::function<void(metadb_handle_list_cref)> then) {
	auto urls = std::make_shared<std::vector<std::string>>(makeUrls(ids));
	pfc::list_t<const char*> ptrs;
	for (auto& u : *urls) ptrs.add_item(u.c_str());
	auto notify = process_locations_notify::create([then, urls](metadb_handle_list_cref items) {
		then(items);
	});
	playlist_incoming_item_filter_v2::get()->process_locations_async(
		ptrs,
		playlist_incoming_item_filter_v2::op_flag_delay_ui | playlist_incoming_item_filter_v2::op_flag_no_filter,
		"*", "",
		core_api::get_main_window(),
		notify);
}

static void startPlaybackAt(t_size playlist, t_size item) {
	auto plm = playlist_manager::get();
	plm->set_active_playlist(playlist);
	plm->playlist_set_focus_item(playlist, item);
	playback_control::get()->start(playback_control::track_command_settrack);
}

void addTracksToNamedPlaylist(std::vector<uint64_t> ids, pfc::string8 playlistName, bool clearFirst, bool activate, bool play) {
	if (ids.empty()) { reportError("The track list is empty"); return; }
	processAndThen(ids, [playlistName, clearFirst, activate, play](metadb_handle_list_cref items) {
		if (items.get_count() == 0) return;
		auto plm = playlist_manager::get();
		t_size pl = plm->find_or_create_playlist(playlistName);
		if (pl == SIZE_MAX) return;
		if (clearFirst) plm->playlist_clear(pl);
		t_size firstNew = plm->playlist_get_item_count(pl);
		plm->playlist_add_items(pl, items, pfc::bit_array_false());
		if (activate) plm->set_active_playlist(pl);
		if (play) startPlaybackAt(pl, firstNew);
		console::formatter() << "[SoundCloud] Added " << (unsigned)items.get_count() << " tracks to playlist: " << playlistName;
	});
}

void addTracksToActivePlaylist(std::vector<uint64_t> ids, bool play) {
	if (ids.empty()) return;
	processAndThen(ids, [play](metadb_handle_list_cref items) {
		if (items.get_count() == 0) return;
		auto plm = playlist_manager::get();
		t_size pl = plm->get_active_playlist();
		if (pl == SIZE_MAX) {
			pl = plm->find_or_create_playlist("SoundCloud");
			plm->set_active_playlist(pl);
		}
		t_size firstNew = plm->playlist_get_item_count(pl);
		plm->playlist_add_items(pl, items, pfc::bit_array_false());
		if (play) startPlaybackAt(pl, firstNew);
	});
}

} // namespace sc

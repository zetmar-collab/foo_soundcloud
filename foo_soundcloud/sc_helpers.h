#pragma once
#include "stdafx.h"
#include "sc_api.h"

namespace sc {

	// Wywolywac z watku glownego. Dodaje utwory (po id) do playlisty o podanej nazwie.
	// clearFirst - wyczysc playliste przed dodaniem; activate - przelacz na nia; play - rozpocznij odtwarzanie.
	void addTracksToNamedPlaylist(std::vector<uint64_t> ids, pfc::string8 playlistName, bool clearFirst, bool activate, bool play);

	// Wywolywac z watku glownego. Dodaje utwory do aktywnej playlisty (opcjonalnie odtwarza pierwszy dodany).
	void addTracksToActivePlaylist(std::vector<uint64_t> ids, bool play);

	// Uruchamia prace w tle; wynik (lista id) trafia do onDone w watku glownym.
	// Bledy sa raportowane uzytkownikowi (konsola + okienko).
	void runAsync(std::function<std::vector<uint64_t>(abort_callback&)> work,
	              std::function<void(std::vector<uint64_t>)> onDoneMainThread);

	void reportError(const std::string& msg);

	// Okna dialogowe (sc_dialogs.cpp)
	void showSearchDialog();
	void showUrlDialog();
	void showMyPlaylistsDialog();

} // namespace sc

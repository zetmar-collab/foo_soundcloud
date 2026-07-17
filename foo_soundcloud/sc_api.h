#pragma once
#include "stdafx.h"

// Konfiguracja (preferencje)
extern cfg_var_legacy::cfg_string cfg_client_id;      // reczne nadpisanie client_id (opcjonalne)
extern cfg_var_legacy::cfg_string cfg_client_id_auto; // client_id pobrany automatycznie ze strony soundcloud.com
extern cfg_var_legacy::cfg_string cfg_oauth_token;    // token OAuth (opcjonalny - daje dostep do prywatnych danych konta)
extern cfg_var_legacy::cfg_string cfg_profile_url;    // adres profilu uzytkownika, np. https://soundcloud.com/nazwa

namespace sc {

	struct Track {
		uint64_t id = 0;
		std::string title;
		std::string artist;
		std::string album;
		std::string genre;
		std::string permalink;
		std::string date; // YYYY-MM-DD
		double duration = 0; // sekundy
	};

	struct PlaylistInfo {
		uint64_t id = 0;
		std::string title;
		std::string kind; // "playlista" / "album"
		size_t trackCount = 0;
	};

	// Pamiec podreczna metadanych utworow (na czas sesji)
	bool cacheGet(uint64_t id, Track& out);
	void cachePut(const Track& t);

	// Wyjatek z czytelnym komunikatem (UTF-8)
	class Error : public std::runtime_error {
	public:
		Error(const std::string& msg) : std::runtime_error(msg) {}
	};

	std::string getClientId(abort_callback& abort); // z konfiguracji lub scraping strony
	void invalidateClientId();

	// Podstawowe operacje API (api-v2.soundcloud.com)
	Track getTrack(uint64_t id, abort_callback& abort);
	std::vector<Track> searchTracks(const std::string& query, size_t limit, abort_callback& abort);
	std::string getStreamUrl(uint64_t trackId, abort_callback& abort);

	// Rozwiazywanie adresow soundcloud.com; zwraca liste id utworow (1 dla utworu, N dla playlisty/albumu)
	// outName - tytul playlisty/albumu (puste dla pojedynczego utworu)
	std::vector<uint64_t> resolvePageUrl(const std::string& pageUrl, std::string& outName, abort_callback& abort);

	// Dane uzytkownika: przez token OAuth (/me) albo przez adres profilu z preferencji
	uint64_t getMyUserId(abort_callback& abort);
	std::vector<Track> getUserLikes(uint64_t userId, abort_callback& abort);
	std::vector<Track> getUserTracks(uint64_t userId, abort_callback& abort);
	std::vector<PlaylistInfo> getUserPlaylists(uint64_t userId, abort_callback& abort);
	std::vector<uint64_t> getPlaylistTracks(uint64_t playlistId, abort_callback& abort);

} // namespace sc

#include "stdafx.h"
#include "sc_api.h"

#include "json.hpp"
using nlohmann::json;

// GUID-y zmiennych konfiguracyjnych
static const GUID guid_cfg_client_id      = { 0x8e1c4f21, 0x62a3, 0x4d9b, { 0x9c, 0x11, 0x5a, 0x7e, 0x30, 0xd2, 0x44, 0x01 } };
static const GUID guid_cfg_client_id_auto = { 0x8e1c4f21, 0x62a3, 0x4d9b, { 0x9c, 0x11, 0x5a, 0x7e, 0x30, 0xd2, 0x44, 0x02 } };
static const GUID guid_cfg_oauth_token    = { 0x8e1c4f21, 0x62a3, 0x4d9b, { 0x9c, 0x11, 0x5a, 0x7e, 0x30, 0xd2, 0x44, 0x03 } };
static const GUID guid_cfg_profile_url    = { 0x8e1c4f21, 0x62a3, 0x4d9b, { 0x9c, 0x11, 0x5a, 0x7e, 0x30, 0xd2, 0x44, 0x04 } };

cfg_var_legacy::cfg_string cfg_client_id(guid_cfg_client_id, "");
cfg_var_legacy::cfg_string cfg_client_id_auto(guid_cfg_client_id_auto, "");
cfg_var_legacy::cfg_string cfg_oauth_token(guid_cfg_oauth_token, "");
cfg_var_legacy::cfg_string cfg_profile_url(guid_cfg_profile_url, "");

namespace sc {

// ---------------------------------------------------------------- cache

static std::mutex g_cacheMutex;
static std::map<uint64_t, Track> g_cache;

bool cacheGet(uint64_t id, Track& out) {
	std::lock_guard<std::mutex> lock(g_cacheMutex);
	auto it = g_cache.find(id);
	if (it == g_cache.end()) return false;
	out = it->second;
	return true;
}

void cachePut(const Track& t) {
	std::lock_guard<std::mutex> lock(g_cacheMutex);
	g_cache[t.id] = t;
}

// ---------------------------------------------------------------- HTTP

static std::string readAll(file::ptr f, abort_callback& abort) {
	std::string out;
	char buf[16384];
	for (;;) {
		t_size got = f->read(buf, sizeof(buf), abort);
		if (got == 0) break;
		out.append(buf, got);
		if (out.size() > (64u << 20)) throw Error("Server response too large");
	}
	return out;
}

// Zwraca tresc odpowiedzi; status HTTP w outStatus (np. 200)
static std::string httpGet(const std::string& url, abort_callback& abort, bool withAuth, int* outStatus = nullptr) {
	auto request = http_client::get()->create_request("GET");
	request->add_header("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) foobar2000/2.x foo_soundcloud/1.0");
	if (withAuth) {
		const char* token = cfg_oauth_token.get_ptr();
		if (token != nullptr && token[0] != 0) {
			pfc::string8 header = "Authorization: OAuth ";
			header += token;
			request->add_header(header);
		}
	}
	file::ptr f = request->run_ex(url.c_str(), abort);
	// Linia statusu moze miec postac "200 OK" albo "HTTP/1.1 200 OK" - bierzemy pierwsza liczbe.
	// Brak mozliwosci odczytu statusu (-1) nie jest bledem; run_ex i tak rzuca przy awarii polaczenia.
	int status = -1;
	http_reply::ptr reply;
	if (f->service_query_t(reply)) {
		pfc::string8 line;
		reply->get_status(line);
		const char* s = line.get_ptr();
		while (*s != 0 && !isdigit((unsigned char)*s)) ++s;
		int v = atoi(s);
		if (v >= 100 && v <= 599) status = v;
	}
	if (outStatus != nullptr) *outStatus = status;
	std::string body = readAll(f, abort);
	if (outStatus == nullptr && status != -1 && (status < 200 || status >= 300)) {
		throw Error("HTTP error " + std::to_string(status) + " for " + url);
	}
	return body;
}

static std::string urlEncode(const std::string& in) {
	static const char* hex = "0123456789ABCDEF";
	std::string out;
	for (unsigned char c : in) {
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
		else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
	}
	return out;
}

// ---------------------------------------------------------------- client_id

static std::mutex g_clientIdMutex; // pojedynczy przebieg scrapingu; chroni tez cfg_client_id_auto

// Szybkie wyszukiwanie tekstowe zamiast std::regex - zminifikowane pliki JS maja
// po kilka MB i std::regex potrafi mielic je minutami.
static std::vector<std::string> findAssetUrls(const std::string& html) {
	std::vector<std::string> assets;
	const std::string prefix = "https://a-v2.sndcdn.com/assets/";
	size_t pos = 0;
	while ((pos = html.find(prefix, pos)) != std::string::npos) {
		size_t end = pos + prefix.size();
		while (end < html.size()) {
			char c = html[end];
			if (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_') ++end;
			else break;
		}
		std::string url = html.substr(pos, end - pos);
		if (url.size() > 3 && url.compare(url.size() - 3, 3, ".js") == 0) assets.push_back(url);
		pos = end;
	}
	return assets;
}

static std::string findClientIdIn(const std::string& js) {
	size_t pos = 0;
	while ((pos = js.find("client_id", pos)) != std::string::npos) {
		size_t p = pos + 9;
		while (p < js.size() && (js[p] == ' ' || js[p] == '\t')) ++p;
		if (p < js.size() && (js[p] == ':' || js[p] == '=')) {
			++p;
			while (p < js.size() && (js[p] == ' ' || js[p] == '\t')) ++p;
			if (p < js.size() && js[p] == '"') {
				size_t start = ++p;
				while (p < js.size() && isalnum((unsigned char)js[p])) ++p;
				if (p < js.size() && js[p] == '"' && p - start >= 16 && p - start <= 64)
					return js.substr(start, p - start);
			}
		}
		pos += 9;
	}
	return std::string();
}

static std::string scrapeClientId(abort_callback& abort) {
	console::info("[SoundCloud] Fetching client_id from soundcloud.com...");
	std::string html = httpGet("https://soundcloud.com/discover", abort, false);
	std::vector<std::string> assets = findAssetUrls(html);
	for (auto it = assets.rbegin(); it != assets.rend(); ++it) {
		abort.check();
		std::string id = findClientIdIn(httpGet(*it, abort, false));
		if (!id.empty()) return id;
	}
	throw Error("Could not automatically obtain a client_id from soundcloud.com. Enter one manually in Preferences > Tools > SoundCloud.");
}

std::string getClientId(abort_callback& abort) {
	if (!cfg_client_id.is_empty()) return cfg_client_id.get_ptr();
	std::lock_guard<std::mutex> lock(g_clientIdMutex);
	if (!cfg_client_id_auto.is_empty()) return cfg_client_id_auto.get_ptr();
	std::string fresh = scrapeClientId(abort);
	cfg_client_id_auto = fresh.c_str();
	console::info("[SoundCloud] Obtained a new client_id");
	return fresh;
}

void invalidateClientId() {
	std::lock_guard<std::mutex> lock(g_clientIdMutex);
	cfg_client_id_auto = "";
}

// ---------------------------------------------------------------- API core

static json apiGetUrl(std::string url, abort_callback& abort) {
	std::string clientId = getClientId(abort);
	auto buildUrl = [&](const std::string& id) {
		std::string u = url;
		u += (u.find('?') == std::string::npos) ? "?" : "&";
		u += "client_id=" + id;
		return u;
	};
	int status = -1;
	std::string body = httpGet(buildUrl(clientId), abort, true, &status);
	if ((status == 401 || status == 403) && cfg_client_id.is_empty()) {
		// client_id mogl wygasnac - pobierz swiezy i sprobuj ponownie
		invalidateClientId();
		clientId = getClientId(abort);
		body = httpGet(buildUrl(clientId), abort, true, &status);
	}
	if (status != -1 && (status < 200 || status >= 300)) {
		std::string msg = "SoundCloud API: HTTP error " + std::to_string(status);
		if (status == 401) msg += " (unauthorized - check client_id / token in preferences)";
		if (status == 404) msg += " (not found)";
		throw Error(msg);
	}
	try {
		return json::parse(body);
	} catch (std::exception&) {
		throw Error("SoundCloud API: invalid JSON response");
	}
}

static json apiGet(const std::string& pathWithQuery, abort_callback& abort) {
	return apiGetUrl("https://api-v2.soundcloud.com" + pathWithQuery, abort);
}

// ---------------------------------------------------------------- parsowanie utworow

static std::string jstr(const json& j, const char* key) {
	auto it = j.find(key);
	if (it != j.end() && it->is_string()) return it->get<std::string>();
	return std::string();
}

static Track trackFromJson(const json& j) {
	Track t;
	t.id = j.value("id", (uint64_t)0);
	t.title = jstr(j, "title");
	t.duration = j.value("duration", 0.0) / 1000.0;
	t.genre = jstr(j, "genre");
	t.permalink = jstr(j, "permalink_url");
	auto user = j.find("user");
	if (user != j.end() && user->is_object()) t.artist = jstr(*user, "username");
	auto pub = j.find("publisher_metadata");
	if (pub != j.end() && pub->is_object()) {
		t.album = jstr(*pub, "album_title");
		std::string a = jstr(*pub, "artist");
		if (!a.empty()) t.artist = a;
	}
	std::string date = jstr(j, "display_date");
	if (date.empty()) date = jstr(j, "created_at");
	if (date.size() >= 10) t.date = date.substr(0, 10);
	return t;
}

static bool isFullTrackJson(const json& j) {
	return j.is_object() && j.contains("title") && j.contains("user");
}

Track getTrack(uint64_t id, abort_callback& abort) {
	Track t;
	if (cacheGet(id, t)) return t;
	json j = apiGet("/tracks/" + std::to_string(id), abort);
	t = trackFromJson(j);
	if (t.id == 0) throw Error("Track not found, id " + std::to_string(id));
	cachePut(t);
	return t;
}

// Pobiera pelne metadane dla listy id (porcjami po 50) i wypelnia cache
static void fetchTracksBatch(const std::vector<uint64_t>& ids, abort_callback& abort) {
	std::vector<uint64_t> missing;
	Track tmp;
	for (uint64_t id : ids) if (!cacheGet(id, tmp)) missing.push_back(id);
	for (size_t i = 0; i < missing.size(); i += 50) {
		abort.check();
		std::string list;
		for (size_t k = i; k < missing.size() && k < i + 50; ++k) {
			if (!list.empty()) list += "%2C";
			list += std::to_string(missing[k]);
		}
		json arr = apiGet("/tracks?ids=" + list, abort);
		if (arr.is_array()) {
			for (auto& j : arr) {
				if (!isFullTrackJson(j)) continue;
				Track t = trackFromJson(j);
				if (t.id != 0) cachePut(t);
			}
		}
	}
}

// ---------------------------------------------------------------- wyszukiwanie

std::vector<Track> searchTracks(const std::string& query, size_t limit, abort_callback& abort) {
	json j = apiGet("/search/tracks?q=" + urlEncode(query) + "&limit=" + std::to_string(limit), abort);
	std::vector<Track> out;
	auto coll = j.find("collection");
	if (coll != j.end() && coll->is_array()) {
		for (auto& item : *coll) {
			if (!isFullTrackJson(item)) continue;
			Track t = trackFromJson(item);
			if (t.id == 0) continue;
			cachePut(t);
			out.push_back(t);
		}
	}
	return out;
}

// ---------------------------------------------------------------- stream

std::string getStreamUrl(uint64_t trackId, abort_callback& abort) {
	json j = apiGet("/tracks/" + std::to_string(trackId), abort);
	auto media = j.find("media");
	if (media == j.end() || !media->is_object()) throw Error("Track has no available streams (may require a Go+ subscription)");
	auto transcodings = media->find("transcodings");
	if (transcodings == media->end() || !transcodings->is_array()) throw Error("Track has no available streams");

	// Preferuj strumien progresywny (zwykly MP3 przez HTTP), potem HLS
	std::string chosen;
	int chosenScore = -1;
	for (auto& tr : *transcodings) {
		std::string url = jstr(tr, "url");
		if (url.empty()) continue;
		std::string protocol;
		auto fmt = tr.find("format");
		if (fmt != tr.end() && fmt->is_object()) protocol = jstr(*fmt, "protocol");
		int score = 0;
		if (protocol == "progressive") score = 2;
		else if (protocol == "hls") score = 1;
		if (score > chosenScore) { chosenScore = score; chosen = url; }
	}
	if (chosen.empty()) throw Error("No supported stream for this track");

	std::string sep = (chosen.find('?') == std::string::npos) ? "?" : "&";
	std::string auth = jstr(j, "track_authorization");
	if (!auth.empty()) chosen += sep + "track_authorization=" + urlEncode(auth);

	json res = apiGetUrl(chosen, abort);
	std::string streamUrl = jstr(res, "url");
	if (streamUrl.empty()) throw Error("SoundCloud did not return a stream URL");
	return streamUrl;
}

// ---------------------------------------------------------------- resolve

static json resolve(const std::string& pageUrl, abort_callback& abort) {
	return apiGet("/resolve?url=" + urlEncode(pageUrl), abort);
}

std::vector<uint64_t> resolvePageUrl(const std::string& pageUrl, std::string& outName, abort_callback& abort) {
	outName.clear();
	json j = resolve(pageUrl, abort);
	std::string kind = jstr(j, "kind");
	std::vector<uint64_t> ids;
	if (kind == "track") {
		Track t = trackFromJson(j);
		if (t.id == 0) throw Error("Could not read the track");
		cachePut(t);
		ids.push_back(t.id);
	} else if (kind == "playlist") {
		outName = jstr(j, "title");
		auto tracks = j.find("tracks");
		if (tracks != j.end() && tracks->is_array()) {
			for (auto& tj : *tracks) {
				uint64_t id = tj.value("id", (uint64_t)0);
				if (id == 0) continue;
				if (isFullTrackJson(tj)) cachePut(trackFromJson(tj));
				ids.push_back(id);
			}
		}
		fetchTracksBatch(ids, abort);
	} else if (kind == "user") {
		throw Error("This URL points to a user profile - provide a track, playlist or album URL");
	} else {
		throw Error("Unsupported SoundCloud resource type: " + kind);
	}
	return ids;
}

// ---------------------------------------------------------------- dane uzytkownika

uint64_t getMyUserId(abort_callback& abort) {
	if (!cfg_oauth_token.is_empty()) {
		json j = apiGet("/me", abort);
		uint64_t id = j.value("id", (uint64_t)0);
		if (id != 0) return id;
	}
	if (!cfg_profile_url.is_empty()) {
		json j = resolve(cfg_profile_url.get_ptr(), abort);
		if (jstr(j, "kind") == "user") {
			uint64_t id = j.value("id", (uint64_t)0);
			if (id != 0) return id;
		}
		throw Error("The profile URL in preferences does not point to a SoundCloud user");
	}
	throw Error("Configure your account: enter an OAuth token or your profile URL in Preferences > Tools > SoundCloud");
}

// Pobiera kolejne strony (collection/next_href), item moze byc opakowany w klucz "track"
static std::vector<Track> collectTrackPages(std::string url, size_t maxItems, abort_callback& abort) {
	std::vector<Track> out;
	for (int page = 0; page < 20 && !url.empty() && out.size() < maxItems; ++page) {
		abort.check();
		json j = apiGetUrl(url, abort);
		auto coll = j.find("collection");
		if (coll == j.end() || !coll->is_array()) break;
		for (auto& item : *coll) {
			const json* tj = &item;
			auto inner = item.find("track");
			if (inner != item.end() && inner->is_object()) tj = &*inner;
			if (!isFullTrackJson(*tj)) continue;
			Track t = trackFromJson(*tj);
			if (t.id == 0) continue;
			cachePut(t);
			out.push_back(t);
		}
		url = jstr(j, "next_href");
	}
	return out;
}

std::vector<Track> getUserLikes(uint64_t userId, abort_callback& abort) {
	return collectTrackPages("https://api-v2.soundcloud.com/users/" + std::to_string(userId) + "/track_likes?limit=100", 1000, abort);
}

std::vector<Track> getUserTracks(uint64_t userId, abort_callback& abort) {
	return collectTrackPages("https://api-v2.soundcloud.com/users/" + std::to_string(userId) + "/tracks?limit=100", 1000, abort);
}

std::vector<PlaylistInfo> getUserPlaylists(uint64_t userId, abort_callback& abort) {
	std::vector<PlaylistInfo> out;
	auto grab = [&](const std::string& endpoint, const char* kindLabel) {
		std::string url = "https://api-v2.soundcloud.com/users/" + std::to_string(userId) + endpoint + "?limit=50";
		for (int page = 0; page < 10 && !url.empty(); ++page) {
			abort.check();
			json j = apiGetUrl(url, abort);
			auto coll = j.find("collection");
			if (coll == j.end() || !coll->is_array()) break;
			for (auto& item : *coll) {
				const json* pj = &item;
				auto inner = item.find("playlist");
				if (inner != item.end() && inner->is_object()) pj = &*inner;
				if (!pj->is_object()) continue;
				PlaylistInfo p;
				p.id = pj->value("id", (uint64_t)0);
				p.title = jstr(*pj, "title");
				p.trackCount = pj->value("track_count", (size_t)0);
				p.kind = kindLabel;
				if (p.id != 0) out.push_back(p);
			}
			url = jstr(j, "next_href");
		}
	};
	grab("/playlists_without_albums", "playlist");
	grab("/albums", "album");
	if (out.empty()) grab("/playlists", "playlist");
	// playlisty polubione przez uzytkownika
	{
		std::string url = "https://api-v2.soundcloud.com/users/" + std::to_string(userId) + "/playlist_likes?limit=50";
		try {
			for (int page = 0; page < 5 && !url.empty(); ++page) {
				abort.check();
				json j = apiGetUrl(url, abort);
				auto coll = j.find("collection");
				if (coll == j.end() || !coll->is_array()) break;
				for (auto& item : *coll) {
					const json* pj = &item;
					auto inner = item.find("playlist");
					if (inner != item.end() && inner->is_object()) pj = &*inner;
					if (!pj->is_object()) continue;
					PlaylistInfo p;
					p.id = pj->value("id", (uint64_t)0);
					p.title = jstr(*pj, "title");
					p.trackCount = pj->value("track_count", (size_t)0);
					p.kind = "liked";
					if (p.id != 0) out.push_back(p);
				}
				url = jstr(j, "next_href");
			}
		} catch (Error&) { /* polubione playlisty sa opcjonalne */ }
	}
	return out;
}

std::vector<uint64_t> getPlaylistTracks(uint64_t playlistId, abort_callback& abort) {
	json j = apiGet("/playlists/" + std::to_string(playlistId), abort);
	std::vector<uint64_t> ids;
	auto tracks = j.find("tracks");
	if (tracks != j.end() && tracks->is_array()) {
		for (auto& tj : *tracks) {
			uint64_t id = tj.value("id", (uint64_t)0);
			if (id == 0) continue;
			if (isFullTrackJson(tj)) cachePut(trackFromJson(tj));
			ids.push_back(id);
		}
	}
	fetchTracksBatch(ids, abort);
	return ids;
}

} // namespace sc

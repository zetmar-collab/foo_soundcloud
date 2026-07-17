#include "stdafx.h"
#include "sc_api.h"

// GUID-y komponentu
static const GUID guid_input_soundcloud = { 0x3f8a2c55, 0x9b41, 0x4a77, { 0xb2, 0x0e, 0x6d, 0x91, 0xf4, 0xa8, 0x33, 0x10 } };
extern const GUID guid_sc_prefs_page; // sc_prefs.cpp

// Wejscie obslugujace:
//  - soundcloud://track/<id>           pojedynczy utwor
//  - https://soundcloud.com/...        strona utworu, playlisty lub albumu (rozwijana na podutwory)
class input_soundcloud : public input_stubs {
public:
	void open(service_ptr_t<file> p_filehint, const char* p_path, t_input_open_reason p_reason, abort_callback& p_abort) {
		(void)p_filehint;
		if (p_reason == input_open_info_write) throw exception_tagging_unsupported();
		m_path = p_path;

		const char* prefix = "soundcloud://track/";
		if (pfc::strcmp_partial(p_path, prefix) == 0) {
			uint64_t id = _strtoui64(p_path + strlen(prefix), nullptr, 10);
			if (id == 0) throw exception_io_data("Invalid soundcloud:// URL");
			m_ids.push_back(id);
		} else if (strstr(p_path, "soundcloud.com/") != nullptr) {
			std::string name;
			m_ids = sc::resolvePageUrl(p_path, name, p_abort);
			if (m_ids.empty()) throw exception_io_data("No tracks found at the given SoundCloud URL");
		} else {
			throw exception_io_unsupported_format();
		}
	}

	unsigned get_subsong_count() { return (unsigned)m_ids.size(); }
	t_uint32 get_subsong(unsigned p_index) { return (t_uint32)m_ids[p_index]; }

	void get_info(t_uint32 p_subsong, file_info& p_info, abort_callback& p_abort) {
		sc::Track t = sc::getTrack(trackId(p_subsong), p_abort);
		p_info.reset();
		if (t.duration > 0) p_info.set_length(t.duration);
		if (!t.title.empty())     p_info.meta_set("TITLE", t.title.c_str());
		if (!t.artist.empty())    p_info.meta_set("ARTIST", t.artist.c_str());
		if (!t.album.empty())     p_info.meta_set("ALBUM", t.album.c_str());
		if (!t.genre.empty())     p_info.meta_set("GENRE", t.genre.c_str());
		if (!t.date.empty())      p_info.meta_set("DATE", t.date.c_str());
		if (!t.permalink.empty()) p_info.meta_set("URL", t.permalink.c_str());
		p_info.info_set("SOUNDCLOUD_TRACK_ID", pfc::format_uint(t.id));
	}

	t_filestats2 get_stats2(uint32_t, abort_callback&) {
		t_filestats2 stats;
		stats.set_remote(true);
		stats.set_folder(false);
		stats.set_readonly(true);
		return stats;
	}

	void decode_initialize(t_uint32 p_subsong, unsigned p_flags, abort_callback& p_abort) {
		std::string url = sc::getStreamUrl(trackId(p_subsong), p_abort);
		m_decoder.release();
		input_entry::g_open_for_decoding(m_decoder, nullptr, url.c_str(), p_abort, true);
		m_decoder->initialize(0, p_flags, p_abort);
	}

	bool decode_run(audio_chunk& p_chunk, abort_callback& p_abort) { return m_decoder->run(p_chunk, p_abort); }
	void decode_seek(double p_seconds, abort_callback& p_abort) { m_decoder->seek(p_seconds, p_abort); }
	bool decode_can_seek() { return m_decoder.is_valid() && m_decoder->can_seek(); }

	bool decode_get_dynamic_info(file_info& p_out, double& p_timestamp_delta) {
		if (m_decoder.is_valid()) return m_decoder->get_dynamic_info(p_out, p_timestamp_delta);
		return false;
	}

	void retag_set_info(t_uint32, const file_info&, abort_callback&) { throw exception_tagging_unsupported(); }
	void retag_commit(abort_callback&) { throw exception_tagging_unsupported(); }
	void remove_tags(abort_callback&) { throw exception_tagging_unsupported(); }

	static bool g_is_our_content_type(const char*) { return false; }
	static bool g_is_our_path(const char* p_path, const char* p_extension) {
		(void)p_extension;
		if (pfc::strcmp_partial(p_path, "soundcloud://") == 0) return true;
		if (pfc::strcmp_partial(p_path, "http") == 0 && strstr(p_path, "soundcloud.com/") != nullptr) return true;
		return false;
	}
	static GUID g_get_guid() { return guid_input_soundcloud; }
	static const char* g_get_name() { return "SoundCloud"; }
	static GUID g_get_preferences_guid() { return guid_sc_prefs_page; }
	static bool g_is_low_merit() { return false; }

private:
	uint64_t trackId(t_uint32 p_subsong) const {
		// Dla lokalizacji tworzonych przez nas subsong == id utworu
		for (uint64_t id : m_ids) if ((t_uint32)id == p_subsong) return id;
		return p_subsong;
	}

	std::string m_path;
	std::vector<uint64_t> m_ids;
	input_decoder::ptr m_decoder;
};

static input_factory_t<input_soundcloud> g_input_soundcloud_factory;

// Bez zarejestrowanego serwisu filesystem foobar2000 odrzuca sciezki soundcloud://
// (Error walking directory / Invalid path) zanim w ogole zapyta inputy.
// Zgloszenie is_remote=false jest celowe: dzieki temu playlist_loader czyta metadane
// (get_info) juz przy dodawaniu, zamiast wstawiac pusty wpis jak dla radia internetowego.
class filesystem_soundcloud : public filesystem {
public:
	bool get_canonical_path(const char* p_path, pfc::string_base& p_out) override {
		if (!is_our_path(p_path)) return false;
		p_out = p_path;
		return true;
	}
	bool is_our_path(const char* p_path) override {
		return pfc::strcmp_partial(p_path, "soundcloud://") == 0;
	}
	bool get_display_path(const char* p_path, pfc::string_base& p_out) override {
		p_out = p_path;
		return true;
	}
	void open(service_ptr_t<file>&, const char*, t_open_mode, abort_callback&) override {
		throw exception_io_unsupported_format();
	}
	void remove(const char*, abort_callback&) override { throw exception_io_denied(); }
	void move(const char*, const char*, abort_callback&) override { throw exception_io_denied(); }
	bool is_remote(const char*) override { return false; }
	void get_stats(const char* p_path, t_filestats& p_stats, bool& p_is_writeable, abort_callback&) override {
		if (!is_our_path(p_path)) throw exception_io_no_handler_for_path();
		p_stats = filestats_invalid;
		p_is_writeable = false;
	}
	void create_directory(const char*, abort_callback&) override { throw exception_io_denied(); }
	void list_directory(const char*, directory_callback&, abort_callback&) override {
		throw exception_io_not_directory();
	}
	bool supports_content_types() override { return false; }
};

static service_factory_single_t<filesystem_soundcloud> g_filesystem_soundcloud_factory;

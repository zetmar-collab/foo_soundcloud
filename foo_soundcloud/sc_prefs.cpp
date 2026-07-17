#include "stdafx.h"
#include "sc_api.h"
#include "resource.h"

extern const GUID guid_sc_prefs_page = { 0x5d0e77c2, 0x18f4, 0x4b6a, { 0xa5, 0x42, 0x0c, 0x9e, 0x81, 0x2b, 0x66, 0x30 } };

namespace {

class sc_prefs_instance : public preferences_page_instance {
public:
	sc_prefs_instance(HWND parent, preferences_page_callback::ptr callback) : m_callback(callback) {
		m_wnd = CreateDialogParamW(core_api::get_my_instance(), MAKEINTRESOURCEW(IDD_PREFS), parent,
			dlgProcStatic, reinterpret_cast<LPARAM>(this));
	}

	t_uint32 get_state() override {
		t_uint32 state = preferences_state::resettable | preferences_state::dark_mode_supported;
		if (isChanged()) state |= preferences_state::changed;
		return state;
	}

	fb2k::hwnd_t get_wnd() override { return m_wnd; }

	void apply() override {
		cfg_client_id = readEdit(IDC_CLIENTID);
		cfg_oauth_token = readEdit(IDC_TOKEN);
		cfg_profile_url = readEdit(IDC_PROFILE);
		m_callback->on_state_changed();
	}

	void reset() override {
		setEdit(IDC_CLIENTID, "");
		setEdit(IDC_TOKEN, "");
		setEdit(IDC_PROFILE, "");
		m_callback->on_state_changed();
	}

private:
	bool isChanged() {
		return strcmp(readEdit(IDC_CLIENTID), cfg_client_id.get_ptr()) != 0
			|| strcmp(readEdit(IDC_TOKEN), cfg_oauth_token.get_ptr()) != 0
			|| strcmp(readEdit(IDC_PROFILE), cfg_profile_url.get_ptr()) != 0;
	}

	const char* readEdit(int id) {
		HWND edit = GetDlgItem(m_wnd, id);
		int len = GetWindowTextLengthW(edit);
		std::wstring buf(len + 1, 0);
		GetWindowTextW(edit, &buf[0], len + 1);
		buf.resize(len);
		m_readBuffer = pfc::stringcvt::string_utf8_from_wide(buf.c_str()).get_ptr();
		return m_readBuffer.get_ptr();
	}

	void setEdit(int id, const char* text) {
		SetWindowTextW(GetDlgItem(m_wnd, id), pfc::stringcvt::string_wide_from_utf8(text).get_ptr());
	}

	void onInit() {
		setEdit(IDC_CLIENTID, cfg_client_id);
		setEdit(IDC_TOKEN, cfg_oauth_token);
		setEdit(IDC_PROFILE, cfg_profile_url);
	}

	static INT_PTR CALLBACK dlgProcStatic(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
		sc_prefs_instance* self;
		if (msg == WM_INITDIALOG) {
			self = reinterpret_cast<sc_prefs_instance*>(lp);
			self->m_wnd = dlg;
			SetWindowLongPtrW(dlg, DWLP_USER, lp);
			self->onInit();
			return TRUE;
		}
		self = reinterpret_cast<sc_prefs_instance*>(GetWindowLongPtrW(dlg, DWLP_USER));
		if (self == nullptr) return FALSE;
		switch (msg) {
		case WM_COMMAND:
			if (LOWORD(wp) == IDC_BTN_RESET_CID) {
				sc::invalidateClientId();
				popup_message::g_show("The cached client_id has been cleared - it will be fetched again on next use.", "SoundCloud");
				return TRUE;
			}
			if (HIWORD(wp) == EN_CHANGE) {
				self->m_callback->on_state_changed();
				return TRUE;
			}
			break;
		}
		return FALSE;
	}

	HWND m_wnd = nullptr;
	preferences_page_callback::ptr m_callback;
	pfc::string8 m_readBuffer;
};

class sc_prefs_page : public preferences_page_v3 {
public:
	const char* get_name() override { return "SoundCloud"; }
	GUID get_guid() override { return guid_sc_prefs_page; }
	GUID get_parent_guid() override { return preferences_page::guid_tools; }
	bool reset_query() override { return true; }

	preferences_page_instance::ptr instantiate(fb2k::hwnd_t parent, preferences_page_callback::ptr callback) override {
		return fb2k::service_new<sc_prefs_instance>(parent, callback);
	}
};

preferences_page_factory_t<sc_prefs_page> g_sc_prefs_page_factory;

} // namespace

#include "stdafx.h"
#include "sc_helpers.h"
#include "resource.h"

namespace sc {

static HINSTANCE inst() { return core_api::get_my_instance(); }
static HWND mainWnd() { return core_api::get_main_window(); }

static std::wstring toWide(const std::string& s) {
	pfc::stringcvt::string_wide_from_utf8 w(s.c_str(), s.size());
	return std::wstring(w.get_ptr());
}
static std::string toUtf8(const wchar_t* s) {
	pfc::stringcvt::string_utf8_from_wide u(s);
	return std::string(u.get_ptr());
}
static std::string getWindowTextUtf8(HWND wnd) {
	int len = GetWindowTextLengthW(wnd);
	std::wstring buf(len + 1, 0);
	GetWindowTextW(wnd, &buf[0], len + 1);
	buf.resize(len);
	return toUtf8(buf.c_str());
}
static std::wstring formatDuration(double seconds) {
	int total = (int)(seconds + 0.5);
	wchar_t buf[32];
	if (total >= 3600) swprintf_s(buf, L"%d:%02d:%02d", total / 3600, (total / 60) % 60, total % 60);
	else swprintf_s(buf, L"%d:%02d", total / 60, total % 60);
	return buf;
}

// ================================================================ wyszukiwarka

static HWND g_searchDlg = nullptr;
static std::vector<Track> g_searchResults;
static unsigned g_searchGeneration = 0;

static void lvAddColumn(HWND lv, int index, const wchar_t* name, int width) {
	LVCOLUMNW col = {};
	col.mask = LVCF_TEXT | LVCF_WIDTH;
	col.pszText = const_cast<wchar_t*>(name);
	col.cx = width;
	ListView_InsertColumn(lv, index, &col);
}

static void lvSetItem(HWND lv, int row, int column, const std::wstring& text) {
	LVITEMW item = {};
	item.iItem = row;
	item.iSubItem = column;
	item.pszText = const_cast<wchar_t*>(text.c_str());
	if (column == 0) {
		item.mask = LVIF_TEXT;
		ListView_InsertItem(lv, &item);
	} else {
		SendMessageW(lv, LVM_SETITEMTEXTW, row, (LPARAM)&item);
	}
}

static void searchFillResults(HWND dlg, const std::vector<Track>& results) {
	HWND lv = GetDlgItem(dlg, IDC_LIST);
	ListView_DeleteAllItems(lv);
	int row = 0;
	for (const Track& t : results) {
		lvSetItem(lv, row, 0, toWide(t.title));
		lvSetItem(lv, row, 1, toWide(t.artist));
		lvSetItem(lv, row, 2, toWide(t.album));
		lvSetItem(lv, row, 3, formatDuration(t.duration));
		++row;
	}
	std::wstring status = L"Found: " + std::to_wstring(results.size());
	SetDlgItemTextW(dlg, IDC_STATUS, status.c_str());
	EnableWindow(GetDlgItem(dlg, IDC_BTN_SEARCH), TRUE);
}

static std::vector<uint64_t> searchSelectedIds(HWND dlg) {
	HWND lv = GetDlgItem(dlg, IDC_LIST);
	std::vector<uint64_t> ids;
	int i = -1;
	while ((i = ListView_GetNextItem(lv, i, LVNI_SELECTED)) != -1) {
		if ((size_t)i < g_searchResults.size()) ids.push_back(g_searchResults[i].id);
	}
	if (ids.empty()) {
		int focus = ListView_GetNextItem(lv, -1, LVNI_FOCUSED);
		if (focus >= 0 && (size_t)focus < g_searchResults.size()) ids.push_back(g_searchResults[focus].id);
	}
	return ids;
}

static void searchRun(HWND dlg) {
	std::string query = getWindowTextUtf8(GetDlgItem(dlg, IDC_QUERY));
	if (query.empty()) return;
	EnableWindow(GetDlgItem(dlg, IDC_BTN_SEARCH), FALSE);
	SetDlgItemTextW(dlg, IDC_STATUS, L"Searching...");
	unsigned generation = ++g_searchGeneration;
	std::thread([query, generation] {
		try {
			abort_callback_dummy abort;
			auto results = searchTracks(query, 50, abort);
			fb2k::inMainThread([results, generation] {
				if (g_searchDlg == nullptr || generation != g_searchGeneration) return;
				g_searchResults = results;
				searchFillResults(g_searchDlg, results);
			});
		} catch (std::exception& e) {
			std::string msg = e.what();
			fb2k::inMainThread([msg, generation] {
				if (g_searchDlg != nullptr && generation == g_searchGeneration) {
					SetDlgItemTextW(g_searchDlg, IDC_STATUS, L"Search failed");
					EnableWindow(GetDlgItem(g_searchDlg, IDC_BTN_SEARCH), TRUE);
				}
				console::formatter() << "[SoundCloud] Error: " << msg.c_str();
			});
		}
	}).detach();
}

static INT_PTR CALLBACK searchDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
	switch (msg) {
	case WM_INITDIALOG: {
		HWND lv = GetDlgItem(dlg, IDC_LIST);
		ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
		lvAddColumn(lv, 0, L"Title", 260);
		lvAddColumn(lv, 1, L"Artist", 150);
		lvAddColumn(lv, 2, L"Album", 120);
		lvAddColumn(lv, 3, L"Length", 50);
		return TRUE;
	}
	case WM_COMMAND:
		switch (LOWORD(wp)) {
		case IDC_BTN_SEARCH:
			searchRun(dlg);
			return TRUE;
		case IDC_BTN_ADD: {
			auto ids = searchSelectedIds(dlg);
			if (!ids.empty()) addTracksToActivePlaylist(ids, false);
			return TRUE;
		}
		case IDC_BTN_PLAY: {
			auto ids = searchSelectedIds(dlg);
			if (!ids.empty()) addTracksToActivePlaylist(ids, true);
			return TRUE;
		}
		case IDCANCEL:
			DestroyWindow(dlg);
			return TRUE;
		}
		break;
	case WM_NOTIFY: {
		auto hdr = reinterpret_cast<NMHDR*>(lp);
		if (hdr->idFrom == IDC_LIST && hdr->code == NM_DBLCLK) {
			auto ids = searchSelectedIds(dlg);
			if (!ids.empty()) addTracksToActivePlaylist(ids, true);
			return TRUE;
		}
		break;
	}
	case WM_CLOSE:
		DestroyWindow(dlg);
		return TRUE;
	case WM_DESTROY:
		modeless_dialog_manager::g_remove(dlg);
		g_searchDlg = nullptr;
		return TRUE;
	}
	return FALSE;
}

void showSearchDialog() {
	if (g_searchDlg != nullptr) {
		SetForegroundWindow(g_searchDlg);
		return;
	}
	g_searchDlg = CreateDialogParamW(inst(), MAKEINTRESOURCEW(IDD_SEARCH), mainWnd(), searchDlgProc, 0);
	if (g_searchDlg != nullptr) {
		modeless_dialog_manager::g_add(g_searchDlg);
		ShowWindow(g_searchDlg, SW_SHOW);
	}
}

// ================================================================ otworz URL

static INT_PTR CALLBACK urlDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
	switch (msg) {
	case WM_INITDIALOG:
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wp)) {
		case IDOK: {
			std::string url = getWindowTextUtf8(GetDlgItem(dlg, IDC_URL));
			EndDialog(dlg, IDOK);
			if (url.find("soundcloud.com/") == std::string::npos) {
				reportError("Please enter a soundcloud.com URL");
				return TRUE;
			}
			std::thread([url] {
				try {
					abort_callback_dummy abort;
					std::string name;
					auto ids = resolvePageUrl(url, name, abort);
					fb2k::inMainThread([ids, name] {
						if (name.empty()) addTracksToActivePlaylist(ids, false);
						else addTracksToNamedPlaylist(ids, ("SC: " + name).c_str(), true, true, false);
					});
				} catch (std::exception& e) {
					reportError(e.what());
				}
			}).detach();
			return TRUE;
		}
		case IDCANCEL:
			EndDialog(dlg, IDCANCEL);
			return TRUE;
		}
		break;
	}
	return FALSE;
}

void showUrlDialog() {
	DialogBoxParamW(inst(), MAKEINTRESOURCEW(IDD_URL), mainWnd(), urlDlgProc, 0);
}

// ================================================================ moje playlisty

static std::vector<PlaylistInfo> g_playlists;

static INT_PTR CALLBACK playlistsDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
	auto loadSelected = [dlg]() {
		HWND lv = GetDlgItem(dlg, IDC_PLLIST);
		int sel = ListView_GetNextItem(lv, -1, LVNI_SELECTED);
		if (sel < 0 || (size_t)sel >= g_playlists.size()) return;
		PlaylistInfo info = g_playlists[sel];
		EndDialog(dlg, IDOK);
		std::thread([info] {
			try {
				abort_callback_dummy abort;
				auto ids = getPlaylistTracks(info.id, abort);
				fb2k::inMainThread([ids, info] {
					addTracksToNamedPlaylist(ids, ("SC: " + info.title).c_str(), true, true, false);
				});
			} catch (std::exception& e) {
				reportError(e.what());
			}
		}).detach();
	};

	switch (msg) {
	case WM_INITDIALOG: {
		HWND lv = GetDlgItem(dlg, IDC_PLLIST);
		ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
		lvAddColumn(lv, 0, L"Name", 200);
		lvAddColumn(lv, 1, L"Type", 60);
		lvAddColumn(lv, 2, L"Tracks", 50);
		int row = 0;
		for (const PlaylistInfo& p : g_playlists) {
			lvSetItem(lv, row, 0, toWide(p.title));
			lvSetItem(lv, row, 1, toWide(p.kind));
			lvSetItem(lv, row, 2, std::to_wstring(p.trackCount));
			++row;
		}
		return TRUE;
	}
	case WM_COMMAND:
		switch (LOWORD(wp)) {
		case IDC_BTN_LOAD:
			loadSelected();
			return TRUE;
		case IDCANCEL:
			EndDialog(dlg, IDCANCEL);
			return TRUE;
		}
		break;
	case WM_NOTIFY: {
		auto hdr = reinterpret_cast<NMHDR*>(lp);
		if (hdr->idFrom == IDC_PLLIST && hdr->code == NM_DBLCLK) {
			loadSelected();
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}

void showMyPlaylistsDialog() {
	std::thread([] {
		try {
			abort_callback_dummy abort;
			uint64_t uid = getMyUserId(abort);
			auto playlists = getUserPlaylists(uid, abort);
			fb2k::inMainThread([playlists] {
				g_playlists = playlists;
				if (g_playlists.empty()) {
					popup_message::g_show("No playlists or albums found on this account", "SoundCloud");
					return;
				}
				DialogBoxParamW(inst(), MAKEINTRESOURCEW(IDD_PLAYLISTS), mainWnd(), playlistsDlgProc, 0);
			});
		} catch (std::exception& e) {
			reportError(e.what());
		}
	}).detach();
}

} // namespace sc

#include "stdafx.h"

DECLARE_COMPONENT_VERSION(
	"SoundCloud",
	"1.0.0",
	"Play music from SoundCloud.\n"
	"Features: track search, albums and playlists, liked tracks\n"
	"and tracks published on the user's account.\n"
	"Menu: Library > SoundCloud. Settings: Preferences > Tools > SoundCloud.\n"
	"\n"
	"https://github.com/zetmar-collab/foo_soundcloud\n"
);

VALIDATE_COMPONENT_FILENAME("foo_soundcloud.dll");

FOOBAR2000_IMPLEMENT_CFG_VAR_DOWNGRADE;

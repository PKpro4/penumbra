VERSION  = 1

PKG_CONFIG = pkg-config

PREFIX = /usr/local
MANDIR = $(PREFIX)/share/man
DATADIR = $(PREFIX)/share

# scenefx 0.4 (wlroots 0.19 build) is installed in ~/.local; rpath lets the
# binary find it without LD_LIBRARY_PATH.
# scenefx must be listed before wlroots: both export wlr_scene_*, but with
# different struct layouts, and the library that is linked first wins.
SCENEFX_PC = $(HOME)/.local/lib/pkgconfig
WLR_INCS = `PKG_CONFIG_PATH=$(SCENEFX_PC):$$PKG_CONFIG_PATH $(PKG_CONFIG) --cflags scenefx-0.4 wlroots-0.19`
WLR_LIBS = `PKG_CONFIG_PATH=$(SCENEFX_PC):$$PKG_CONFIG_PATH $(PKG_CONFIG) --libs scenefx-0.4 wlroots-0.19` -Wl,-rpath,$(HOME)/.local/lib

XWAYLAND = -DXWAYLAND
XLIBS = xcb xcb-icccm

CC = cc

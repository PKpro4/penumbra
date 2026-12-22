VERSION  = 1

PKG_CONFIG = pkg-config

PREFIX = /usr/local
MANDIR = $(PREFIX)/share/man
DATADIR = $(PREFIX)/share

# scenefx 0.4 (wlroots 0.19 build) is installed in ~/.local; rpath lets the
# binary find it without LD_LIBRARY_PATH.
SCENEFX_PC = $(HOME)/.local/lib/pkgconfig
WLR_INCS = `PKG_CONFIG_PATH=$(SCENEFX_PC):$$PKG_CONFIG_PATH $(PKG_CONFIG) --cflags wlroots-0.19 scenefx-0.4`
WLR_LIBS = `PKG_CONFIG_PATH=$(SCENEFX_PC):$$PKG_CONFIG_PATH $(PKG_CONFIG) --libs wlroots-0.19 scenefx-0.4` -Wl,-rpath,$(HOME)/.local/lib

XWAYLAND = -DXWAYLAND
XLIBS = xcb xcb-icccm

CC = cc

.POSIX:
.SUFFIXES:

include config.mk

VPATH = src

PENUMBRACPPFLAGS = -I. -DWLR_USE_UNSTABLE -D_POSIX_C_SOURCE=200809L \
	-DVERSION=\"$(VERSION)\" $(XWAYLAND)
PENUMBRADEVCFLAGS = -g -Wpedantic -Wall -Wextra -Wdeclaration-after-statement \
	-Wno-unused-parameter -Wshadow -Wunused-macros -Werror=strict-prototypes \
	-Werror=implicit -Werror=return-type -Werror=incompatible-pointer-types \
	-Wfloat-conversion

PKGS      = wayland-server xkbcommon libinput libdrm fcft pixman-1 $(XLIBS)
PENUMBRACFLAGS = `$(PKG_CONFIG) --cflags $(PKGS)` $(WLR_INCS) $(PENUMBRACPPFLAGS) $(PENUMBRADEVCFLAGS) $(CFLAGS)
LDLIBS    = `$(PKG_CONFIG) --libs $(PKGS)` $(WLR_LIBS) -lm $(LIBS)

all: penumbra
penumbra: penumbra.o util.o
	$(CC) penumbra.o util.o $(PENUMBRACFLAGS) $(LDFLAGS) $(LDLIBS) -o $@
penumbra.o: penumbra.c client.h blur.h wallpaper.h bar.h tabletmode.h touch.h pen.h tile.h orbit.h globe.h focusfx.h parallax.h settings.h theme.h stb_image.h config.h wal_colors.h config.mk \
	config/config_appearance.h config/config_animation.h config/config_bar.h \
	config/config_input.h config/config_keys.h cursor-shape-v1-protocol.h \
	pointer-constraints-unstable-v1-protocol.h wlr-layer-shell-unstable-v1-protocol.h \
	wlr-output-power-management-unstable-v1-protocol.h xdg-shell-protocol.h \
	tablet-v2-protocol.h
util.o: util.c util.h

# fresh clone: start with the default palette (wal-penumbra replaces it)
wal_colors.h:
	cp config/wal_colors.default.h $@

WAYLAND_SCANNER   = `$(PKG_CONFIG) --variable=wayland_scanner wayland-scanner`
WAYLAND_PROTOCOLS = `$(PKG_CONFIG) --variable=pkgdatadir wayland-protocols`

cursor-shape-v1-protocol.h:
	$(WAYLAND_SCANNER) enum-header \
		$(WAYLAND_PROTOCOLS)/staging/cursor-shape/cursor-shape-v1.xml $@
pointer-constraints-unstable-v1-protocol.h:
	$(WAYLAND_SCANNER) enum-header \
		$(WAYLAND_PROTOCOLS)/unstable/pointer-constraints/pointer-constraints-unstable-v1.xml $@
wlr-layer-shell-unstable-v1-protocol.h:
	$(WAYLAND_SCANNER) enum-header \
		protocols/wlr-layer-shell-unstable-v1.xml $@
wlr-output-power-management-unstable-v1-protocol.h:
	$(WAYLAND_SCANNER) server-header \
		protocols/wlr-output-power-management-unstable-v1.xml $@
xdg-shell-protocol.h:
	$(WAYLAND_SCANNER) server-header \
		$(WAYLAND_PROTOCOLS)/stable/xdg-shell/xdg-shell.xml $@
tablet-v2-protocol.h:
	$(WAYLAND_SCANNER) server-header \
		$(WAYLAND_PROTOCOLS)/unstable/tablet/tablet-unstable-v2.xml $@
clean:
	rm -f penumbra *.o *-protocol.h penumbra-*.tar.gz

dist: clean
	mkdir -p penumbra-$(VERSION)
	mkdir -p penumbra-$(VERSION)/src
	cp -R LICENSE* Makefile config.h config \
		config.mk protocols penumbra.desktop \
		penumbra-$(VERSION)
	cp -R src/penumbra.c src/client.h src/wallpaper.h src/bar.h src/tabletmode.h src/stb_image.h src/util.c src/util.h penumbra-$(VERSION)/src/
	tar -caf penumbra-$(VERSION).tar.gz penumbra-$(VERSION)

	rm -rf penumbra-$(VERSION)

install: penumbra

	mkdir -p $(DESTDIR)$(PREFIX)/bin
	rm -f $(DESTDIR)$(PREFIX)/bin/penumbra
	cp -f penumbra $(DESTDIR)$(PREFIX)/bin
	chmod 755 $(DESTDIR)$(PREFIX)/bin/penumbra
	mkdir -p $(DESTDIR)$(MANDIR)/man1
	mkdir -p $(DESTDIR)$(DATADIR)/wayland-sessions
	cp -f penumbra.desktop $(DESTDIR)$(DATADIR)/wayland-sessions/penumbra.desktop
	chmod 644 $(DESTDIR)$(DATADIR)/wayland-sessions/penumbra.desktop
uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/penumbra \
		$(DESTDIR)$(DATADIR)/wayland-sessions/penumbra.desktop

.SUFFIXES: .c .o
.c.o:
	$(CC) $(CPPFLAGS) $(PENUMBRACFLAGS) -o $@ -c $<

/*
 * Status bar configuration.
 * Colors are 0xRRGGBBAA, sizes are in pixels, durations in seconds.
 */

/* --- Enumerations used by the options below --- */

/* Screen edge the bar is attached to. */
enum { BarTop, BarBottom, BarLeft, BarRight };
/* Text orientation on vertical bars: rotated clockwise, rotated counter-clockwise, or upright. */
enum { BarRotCW, BarRotCCW, BarUpright };
/* Alignment: start, center or end of the available space. */
enum { BarAlignStart, BarAlignCenter, BarAlignEnd };
/* Touch buttons (tap them, or left click): BarModLaunch = app launcher,
 * BarModKbd = on-screen keyboard, BarModRotate = rotation lock, BarModFull =
 * fullscreen, BarModKill = close the focused window. See bartouchbtns.
 * Bar modules; list them in barorder[] to show them.
 * BarModSpacer is flexible empty space that pushes later modules to the far end. */
enum { BarModTags, BarModStatus, BarModSpacer,
       BarModVolume, BarModBrightness, BarModBattery,
       BarModCpu, BarModRam, BarModTemp, BarModLayout,
       BarModTitle, BarModCanvas, BarModWifi, BarModBluetooth, BarModDistro,
       BarModLaunch, BarModKbd, BarModRotate, BarModFull, BarModKill, BarModCount };  /* BarModWifi = connected wifi network, BarModBluetooth = connected bluetooth device(s) */  /* BarModTitle = focused window title, BarModCanvas = canvas position (barfmt_canvas) */
/* Decoration of active tags: none, line on the inner edge, line on the outer edge, both edges, or a full rectangle border. */
enum { BarDecoNone, BarDecoInner, BarDecoOuter, BarDecoBoth, BarDecoBorder };
/* Indicator for tags that contain windows: none, dwm-style square, dot, or line. */
enum { BarOccNone, BarOccDwm, BarOccDot, BarOccLine };
/* Tag highlight animation: slide between tags, or cross-fade. */
enum { BarAnimSlide, BarAnimFade };
/* Bar show/hide animation: slide off the screen edge, fade, or both. */
enum { BarHideSlide, BarHideFade, BarHideBoth };
/* Color scheme indices into barcolors[]. They continue after the base
 * schemes SchemeNorm, SchemeSel and SchemeUrg defined in penumbra.c. */
enum { SchemeOcc = SchemeUrg + 1, SchemeBar, SchemeStatus, SchemeSep, SchemeBorder,
       SchemeVolume, SchemeMuted, SchemeBrightness,
       SchemeBattery, SchemeBatChg, SchemeBatLow,
       SchemeCpu, SchemeCpuWarn, SchemeRam, SchemeRamWarn,
       SchemeTemp, SchemeTempWarn, SchemeLayout, SchemeTitle, SchemeCanvas,
       SchemeWifi, SchemeBluetooth, SchemeNetOff, SchemeSlider,
       SchemeButton, SchemeButtonOn, SchemeDistro, SchemeCount };

/* --- Position and size --- */
static int showbar         = 1;  /* 1 = bar visible at startup */
static int barpos          = BarBottom;  /* screen edge: BarTop, BarBottom, BarLeft or BarRight */
static int barreserve      = 0;  /* 1 = reserve screen space for the bar, 0 = bar floats over the windows */
static const int barliftlayers   = 1;  /* 1 = move the bar above panels/the on-screen keyboard that take space on its edge */
static int barabovewindows = 1;  /* 1 = bar is drawn above windows, 0 = below them */
static const int barmargin[4]    = { 0, 0, 0, 0 };  /* outer margin in pixels: { top, right, bottom, left } */
static const int bargap          = 0;  /* extra space between the bar and the windows when space is reserved */
static const int barthickness    = 0;  /* bar height (width when vertical); 0 = derived from font size and padding */
static const int barlength       = 0;  /* fixed bar length; 0 = use barlengthpct or the full edge */
static int barlengthpct    = 0;  /* bar length as a percentage of the edge (used when barlength is 0); 0 = full edge */
static int baralign        = BarAlignCenter;  /* position of a shorter-than-edge bar along the edge: BarAlignStart/Center/End */
static const int barvertmode     = BarRotCW;  /* text orientation on vertical bars: BarRotCW, BarRotCCW or BarUpright */

/* --- Bar frame and fonts --- */
static const int barborderpx     = 0;  /* width of the bar border (colored by SchemeBorder) */
static const int barpad          = 0;  /* padding between the border and the bar content */

/* Fonts as fontconfig patterns; the first is primary, the rest are fallbacks (put an icon font here for the ICO_* glyphs). */
static const char *barfonts[]    = { "monospace:size=12", "CaskaydiaCove Nerd Font:size=13" };  /* second = fallback for the icons (battery, ...) */
static int barvpad         = 5;  /* vertical padding above and below text */
static int barlrpad        = 12;  /* horizontal padding around text; 0 = use the font height */

/* --- Modules and separators --- */
static const int barorder[]      = { BarModDistro, BarModTags, BarModCanvas, BarModTitle, BarModSpacer,
                                     BarModLaunch, BarModKbd, BarModRotate, BarModFull, BarModKill,
                                     BarModWifi, BarModBluetooth, BarModVolume, BarModBrightness, BarModBattery, BarModStatus };  /* modules from start to end of the bar */
static int barmodulegap    = 8;  /* gap between modules */
static const int barsepwidth     = 0;  /* thickness of the separator line between modules; 0 = none (needs barmodulegap > 0) */
static const int barseppct       = 60;  /* separator line length as a percentage of the bar thickness (max 100) */
static const char *barseptext    = "";  /* text drawn between modules instead of a line; "" = none */
static const int barcontentalign = BarAlignStart;  /* alignment of the modules when no BarModSpacer takes up the free space */

/* --- Tag buttons --- */
static const char *bartags[TAGCOUNT] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX" };  /* tag labels; one per tag, must have TAGCOUNT entries */
static const int bartaggap       = 0;  /* gap between tag buttons */
static const int bartagminw      = 0;  /* minimum width of a tag button */
static const int bartaginset     = 0;  /* inset of the tag button background inside the bar */
static int bartaghideempty = 1;  /* 1 = hide tags that are empty, unselected and not urgent */
static int bartagalwaysshow = 4;  /* the first N tags are always shown, even when bartaghideempty hides empty ones */
static int bartagdeco      = BarDecoNone;  /* active tag decoration: BarDecoNone/Inner/Outer/Both/Border */
static const int bartagline      = 0;  /* thickness of the decoration line */
static const int bartagdecoall   = 0;  /* 1 = decorate all tags, 0 = only active ones */
static int baroccstyle     = BarOccNone;  /* occupied tag indicator: BarOccNone/Dwm/Dot/Line */
static const int baroccsize      = 0;  /* size of the occupied indicator; 0 = derived from font height */
static const int baroccscheme    = 1;  /* 1 = occupied tags use the SchemeOcc colors */

/* --- Tag highlight animation --- */
static int baranimtag      = 1;  /* 1 = animate the highlight when the selected tag changes */
static const int baranimstyle    = BarAnimSlide;  /* BarAnimSlide or BarAnimFade */
static const double baranimdur   = 0.25;  /* animation length */
static const char *baranimbezier = ".28,.67,.28,1.04";  /* easing curve (cubic-bezier "x1,y1,x2,y2") */

/* --- Bar show/hide animation --- */
static const int barhideanim        = 1;  /* 1 = animate hiding and showing the bar */
static const int barhidestyle       = BarHideBoth;  /* BarHideSlide, BarHideFade or BarHideBoth */
static const double barhidedur      = 0.35;  /* hide animation length */
static const double barshowdur      = 0.35;  /* show animation length */
static const char *barhidebezier    = ".28,.67,.28,1.04";  /* hide easing curve */
static const char *barshowbezier    = ".28,.67,.28,1.04";  /* show easing curve */

/* --- Status modules and data sources --- */
static const int barstatusallmons = 0;  /* 1 = show status modules on every monitor, 0 = only on the focused one */
#define barstatusstdin  0  /* 1 = read the status text from stdin when it is not a terminal (dwm-style status pipe) */
static const char *barclockfmt   = "penumbra | %H:%M";  /* strftime() format of the built-in clock (updates every second if it contains seconds, otherwise every minute) */

/* Polling intervals and device selection. */
static const int barsysinterval  = 2000;  /* ms between CPU/RAM/temperature/battery/brightness updates */
static const int barvolinterval  = 5000;  /* ms between volume refreshes (checked on the system tick) */
static const int barkickms       = 150;  /* ms after a barspawn() command before modules are refreshed, so volume and brightness react to key presses */
static const char *barvolcmd[]   = { "wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@", NULL };  /* command whose output is parsed for the volume */
static const char *const barvolset[] = { "wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", "%p", NULL };  /* sets the volume from the slider; "%p" becomes e.g. "45%" */
static const char *const barbriset[] = { "brightnessctl", "-q", "set", "%p", NULL };  /* sets the brightness from the slider */
static const int barbrimin       = 1;  /* lowest brightness % the slider can set (0 would turn the screen off) */
static const char *const barwificmd[] = { "nmcli", "-t", "-f", "TYPE,NAME", "connection", "show", "--active", NULL };  /* lists active connections (wifi module) */
static const char *const barbtcmd[]   = { "bluetoothctl", "devices", "Connected", NULL };  /* lists connected bluetooth devices */
static const int barnetinterval  = 10000;  /* ms between wifi/bluetooth refreshes */

/* --- Sliders (volume and brightness modules): drag or click them with the
 *     mouse or a finger, scroll over the module to change in steps --- */
static int barslider       = 1;  /* 1 = show a slider after the volume/brightness text */
static int barsliderw      = 80;  /* slider length */
static const int barsliderh      = 4;  /* slider track thickness */
static const int barsliderknob   = 4;  /* how far the knob sticks out above/below the track */
static const int barslidergap    = 8;  /* space between the text and the slider */
static const int barsliderstep   = 5;  /* % per scroll step */
static const char *barbatname    = "";  /* battery under /sys/class/power_supply (e.g. "BAT0"); "" = first found */
static const char *barblname     = "";  /* backlight under /sys/class/backlight; "" = first found */
static const char *bartemppath   = "";  /* temperature file (e.g. /sys/class/thermal/thermal_zone0/temp); "" = auto-detect */
static const int barbatwarn      = 20;  /* battery % at or below which the low-battery color is used */
static const int barcpuwarn      = 85;  /* CPU load % at or above which the warning color is used */
static const int barramwarn      = 85;  /* RAM usage % at or above which the warning color is used */
static const int bartempwarn     = 80;  /* temperature in degrees C at or above which the warning color is used */
static const char *barlayoutnames[] = { "us" };  /* display names for keyboard layouts, indexed by layout number (see xkb_rules) */

/* --- Icons: UTF-8 byte sequences of Font Awesome glyphs (an icon font must
 *     be available in barfonts[]) --- */
#define ICO_VOL_MUTE  "\xef\x80\xa6"  /* volume muted */
#define ICO_VOL_LOW   "\xef\x80\xa7"  /* volume below 50% */
#define ICO_VOL_HIGH  "\xef\x80\xa8"  /* volume 50% and above */
#define ICO_BRI       "\xef\x86\x85"  /* brightness */
#define ICO_BAT_CHG   "\xef\x83\xa7"  /* battery charging */
#define ICO_BAT_0     "\xef\x89\x84"  /* battery 0-20% */
#define ICO_BAT_1     "\xef\x89\x83"  /* battery 20-40% */
#define ICO_BAT_2     "\xef\x89\x82"  /* battery 40-60% */
#define ICO_BAT_3     "\xef\x89\x81"  /* battery 60-80% */
#define ICO_BAT_4     "\xef\x89\x80"  /* battery 80-100% */
#define ICO_CPU       "\xef\x8b\x9b"  /* CPU */
#define ICO_RAM       "\xef\x87\x80"  /* RAM */
#define ICO_TEMP      "\xef\x8b\x89"  /* temperature */
#define ICO_LAYOUT    "\xef\x84\x9c"  /* keyboard layout */

/* --- Module text formats ---
 * Placeholders: %i = icon, %v = integer value, %s = text (volume: "muted" or
 * empty; layout: layout name), %u / %t = used / total (RAM), %% = literal %. */
static const char *barfmt_vol    = "vol %v%%";  /* volume */
static const char *barfmt_bri    = "bri %v%%";  /* brightness */
static const char *barfmt_bat    = "%i  %v%%";  /* battery */
static const char *barfmt_distro = "%i";  /* BarModDistro: %i = distro logo, %s = distro name */
static const char *bardistro     = "auto";  /* distro whose logo BarModDistro shows: "auto" = ID from /etc/os-release, or an ID like "gentoo", "arch", "debian" */
static const char *barfmt_cpu    = "%v%%";  /* CPU load */
static const char *barfmt_ram    = "%u/%tG";  /* RAM: used/total */
static const char *barfmt_temp   = "%v°C";  /* temperature */
static const char *barfmt_layout = "%s";  /* keyboard layout name */
static const char *barfmt_wifi   = "wifi %s";  /* wifi: %s = network name */
static const char *barwifioff    = "wifi -";  /* shown when no wifi is connected ("" = hide the module) */
static const char *barfmt_bt     = "bt %s";  /* bluetooth: %s = device name ("+N" when several), %v = count */
static const char *barbtoff      = "bt -";  /* shown when no device is connected ("" = hide the module) */
static const char *barfmt_tiling = "[]=  dwindle";  /* shown instead of the canvas position on tiling tags */
static const char *barfmt_canvas = "><>  [x%d y%d]";  /* canvas position: first %d = x, second %d = y */
static int bartouchbtns    = 1;  /* touch buttons: 0 = never, 1 = in tablet mode or after touching the screen, 2 = always */
static const char *barlaunchtxt  = "apps";  /* BarModLaunch: open touchlaunchcmd */
static int barlaunchalways = 1;  /* 1 = always show the "apps" button (mouse too), 0 = only with the other touch buttons */
static const char *barkbdtxt     = "kbd";  /* BarModKbd: show/hide the on-screen keyboard */
static int barkbdalways    = 1;  /* 1 = always show the "kbd" button (mouse too), 0 = only with the other touch buttons */
static const char *barrottxt     = "rot";  /* BarModRotate while the screen rotates by itself */
static const char *barrotlocktxt = "lock";  /* BarModRotate while the rotation is locked */
static const char *barfulltxt    = "full";  /* BarModFull: toggle fullscreen */
static const char *barkilltxt    = "x";  /* BarModKill: close the focused window */
static int bartitlemax     = 60;  /* max characters of the window title (longer ones get "..."); 0 = no limit */

/* --- Icon assignment (shown where a format contains %i) --- */
static const char *baricons_vol[3] = { ICO_VOL_MUTE, ICO_VOL_LOW, ICO_VOL_HIGH };  /* { muted, low, high } */
static const char *baricon_bri     = ICO_BRI;  /* brightness */
static const char *baricons_bat[6] = { ICO_BAT_CHG, ICO_BAT_0, ICO_BAT_1, ICO_BAT_2, ICO_BAT_3, ICO_BAT_4 };  /* { charging, 0-20%, 20-40%, 40-60%, 60-80%, 80-100% } */
static const char *baricon_cpu     = ICO_CPU;  /* CPU */
static const char *baricon_ram     = ICO_RAM;  /* RAM */
static const char *baricon_temp    = ICO_TEMP;  /* temperature */
static const char *baricon_layout  = ICO_LAYOUT;  /* keyboard layout */

/* --- Colors ---
 * Each scheme is { foreground, background, accent } as 0xRRGGBBAA.
 * The accent is used for tag decorations and occupied indicators;
 * 0 = use the foreground color. A background alpha of 00 is transparent.
 * All colors come from pywal16 (WALR_* raw hex defines in wal_colors.h). */
static uint32_t barcolors[SchemeCount][3] = {  /* not const: ~/.config/penumbra/theme recolors it live */
	[SchemeNorm]      = { WALR_FG,      WALR_BG,       0 },  /* tag: normal */
	[SchemeSel]       = { WALR_BG,      WALR_FG,       0 },  /* tag: selected */
	[SchemeUrg]       = { WALR_BG,      WALR_URGENT,   0 },  /* tag: urgent */
	[SchemeOcc]       = { WALR_FG,      WALR_BG,       WALR_ACCENT },  /* tag: occupied (see baroccscheme) */
	[SchemeBar]       = { WALR_FG,      WALR_BG,       0 },  /* bar background */
	[SchemeStatus]    = { WALR_FG,      0x00000000,    0 },  /* status text */
	[SchemeSep]       = { WALR_DIM,     WALR_DIM,      0 },  /* module separators */
	[SchemeBorder]    = { 0,            WALR_ACCENT,   0 },  /* bar border (background value is the border color) */
	[SchemeVolume]    = { WALR_FG,      0x00000000,    0 },  /* volume module */
	[SchemeMuted]     = { WALR_DIM,     0x00000000,    0 },  /* volume module while muted */
	[SchemeBrightness]= { WALR_FG,      0x00000000,    0 },  /* brightness module */
	[SchemeBattery]   = { WALR_FG,      0x00000000,    0 },  /* battery module */
	[SchemeBatChg]    = { WALR_ACCENT,  0x00000000,    0 },  /* battery module while charging */
	[SchemeBatLow]    = { WALR_BG,      WALR_URGENT,   0 },  /* battery module below barbatwarn */
	[SchemeCpu]       = { WALR_FG,      0x00000000,    0 },  /* CPU module */
	[SchemeCpuWarn]   = { WALR_BG,      WALR_URGENT,   0 },  /* CPU module above barcpuwarn */
	[SchemeRam]       = { WALR_FG,      0x00000000,    0 },  /* RAM module */
	[SchemeRamWarn]   = { WALR_BG,      WALR_URGENT,   0 },  /* RAM module above barramwarn */
	[SchemeTemp]      = { WALR_FG,      0x00000000,    0 },  /* temperature module */
	[SchemeTempWarn]  = { WALR_BG,      WALR_URGENT,   0 },  /* temperature module above bartempwarn */
	[SchemeLayout]    = { WALR_FG,      0x00000000,    0 },  /* keyboard layout module */
	[SchemeTitle]     = { WALR_FG,      0x00000000,    0 },  /* focused window title */
	[SchemeCanvas]    = { WALR_FG,      0x00000000,    0 },  /* canvas position */
	[SchemeWifi]      = { WALR_FG,      0x00000000,    0 },  /* wifi module (connected) */
	[SchemeBluetooth] = { WALR_FG,      0x00000000,    0 },  /* bluetooth module (connected) */
	[SchemeNetOff]    = { WALR_DIM,     0x00000000,    0 },  /* wifi/bluetooth when nothing is connected */
	[SchemeSlider]    = { WALR_FG,      WALR_DIM,      0 },  /* sliders: { fill and knob, track } */
	[SchemeButton]    = { WALR_FG,      0x00000000,    0 },  /* touch buttons */
	[SchemeButtonOn]  = { WALR_BG,      WALR_FG,       0 },  /* touch button that is switched on (keyboard shown, rotation locked) */
	[SchemeDistro]    = { WALR_ACCENT,  0x00000000,    0 },  /* distro logo */
};

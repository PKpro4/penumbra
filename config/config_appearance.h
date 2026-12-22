/* --- Focus --- */
static int sloppyfocus                       = 1;  /* 1 = focus follows the mouse pointer */
static const int bypass_surface_visibility         = 0;  /* 1 = idle inhibitors from any surface count, even invisible ones; 0 = only visible surfaces inhibit idle */

/* Background color of the empty canvas (0xRRGGBBAA). */
static const float rootcolor[]                     = WAL_BG;

/* --- Wallpaper (leave wallpaper_path empty to disable it) --- */
static const char *wallpaper_path = "";  /* path to the image file; "" = no wallpaper */
static int wallpaper_mode = 1;  /* 1 = wallpaper follows canvas zoom and pan, 0 = static image fitted to the monitor (see wallpaper_fit) */
static const float wallpaper_bgcolor[] = WAL_BG;  /* fill color shown where the image does not cover the monitor */
static int wallpaper_fit = 0;  /* mode 0 only: 0 = cover (fill and crop), 1 = contain (fit inside), other = stretch */
static double wallpaper_zoom_strength = 1.0;  /* mode 1 only: exponent applied to the zoom factor; 1.0 = zooms with the windows, 0 = never zooms */
static double wallpaper_pan_factor = 0.55;  /* mode 1 only: share of the canvas pan applied to the wallpaper; 1.0 = moves with windows, 0 = fixed, in between = parallax */
static double wallpaper_zoom_factor = 0.25;  /* mode 1 only: extra wallpaper scale of zoom^this when the canvas zooms (depth feel); 0 = off */
static const int wallpaper_edge = 1;  /* mode 1 only: 1 = never show the background color at the edges (image always covers the monitor) */

/* --- Parallax (depth effects; all live settings, parallax scales every one) --- */
static double parallax = 1.0;  /* master strength 0..2; 0 = no parallax effect at all */
static int parallaxpointer = 24;  /* wallpaper shifts up to this many px against the pointer position; 0 = off */
static int parallaxdots = 1;  /* 1 = faint foreground dots that move faster than the canvas and drift upward */
static double parallaxdrift = 6.0;  /* px/s the dots drift upward; 0 = no drift (no timer) */
static double windowparallax = 0.08;  /* windows behind the focused one lag this share per stacking rank while the canvas pans; 0 = off */

/* --- Window opacity (like Hyprland's active_opacity / inactive_opacity) --- */
static float activeopacity   = 1.0f;  /* focused window */
static float inactiveopacity = 0.9f;  /* every other window; 1.0 = no fading */

/* --- Backdrop blur (like Hyprland's decoration:blur): blurs what is behind
 *     see-through windows (opacity below 1.0) and the bar --- */
static int blur = 1;           /* 1 = blur what is behind see-through windows and the bar */
static int blurstrength = 5;   /* 1 (subtle) .. 10 (strong) */
static int bluradaptive = 1;   /* 1 = lighter on battery, paused while things animate */

/* --- Window borders: each window has an inner and an outer border --- */

/* Inner border width in pixels. */
static const unsigned int innerborderpx = 0;  /* 0 = no inner border */

static const float focused_inner_border_color[]    = WAL_ACCENT_CLEAR;  /* inner border of the focused window (0xRRGGBBAA; alpha 00 = invisible) */
static const float urgent_inner_border_color[]     = WAL_URGENT_CLEAR;  /* inner border of a window requesting attention */
static const float unfocused_inner_border_color[]  = WAL_DIM_CLEAR;  /* inner border of unfocused windows */

/* Outer border width in pixels. */
static const unsigned int outerborderpx = 0;  /* 0 = no outer border */

static const float focused_outer_border_color[]    = WAL_ACCENT;  /* outer border of the focused window */
static const float urgent_outer_border_color[]     = WAL_URGENT;  /* outer border of a window requesting attention */
static const float unfocused_outer_border_color[]  = WAL_DIM;  /* outer border of unfocused windows */

/* Focus border: a line drawn around the focused window (outside it, so layouts
 * do not change). Uses the focused_/unfocused_/urgent_outer colours; needs
 * outerborderpx = 0 above. */
static int focusborder    = 1;  /* 1 = draw a border on the focused window */
static int focusborderpx  = 2;  /* its width in pixels */
static int borderunfocused = 1;  /* 1 = unfocused windows keep a thin outline in the dim colour, 0 = none */
static int unfocusedborderpx = 1;  /* width of that outline in pixels */

/* Window separation: a floating window that was moved, resized or opened slides
 * away from other floating windows it overlaps, leaving windowgap px between. */
static int separate   = 1;  /* 1 = enable */
static int windowgap  = 8;  /* px between separated windows */

/* Gap in pixels between windows when they snap to each other while being
 * moved or resized; negative values make neighbouring borders overlap. */
#define WINDOW_GAP 0

/* --- Spawn region: the rectangle drawn while dragging out an area on the
 *     empty canvas to choose where a new window opens --- */

/* Appearance: 0 = invisible, 1 = filled with SPAWNREGION_COLOR,
 * 2 = outlined using the spawnregion_* border settings below. */
#define SPAWNREGION_STYLE 1

/* Fill color for style 1 (0xRRGGBBAA). */
#define SPAWNREGION_COLOR WAL_ACCENT_DIM

/* Border settings used by style 2: inner border width in pixels. */
static const unsigned int spawnregion_innerborderpx  = 5;
static const unsigned int spawnregion_outerborderpx  = 5;  /* outer border width in pixels */
static const float spawnregion_inner_border_color[]  = WAL_ACCENT;  /* inner border color */
static const float spawnregion_outer_border_color[]  = WAL_ACCENT;  /* outer border color */

/* Background color (RGBA floats) behind fullscreen windows. */
static const float fullscreen_bg[]         = WAL_BG;

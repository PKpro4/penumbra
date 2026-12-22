/*
 * Animation settings.
 * All durations are in seconds. All "bezier" strings are cubic-bezier easing
 * curves given as "x1,y1,x2,y2" (CSS cubic-bezier control points); values
 * above 1.0 on the y axis produce an overshoot.
 */

/* --- Global: master switch and speed (settings keys animations, animspeed) --- */
static int animations =    1;  /* 0 = every animation is instant */
static double animspeed =  1.0;  /* divides all animation durations (2.0 = twice as fast) */

/* --- Tag (workspace) switching --- */
static int animatetag =   1;  /* 1 = animate tag switches, 0 = switch instantly */
static int tagstyle =      2;  /* 0 = whole view slides, 1 = old windows fade out in place, 2 = old windows play the close animation and new ones the open animation, 3 = zoom through: old windows grow to 1.15 and fade while new ones grow from 0.9 */
static double tagduration =  0.4;  /* length of the tag switch animation */
#define tagbezier    ".28,.67,.28,1.04"  /* easing curve of the tag switch animation */

/* 1 = the canvas view offset carries over when switching tags and windows
 * sent to another tag keep their on-screen position; 0 = every tag restores
 * its own saved view. */
#define TAG_KEEP_VIEW 1

/* --- Inertia: floating windows keep gliding after being flicked with
 *     the mouse and slowly come to rest --- */
static int animateinertia =    1;  /* 1 = enable inertia, 0 = windows stop as soon as released */
#define inertiatau        0.4  /* decay time constant: larger = longer glide */
#define inertiagain       0.6  /* multiplier applied to the measured release velocity */
#define inertiamaxspeed   2400  /* maximum glide speed (px/s) */
#define inertiaminstart   150  /* release speed (px/s) below which no glide starts */
#define inertiaminspeed   20  /* speed (px/s) below which the glide stops */
#define inertiawindowms   100  /* only pointer samples from the last N ms are used to estimate the release velocity */
#define inertiastalems    100  /* no glide if the pointer was idle for this many ms before release */

/* --- Canvas panning (homecanvas, movecanvas, centering windows, ...) --- */
static int animatecanvas = 1;  /* 1 = animate canvas movement, 0 = jump instantly */
static double canvasduration = 0.7;  /* length of the canvas pan animation */
#define canvasbezier ".28,.67,.28,1.04"  /* easing curve of the canvas pan animation */

/* --- Window close animation: the window shrinks and fades out --- */
static int animateclose =   1;  /* 1 = enabled, 0 = windows vanish instantly */
static double closeduration =  0.4;  /* animation length */
#define closebezier    ".28,.67,.28,1.04"  /* easing curve */
#define closescale     0.8  /* final size relative to the original (1.0 = no shrink) */
#define closealpha     0.0  /* final opacity (0.0 = fully transparent) */
static int closestyle =    0;  /* 0 = zoom (closescale), 1 = shrink to 0.6, 2 = slide down, 3 = fade only, 4 = pop (grow to 1.06, then shrink and fade) */
#define closepopbezier ".4,0,.6,1"  /* easing of the pop close style's shrinking half */

/* --- Window open animation: the window grows and fades in --- */
static int animateopen =   1;  /* 1 = enabled, 0 = windows appear instantly */
static double openduration =  0.4;  /* animation length */
#define openbezier    ".28,.67,.28,1.04"  /* easing curve */
#define openscale     0.8  /* starting size relative to the final size */
#define openalpha     0.0  /* starting opacity (0.0 = fully transparent) */
static int openstyle =     0;  /* 0 = zoom (openscale), 1 = pop (overshoot), 2 = slide up while fading in, 3 = drop from above with a bounce, 4 = fade only */
#define openpopbezier ".34,1.56,.64,1"  /* easing of the pop open style */
#define opendropbezier ".3,1.5,.5,1"  /* easing of the drop open style (overshoot = bounce) */

/* --- Canvas zoom --- */
#define ZOOMMIN 0.01  /* smallest zoom factor (0.01 = 1%); practically unlimited. Also used to warn when the wallpaper is too small */
#define ZOOMMAX 100.0  /* largest zoom factor (100 = 10000%); practically unlimited. Zoom steps are multiplicative: +0.25 = x1.19, -0.25 = /1.19 */
static double animatezoom = 1.5;  /* non-zero = animate zoom changes, 0 = instant (only used as an on/off switch) */
static double zoomduration = 0.55;  /* length of the zoom animation */
#define zoombezier ".22,1.3,.36,1.0"  /* easing curve (y > 1 gives a slight overshoot) */
#define movecanvasmouse_multiplier_is_affected_by_zoom 0  /* 1 = mouse canvas dragging is divided by the zoom factor, 0 = raw pointer distance */
#define ZOOM_IN_TOWARDS_CURSOR 0  /* reserved: not read by the current code (zoom is anchored at the center of the monitor) */
#define ZOOM_OUT_TOWARDS_CURSOR 0  /* reserved: not read by the current code (zoom is anchored at the center of the monitor) */

/* --- Tiling (Super+T per tag): dwindle layout like Hyprland --- */
static int animatetile =   1;  /* 1 = windows slide into their tiles, 0 = jump */
static double tileduration =  0.35;  /* length of the slide */
#define tilebezier    ".22,1.2,.36,1.0"  /* easing curve (slight overshoot) */
static int tilegapsin    = 8;  /* gap between tiled windows */
static int tilegapsout   = 14;  /* gap between tiles and the screen edge */
static double tilesplit  = 0.5;  /* share of the space each window takes before the next split (master/centered: width of the master) */
static int tilelayout    = 0;  /* default layout of a tag: 0 dwindle, 1 master, 2 centered, 3 columns, 4 grid, 5 monocle (Super+Ctrl+T cycles it per tag) */

/* --- Focus: border fade and pop --- */
static int animatefocus  = 1;  /* 1 = the focus border fades and a window gaining focus pops (97% -> 100%), 0 = instant */
static double focusduration = 0.22;  /* length of the focus border fade and pop */

/* --- Fullscreen: the window grows to the output / shrinks back --- */
static int animatefullscreen = 1;  /* 1 = animate entering and leaving fullscreen */
static double fullscreenduration = 0.28;  /* animation length */
#define fullscreenbezier ".22,1,.36,1"  /* easing curve */

/* --- Urgent windows shake sideways and pulse their border --- */
static int animateurgent = 1;  /* 1 = wiggle when a window becomes urgent (repeats every 4 s, 3 times at most, while it stays urgent) */

/* --- Click ripple: a soft disc grows and fades where you press a mouse button or touch --- */
static int clickripple = 0;  /* 1 = a soft ring grows where you click (off by default) */

/* --- Orbit mode (Super+Shift+O): the focused window sits in the middle and the others circle it on a ring --- */
static int orbitenable =   1;  /* 0 = the orbit keybinds do nothing */
static double orbitspeed = 14.0;  /* spin speed in degrees per second (negative = reverse) */
static int orbitgap      = 36;  /* free space between the sun, the ring windows and each other */
static int orbitrings    = 1;  /* 1 = draw the dotted ring */
static double orbitringalpha = 0.35;  /* opacity of the ring dots (0..1) */
static double orbitpitch = 38.0;  /* camera tilt of the 3D view in degrees (90 = straight down = 2D) */
static int orbit3d       = 0;  /* 1 = start orbiting in the tilted 3D view */
#define orbitbezier   "0.65,0.0,0.35,1.0"  /* easing curve of the 2D <-> 3D switch */
#define ORBIT_SWITCH_SECS 0.95  /* length of the 2D <-> 3D switch */

/* --- Globe mode (Super+G): all windows of the tag on the inside of a big sphere around you --- */
static int globeenable   = 1;  /* 0 = the globe keybinds do nothing */
static int globeradius   = 1200;  /* sphere radius in canvas pixels (bigger = windows look smaller and further apart) */
static double globefov   = 1.0;  /* field of view / focal length factor (mouse wheel changes it) */
static double globespin  = 4.0;  /* idle drift in degrees per second (0 = off, negative = reverse) */
static int globegrid     = 1;  /* 1 = draw the dotted latitude/longitude wireframe */
static int globeghosts   = 0;  /* 1 = windows on the far side show as small dim ghosts */
static double globeinspectmax = 2.0;  /* biggest size factor of an inspected window (small windows grow up to this) */
static int globeanimate  = 1;  /* 1 = windows fly in and out when the globe starts / stops */
static int globeeye      = 1;  /* 1 = eye look: vignette, depth shadows, limb darkening (0 = plain globe) */
static int globeeyestrength = 70;  /* strength of the eye look in percent */
static int globeiris     = 1;  /* 1 = faint iris rings in the middle (drawn with the wireframe) */
static int globestyle    = 0;  /* 0 = eye: a little eye in the middle holds all windows, 1 = globe: the big sphere (eye look options above) */
static int eyesize       = 46;  /* eye style: width of the eye in percent (of 1.9 x the shorter side of the output) */
static int eyegaze       = 1;  /* eye style: 1 = the iris and the windows follow the pointer */
static int eyeblink      = 1;  /* eye style: 1 = the eye blinks every few seconds and when a window is clicked */
#define globebezier   "0.22,1.0,0.36,1.0"  /* easing curve of flying in and out */
#define GLOBE_SECS 0.9  /* length of flying in and out */

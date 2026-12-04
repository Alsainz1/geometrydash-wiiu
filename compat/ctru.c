/*
ctru_psp.c - libctru on the PSP: time, threads, input, paths and the rest

Controls (the 3DS has a touch screen the PSP lacks):
  Cross      A, and a touch at the cursor while the touch screen is shown
  Circle     B         Square     Y          Triangle   X
  Start      Start     Select     Select     R          R
  D-pad      in the menus: from button to button; playing: the d-pad
  Analog     moves the cursor when the touch screen is shown, else the circle pad
  GamePad touchscreen  the 3DS touch screen itself (it is shown there)
*/
#include "platform.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <3ds.h>
#include <string.h>
#include <malloc.h>
#include <errno.h>
#include <fcntl.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>

#include <citro2d.h>
#include "compat.h"
#include "menus/core/ui_screen.h"
#include "main.h" // game_state


/*
==============================================================================

Log

==============================================================================
*/
int psp_main_thread = 0;
int psp_debug_logging;
void psp_log( const char *fmt, ... )
{
	static FILE *f;
	va_list args;

	if( !psp_debug_logging )
		return;


	if( !f )
	{
		// "w" alone doesn't always truncate under PPSSPP: a shorter log kept
		// the previous run's tail
		if (!platform_has_sd()) return;
		f = fopen(WIIU_SAVE_DIR "/log.txt", "w");
	}

	va_start( args, fmt );
	if( f )
	{
		vfprintf( f, fmt, args );
		fflush( f );
	}
	va_end( args );
}

/*
==============================================================================

Memory watch: an allocation that fails goes to the log with its size, and
psp_log_memory() says how much is left (the biggest block malloc gives)

==============================================================================
*/
#define __real_malloc malloc
void *__real_calloc( size_t n, size_t size );
void *__real_realloc( void *p, size_t size );
void *__real_memalign( size_t align, size_t size );

static void PSP_AllocFailed( const char *what, size_t size, void *caller )
{
	// intentionally silent: psp_log is not thread-safe and may be called from
	// the audio thread here. Failures are rare; the game will svcBreak on NULL.
	(void)what; (void)size; (void)caller;
}

// big blocks go to the log too, with who asked
#define PSP_BIG_ALLOC ( 256 * 1024 )

void *__wrap_malloc( size_t size )
{
	void *p = __real_malloc( size );
	if( !p && size ) PSP_AllocFailed( "malloc", size, __builtin_return_address( 0 ));

	return p;
}

void *__wrap_calloc( size_t n, size_t size )
{
	void *p = __real_calloc( n, size );
	if( !p && n && size ) PSP_AllocFailed( "calloc", n * size, __builtin_return_address( 0 ));

	return p;
}

void *__wrap_realloc( void *old, size_t size )
{
	void *p = __real_realloc( old, size );
	if( !p && size ) PSP_AllocFailed( "realloc", size, __builtin_return_address( 0 ));

	return p;
}

void *__wrap_memalign( size_t align, size_t size )
{
	void *p = __real_memalign( align, size );
	if( !p && size ) PSP_AllocFailed( "memalign", size, __builtin_return_address( 0 ));
	return p;
}

void psp_log_memory( const char *when )
{
	struct mallinfo mi = mallinfo();
	size_t lo = 0, hi = 64 << 20;

	// the biggest single block, by bisection
	while( hi - lo > 16 * 1024 )
	{
		size_t mid = ( lo + hi ) / 2;
		void *p = __real_malloc( mid );
		if( p ) { free( p ); lo = mid; }
		else hi = mid;
	}
	psp_log( "memory %s: in use %d KB, biggest free block %d KB\n", when, mi.uordblks / 1024, (int)( lo / 1024 ));
}

/*
==============================================================================

Time

==============================================================================
*/
u64 svcGetSystemTick( void )
{
	u64 us = sceKernelGetSystemTimeWide();
	return us * 268 + us * 111856 / 1000000; // SYSCLOCK_ARM11 / 1e6 per microsecond
}

void svcSleepThread( s64 ns )
{
	if( ns <= 0 )
	{
		sceKernelDelayThread( 0 );
		return;
	}
	sceKernelDelayThread( (SceUInt)( ns / 1000 ));
}

u64 osGetTime( void )
{
	// milliseconds; the game only takes differences
	u64 tick;
	sceRtcGetCurrentTick( &tick );
	return tick / 1000;
}

void svcBreak( u32 reason )
{
	psp_log( "svcBreak(%u): the game stopped on a fatal error\n", (unsigned)reason );
	sceKernelDelayThread( 3 * 1000 * 1000 );
	sceKernelExitGame();
}

Result svcGetSystemInfo( s64 *out, u32 type, s32 param )
{
	(void)type; (void)param;
	*out = 0; // not Citra
	return 0;
}

Result svcGetThreadPriority( s32 *out, Handle handle )
{
	(void)handle;
	*out = 0x30;
	return 0;
}

void osSetSpeedupEnable( bool enable )
{
	(void)enable; // the Wii U always runs at full speed
}

float osGet3DSliderState( void ) { return 0; }

size_t envGetHeapSize( void )
{
	return 20 * 1024 * 1024;
}

/*
==============================================================================

Memory

==============================================================================
*/
void *linearAlloc( size_t size ) { return memalign( 64, size ); }
void linearFree( void *mem ) { free( mem ); }

u32 linearSpaceFree( void )
{
	struct mallinfo mi = mallinfo();
	return (u32)mi.fordblks;
}

/*
==============================================================================

App, system

==============================================================================
*/

bool aptMainLoop( void )
{
	return !platform_exit_requested();
}

bool platform_opti_layouts;
const void *platform_focus_target;
const void *platform_hover_target;
bool platform_finger_touch;
static void PSP_InputInit( void );
static void PSP_MoveOldSaves( void );

/*
A real PSP's FPU traps on a float division by zero, an invalid operation
(0/0, sqrt of a negative...) or an overflow, and the game dies on the spot;
PPSSPP doesn't, and the 3DS's VFP doesn't either, so the game's code does
them without a care (a volume slider, the pause menu...). Each thread starts
with them on, so every thread turns them off first
*/
static void __attribute__(( constructor )) PSP_FpuQuiet( void )
{
	pspSdkDisableFPUExceptions();
}

Result romfsInit( void )
{

	platform_mount_filesystems();
	if (!platform_asset_root()) return -1;
	FILE *layout = fopen("romfs:/menus/main_menu_top_ps2.txt", "r");
	platform_opti_layouts = layout != NULL;
	if (layout) fclose(layout);

	PSP_InputInit();
	// which build and which firmware, first line of the log: a report of "it
	// doesn't start" is only worth something if we know what it ran
	{
		extern const char *psp_build_id; // src/build_id.c
		psp_log( "gdwiiu: started, built %s\n", psp_build_id );
	}
	PSP_MoveOldSaves(); // before the game reads its saves
	return 0;
}

Result romfsExit( void ) { return 0; }

Result cfguInit( void ) { return 0; }
void cfguExit( void ) {}

Result CFGU_GetSystemModel( u8 *model )
{
	// a New 3DS: the full speed paths, no 2DS limits
	*model = CFG_MODEL_N3DS;
	return 0;
}

Result socInit( u32 *context_addr, u32 context_size ) { (void)context_addr; (void)context_size; return -1; }
Result socExit( void ) { return 0; }

void gfxInitDefault( void ) {}
void gfxExit( void ) {}
void gfxSet3D( bool enable ) { (void)enable; }
void gfxSetWide( bool enable ) { (void)enable; }
void gfxSwapBuffers( void ) {}
void gfxFlushBuffers( void ) {}
void gspWaitForVBlank( void ) { sceDisplayWaitVblankStart(); }

PrintConsole *portableConsoleInit( gfxScreen_t screen, PrintConsole *console )
{
	(void)screen;
	return console;
}

Result HIDUSER_GetSoundVolume( u8 *volume )
{
	*volume = 63;
	return 0;
}

/*
==============================================================================

Threads

==============================================================================
*/
struct PspThread_s {
	SceUID id;
	ThreadFunc func;
	void *arg;
};

static int PSP_ThreadEntry( SceSize args, void *argp )
{
	struct PspThread_s *t = *(struct PspThread_s **)argp;
	(void)args;
	pspSdkDisableFPUExceptions(); // (see PSP_FpuQuiet)
	t->func( t->arg );
	return 0;
}

Thread threadCreate( ThreadFunc entrypoint, void *arg, size_t stack_size, int prio, int core_id, bool detached )
{
	struct PspThread_s *t = calloc( 1, sizeof( *t ));
	int psp_prio;

	(void)core_id; (void)detached;
	if( !t )
		return NULL;

	// the 3DS main thread runs at 0x30 and the PSP's at 0x20; lower is more urgent on both
	psp_prio = 0x20 + ( prio - 0x30 );
	if( psp_prio < 0x10 ) psp_prio = 0x10;
	if( psp_prio > 0x6f ) psp_prio = 0x6f;

	t->func = entrypoint;
	t->arg = arg;
	t->id = sceKernelCreateThread( "ctru", PSP_ThreadEntry, psp_prio,
		stack_size < 0x4000 ? 0x4000 : stack_size, PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, NULL );
	if( t->id < 0 )
	{
		free( t );
		return NULL;
	}
	sceKernelStartThread( t->id, sizeof( t ), &t );
	return t;
}

Result threadJoin( Thread thread, u64 timeout_ns )
{
	(void)timeout_ns;
	if( !thread )
		return -1;
	sceKernelWaitThreadEnd( thread->id, NULL );
	sceKernelDeleteThread( thread->id );
	free( thread );
	return 0;
}

void threadFree( Thread thread ) { (void)thread; }

// a zeroed LightLock is a valid unlocked one on the 3DS, so it's made on first use
static void PSP_LockMake( LightLock *lock )
{
	if( lock->sema <= 0 )
		lock->sema = sceKernelCreateSema( "lightlock", 0, 1, 1, NULL );
}

void LightLock_Init( LightLock *lock )
{
	lock->sema = 0;
	PSP_LockMake( lock );
}

void LightLock_Lock( LightLock *lock )
{
	PSP_LockMake( lock );
	sceKernelWaitSema( lock->sema, 1, NULL );
}

void LightLock_Unlock( LightLock *lock )
{
	PSP_LockMake( lock );
	sceKernelSignalSema( lock->sema, 1 );
}

void LightEvent_Init( LightEvent *event, ResetType reset_type )
{
	if( event->inited && event->sema > 0 )
	{
		// back to "not signalled"
		while( sceKernelPollSema( event->sema, 1 ) >= 0 )
			;
	}
	else
	{
		event->sema = sceKernelCreateSema( "lightevent", 0, 0, 1, NULL );
		event->inited = 1;
	}
	event->type = reset_type;
}

void LightEvent_Signal( LightEvent *event )
{
	if( !event->inited )
		LightEvent_Init( event, RESET_ONESHOT );
	sceKernelSignalSema( event->sema, 1 ); // fails when already signalled, as it should
}

void LightEvent_Wait( LightEvent *event )
{
	if( !event->inited )
		LightEvent_Init( event, RESET_ONESHOT );
	sceKernelWaitSema( event->sema, 1, NULL );
	if( event->type == RESET_STICKY )
		sceKernelSignalSema( event->sema, 1 );
}

void LightEvent_Clear( LightEvent *event )
{
	if( event->inited )
		while( sceKernelPollSema( event->sema, 1 ) >= 0 )
			;
}

/*
==============================================================================

Input

==============================================================================
*/
#define TOUCH_W 320
#define TOUCH_H 240

static u32 keys_held, keys_old;
static touchPosition touch_pos;
static circlePosition circle_pos;
static circlePosition cstick_pos;
static float cursor_x = TOUCH_W / 2, cursor_y = TOUCH_H / 2;
static bool cursor_used;
static bool finger_mode; // the GamePad touchscreen was used last: no cursor
static bool cursor_shown; // the stick moved since the screen changed
// a button is selected (by the stick, the d-pad or A) since the screen
// changed or the last touch: before that nothing is, and A or the d-pad
// first only show the selection
static bool nav_active;
static bool cross_swallowed; // the A that showed it: not a press when let go

// the HID shared memory, as utils/precise_input.c reads it
static u32 hid_mem[0x400];
vu32 *hidSharedMem = hid_mem;

#define PAD_TICK_WORD    0
#define PAD_IDX_WORD     4
#define PAD_RING_WORD    ( 0x28 / 4 )
#define TOUCH_TICK_WORD  42
#define TOUCH_IDX_WORD   46
#define TOUCH_RING_WORD  (( 0xA8 + 0x20 ) / 4 )

static void PSP_SetTick( int word, u64 tick )
{
	hid_mem[word] = (u32)tick;
	hid_mem[word + 1] = (u32)( tick >> 32 );
}

static u64 PSP_GetTick( int word )
{
	return hid_mem[word] | ( (u64)hid_mem[word + 1] << 32 );
}

// one sample per scan, the ring laps every 8 like the 3DS's
static void PSP_PushSample( int tick_word, int idx_word, int ring_word, int entry_words, const u32 *entry )
{
	u32 idx = ( hid_mem[idx_word] + 1 ) & 7;
	int i;

	if( idx == 0 )
	{
		PSP_SetTick( tick_word + 2, PSP_GetTick( tick_word ));
		PSP_SetTick( tick_word, svcGetSystemTick());
	}
	for( i = 0; i < entry_words; i++ )
		hid_mem[ring_word + idx * entry_words + i] = entry[i];
	hid_mem[idx_word] = idx;
}

static void PSP_InputInit( void )
{
	u64 now = svcGetSystemTick();
	u64 frame = (u64)( CPU_TICKS_PER_MSEC * 16.7 );

	sceCtrlSetSamplingCycle( 0 );
	sceCtrlSetSamplingMode( CTRL_MODE_ANALOG );

	// a lap of history, so the sample interval is sane from the start
	PSP_SetTick( PAD_TICK_WORD, now );
	PSP_SetTick( PAD_TICK_WORD + 2, now - 8 * frame );
	PSP_SetTick( TOUCH_TICK_WORD, now );
	PSP_SetTick( TOUCH_TICK_WORD + 2, now - 8 * frame );
}

// the cursor is out, Cross touches with it: in the menus, and while playing
// only in the pause menu and the level complete window (Cross jumps else;
// the practice buttons over the level go by their keys)
static bool PSP_TouchShown( void )
{
	if( game_state == STATE_GAME && !game_paused && !in_level_complete )
		return false;
	return psp_view == PSP_VIEW_BOTTOM || psp_view == PSP_VIEW_BOTH || psp_view == PSP_VIEW_MERGED;
}

/*
==============================================================================

D-pad navigation in the menus

ui_screen.c lists what can be touched while the menus update; the d-pad
moves the cursor to the nearest one that way and Cross touches it. A
direction a button already answers to (level select's arrows) stays a key,
and on a slider left/right move it.

==============================================================================
*/
static PspTarget nav[PSP_MAX_TARGETS]; // the last frame's
static int nav_count;
static int snap_pending; // frames until the cursor goes to the nearest button
static bool cursor_by_dpad;

// a target where the cursor moves (top screen units when merged, touch screen ones else)
static bool PSP_TargetToCursor( const PspTarget *t, float *cx, float *cy, float *hw, float *hh )
{
	float k = 1, dx = 0, dy = 0;

	// a list's row scrolled out of sight
	if( t->in_list && ( t->x < t->cx0 || t->x > t->cx1 || t->y < t->cy0 || t->y > t->cy1 ))
		return false;

	if( psp_view == PSP_VIEW_MERGED )
	{
		if( t->bottom )
			psp_get_merge( &dx, &dy, &k );
	}
	else if( !t->bottom )
	{
		return false;
	}

	*cx = dx + t->x * k;
	*cy = dy + t->y * k;
	*hw = t->hw * k;
	*hh = t->hh * k;
	return true;
}

static const PspTarget *PSP_TargetAt( float x, float y )
{
	const PspTarget *best = NULL;
	float best_area = 1e9f;
	int i;

	for( i = 0; i < nav_count; i++ )
	{
		float cx, cy, hw, hh;
		if( !PSP_TargetToCursor( &nav[i], &cx, &cy, &hw, &hh ))
			continue;
		if( x < cx - hw || x >= cx + hw || y < cy - hh || y >= cy + hh )
			continue;
		if( hw * hh < best_area )
		{
			best_area = hw * hh;
			best = &nav[i];
		}
	}
	return best;
}

// to the nearest target that way; any direction (0, 0) takes the nearest at all
static bool PSP_Navigate( int dx, int dy )
{
	float best_score = 1e9f, bx = 0, by = 0;
	bool found = false;
	int i;

	for( i = 0; i < nav_count; i++ )
	{
		float cx, cy, hw, hh, vx, vy, along, across, score;

		if( !PSP_TargetToCursor( &nav[i], &cx, &cy, &hw, &hh ))
			continue;

		vx = cx - cursor_x;
		vy = cy - cursor_y;
		if( dx || dy )
		{
			along = vx * dx + vy * dy;
			across = fabsf( vx * dy ) + fabsf( vy * dx );
			if( along < 6 )
				continue;
			score = along + across * 2;
		}
		else
		{
			score = vx * vx + vy * vy;
		}

		if( score < best_score )
		{
			best_score = score;
			bx = cx;
			by = cy;
			found = true;
		}
	}

	if( found )
	{
		cursor_x = bx;
		cursor_y = by;
	}
	return found;
}

// the cursor lives in the 3DS screen's coordinates, but it is the PSP screen
// the player sees: in the views that fill it with the top screen the ends of
// it are cut, and the cursor used to keep going past the bottom edge
static void psp_clamp_cursor( void )
{
	float x0, y0, w, h;
	int screen = psp_view == PSP_VIEW_MERGED ? GFX_TOP : GFX_BOTTOM;

	if( PSP_ScreenRect( screen, &x0, &y0, &w, &h ))
	{
		const float m = 6.0f; // the cross's half, so it stays whole
		if( cursor_x < x0 + m ) cursor_x = x0 + m;
		if( cursor_y < y0 + m ) cursor_y = y0 + m;
		if( cursor_x > x0 + w - m ) cursor_x = x0 + w - m;
		if( cursor_y > y0 + h - m ) cursor_y = y0 + h - m;
	}
	else
	{
		float cursor_w = psp_view == PSP_VIEW_MERGED ? GSP_SCREEN_HEIGHT_TOP : TOUCH_W;
		if( cursor_x < 0 ) cursor_x = 0;
		if( cursor_y < 0 ) cursor_y = 0;
		if( cursor_x > cursor_w - 1 ) cursor_x = cursor_w - 1;
		if( cursor_y > TOUCH_H - 1 ) cursor_y = TOUCH_H - 1;
	}
}

void hidScanInput( void )
{
	SceCtrlData pad;
	u32 keys = 0;
	float ax, ay;
	static u32 psp_old;
	u32 entry[4] = { 0 };
	u32 tentry[2] = { 0 };
	static int last_state = -1;
	static bool last_merged, last_paused, last_complete;

	sceCtrlPeekBufferPositive( &pad, 1 );
	platform_focus_target = NULL;
	platform_hover_target = NULL;

	// what the menus offered last frame; this frame's list starts empty
	memcpy( nav, psp_targets, sizeof( PspTarget ) * psp_target_count );
	nav_count = psp_target_count;
	psp_target_count = 0;

	// the view follows the game: a menu with a PSP layout is one screen, the
	// others show both; playing, the level fills the PSP's screen with the
	// touch screen's buttons over it (pause, practice), like the phone game
	if( game_state != last_state || psp_menu_merged != last_merged || game_paused != last_paused
		|| in_level_complete != last_complete )
	{
		// one screen, the same on the TV and the GamePad
		if( game_state == STATE_GAME )
			psp_view = psp_menu_merged ? PSP_VIEW_MERGED : PSP_VIEW_TOP;
		else
			psp_view = psp_menu_merged ? PSP_VIEW_MERGED : PSP_VIEW_BOTH;
		cursor_shown = false; // until the stick moves
		nav_active = false;
		last_state = game_state;
		last_merged = psp_menu_merged;
		last_paused = game_paused;
		last_complete = in_level_complete;

		// the cursor starts in the middle, then goes to the nearest button
		cursor_x = ( psp_view == PSP_VIEW_MERGED ? GSP_SCREEN_HEIGHT_TOP : TOUCH_W ) / 2;
		cursor_y = TOUCH_H / 2;
		snap_pending = 3;
	}

	// no cursor: in the menus the stick is a d-pad (a push moves to the next
	// button, held it repeats), and never moves the cursor
	if( PSP_TouchShown())
	{
		float sx = ( pad.Lx - 128 ) / 128.0f, sy = ( pad.Ly - 128 ) / 128.0f;
		if( sx > 0.5f )  pad.Buttons |= CTRL_BUTTON_RIGHT;
		if( sx < -0.5f ) pad.Buttons |= CTRL_BUTTON_LEFT;
		if( sy > 0.5f )  pad.Buttons |= CTRL_BUTTON_DOWN;
		if( sy < -0.5f ) pad.Buttons |= CTRL_BUTTON_UP;
		pad.Lx = pad.Ly = 128;
	}

    // Pointing A uses the same press/release path as a GamePad tap.
    if (platform_ir_valid && platform_ir_click && !pad.touched && PSP_TouchShown()) {
        pad.Buttons &= ~CTRL_BUTTON_CROSS;
        pad.touched = true;
        pad.tx = platform_ir_x;
        pad.ty = platform_ir_y;
    }

	// Cross touches in the menus (A would also fire the buttons bound to A,
	// whichever is selected), jumps when playing
	if(( pad.Buttons & CTRL_BUTTON_CROSS ) && !PSP_TouchShown()) keys |= KEY_A;
	if( pad.Buttons & CTRL_BUTTON_CIRCLE )   keys |= KEY_B;
	if( pad.Buttons & CTRL_BUTTON_SQUARE )   keys |= KEY_Y;
	if( pad.Buttons & CTRL_BUTTON_TRIANGLE ) keys |= KEY_X;
	if( pad.Buttons & CTRL_BUTTON_START )    keys |= KEY_START;
	if( pad.Buttons & CTRL_BUTTON_SELECT )   keys |= KEY_SELECT;
	if( pad.Buttons & CTRL_BUTTON_RTRIGGER ) keys |= KEY_R;
	// left in the level select and the icon kit, a checkpoint off in practice
	if( pad.Buttons & CTRL_BUTTON_LTRIGGER ) keys |= KEY_L;
	if( pad.Buttons & CTRL_BUTTON_ZL )       keys |= KEY_ZL;
	if( pad.Buttons & CTRL_BUTTON_ZR )       keys |= KEY_ZR;
	if( pad.Buttons & CTRL_BUTTON_UP )       keys |= KEY_DUP;
	if( pad.Buttons & CTRL_BUTTON_DOWN )     keys |= KEY_DDOWN;
	if( pad.Buttons & CTRL_BUTTON_LEFT )     keys |= KEY_DLEFT;
	if( pad.Buttons & CTRL_BUTTON_RIGHT )    keys |= KEY_DRIGHT;


	ax = ( pad.Lx - 128 ) / 128.0f;
	ay = ( pad.Ly - 128 ) / 128.0f;
	if( ax > -0.25f && ax < 0.25f ) ax = 0;
	if( ay > -0.25f && ay < 0.25f ) ay = 0;

	// the right stick, as the New 3DS's C-stick (up positive, like the circle
	// pad): the menus' lists scroll with it (ui_list.c)
	{
		float rx = pad.Rx / 128.0f, ry = pad.Ry / 128.0f;
		if( rx > -0.25f && rx < 0.25f ) rx = 0;
		if( ry > -0.25f && ry < 0.25f ) ry = 0;
		cstick_pos.dx = (s16)( rx * 156 );
		cstick_pos.dy = (s16)( -ry * 156 );
	}

	circle_pos.dx = circle_pos.dy = 0;
	if( !( pad.Buttons & CTRL_BUTTON_CROSS ))
		cross_swallowed = false;
	if( PSP_TouchShown())
	{
		// the first stick move, d-pad press or A since the screen changed
		// only selects the nearest button (a d-pad direction a button is
		// bound to, a page change, still does its job)
		bool waking = false;
		{
			u32 pressed = pad.Buttons & ~psp_old;
			u32 dpad_keys = 0;
			if( pressed & CTRL_BUTTON_UP )    dpad_keys |= KEY_DUP;
			if( pressed & CTRL_BUTTON_DOWN )  dpad_keys |= KEY_DDOWN;
			if( pressed & CTRL_BUTTON_LEFT )  dpad_keys |= KEY_DLEFT;
			if( pressed & CTRL_BUTTON_RIGHT ) dpad_keys |= KEY_DRIGHT;
			bool bound = false;
			for( int j = 0; j < nav_count; j++ )
				if( nav[j].keys & dpad_keys )
					bound = true;
			if( ax || ay )
				nav_active = true;
			else if( !nav_active && (( dpad_keys && !bound ) || ( pressed & CTRL_BUTTON_CROSS )))
			{
				nav_active = true;
				waking = true;
				if( pressed & CTRL_BUTTON_CROSS )
					cross_swallowed = true;
				if( nav_count )
				{
					PSP_Navigate( 0, 0 );
					cursor_by_dpad = true;
				}
				keys &= ~( KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT );
			}
		}

		// Keep the same control focused for the duration of an A press.
		if (cursor_by_dpad && (pad.Buttons & CTRL_BUTTON_CROSS)) ax = ay = 0;
		// the cursor, faster the further the stick goes; merged, it moves
		// over the top screen and touches the touch screen laid on it
		cursor_x += ax * fabsf( ax ) * 6.0f;
		cursor_y += ay * fabsf( ay ) * 6.0f;
		psp_clamp_cursor();
		if( ax || ay )
			cursor_used = true;

		if( ax || ay )
			cursor_by_dpad = false;

		// a couple of frames in, the list is the new menu's
		if( snap_pending && --snap_pending <= 0 )
		{
			if( nav_count )
			{
				PSP_Navigate( 0, 0 );
				cursor_by_dpad = true;
			}
			else
			{
				snap_pending = 1;
			}
		}

		// going by d-pad and the button went away (a popup opened, a menu
		// closed): on to the nearest one
		if( cursor_by_dpad && !snap_pending && nav_count && !PSP_TargetAt( cursor_x, cursor_y ))
			PSP_Navigate( 0, 0 );

		// the d-pad: from button to button
		if( !waking )
		{
			static const struct { u32 psp, key; int dx, dy; } dirs[4] = {
				{ CTRL_BUTTON_UP, KEY_DUP, 0, -1 }, { CTRL_BUTTON_DOWN, KEY_DDOWN, 0, 1 },
				{ CTRL_BUTTON_LEFT, KEY_DLEFT, -1, 0 }, { CTRL_BUTTON_RIGHT, KEY_DRIGHT, 1, 0 },
			};
			static int repeat;
			bool moved = false; // the d-pad (or the stick) went to a button
			const PspTarget *at = PSP_TargetAt( cursor_x, cursor_y );
			int i, j;

			if( pad.Buttons & ( CTRL_BUTTON_UP | CTRL_BUTTON_DOWN | CTRL_BUTTON_LEFT | CTRL_BUTTON_RIGHT ))
				repeat++;
			else
				repeat = 0;

			for( i = 0; i < 4; i++ )
			{
				bool bound = false;
				bool edge = ( pad.Buttons & dirs[i].psp ) && !( psp_old & dirs[i].psp );

				if( !( pad.Buttons & dirs[i].psp ))
					continue;

				for( j = 0; j < nav_count; j++ )
					if( nav[j].keys & dirs[i].key )
						bound = true;
				if (cursor_by_dpad && (pad.Buttons & CTRL_BUTTON_CROSS)) {
					keys &= ~dirs[i].key;
					continue;
				}
				if (bound && !(at && at->slider && dirs[i].dx)) {
					// Prefer moving focus. If there is no control in
					// that direction, keep the menu's page shortcut.
					if (edge && (at ? PSP_Navigate(dirs[i].dx, dirs[i].dy)
					                : PSP_Navigate(0, 0))) {
						cursor_by_dpad = true;
						moved = true;
						keys &= ~dirs[i].key;
					}
					continue;
				}

				// in a list, up and down also scroll it (to the rows below)
				if( at && at->in_list && dirs[i].dy )
				{
					if( edge )
					{
						PSP_Navigate( dirs[i].dx, dirs[i].dy );
						cursor_by_dpad = true;
						moved = true;
					}
					continue;
				}

				keys &= ~dirs[i].key;

				if( at && at->slider && dirs[i].dx )
				{
					// held: a step every few frames
					if( edge || ( repeat > 20 && !( repeat % 3 )))
					{
						psp_slider_focus = at->elem;
						psp_slider_nudge = dirs[i].dx;
					}
				}
				else if (edge || (repeat > 20 && repeat % 6 == 0))
				{
					// off any button: first to the nearest one
					if( !at )
						PSP_Navigate( 0, 0 );
					else
						PSP_Navigate( dirs[i].dx, dirs[i].dy );
					cursor_by_dpad = true;
					moved = true;
				}
			}
			// a button picked with the d-pad or the stick is selected: framed,
			// and A presses it (the stick used to do this by moving the cursor;
			// in a menu whose d-pad directions are also shortcuts nothing did)
			if( moved )
				nav_active = true;
		}

		// the d-pad may have jumped to a button near an edge
		psp_clamp_cursor();

		const PspTarget *under_cursor = PSP_TargetAt(cursor_x, cursor_y);
		// nothing is selected before the stick, the d-pad or A
		platform_hover_target = ( nav_active && under_cursor ) ? under_cursor->elem : NULL;
		if(( pad.Buttons & CTRL_BUTTON_CROSS ) && nav_active && !cross_swallowed )
		{
			float tx = cursor_x, ty = cursor_y;
			const PspTarget *focused = cursor_by_dpad ? under_cursor : NULL;
			platform_focus_target = focused ? focused->elem : NULL;
			if (psp_view == PSP_VIEW_MERGED && (!focused || focused->bottom))
			{
				float dx, dy, k;
				psp_get_merge( &dx, &dy, &k );
				tx = ( cursor_x - dx ) / k;
				ty = ( cursor_y - dy ) / k;
			}

			keys |= KEY_TOUCH;
			// past the touch screen's edges too (the PSP layouts put buttons
			// there): the game reads these as signed (ui_screen.c)
			touch_pos.px = (u16)(s16)(int)tx;
			touch_pos.py = (u16)(s16)(int)ty;
			if( !touch_pos.px && !touch_pos.py )
				touch_pos.px = 1; // 0,0 means "no touch" to the game
		}
	}
	else
	{
		circle_pos.dx = (s16)( ax * 156 );
		circle_pos.dy = (s16)( -ay * 156 );
		if( ax > 0.5f )  keys |= KEY_CPAD_RIGHT;
		if( ax < -0.5f ) keys |= KEY_CPAD_LEFT;
		if( ay > 0.5f )  keys |= KEY_CPAD_DOWN;
		if( ay < -0.5f ) keys |= KEY_CPAD_UP;
	}

	// The cursor shows only once the stick moves; a finger hides it again
	if( ax || ay )
	{
		cursor_shown = true;
		finger_mode = false;
	}
	if( pad.Buttons & ( CTRL_BUTTON_CROSS | CTRL_BUTTON_UP | CTRL_BUTTON_DOWN | CTRL_BUTTON_LEFT | CTRL_BUTTON_RIGHT ))
		finger_mode = false;

	// The GamePad touchscreen: the GamePad shows the one screen scaled, so
	// a finger there is a point of the 1280x720 screen, and from that a
	// touch of the 3DS touch screen wherever it is laid
	if( pad.touched )
	{
		float px = pad.tx * (float)WIIU_TV_W / WIIU_DRC_W;
		float py = pad.ty * (float)WIIU_TV_H / WIIU_DRC_H;
		float bx = TOUCH_W / 2, by = TOUCH_H / 2, cx, cy;
		bool shown = PSP_PspToScreen( GFX_BOTTOM, px, py, &bx, &by );
		bool playing = game_state == STATE_GAME && !PSP_TouchShown();
		// side by side, only the touch screen's own half; merged, the one-
		// screen layouts put buttons past its edges too (read as signed)
		bool inside = psp_view == PSP_VIEW_MERGED
			|| ( shown && bx >= 0 && bx < TOUCH_W && by >= 0 && by < TOUCH_H );
		// playing, a tap anywhere jumps, like the phone game: where the touch
		// screen isn't shown, the touch goes to its middle (main.c keeps the
		// pause button's corner out of the jump)
		if( playing && !inside )
		{
			bx = TOUCH_W / 2;
			by = TOUCH_H / 2;
			inside = true;
		}
		if( inside )
		{
			finger_mode = true;
			cursor_shown = false;
			nav_active = false;
			keys |= KEY_TOUCH;
			touch_pos.px = (u16)(s16)(int)bx;
			touch_pos.py = (u16)(s16)(int)by;
			if( !touch_pos.px && !touch_pos.py )
				touch_pos.px = 1; // 0,0 means "no touch" to the game
			// the cursor waits where the finger was (in the top screen's
			// units when merged), for the stick to go on from
			if( psp_view == PSP_VIEW_MERGED && PSP_PspToScreen( GFX_TOP, px, py, &cx, &cy ))
				cursor_x = cx, cursor_y = cy;
			else if( shown )
				cursor_x = bx, cursor_y = by;
			cursor_by_dpad = false;
			snap_pending = 0;
			platform_focus_target = NULL;
			// The element under the finger is the one touched, whichever
			// screen's layout it is in: merged, the top screen's elements
			// (the settings' pages, some checkboxes) are in its coordinates,
			// not the touch screen's the finger was turned into, and only
			// matched by chance. The cursor and A do the same through focus
			if( !playing && PSP_TouchShown())
			{
				const PspTarget *under = PSP_TargetAt( cursor_x, cursor_y );
				if( under )
				{
					platform_focus_target = under->elem;
					if( psp_view == PSP_VIEW_MERGED && !under->bottom )
					{
						touch_pos.px = (u16)(s16)(int)cursor_x;
						touch_pos.py = (u16)(s16)(int)cursor_y;
						if( !touch_pos.px && !touch_pos.py )
							touch_pos.px = 1;
					}
				}
			}
		}
	}
	// a button fires on release only if it is also the one under the cursor
	// (ui_button.c), so the hover follows the finger; the cursor stays where
	// the finger lifted, which keeps it for the release frame
	// (keys_held is still last frame's here: the frame the finger lifts counts)
	if( finger_mode && PSP_TouchShown() && ( pad.touched || ( keys_held & KEY_TOUCH )))
	{
		const PspTarget *under = PSP_TargetAt( cursor_x, cursor_y );
		platform_hover_target = under ? under->elem : NULL;
	}

	platform_finger_touch = finger_mode;
	if( !( keys & KEY_TOUCH ))
		touch_pos.px = touch_pos.py = 0;

	keys_old = keys_held;
	keys_held = keys;

	entry[0] = keys;
	PSP_PushSample( PAD_TICK_WORD, PAD_IDX_WORD, PAD_RING_WORD, 4, entry );
	tentry[0] = touch_pos.px | ( (u32)touch_pos.py << 16 );
	tentry[1] = ( keys & KEY_TOUCH ) ? 1 : 0;
	PSP_PushSample( TOUCH_TICK_WORD, TOUCH_IDX_WORD, TOUCH_RING_WORD, 2, tentry );

	psp_old = pad.Buttons;
}

u32 hidKeysDown( void ) { return keys_held & ~keys_old; }
u32 hidKeysHeld( void ) { return keys_held; }
u32 hidKeysUp( void ) { return ~keys_held & keys_old; }
void hidTouchRead( touchPosition *pos ) { *pos = touch_pos; }
void hidCircleRead( circlePosition *pos ) { *pos = circle_pos; }
void hidCstickRead( circlePosition *pos ) { *pos = cstick_pos; }

static bool gamepad_cursor_this_frame;
void PSP_GamePadCursorThisFrame( void ) { gamepad_cursor_this_frame = true; }

static void draw_menu_cursor(float x, float y) {
    C2D_Sprite cursor = {0};
    C2D_SpriteFromSheet(&cursor, *get_sheet(10), 5);
    if (!cursor.image.tex) return;
    C2D_SpriteSetCenter(&cursor, 0.08f, 0.05f);
    C2D_SpriteSetPos(&cursor, x, y);
    C2D_DrawSprite(&cursor);
}

void PSP_DrawOverlay( void )
{
    bool gamepad_only = gamepad_cursor_this_frame;
    gamepad_cursor_this_frame = false;
	float x, y;

	int screen = psp_view == PSP_VIEW_MERGED ? GFX_TOP : GFX_BOTTOM;
	const PspTarget *at;

    if (!gamepad_only && platform_ir_valid && !platform_raw_touch && PSP_TouchShown()) {
        float px = platform_ir_x * (float)WIIU_TV_W / WIIU_DRC_W;
        float py = platform_ir_y * (float)WIIU_TV_H / WIIU_DRC_H;
        if (PSP_PspToScreen(screen, px, py, &x, &y)) {
            PSP_UseScreen(screen);
            C2D_ViewReset();
            PSP_DisplayOnly(PSP_DISPLAY_TV);
            draw_menu_cursor(x, y);
            PSP_DisplayOnly(PSP_DISPLAY_BOTH);
        }
        return;
    }

	if( finger_mode || !nav_active || !PSP_TouchShown() || !PSP_ScreenToPsp( screen, cursor_x, cursor_y, &x, &y ))
		return;
	PSP_UseScreen( screen );
	if( gamepad_only ) PSP_DisplayOnly( PSP_DISPLAY_GAMEPAD );

	// the selected button, framed
	if(( at = PSP_TargetAt( cursor_x, cursor_y )))
	{
		float cx, cy, hw, hh, x0, y0, x1, y1;
		if( PSP_TargetToCursor( at, &cx, &cy, &hw, &hh )
			&& PSP_ScreenToPsp( screen, cx - hw, cy - hh, &x0, &y0 )
			&& PSP_ScreenToPsp( screen, cx + hw, cy + hh, &x1, &y1 ))
		{
			// PS2 GS overlay: RGB (125, 112, 25), alpha 75 of 128.
			const u32 c = C2D_Color32(125, 112, 25, 149);
			const float t = 1.5f * WIIU_TV_W / 480; // sized for a 480-wide screen
			PSP_DrawRect2D(x0, y0, x1, y0 + t, c);
			PSP_DrawRect2D(x0, y1 - t, x1, y1, c);
			PSP_DrawRect2D(x0, y0 + t, x0 + t, y1 - t, c);
			PSP_DrawRect2D(x1 - t, y0 + t, x1, y1 - t, c);
		}
	}

	// the cross itself only once the stick has moved it (the frame above
	// shows what A presses either way)
	if( !cursor_shown )
	{
		if( gamepad_only ) PSP_DisplayOnly( PSP_DISPLAY_BOTH );
		return;
	}

	C2D_ViewReset();
	draw_menu_cursor(cursor_x, cursor_y);
	PSP_DisplayOnly( PSP_DISPLAY_BOTH );
	(void)cursor_used;
}

/*
==============================================================================

Software keyboard: none yet, every request is cancelled

==============================================================================
*/
void swkbdInit( SwkbdState *swkbd, SwkbdType type, int numButtons, int maxTextLength )
{
	memset( swkbd, 0, sizeof( *swkbd ));
	swkbd->type = type;
	swkbd->num_buttons = numButtons;
	swkbd->max_len = maxTextLength;
}
void swkbdSetFeatures( SwkbdState *swkbd, u32 features ) { swkbd->features = features; }
void swkbdSetHintText( SwkbdState *swkbd, const char *text ) { snprintf( swkbd->hint, sizeof( swkbd->hint ), "%s", text ? text : "" ); }
void swkbdSetInitialText( SwkbdState *swkbd, const char *text ) { snprintf( swkbd->initial, sizeof( swkbd->initial ), "%s", text ? text : "" ); }
void swkbdSetValidation( SwkbdState *swkbd, SwkbdValidInput validInput, u32 filterFlags, u32 maxDigits ) { (void)swkbd; (void)validInput; (void)filterFlags; (void)maxDigits; }
void swkbdSetButton( SwkbdState *swkbd, SwkbdButton button, const char *text, bool submit ) { (void)swkbd; (void)button; (void)text; (void)submit; }

SwkbdButton swkbdInputText( SwkbdState *swkbd, char *buf, size_t bufsize )
{
	if( buf && bufsize )
		snprintf( buf, bufsize, "%s", swkbd->initial );
	return SWKBD_BUTTON_LEFT;
}

/*
==============================================================================

Paths

The game names its files "romfs:/..." (inside the 3DS executable) and
"sdmc:/..." (the SD card). Here both are folders next to the EBOOT: romfs/,
and mstick/ for the SD card, where the game's own folder 3ds/gd3ds/ is
psp/gdpsp/ (saves, external_levels, saved_songs). The calls are wrapped at
link time (-Wl,--wrap=...), which also reaches the libraries (mpg123 opens
the songs itself).

==============================================================================
*/
// the SD card; the game's folder (saves, external levels, songs) on it
#define PSP_CARD     "fs:/vol/external01/"
#define PSP_GAME_DIR WIIU_SAVE_DIR

static const char *PSP_Path( const char *in, char *buf, size_t size )
{
	const char *tail;

	if( !in )
		return in;
	if( !strncmp( in, "romfs:/", 7 ))
	{
		if (!platform_asset_root()) { errno = ENODEV; return NULL; }
		snprintf(buf, size, "%s/romfs/%s", platform_asset_root(), in + 7);
		return buf;
	}

	// the SD card is the 3DS's default device: "/3ds/gd3ds/..." is on it
	if( !strncmp( in, "sdmc:/", 6 ))
		tail = in + 6;
	else if( in[0] == '/' )
		tail = in + 1;
	else
		return in;


	if( !strncmp( tail, "3ds/gd3ds", 9 ) && ( tail[9] == '/' || !tail[9] ))
	{
		// what the player adds (and the log) on the SD card; the progress
		// and settings in the save data when installed as a title
		static const char *const on_sd[] = { "/external_levels", "/saved_songs", "/mappacks",
		                                     "/extra_levels", "/output.txt" };
		const char *rest = tail + 9;
		const char *dir = platform_save_dir();
		for( size_t i = 0; i < sizeof( on_sd ) / sizeof( on_sd[0] ); i++ )
		{
			size_t n = strlen( on_sd[i] );
			if( !strncmp( rest, on_sd[i], n ) && ( rest[n] == '/' || !rest[n] ))
				dir = PSP_GAME_DIR;
		}
		snprintf( buf, size, "%s%s", dir, rest );
	}
	else if( !strncmp( tail, "3ds/", 4 ))
		snprintf( buf, size, PSP_CARD "psp/%s", tail + 4 );
	else
		snprintf( buf, size, PSP_CARD "%s", tail );
	return buf;
}

int __real_mkdir( const char *path, mode_t mode );
int __real_rename( const char *from, const char *to );
int __real_access( const char *path, int mode );

static void PSP_MoveOldSaves( void )
{
	// nothing older to move: the folder is made the first time a save is written
}

// a NULL string crashed a menu (read at 0 in strcmp): say who passed it, and
// compare it as an empty string instead
int __real_strcmp( const char *a, const char *b );
int __wrap_strcmp( const char *a, const char *b )
{
	if( !a || !b )
	{
		static void *seen[16];
		void *from = __builtin_return_address( 0 );
		int i;

		for( i = 0; i < 16 && seen[i] && seen[i] != from; i++ );
		if( i < 16 && !seen[i] )
		{
			seen[i] = from;
			// __wrap_strcmp's own address gives the module's load address
			psp_log( "strcmp: NULL string from %p (this function at %p) other: %s\n",
				from, (void *)__wrap_strcmp, a ? a : b ? b : "NULL too" );
		}
		return __real_strcmp( a ? a : "", b ? b : "" );
	}
	return __real_strcmp( a, b );
}

FILE *__real_fopen( const char *path, const char *mode );
FILE *__wrap_fopen( const char *path, const char *mode )
{
	char buf[512];
	PSP_PresentPending(); // a "Loading..." frame shows before the load
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_fopen(mapped, mode) : NULL;
}

int __real_open( const char *path, int flags, int mode );
int __wrap_open( const char *path, int flags, int mode )
{
	char buf[512];
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_open(mapped, flags, mode) : -1;
}

int __real_stat( const char *path, struct stat *st );
int __wrap_stat( const char *path, struct stat *st )
{
	char buf[512];
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_stat(mapped, st) : -1;
}

DIR *__real_opendir( const char *path );
DIR *__wrap_opendir( const char *path )
{
	char buf[512];
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_opendir(mapped) : NULL;
}

int __real_access( const char *path, int mode );
int __wrap_access( const char *path, int mode )
{
	char buf[512];
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_access(mapped, mode) : -1;
}

int __real_remove( const char *path );
int __wrap_remove( const char *path )
{
	char buf[512];
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_remove(mapped) : -1;
}

int __real_unlink( const char *path );
int __wrap_unlink( const char *path )
{
	char buf[512];
	const char *mapped = PSP_Path(path, buf, sizeof(buf));
	return mapped ? __real_unlink(mapped) : -1;
}

int __real_rename( const char *from, const char *to );
int __wrap_rename( const char *from, const char *to )
{
	char a[512], b[512];
	const char *src = PSP_Path(from, a, sizeof(a));
	const char *dst = PSP_Path(to, b, sizeof(b));
	return src && dst ? __real_rename(src, dst) : -1;
}

// the 3DS SD card has its folders; here the parents may be missing too
int __real_mkdir( const char *path, mode_t mode );
int __wrap_mkdir( const char *path, mode_t mode )
{
	char tmp[512], buf[512];
	char *p;

	const char *mapped = PSP_Path(path, tmp, sizeof(tmp));
	if (!mapped) return -1;
	if (!strncmp(mapped, "gcdvd:", 6)) { errno = EROFS; return -1; }
	snprintf(buf, sizeof(buf), "%s", mapped);
	p = strchr(buf, ':');
	if (!p) p = buf;
	for( ++p; *p; p++ )
	{
		if( *p == '/' && p[-1] != ':' )
		{
			*p = 0;
			__real_mkdir( buf, mode );
			*p = '/';
		}
	}
	return __real_mkdir( buf, mode );
}

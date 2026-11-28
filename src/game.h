#ifndef TOPGEAR_GAME_H
#define TOPGEAR_GAME_H

#include <stdint.h>
#include <stdbool.h>

/* ===== Hardware button bit helpers (match console.h layout) ===== */
#define BTN_UP(b)       (((b) >> 4)  & 1u)
#define BTN_RIGHT(b)    (((b) >> 5)  & 1u)
#define BTN_DOWN(b)     (((b) >> 6)  & 1u)
#define BTN_LEFT(b)     (((b) >> 7)  & 1u)
#define BTN_L2(b)       (((b) >> 8)  & 1u)
#define BTN_R2(b)       (((b) >> 9)  & 1u)
#define BTN_L1(b)       (((b) >> 10) & 1u)
#define BTN_R1(b)       (((b) >> 11) & 1u)
#define BTN_TRIANGLE(b) (((b) >> 12) & 1u)
#define BTN_CIRCLE(b)   (((b) >> 13) & 1u)
#define BTN_X(b)        (((b) >> 14) & 1u)
#define BTN_SQUARE(b)   (((b) >> 15) & 1u)

/* ===== Game states ===== */
enum {
    STATE_TITLE  = 0,
    STATE_COUNT  = 1,
    STATE_RACE   = 2,
    STATE_FINISH = 3,
    STATE_PAUSE  = 4
};

/* Title menu rows (UP/DOWN selects, LEFT/RIGHT changes) */
enum { MENU_CAR = 0, MENU_TRACK, MENU_LAPS, MENU_RIVALS, MENU_ASSIST, MENU_ROWS };

/* Result screen options */
enum { RESULT_RESTART = 0, RESULT_MENU };
#define FINISH_DELAY      90            /* ticks coasting before the result table */
#define RESULT_PLAYER     MAX_RIVALS    /* id of the player in result_order[] */

/* Pause menu options (L2 pauses and resumes) */
enum { PAUSE_CONTINUE = 0, PAUSE_RESTART, PAUSE_MENU, PAUSE_ROWS };

/* ===== Core world & road constants ===== */
#define BASE_HORIZON      76

/*
 * True pseudo-3D perspective (one screen row per road line):
 *   row r below the horizon shows world distance  z = PROJ_K / r  (from the camera)
 *   road half width on that row                    = r * 9 / 8 px   (ROAD_HALF_WORLD units)
 *   any world X offset projects to                 = X * r * 9 / 1024 px
 * The player car's rear wheels touch the road at screen row CAR_ROW_Y, so the
 * camera always sits PROJ_K / (CAR_ROW_Y - horizon) units BEHIND g.player_z.
 * g.player_z is therefore the car's real position: ranking, laps, collisions
 * and the drawn finish line all use the same Z (no more "ahead on screen,
 * behind in the standings").
 */
#define PROJ_K            5200
#define CAR_ROW_Y         175
#define CAR_LEN_U         18     /* bumper-to-bumper collision window (world units) */
#define SIM_HZ_NUM        3      /* physics runs at a fixed 30 Hz: ticks = cs * 3 / 10 */
#define SIM_HZ_DEN        10
#define SIM_MAX_STEPS     4

#define DEFAULT_LAPS      3
#define MAX_LAPS          5
#define TRACK_LEN_UNITS   9600
#define TRACK_LEN         (TRACK_LEN_UNITS << 4)
#define PIT_START_U       9100
#define PIT_END_U         9520
/* Pit lane: open ramps at both ends, a divider wall in the middle section */
#define PIT_WALL_START_U  9180
#define PIT_WALL_END_U    9440
#define PIT_DIVIDER_X     138   /* beyond this (inside the zone) = in the pit lane */
#define PIT_ROAD_MAX_X    128   /* the wall keeps road cars at or below this ... */
#define PIT_LANE_MIN_X    150   /* ... and pit-lane cars at or above this */
#define PIT_LANE_X        170
#define PIT_LIMIT         170   /* speed limiter inside the pit lane */
#define PIT_REFUEL        8     /* fuel per 30 Hz tick (fuel only, no nitro) */
#define FUEL_TICK_MASK    15u   /* one burn every 16 ticks: ~2 laps per tank */
#define FUEL_WARN         450   /* blink PIT while about one lap of fuel is left */
#define RIVAL_BURN        4
#define RIVAL_PIT_FUEL    620   /* more than the worst-case lap: pit if below */
#define RIVAL_LAST_FUEL   120   /* on the last lap only a nearly empty rival stops */

enum { PIT_NONE = 0, PIT_ENTERING, PIT_REFUELING, PIT_EXITING };

#define NUM_CARS          4
#define NUM_TRACKS        4
#define DEFAULT_RIVALS    3
#define MAX_RIVALS        5

#define ROAD_HALF_WORLD   128
#define STEER_MAX         16

/* Roadside limits (world X) */
#define PROP_SIDE_X       210   /* trees and signs stand this far from the centre */
#define PROP_HIT_X        192   /* the car touches them from here */
#define CAR_MAX_X         230
#define PIT_LANE_MAX_X    200

/*
 * Grip model (one limit per corner). "w" is (speed >> 3) squared, so no square
 * root or division is needed: the cornering load is |curve * 16| * w, and braking
 * at a constant rate d lowers w by 2 * d per world unit travelled.
 * Lateral values are in quarter units per tick.
 */
#define STEER_AUTH        34    /* lateral rate at full lock */
#define GRIP_PUSH         27    /* outward push at the limit (load >> 12) */
#define GRIP_SQUEAL       23    /* tyres start to complain (~85 % of the limit) */
#define GRIP_PUSH_MAX     72
/* Nitro presses the car to the road: ~1/8 more cornering grip (~7 % faster) */
#define NITRO_GRIP_SHIFT  3
#define NITRO_MARGIN      15    /* assist stops counting on nitro this many ticks early */
#define BRAKE_STEP        8     /* speed per tick with the brake pressed */
#define BRAKE_GRIP_PUSH   20    /* braking hard costs ~25 % of the cornering grip */
#define BRAKE_STEER_AUTH  26
#define ASSIST_TRIM       4     /* assist aims at w * (64 - 4) / 64 = 97 % of safe speed */
#define ASSIST_PLAN_DECEL 7     /* ... planning braking a little gentler than the maximum */
#define ASSIST_BRAKE_STEP 6
#define RIVAL_TRIM        4     /* rivals: later ones lose less speed in corners */
#define RIVAL_PLAN_DECEL  7
#define RIVAL_ACCEL       4     /* speed per tick out of a corner */
#define HIT_TICKS         28
#define WARN_AHEAD_U      768   /* corner sign on the HUD from this far */
#define LOOKAHEAD_U       512
#define NO_NITRO          (-30000) /* drive_allow_w: no extra grip anywhere */
#define W_FREE            30000 /* "no limit" */
#define HORIZON_WRAP_PX   1008  /* 8 skyline tiles of 126 px */
#define HORIZON_WRAP_FP   (HORIZON_WRAP_PX << 4)

/*
 * a * b for a small NON-NEGATIVE b (loop runs once per bit of b).
 * libgcc's __mulsi3 iterates over its 2nd operand, which takes 32 rounds when
 * GCC happens to pass a negative value there; this keeps hot loops cheap on RV32I.
 */
static inline __attribute__((always_inline)) int32_t mul_small(int32_t a, uint32_t b) {
    int32_t r = 0;
    while (b) {
        if (b & 1u) r += a;
        a <<= 1;
        b >>= 1;
    }
    return r;
}

/* ===== Data structures ===== */
typedef struct {
    int16_t max_speed;
    int16_t accel;
    int16_t grip;
    int16_t fuel_burn;
} CarSpec;

typedef struct {
    int32_t z;          /* World Z in << 4 fixed-point */
    int16_t x;          /* World X (-128..+128 inside road) */
    int16_t target_x;   /* Smooth lane-change target */
    uint8_t lane_timer; /* Frames until next lane decision */
    int16_t speed;
    uint8_t car_id;
    uint8_t pit_state;  /* PIT_* */
    int16_t fuel;       /* 0..1000 */
    uint32_t finish_cs; /* race time at the flag (0 = still racing) */
} Rival;

typedef struct {
    uint8_t  state;
    uint8_t  sel_car;
    uint8_t  sel_track;
    uint8_t  assist;        /* brake assist on/off (gears are always automatic) */
    uint8_t  menu_row;
    uint8_t  total_laps;    /* 1..MAX_LAPS */
    uint8_t  num_rivals;    /* 1..MAX_RIVALS: only rivals[0..num_rivals-1] race */
    uint32_t prev_btn;
    uint32_t frame;         /* rendered frames (animations) */
    uint32_t tick;          /* fixed 30 Hz simulation steps */
    uint32_t sim_last;
    uint32_t pend_edge;
    uint8_t  audio_rem;
    uint8_t  fps;
    uint16_t fps_frames;
    uint32_t fps_last_cs;

    int32_t  player_z;      /* Fixed-point << 4 */
    int16_t  player_x;      /* World X: 0 center, +-128 road edge */
    int16_t  speed;         /* 0..640 */
    int16_t  steer;         /* Smooth steer angle: -STEER_MAX..+STEER_MAX */
    int16_t  lat_vel;       /* Lateral velocity in << 2 fixed-point */
    int32_t  horizon_fp;    /* Horizon scroll in << 4 pixels (0..HORIZON_WRAP_FP-1) */

    uint8_t  gear;
    uint8_t  nitros;
    uint16_t nitro_timer;
    int16_t  fuel;          /* 0..1000 */
    uint8_t  lap;
    uint8_t  pos;
    uint8_t  finish_pos;
    uint16_t count_timer;
    uint32_t race_start_cs;
    uint32_t race_time_cs;
    uint32_t lap_start_cs;  /* race time when the current lap began */
    uint32_t best_lap_cs;   /* 0 = no lap completed yet */
    uint8_t  menu_sel;      /* selected option of the result / pause menus */
    uint8_t  paused_from;   /* STATE_COUNT or STATE_RACE */
    uint32_t pause_start_cs;
    uint8_t  result_order[MAX_RIVALS + 1];   /* ids by place (RESULT_PLAYER = you) */
    uint8_t  hit_cooldown;
    int8_t   prop_hit;      /* eases the car back after hitting a prop */
    uint8_t  bubble_id;
    uint16_t bubble_timer;
    uint8_t  in_pit;
    uint8_t  braking;
    uint8_t  sliding;       /* beyond the grip limit: running wide */
    uint8_t  squeal;        /* close to the limit */
    uint8_t  draft;
    uint8_t  lat_rem;       /* sub-unit remainder of the lateral movement */
    uint8_t  warn_level;    /* 0 none, 1 corner ahead, 2 brake now */
    int8_t   warn_dir;      /* -1 left, +1 right */
    uint8_t  warn_sharp;

    Rival    rivals[MAX_RIVALS];
} GameCtx;

extern GameCtx g;
extern const CarSpec CAR_SPECS[NUM_CARS];

/* ===== Physics & gameplay (physics.c) ===== */
void game_init(void);
void game_start_race(void);
void game_update_title(uint32_t edge);
void game_update_race(uint32_t btn, uint32_t edge);
void game_update_finish(uint32_t edge);
void game_update_pause(uint32_t edge);

/* Safe speed of a corner of this sharpness (1..6), as w = (speed >> 3)^2 */
int32_t drive_corner_w(uint8_t car, int sharp);
/*
 * Highest w allowed at lap_u so that every corner ahead can still be reached at
 * its safe speed (lowered by trim/64 of w) braking `decel` per tick. Corners
 * within nitro_reach units get the nitro grip (NO_NITRO = none).
 */
int32_t drive_allow_w(uint8_t car, uint8_t track, int32_t lap_u, int trim, int decel,
                      int32_t nitro_reach);

/* ===== Rendering & hardware PPU/controller (render.c) ===== */
uint32_t hw_read_buttons(void);
uint32_t hw_read_time_cs(void);
void     hw_present_frame(uint32_t fb);
uint32_t render_fb_addr(uint32_t frame_idx);
void     render_frame(uint32_t fb);

#endif

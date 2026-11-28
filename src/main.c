#include "game.h"
#include "riscplay_audio.h"

static void update_fps(uint32_t now_cs) {
    g.fps_frames++;
    uint32_t dt = now_cs - g.fps_last_cs;
    if (dt >= 50u) {
        uint32_t f = ((uint32_t)g.fps_frames * 100u + (dt >> 1)) / dt;
        if (f > 99u) f = 99u;
        g.fps = (uint8_t)f;
        g.fps_frames = 0;
        g.fps_last_cs = now_cs;
    }
}

int main(void) {
    riscplay_audio_init();
    game_init();
    g.sim_last = (hw_read_time_cs() * SIM_HZ_NUM) / SIM_HZ_DEN;

    uint32_t audio_cs = 0, audio_last_cs = hw_read_time_cs();

    for (;;) {
        uint32_t now_cs = hw_read_time_cs();
        uint32_t btn  = hw_read_buttons();
        g.pend_edge |= btn & ~g.prev_btn;
        g.prev_btn = btn;

        /* Fixed-timestep simulation: game speed no longer depends on the render FPS */
        uint32_t due   = (now_cs * SIM_HZ_NUM) / SIM_HZ_DEN;
        uint32_t steps = due - g.sim_last;
        g.sim_last = due;
        if (steps > SIM_MAX_STEPS) steps = SIM_MAX_STEPS;

        while (steps--) {
            uint32_t edge = g.pend_edge;
            g.pend_edge = 0;
            if (g.state == STATE_TITLE) {
                game_update_title(edge);
            } else if (g.state == STATE_COUNT || g.state == STATE_RACE) {
                game_update_race(btn, edge);
            } else if (g.state == STATE_FINISH) {
                game_update_finish(edge);
            } else if (g.state == STATE_PAUSE) {
                game_update_pause(edge);
            }
            g.tick++;
        }

        /* The music clock stands still while paused (the SDK has no pause) */
        if (g.state != STATE_PAUSE) audio_cs += now_cs - audio_last_cs;
        audio_last_cs = now_cs;
        riscplay_audio_update_time(audio_cs * 10u);

        uint32_t fb = render_fb_addr(g.frame);
        render_frame(fb);
        hw_present_frame(fb);
        update_fps(hw_read_time_cs());
        g.frame++;
    }
}

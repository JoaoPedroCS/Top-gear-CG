/* ===== 1.1 Menu ===== */
static void test_menu_defaults(void) {
    boot();
    CHECK(g.total_laps == 3);
    CHECK(g.num_rivals == 3);
    CHECK(g.menu_row == MENU_CAR);
}

static void test_menu_navigation(void) {
    boot();
    step(0, B_RIGHT);  CHECK(g.sel_car == 1);
    step(0, B_LEFT); step(0, B_LEFT); CHECK(g.sel_car == 3);
    step(0, B_DOWN); step(0, B_RIGHT); CHECK(g.menu_row == MENU_TRACK && g.sel_track == 1);
    step(0, B_DOWN);
    for (int i = 0; i < 9; i++) step(0, B_RIGHT);
    CHECK(g.total_laps == MAX_LAPS);
    for (int i = 0; i < 9; i++) step(0, B_LEFT);
    CHECK(g.total_laps == 1);
    step(0, B_DOWN);
    for (int i = 0; i < 9; i++) step(0, B_RIGHT);
    CHECK(g.num_rivals == MAX_RIVALS);
    for (int i = 0; i < 9; i++) step(0, B_LEFT);
    CHECK(g.num_rivals == 1);
    step(0, B_DOWN); step(0, B_RIGHT); CHECK(g.manual_gear == 1);
    step(0, B_DOWN); CHECK(g.menu_row == MENU_CAR);      /* dá a volta */
    step(0, B_UP);   CHECK(g.menu_row == MENU_GEAR);
    step(0, B_X);    CHECK(g.state == STATE_COUNT);
}

static void test_grid_follows_menu(void) {
    boot();
    g.num_rivals = 5; g.sel_car = 2;
    game_start_race();
    CHECK(g.pos == 6);
    for (int i = 0; i < 5; i++) {
        CHECK(g.rivals[i].car_id != 2 && g.rivals[i].car_id < NUM_CARS);
        CHECK(g.rivals[i].z > g.player_z);
        for (int j = 0; j < i; j++)
            CHECK(g.rivals[i].z - g.rivals[j].z > (CAR_LEN_U << 4));
    }
}

static void test_inactive_rivals_do_not_rank(void) {
    boot();
    g.num_rivals = 1;
    start_green();
    g.rivals[3].z = 0x100000;       /* fora da corrida */
    g.rivals[0].z = g.player_z + (100 << 4);
    step(0, 0);
    CHECK(g.pos == 2);
}

static void test_lap_count_follows_menu(void) {
    boot();
    g.total_laps = 1;
    start_green();
    g.player_z = TRACK_LEN - 8; g.speed = 300;
    step(B_X, 0);
    CHECK(g.state == STATE_FINISH);
}

/* ===== 1.2 Pit stop ===== */
#define ZU(lap_u) ((int32_t)(lap_u) << 4)

static void put_player(int lap_u, int x, int speed) {
    g.player_z = ZU(lap_u); g.player_x = (int16_t)x; g.speed = (int16_t)speed; g.steer = 0;
    for (int i = 0; i < MAX_RIVALS; i++) g.rivals[i].z = ZU(lap_u + 1500 + i * 100);
}

static void test_pit_limiter_and_refuel(void) {
    boot(); start_green();
    put_player(3200, PIT_LANE_X, 400);
    g.fuel = 300; g.nitros = 1;
    for (int i = 0; i < 25; i++) { g.player_x = PIT_LANE_X; step(B_X, 0); }
    CHECK(g.in_pit == 1);
    CHECK(g.speed <= PIT_LIMIT + 4);
    CHECK(g.fuel > 450);
    CHECK(g.nitros == 1);                       /* só gasolina */
}

static void test_pit_full_tank_during_one_pass(void) {
    boot(); start_green();
    put_player(PIT_START_U, PIT_LANE_X, PIT_LIMIT);
    g.fuel = 100;
    while ((g.player_z >> 4) < PIT_END_U) { g.player_x = PIT_LANE_X; step(B_X, 0); }
    CHECK(g.fuel >= 900);
}

static void test_pit_wall_blocks_from_both_sides(void) {
    boot(); start_green();
    put_player(PIT_WALL_START_U + 40, PIT_ROAD_MAX_X - 4, 300);
    for (int i = 0; i < 12; i++) step(B_X | B_RIGHT, 0);
    CHECK(g.player_x <= PIT_ROAD_MAX_X);
    CHECK(g.in_pit == 0);
    put_player(PIT_WALL_START_U + 40, PIT_LANE_MIN_X + 4, 150);
    for (int i = 0; i < 12; i++) step(B_X | B_LEFT, 0);
    CHECK(g.player_x >= PIT_LANE_MIN_X);
    CHECK(g.in_pit == 1);
}

static void test_pit_ramps_are_open(void) {
    boot(); start_green();
    put_player(PIT_START_U + 4, 120, 150);
    for (int i = 0; i < 10; i++) step(B_X | B_RIGHT, 0);
    CHECK(g.player_x > PIT_DIVIDER_X);
}

static void test_no_pit_outside_zone(void) {
    boot(); start_green();
    put_player(1000, PIT_LANE_X, 300);
    g.fuel = 300;
    step(B_X, 0);
    CHECK(g.in_pit == 0 && g.fuel <= 300);
}

static void test_fuel_makes_pit_strategic(void) {
    boot(); start_green();
    put_player(10, 0, 490);
    g.total_laps = 5;
    int32_t start = g.player_z;
    while (g.fuel > 0 && g.player_z - start < TRACK_LEN * 4) { g.player_x = 0; step(B_X, 0); }
    /* um tanque dura entre 1,5 e 2,6 voltas */
    CHECK(g.player_z - start > TRACK_LEN * 3 / 2);
    CHECK(g.player_z - start < TRACK_LEN * 13 / 5);
}

static void test_low_fuel_rival_uses_pit(void) {
    boot(); g.num_rivals = 1; start_green();
    Rival *rv = &g.rivals[0];
    put_player(1000, 0, 0);
    rv->z = ZU(2700); rv->x = -64; rv->target_x = -64; rv->speed = 390; rv->fuel = 300;
    int entered = 0, refueled = 0, crossed_wall = 0, max_pit_speed = 0;
    for (int i = 0; i < 400 && (rv->z >> 4) < 3650; i++) {
        int before = rv->x;
        step(0, 0);
        int u = rv->z >> 4;
        if (rv->pit_state == PIT_REFUELING) {
            refueled = 1;
            if (u > PIT_WALL_START_U + 40 && rv->speed > max_pit_speed) max_pit_speed = rv->speed;
        }
        if (rv->pit_state != PIT_NONE) entered = 1;
        if (u >= PIT_WALL_START_U && u < PIT_WALL_END_U &&
            ((before <= PIT_ROAD_MAX_X) != (rv->x <= PIT_ROAD_MAX_X))) crossed_wall = 1;
    }
    CHECK(entered && refueled);
    CHECK(!crossed_wall);
    CHECK(max_pit_speed > 0 && max_pit_speed <= PIT_LIMIT + 8);
    CHECK(rv->fuel > 850);
    for (int i = 0; i < 90; i++) step(0, 0);
    CHECK(rv->pit_state == PIT_NONE && rv->x <= 100);
}

static void test_full_rival_ignores_pit_and_empty_rival_crawls(void) {
    boot(); g.num_rivals = 1; start_green();
    put_player(1000, 0, 0);
    Rival *rv = &g.rivals[0];
    rv->z = ZU(2700); rv->fuel = 1000; rv->speed = 390;
    for (int i = 0; i < 60; i++) { step(0, 0); CHECK(rv->pit_state == PIT_NONE); }
    rv->z = ZU(1600); rv->fuel = 0;
    for (int i = 0; i < 200; i++) step(0, 0);
    CHECK(rv->speed <= 115);
}

static void test_rivals_finish_five_laps_with_fuel(void) {
    boot(); g.num_rivals = 5; g.total_laps = 5; start_green();
    int ran_dry = 0;
    for (int i = 0; i < 6000; i++) {
        g.player_z = ZU(100); g.speed = 0; g.player_x = -170;
        step(0, 0);
        for (int k = 0; k < 5; k++)
            if (g.rivals[k].fuel <= 0 && g.rivals[k].z < TRACK_LEN * 5) ran_dry = 1;
    }
    CHECK(!ran_dry);
}

static void test_wall_stops_cross_collision(void) {
    boot(); g.num_rivals = 1; start_green();
    put_player(3250, PIT_ROAD_MAX_X, 200);
    g.rivals[0].z = g.player_z + (6 << 4);
    g.rivals[0].x = PIT_LANE_MIN_X + 4; g.rivals[0].target_x = g.rivals[0].x;
    g.rivals[0].pit_state = PIT_REFUELING; g.rivals[0].speed = 170; g.rivals[0].fuel = 500;
    step(B_X, 0);
    CHECK(g.hit_cooldown == 0);
}

/* ===== 1.3 Resultado e melhor volta ===== */
static void cross_lap(int lap_done) {
    g.player_z = mul_small(TRACK_LEN, (uint32_t)lap_done) - 8; g.speed = 300; g.player_x = 0;
    step(B_X, 0);
}

static void test_best_lap(void) {
    boot(); start_green();
    put_player(100, 0, 0);
    uint32_t t0 = g.race_start_cs;
    fake_cs = t0 + 5000; cross_lap(1);
    uint32_t first = g.race_time_cs;
    CHECK(g.best_lap_cs == first);
    put_player(100, 0, 0);
    fake_cs = t0 + 9000; cross_lap(2);
    CHECK(g.best_lap_cs == g.race_time_cs - first && g.best_lap_cs < first);
    uint32_t best = g.best_lap_cs;
    put_player(100, 0, 0);
    fake_cs = t0 + 20000; cross_lap(3);
    CHECK(g.state == STATE_FINISH && g.best_lap_cs == best);
}

static void test_standings_with_estimates(void) {
    boot(); g.total_laps = 1; g.num_rivals = 3; start_green();
    put_player(3500, 0, 300);
    for (int i = 0; i < 3; i++) { g.rivals[i].fuel = 1000; g.rivals[i].speed = 400; }
    g.rivals[0].z = TRACK_LEN - 40;       /* cruza durante a corrida */
    g.rivals[1].z = ZU(3000);             /* ainda não chegou: estimar */
    g.rivals[2].z = ZU(2000);
    for (int i = 0; i < 400 && g.state == STATE_RACE; i++) { g.player_x = 0; step(B_X, 0); }
    CHECK(g.state == STATE_FINISH);
    CHECK(g.finish_pos == 2);
    CHECK(g.result_order[0] == 0 && g.result_order[1] == RESULT_PLAYER);
    CHECK(g.result_order[2] == 1 && g.result_order[3] == 2);
    CHECK(g.rivals[0].finish_cs > 0 && g.rivals[0].finish_cs < g.race_time_cs);
    CHECK(g.rivals[1].finish_cs > g.race_time_cs);
    CHECK(g.rivals[2].finish_cs > g.rivals[1].finish_cs);
}

static void finish_race(void) {
    boot(); g.total_laps = 1; g.num_rivals = 2; g.sel_track = 2; start_green();
    cross_lap(1);
}

static void test_result_menu(void) {
    finish_race();
    CHECK(g.state == STATE_FINISH && g.count_timer == FINISH_DELAY);
    step(B_X, B_X);                                   /* ainda desacelerando */
    CHECK(g.state == STATE_FINISH);
    for (int i = 0; i < FINISH_DELAY; i++) step(0, 0);
    CHECK(g.count_timer == 0 && g.menu_sel == RESULT_RESTART);
    step(0, B_X);
    CHECK(g.state == STATE_COUNT && g.total_laps == 1 && g.num_rivals == 2 && g.sel_track == 2);
    CHECK(g.best_lap_cs == 0 && g.player_z == 0);
    finish_race();
    for (int i = 0; i < FINISH_DELAY; i++) step(0, 0);
    step(0, B_DOWN);
    CHECK(g.menu_sel == RESULT_MENU);
    step(0, B_X);
    CHECK(g.state == STATE_TITLE);
}

/* ===== 1.4 Pausa ===== */
static void test_pause_freezes_everything(void) {
    boot(); start_green();
    for (int i = 0; i < 40; i++) step(B_X, 0);
    step(B_X | B_L2, B_L2);
    CHECK(g.state == STATE_PAUSE && g.menu_sel == PAUSE_CONTINUE);
    GameCtx before = g;
    for (int i = 0; i < 300; i++) step(B_X | B_RIGHT, 0);
    CHECK(g.player_z == before.player_z && g.speed == before.speed && g.fuel == before.fuel);
    CHECK(memcmp(g.rivals, before.rivals, sizeof g.rivals) == 0);
    CHECK(g.race_time_cs == before.race_time_cs && g.nitro_timer == before.nitro_timer);
    step(0, B_X);                                       /* CONTINUE */
    CHECK(g.state == STATE_RACE);
    step(B_X, 0);
    CHECK(g.race_time_cs <= before.race_time_cs + 9);   /* a pausa não conta */
}

static void test_pause_in_countdown(void) {
    boot(); game_start_race();
    for (int i = 0; i < 10; i++) step(0, 0);
    uint16_t left = g.count_timer;
    step(0, B_L2);
    for (int i = 0; i < 200; i++) step(0, 0);
    CHECK(g.state == STATE_PAUSE && g.count_timer == left);
    step(0, B_L2);                                      /* L2 também continua */
    CHECK(g.state == STATE_COUNT && g.count_timer == left);
}

static void test_pause_options(void) {
    boot(); g.sel_track = 3; start_green();
    for (int i = 0; i < 40; i++) step(B_X, 0);
    step(0, B_L2); step(0, B_DOWN); step(0, B_X);       /* RESTART */
    CHECK(g.state == STATE_COUNT && g.player_z == 0 && g.sel_track == 3);
    step(0, B_L2); step(0, B_UP);
    CHECK(g.menu_sel == PAUSE_MENU);
    step(0, B_X);
    CHECK(g.state == STATE_TITLE);
    step(0, B_L2);
    CHECK(g.state == STATE_TITLE);                      /* sem pausa no menu */
}

/* ===== 3.2 Morros afetam a velocidade ===== */
static void test_hills_affect_speed(void) {
    /* Brazil z=410 is uphill (hill=-8), z=1370 is downhill (hill=+8); USA z=100 is flat (hill=0) */
    boot(); g.sel_track = 1; start_green();
    put_player(410, 0, 450);
    for (int i = 0; i < 25; i++) { g.player_x = 0; step(B_X, 0); }
    int16_t uphill_spd = g.speed;

    boot(); g.sel_track = 0; start_green();
    put_player(100, 0, 450);
    for (int i = 0; i < 25; i++) { g.player_x = 0; step(B_X, 0); }
    int16_t flat_spd = g.speed;

    boot(); g.sel_track = 1; start_green();
    put_player(1370, 0, 450);
    for (int i = 0; i < 25; i++) { g.player_x = 0; step(B_X, 0); }
    int16_t downhill_spd = g.speed;

    CHECK(uphill_spd < flat_spd && flat_spd < downhill_spd);

    /* Coasting without throttle: uphill decelerates faster than flat, downhill slower */
    boot(); g.sel_track = 1; start_green();
    put_player(410, 0, 300);
    for (int i = 0; i < 25; i++) { g.player_x = 0; step(0, 0); }
    int16_t uphill_coast = g.speed;

    boot(); g.sel_track = 0; start_green();
    put_player(100, 0, 300);
    for (int i = 0; i < 25; i++) { g.player_x = 0; step(0, 0); }
    int16_t flat_coast = g.speed;

    boot(); g.sel_track = 1; start_green();
    put_player(1370, 0, 300);
    for (int i = 0; i < 25; i++) { g.player_x = 0; step(0, 0); }
    int16_t downhill_coast = g.speed;

    CHECK(uphill_coast < flat_coast && flat_coast < downhill_coast);
}

/* ===== 3.3 Luz de freio ===== */
static void test_brake_flag(void) {
    boot(); start_green();
    put_player(100, 0, 300);
    step(B_DOWN, 0);
    CHECK(g.braking == 1);
    step(B_X, 0);
    CHECK(g.braking == 0);
    put_player(100, 0, 0);
    step(B_DOWN, 0);
    CHECK(g.braking == 0);      /* parado nao acende freio */
}

/* ===== 2.1 Inercia lateral e derrapagem ===== */
static void test_lateral_inertia(void) {
    boot(); g.sel_track = 0; start_green();
    put_player(100, 0, 400);
    for (int i = 0; i < 10; i++) step(B_X | B_RIGHT, 0);
    CHECK(g.lat_vel > 0);
    int16_t before_rel = g.player_x;
    step(B_X, 0);
    CHECK(g.player_x > before_rel);
    for (int i = 0; i < 20; i++) step(B_X, 0);
    CHECK(g.lat_vel >= -2 && g.lat_vel <= 2);

    /* Fast cornering in Brazil curve (z=450, curve=-5) triggers mild slide */
    boot(); g.sel_track = 1; start_green();
    put_player(450, 0, 450);
    step(B_X, 0);
    CHECK(g.sliding == 1);
}

/* ===== 2.4 Vacuo (Slipstream) ===== */
static void test_slipstream(void) {
    int16_t spd_draft = 0, spd_ctrl = 0;
    for (int mode = 0; mode < 2; mode++) {
        boot(); g.sel_track = 0; g.num_rivals = 1; start_green();
        put_player(1000, 0, 470);
        g.rivals[0].z = ZU(1150);
        g.rivals[0].x = (mode == 0) ? 0 : 64;
        g.rivals[0].target_x = g.rivals[0].x;
        g.rivals[0].lane_timer = 200;
        g.rivals[0].speed = 460;
        g.rivals[0].fuel = 1000;
        for (int i = 0; i < 60; i++) {
            g.player_x = 0;
            g.rivals[0].z = g.player_z + ZU(150);
            step(B_X, 0);
        }
        if (mode == 0) {
            spd_draft = g.speed;
            CHECK(g.draft > 0);
        } else {
            spd_ctrl = g.speed;
            CHECK(g.draft == 0);
        }
    }
    CHECK(spd_draft > spd_ctrl);
}

/* ===== 2.6 Superficies (grama reduz esterco, zebra vibra) ===== */
static void test_surfaces(void) {
    boot(); g.sel_track = 0; start_green();
    put_player(100, 0, 200);
    for (int i = 0; i < 8; i++) step(B_X | B_RIGHT, 0);
    int16_t road_dx = g.player_x;

    boot(); g.sel_track = 0; start_green();
    put_player(100, -150, 200);
    for (int i = 0; i < 8; i++) step(B_X | B_RIGHT, 0);
    int16_t grass_dx = (int16_t)(g.player_x - (-150));

    CHECK(grass_dx < road_dx);
}

/* ===== 2.5 Colisao com objetos na beira da pista ===== */
static void test_roadside_collisions(void) {
    boot(); g.sel_track = 0; start_green();
    put_player(1022, -160, 300);
    step(B_X, 0);
    CHECK(g.speed < 200 && g.player_x >= -130 && g.player_x <= 130 && g.hit_cooldown > 0);

    boot(); g.sel_track = 0; start_green();
    put_player(1022, 0, 300);
    step(B_X, 0);
    CHECK(g.speed >= 300 && g.hit_cooldown == 0);

    boot(); g.sel_track = 0; start_green();
    put_player(3200, 170, 150);
    step(B_X, 0);
    CHECK(g.hit_cooldown == 0);
}

/* ===== 2.7 Cambio manual com recompensa ===== */
static void test_manual_shift_boost(void) {
    boot(); g.manual_gear = 1; start_green();
    put_player(100, 0, 187);        /* gear 1 cap = 115 + 82 = 197; 187 is in window */
    step(B_X | B_R1, B_R1);
    CHECK(g.gear == 2 && g.shift_boost > 0);

    boot(); g.manual_gear = 1; start_green();
    put_player(100, 0, 100);        /* well below shift window */
    step(B_X | B_R1, B_R1);
    CHECK(g.gear == 2 && g.shift_boost == 0);
}

static void run_all(void) {
    test_manual_shift_boost();
    test_roadside_collisions();
    test_surfaces();
    test_slipstream();
    test_lateral_inertia();
    test_brake_flag();
    test_hills_affect_speed();
    test_pause_freezes_everything();
    test_pause_in_countdown();
    test_pause_options();
    test_best_lap();
    test_standings_with_estimates();
    test_result_menu();
    test_pit_limiter_and_refuel();
    test_pit_full_tank_during_one_pass();
    test_pit_wall_blocks_from_both_sides();
    test_pit_ramps_are_open();
    test_no_pit_outside_zone();
    test_fuel_makes_pit_strategic();
    test_low_fuel_rival_uses_pit();
    test_full_rival_ignores_pit_and_empty_rival_crawls();
    test_rivals_finish_five_laps_with_fuel();
    test_wall_stops_cross_collision();
    test_menu_defaults();
    test_menu_navigation();
    test_grid_follows_menu();
    test_inactive_rivals_do_not_rank();
    test_lap_count_follows_menu();
}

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

static void run_all(void) {
    test_menu_defaults();
    test_menu_navigation();
    test_grid_follows_menu();
    test_inactive_rivals_do_not_rank();
    test_lap_count_follows_menu();
}

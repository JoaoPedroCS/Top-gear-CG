/* ===== Direcao: limite de aderencia, assistencia, avisos e obstaculos ===== */
static int isqrt_i(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }
/* velocidade segura do carro numa curva de intensidade `sharp` */
static int safe_speed(int car, int sharp) { return isqrt_i((int)drive_corner_w((uint8_t)car, sharp)) << 3; }

static void test_safe_speeds_follow_design(void) {
    /* carro vermelho, km/h do HUD = speed * 5 / 8 */
    static const int KMH[5] = { 294, 240, 208, 186, 170 };     /* curvas 2..6 */
    for (int c = 2; c <= 6; c++) {
        int kmh = safe_speed(0, c) * 5 / 8;
        CHECK(kmh >= KMH[c - 2] - 8 && kmh <= KMH[c - 2] + 8);
    }
    CHECK(safe_speed(0, 1) > 515);                      /* de pe' embaixo */
    CHECK(safe_speed(1, 4) > safe_speed(0, 4));         /* mais aderencia, mais rapido */
    CHECK(safe_speed(2, 4) < safe_speed(0, 4));
}

/* segura o volante para dentro numa curva constante; devolve quanto saiu para fora */
static int outward_drift(int sharp, int speed, uint32_t extra_btn, int *slid, int *end_speed) {
    boot(); g.assist = 0; start_green();
    int seg = find_corner(0, sharp);
    int dir = track_segments(0)[seg].curve > 0 ? 1 : -1;
    put_player(seg_start(0, seg) + TRACK_BLEND_LEN + 10, 0, speed);
    g.steer = (int16_t)(dir * STEER_MAX);
    if (slid) *slid = 0;
    for (int i = 0; i < 20; i++) {
        if (!extra_btn) g.speed = (int16_t)speed;       /* velocidade constante */
        g.player_x = 0;
        step((dir > 0 ? B_RIGHT : B_LEFT) | extra_btn, 0);
        if (slid && g.sliding) *slid = 1;
    }
    if (end_speed) *end_speed = g.speed;
    return -dir * (g.lat_vel >> 2);                     /* >0: indo para fora */
}

static void test_grip_limit(void) {
    int v = safe_speed(0, 4), slid = 0;
    CHECK(outward_drift(4, v - 10, 0, &slid, 0) < 0);   /* no limite o volante segura */
    CHECK(!slid);
    CHECK(outward_drift(4, v * 118 / 100, 0, &slid, 0) > 1);   /* rapido demais: sai */
    CHECK(slid);
    CHECK(outward_drift(4, v * 140 / 100, 0, 0, 0) > outward_drift(4, v * 118 / 100, 0, 0, 0));
}

static void test_squeal_warns_before_sliding(void) {
    int v = safe_speed(0, 4), slid = 0;
    outward_drift(4, v * 98 / 100, 0, &slid, 0);
    CHECK(g.squeal == 1 && !slid);
    outward_drift(4, v * 70 / 100, 0, &slid, 0);
    CHECK(g.squeal == 0 && !slid);
    boot(); g.assist = 0; start_green();
    put_player(100, 0, 450);                            /* reta: volante nao faz fumaca */
    for (int i = 0; i < 12; i++) { g.player_x = 0; step(B_X | B_RIGHT, 0); CHECK(!g.sliding && !g.squeal); }
}

static void test_understeer_scrubs_speed(void) {
    boot(); g.assist = 0; start_green();
    int seg = find_corner(0, 5);
    put_player(seg_start(0, seg) + TRACK_BLEND_LEN + 10, 0, 440);
    for (int i = 0; i < 10; i++) { g.player_x = 0; step(B_X, 0); }
    CHECK(g.speed < 440);
}

static void test_braking_costs_grip(void) {
    int v = safe_speed(0, 3);
    CHECK(outward_drift(3, v - 8, 0, 0, 0) < 0);
    int slid = 0;
    boot(); g.assist = 0; start_green();
    int seg = find_corner(0, 3);
    put_player(seg_start(0, seg) + TRACK_BLEND_LEN + 10, 0, v - 8);
    g.player_x = 0; step(B_DOWN, 0); slid = g.sliding;
    CHECK(slid);                                        /* freando, o mesmo ritmo ja escorrega */
}

static void test_brake_strength_and_steering_ramp(void) {
    boot(); g.assist = 0; start_green();
    put_player(100, 0, 480);
    for (int i = 0; i < 10; i++) { g.player_x = 0; step(B_DOWN, 0); }
    CHECK(g.speed >= 390 && g.speed <= 410);            /* 8 por tick */
    put_player(100, 0, 480);
    step(B_X | B_RIGHT, 0);
    CHECK(g.steer <= 2);
    int ticks = 1;
    while (g.steer < STEER_MAX && ticks < 30) { g.player_x = 0; g.speed = 480; step(B_RIGHT, 0); ticks++; }
    CHECK(ticks >= 8 && ticks <= 11);
    for (int i = 0; i < 4; i++) { g.player_x = 0; step(B_X, 0); }
    CHECK(g.steer == 0);
}

/* Piloto automatico: so volante (com atraso de reacao de 6 ticks = 0,2 s) e,
   opcionalmente, freio tardio quando nao ha assistencia. */
enum { BOT_ASSIST, BOT_SKILLED, BOT_NO_BRAKE };
#define BOT_DELAY 6
static int bot_max_x;
static int bot_nitro;          /* dispara nitro sempre que puder */
static int bot_lap(int track, int car, int mode) {
    boot(); g.sel_track = (uint8_t)track; g.sel_car = (uint8_t)car;
    g.assist = (mode == BOT_ASSIST); g.num_rivals = 1; g.total_laps = 2; start_green();
    uint32_t queue[BOT_DELAY] = {0};
    int ticks = 0;
    bot_max_x = 0;
    while (g.player_z < TRACK_LEN && ticks < 6000) {
        g.rivals[0].z = g.player_z + ZU(3000);          /* sem trafego */
        g.fuel = 1000;
        int lap_u = (g.player_z % TRACK_LEN) >> 4;
        uint32_t steer = 0;
        int ahead = g.player_x + (g.lat_vel >> 2) * 5;  /* para onde o carro vai */
        if (ahead > 14) steer = B_LEFT; else if (ahead < -14) steer = B_RIGHT;
        uint32_t btn = queue[ticks % BOT_DELAY];
        queue[ticks % BOT_DELAY] = steer;
        int brake = 0;
        if (mode == BOT_SKILLED) {                      /* limite real, freio forte */
            int32_t allow = drive_allow_w((uint8_t)car, g.sel_track, lap_u + 12, 0, 8, NO_NITRO);
            int w = (g.speed >> 3) * (g.speed >> 3);
            if (w > allow) brake = 1;
        }
        uint32_t fire = 0;
        if (bot_nitro && g.nitro_timer == 0) { g.nitros = 3; fire = 1u << 9; }   /* R2 */
        step(btn | (brake ? B_DOWN : B_X), fire);
        int ax = g.player_x < 0 ? -g.player_x : g.player_x;
        if (ax > bot_max_x) bot_max_x = ax;
        ticks++;
    }
    return ticks;
}

static void test_drivers_on_every_track_and_car(void) {
    for (int t = 0; t < NUM_TRACKS; t++) {
        for (int c = 0; c < NUM_CARS; c++) {
            int assisted = bot_lap(t, c, BOT_ASSIST);
            int ax = bot_max_x;
            int skilled = bot_lap(t, c, BOT_SKILLED);
            int sx = bot_max_x;
            bot_lap(t, c, BOT_NO_BRAKE);
            int nx = bot_max_x;
            if (getenv("TG_VERBOSE"))
                printf("pista %d carro %d: assist %.1fs x=%d | habil %.1fs x=%d (%.1f%%) | sem freio x=%d\n",
                       t, c, assisted / 30.0, ax, skilled / 30.0, sx,
                       100.0 * (assisted - skilled) / assisted, nx);
            CHECK(ax <= 124);                           /* assistido nunca sai da pista */
            CHECK(sx <= 124);
            /* tecnica ainda vale (>= 1%), mas a assistencia perde pouco (<= 3,5%) */
            CHECK(skilled * 100 <= assisted * 99);
            CHECK(assisted * 1000 <= skilled * 1035);
            CHECK(nx > 124);                            /* sem frear, sai nas curvas */
            CHECK(assisted >= 40 * 30 && assisted <= 62 * 30);
        }
    }
}

static void test_assist_never_blocks_player_brake(void) {
    boot(); start_green();
    put_player(100, 0, 300);
    for (int i = 0; i < 10; i++) { g.player_x = 0; step(B_DOWN, 0); }
    CHECK(g.speed <= 225);
}

static void test_warning_gives_time_to_brake(void) {
    for (int t = 0; t < NUM_TRACKS; t++) {
        const TrackSegment *segs = track_segments((uint8_t)t);
        int heavy = 0;
        for (int i = 1; i < TRACK_NUM_SEGS; i++) {
            int sharp = segs[i].curve < 0 ? -segs[i].curve : segs[i].curve;
            int prev = segs[i - 1].curve < 0 ? -segs[i - 1].curve : segs[i - 1].curve;
            if (sharp < 5) continue;
            heavy++;
            CHECK(prev <= 1 && (segs[i - 1].len16 << 4) >= 400);  /* reta antes */
            boot(); g.sel_track = (uint8_t)t; g.assist = 0; start_green();
            int start = seg_start(t, i), red_at = -1, yellow_at = -1;
            int from = start - (segs[i - 1].len16 << 4) + TRACK_BLEND_LEN / 2;
            if (from < start - 700) from = start - 700;
            put_player(from, 0, 515);
            for (int u = from; u < start; u += 8) {
                g.player_z = ZU(u); g.player_x = 0; g.speed = 635;   /* com nitro */
                step(0, 0);
                g.speed = 635;
                int dist = start + TRACK_BLEND_LEN / 2 - u;
                if (g.warn_level >= 1 && yellow_at < 0) yellow_at = dist;
                if (g.warn_level == 2 && red_at < 0) red_at = dist;
                if (g.warn_level) CHECK(g.warn_dir == (segs[i].curve > 0 ? 1 : -1));
            }
            /* distancia para frear a 8/tick: (v2 - vs2) / 1024 */
            int vs = safe_speed(0, sharp);
            CHECK(red_at >= (635 * 635 - vs * vs) / 1024);
            CHECK(yellow_at >= red_at);
        }
        CHECK(heavy >= 2);
    }
    boot(); g.assist = 0; start_green();
    put_player(100, 0, 100);
    step(0, 0);
    CHECK(g.warn_level < 2);
}

static void test_tracks_are_long(void) {
    for (int t = 0; t < NUM_TRACKS; t++) {
        const TrackSegment *s = track_segments((uint8_t)t);
        CHECK(seg_start(t, TRACK_NUM_SEGS) == TRACK_LEN_UNITS && TRACK_LEN_UNITS == 9600);
        CHECK(s[0].curve == 0 && s[TRACK_NUM_SEGS - 1].curve == 0);
        CHECK((s[TRACK_NUM_SEGS - 1].len16 << 4) >= TRACK_LEN_UNITS - PIT_START_U);
    }
}

/* ===== Obstaculos ===== */
static void test_props_are_sparse_and_forgiving(void) {
    boot(); start_green();
    int trees = 0;
    for (int u = 0; u < 2048; u += PROP_STEP_U)
        if (track_prop_at(0, u, u, 1) == PROP_TREE) trees++;
    CHECK(trees <= 8);                                  /* uma arvore a cada 256 */
    /* logo apos a grama nao ha obstaculo */
    boot(); g.assist = 0; start_green();
    put_player(510, -170, 300);
    step(B_X, 0);
    CHECK(g.hit_cooldown == 0);
    /* batida: perde ate ~30% e volta aos poucos */
    boot(); g.assist = 0; start_green();
    put_player(510, -210, 300);
    int prev = g.player_x;
    step(B_X, 0);
    CHECK(g.hit_cooldown > 0);
    CHECK(g.speed >= 200 && g.speed < 300);
    for (int i = 0; i < 12; i++) {
        CHECK(g.player_x - prev <= 14 && prev - g.player_x <= 14);
        prev = g.player_x;
        step(B_X, 0);
    }
    CHECK(g.player_x > -192);
    /* no meio da pista nunca bate */
    boot(); start_green();
    put_player(510, 0, 300);
    step(B_X, 0);
    CHECK(g.hit_cooldown == 0);
    /* lado do pit e' livre */
    boot(); start_green();
    put_player(PIT_START_U + 100, 205, 150);
    step(B_X, 0);
    CHECK(g.hit_cooldown == 0);
}

static void test_sign_markers_before_corners(void) {
    int seg = find_corner(0, 5), start = seg_start(0, seg);
    int outside = track_segments(0)[seg].curve > 0 ? -1 : 1;
    int signs = 0, inside = 0;
    for (int u = (start - 600) & ~(PROP_STEP_U - 1); u < start + 200; u += PROP_STEP_U) {
        if (track_prop_at(0, u, u, outside) == PROP_SIGN) { signs++; CHECK(u < start); }
        if (track_prop_at(0, u, u, -outside) == PROP_SIGN) inside++;
    }
    CHECK(signs == 3 && inside == 0);
}

static void test_rear_end_is_mild(void) {
    boot(); g.num_rivals = 1; start_green();
    put_player(100, 0, 450);
    g.rivals[0].z = g.player_z + ZU(14); g.rivals[0].x = 0; g.rivals[0].target_x = 0;
    g.rivals[0].speed = 150; g.rivals[0].lane_timer = 200;
    step(B_X, 0);
    CHECK(g.hit_cooldown > 0);
    CHECK(g.speed >= 450 * 3 / 4 - 4 && g.speed < 450);
    boot(); g.num_rivals = 1; start_green();
    put_player(100, 0, 420);
    g.rivals[0].z = g.player_z + ZU(14); g.rivals[0].x = 0; g.rivals[0].target_x = 0;
    g.rivals[0].speed = 390; g.rivals[0].lane_timer = 200;
    step(B_X, 0);
    CHECK(g.speed >= 360 && g.speed < 392);             /* um pouco abaixo do rival */
}

static void test_rivals_brake_for_corners(void) {
    for (int t = 0; t < NUM_TRACKS; t++) {
        boot(); g.sel_track = (uint8_t)t; g.num_rivals = 5; start_green();
        int over = 0;
        for (int i = 0; i < 2500; i++) {
            g.player_z = g.rivals[0].z - ZU(300); g.speed = 0; g.player_x = -170;
            step(0, 0);
            for (int k = 0; k < 5; k++) {
                int u = (g.rivals[k].z % TRACK_LEN) >> 4, z = 0, s = 0;
                const TrackSegment *segs = track_segments((uint8_t)t);
                while (z + (segs[s].len16 << 4) <= u) z += segs[s++].len16 << 4;
                int c = segs[s].curve < 0 ? -segs[s].curve : segs[s].curve;
                if (c >= 3 && u - z > TRACK_BLEND_LEN && g.rivals[k].speed > safe_speed(g.sel_car, c) + 8)
                    over = 1;
            }
        }
        CHECK(!over);
    }
}

static void test_assist_holds_with_nitro(void) {
    bot_nitro = 1;
    for (int t = 0; t < NUM_TRACKS; t++)
        for (int c = 0; c < NUM_CARS; c++) {
            bot_lap(t, c, BOT_ASSIST);
            CHECK(bot_max_x <= 124);
        }
    bot_nitro = 0;
}

/*
 * Corrida de verdade (3 voltas, 3 rivais, um pit): o jogador e' o piloto
 * assistido com nitro, o ritmo de quem joga bem com FREIO AUTO. Devolve em out[] a
 * diferenca de cada rival para o jogador na tela de resultado, em decimos de %.
 */
static void race_gaps(int track, int car, int out[3]) {
    boot(); g.sel_track = (uint8_t)track; g.sel_car = (uint8_t)car;
    g.assist = 1; g.num_rivals = 3; g.total_laps = 3; start_green();
    uint32_t queue[BOT_DELAY] = {0};
    int want_pit = 0, dry = 0;
    for (int ticks = 0; ticks < 12000 && g.state == STATE_RACE; ticks++) {
        int lap_u = (g.player_z % TRACK_LEN) >> 4;
        /* para no box quando o tanque nao da' mais outra volta */
        if (lap_u > PIT_START_U - 460 && lap_u < PIT_START_U - 400)
            want_pit = g.fuel < 700 && g.lap < g.total_laps;
        if (lap_u >= PIT_END_U - 30) want_pit = 0;
        int pit = want_pit && lap_u >= PIT_START_U;
        if (pit) g.player_x = PIT_LANE_X;   /* na via dos boxes (o alvo aqui sao os rivais) */
        int target = pit ? PIT_LANE_X : 0;
        int ahead = g.player_x + (g.lat_vel >> 2) * 5 - target;
        uint32_t steer = ahead > 14 ? B_LEFT : ahead < -14 ? B_RIGHT : 0;
        uint32_t btn = queue[ticks % BOT_DELAY];
        queue[ticks % BOT_DELAY] = steer;
        if (ticks % 3 == 2) fake_cs++;                  /* 30 Hz = 3,33 cs por tick */
        /* gasta os 3 nitros nas retas, como quem esta' disputando */
        uint32_t fire = (!pit && g.warn_level == 0 && g.nitro_timer == 0 &&
                         ticks % 900 > 120) ? (1u << 9) : 0;
        step(btn | B_X, fire);
        dry += g.fuel <= 0;
    }
    CHECK(dry == 0);                                    /* o piloto reabasteceu */
    CHECK(g.state == STATE_FINISH);
    for (int i = 0; i < 3; i++)
        out[i] = (int)(((int64_t)g.rivals[i].finish_cs - (int64_t)g.race_time_cs) * 1000 /
                       (int64_t)g.race_time_cs);
}

static void test_rivals_are_competitive(void) {
    for (int t = 0; t < NUM_TRACKS; t++) {
        for (int c = 0; c < NUM_CARS; c++) {
            int gap[3];
            race_gaps(t, c, gap);
            int best = gap[0], worst = gap[0];
            for (int i = 1; i < 3; i++) {
                if (gap[i] < best) best = gap[i];
                if (gap[i] > worst) worst = gap[i];
            }
            if (getenv("TG_VERBOSE"))
                printf("pista %d carro %d: rivais %+.1f%% %+.1f%% %+.1f%% (%.1fs)\n", t, c,
                       gap[0] / 10.0, gap[1] / 10.0, gap[2] / 10.0, g.race_time_cs / 100.0);
            /* quem joga bem e' ~4% mais rapido que este piloto (156 s x 162 s),
               entao o melhor rival precisa ser um pouco mais rapido que ele */
            CHECK(best >= -45 && best <= 0);
            CHECK(worst <= 20);
        }
    }
}

/* ===== Nitro: mais aderencia, e a assistencia sabe disso ===== */
static void test_nitro_adds_grip(void) {
    /* 5% acima do limite: sem nitro escorrega, com nitro segura */
    int v = safe_speed(0, 4) * 105 / 100 + 4;
    for (int boost = 0; boost <= 1; boost++) {
        boot(); g.assist = 0; start_green();
        int seg = find_corner(0, 4);
        put_player(seg_start(0, seg) + TRACK_BLEND_LEN + 10, 0, v);
        g.nitro_timer = boost ? 100 : 0;
        g.speed = (int16_t)v; g.player_x = 0;
        step(0, 0);
        CHECK(g.sliding == !boost);
    }
}

/* velocidade media da assistencia numa curva longa de intensidade 4 */
static int assisted_corner_speed(int nitro_ticks) {
    boot(); start_green();
    int seg = find_corner(0, 4);
    put_player(seg_start(0, seg) + TRACK_BLEND_LEN, 0, safe_speed(0, 4) - 10);
    int sum = 0;
    for (int i = 0; i < 40; i++) {
        g.player_x = 0;
        if (nitro_ticks) g.nitro_timer = (uint16_t)nitro_ticks;
        step(B_X, 0);
        if (i >= 20) sum += g.speed;
    }
    return sum / 20;
}

static void test_assist_uses_nitro_grip(void) {
    int plain = assisted_corner_speed(0);
    CHECK(assisted_corner_speed(100) * 100 >= plain * 104);     /* mais rapida */
    /* nitro no fim: nao conta com uma aderencia que vai sumir */
    CHECK(assisted_corner_speed(8) <= plain + 4);
}

static void test_nitro_grip_in_lookahead(void) {
    int seg = find_corner(0, 5), u = seg_start(0, seg) - 150;
    int32_t none = drive_allow_w(0, 0, u, 0, 8, NO_NITRO);
    CHECK(drive_allow_w(0, 0, u, 0, 8, 600) > none);    /* o nitro chega ate' a curva */
    CHECK(drive_allow_w(0, 0, u, 0, 8, 60) == none);    /* acaba antes dela */
}

/* um disparo de nitro em varios pontos antes de cada curva forte: o nitro acaba
   antes, no meio ou depois da curva, e a assistencia nunca deixa sair */
static void test_assist_survives_nitro_running_out(void) {
    for (int t = 0; t < NUM_TRACKS; t++) {
        const TrackSegment *segs = track_segments((uint8_t)t);
        for (int c = 0; c < NUM_CARS; c++)
            for (int i = 1; i < TRACK_NUM_SEGS; i++) {
                if (segs[i].curve < 5 && segs[i].curve > -5) continue;
                for (int before = 40; before <= 1240; before += 80) {
                    boot(); g.sel_track = (uint8_t)t; g.sel_car = (uint8_t)c;
                    g.num_rivals = 1; start_green();
                    int from = seg_start(t, i) - before;
                    if (from < 0) continue;
                    put_player(from, 0, 420);
                    g.nitro_timer = 110;
                    uint32_t queue[BOT_DELAY] = {0};
                    int max_x = 0;
                    for (int k = 0; k < 330; k++) {
                        g.rivals[0].z = g.player_z + ZU(3000);
                        int ahead = g.player_x + (g.lat_vel >> 2) * 5;
                        uint32_t steer = ahead > 14 ? B_LEFT : ahead < -14 ? B_RIGHT : 0;
                        uint32_t btn = queue[k % BOT_DELAY];
                        queue[k % BOT_DELAY] = steer;
                        step(btn | B_X, 0);
                        if (g.player_x > max_x) max_x = g.player_x;
                        if (-g.player_x > max_x) max_x = -g.player_x;
                    }
                    CHECK(max_x <= 124);
                }
            }
    }
}

static void run_driving_tests(void) {
    test_safe_speeds_follow_design();
    test_grip_limit();
    test_squeal_warns_before_sliding();
    test_understeer_scrubs_speed();
    test_braking_costs_grip();
    test_brake_strength_and_steering_ramp();
    test_assist_never_blocks_player_brake();
    test_warning_gives_time_to_brake();
    test_tracks_are_long();
    test_props_are_sparse_and_forgiving();
    test_sign_markers_before_corners();
    test_rear_end_is_mild();
    test_rivals_brake_for_corners();
    test_drivers_on_every_track_and_car();
    test_assist_holds_with_nitro();
    test_rivals_are_competitive();
    test_nitro_adds_grip();
    test_assist_uses_nitro_grip();
    test_nitro_grip_in_lookahead();
    test_assist_survives_nitro_running_out();
}

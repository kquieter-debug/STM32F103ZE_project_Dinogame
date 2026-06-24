/**
 ****************************************************************************************************
 * @file        main.c
 * @brief       Dino Game - Chrome-style dinosaur game for STM32F103ZE
 *              Press KEY1 or touch screen to make the dino jump over cacti
 * @date        2024-06-24
 ****************************************************************************************************
 */

#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LED/led.h"
#include "./BSP/LCD/lcd.h"
#include "./BSP/KEY/key.h"
#include "./BSP/TOUCH/touch.h"
#include "string.h"
#include "stdio.h"

/* ======================== Game Constants ======================== */

#define GRAVITY             1
#define JUMP_VELOCITY       -11
#define DINO_X              25
#define MAX_OBSTACLES       3
#define INITIAL_SPEED       4
#define MAX_SPEED           12
#define SPAWN_INTERVAL      65
#define MIN_SPAWN_INTERVAL  30
#define FRAME_DELAY_MS      20

/* ======================== Colors (RGB565) ======================== */

#define SKY_COLOR       0xC7FF
#define GROUND_COLOR    0x7BC0
#define DINO_COLOR      0x0000
#define CACTUS_COLOR    0x07E0
#define SCORE_COLOR     0x0000
#define TITLE_COLOR     0xF800
#define TEXT_COLOR      0x0000

/* ======================== Data Structures ======================== */

typedef enum {
    STATE_READY,
    STATE_PLAYING,
    STATE_OVER
} GameState;

typedef struct {
    int16_t  x;
    uint8_t  active;
    uint8_t  type;      /* 0=small cactus, 1=tall cactus */
} Obstacle;

/* ======================== Globals ======================== */

static GameState  game_state = STATE_READY;
static uint16_t   ground_y;
static int16_t    dino_y;           /* dino body-bottom y (feet at dino_y+6) */
static int16_t    dino_old_y;
static int16_t    dino_vy;
static uint32_t   score;
static int16_t    game_speed;       /* signed to avoid promotion issues */
static uint32_t   frame_count;
static Obstacle   obstacles[MAX_OBSTACLES];
static uint16_t   spawn_timer;
static uint16_t   spawn_interval;
static uint32_t   rand_seed;        /* simple PRNG seed */

/* ======================== Simple PRNG ======================== */

static uint16_t simple_rand(void)
{
    rand_seed = rand_seed * 1103515245 + 12345;
    return (uint16_t)(rand_seed >> 16);
}

/* ======================== Drawing Helpers ======================== */

static void safe_fill(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
    if (x1 > lcddev.width  - 1) return;
    if (y1 > lcddev.height - 1) return;
    if (x2 > lcddev.width  - 1) x2 = lcddev.width  - 1;
    if (y2 > lcddev.height - 1) y2 = lcddev.height - 1;
    if (x1 > x2 || y1 > y2)     return;
    lcd_fill(x1, y1, x2, y2, color);
}

/**
 * @brief   Draw dinosaur. by = body bottom y (feet end at by+6 = ground_y)
 */
static void draw_dino(uint16_t x, int16_t by, uint16_t color)
{
    /* Body */
    safe_fill(x,     (uint16_t)(by - 15), x + 12, (uint16_t)by,       color);
    /* Head */
    safe_fill(x + 9, (uint16_t)(by - 22), x + 17, (uint16_t)(by - 15), color);
    /* Eye */
    if (color != SKY_COLOR) {
        safe_fill(x + 13, (uint16_t)(by - 20), x + 15, (uint16_t)(by - 18), WHITE);
    }
    /* Jaw */
    safe_fill(x + 12, (uint16_t)(by - 12), x + 18, (uint16_t)(by - 10), color);
    /* Tail */
    safe_fill(x - 5,  (uint16_t)(by - 9),  x - 1,  (uint16_t)(by - 3),  color);
    /* Front leg */
    safe_fill(x + 3,  (uint16_t)by,        x + 6,  (uint16_t)(by + 6),  color);
    /* Back leg */
    safe_fill(x + 9,  (uint16_t)by,        x + 12, (uint16_t)(by + 6),  color);
}

/**
 * @brief   Draw cactus. h=18 for small, h=24 for tall.
 */
static void draw_cactus(uint16_t x, uint16_t by, uint16_t color, uint8_t tall)
{
    uint16_t h = tall ? 24 : 18;

    safe_fill(x + 3, by - h,      x + 7,  by,           color);  /* trunk */
    safe_fill(x,     by - h + 6,  x + 3,  by - h + 12,  color);  /* left arm */
    safe_fill(x + 7, by - h + 4,  x + 10, by - h + 10,  color);  /* right arm */
    safe_fill(x + 2, by - h - 2,  x + 8,  by - h,       color);  /* top */
}

static void draw_ground(void)
{
    lcd_draw_hline(0, ground_y, lcddev.width, GROUND_COLOR);
    safe_fill(0, ground_y + 1, lcddev.width - 1, lcddev.height - 1, GROUND_COLOR);
}

static void clear_play_area(void)
{
    lcd_fill(0, 0, lcddev.width - 1, ground_y - 1, SKY_COLOR);
}

static void draw_score(void)
{
    char buf[20];
    sprintf(buf, "Score:%u", (unsigned int)score);
    lcd_fill(lcddev.width - 110, 0, lcddev.width - 1, 20, SKY_COLOR);
    lcd_show_string(lcddev.width - 110, 2, 110, 16, 16, buf, SCORE_COLOR);
}

/* ======================== Input ======================== */

static uint8_t check_jump_input(void)
{
    if (key_scan(0) == KEY1_PRES) return 1;
    tp_dev.scan(0);
    if (tp_dev.sta & TP_PRES_DOWN) return 1;
    return 0;
}

/* ======================== Game Logic ======================== */

static void game_init(void)
{
    dino_y          = ground_y - 6;
    dino_old_y      = ground_y - 6;
    dino_vy         = 0;
    score           = 0;
    game_speed      = INITIAL_SPEED;
    frame_count     = 0;
    spawn_timer     = spawn_interval;
    spawn_interval  = SPAWN_INTERVAL;
    rand_seed       = 12345;

    for (int i = 0; i < MAX_OBSTACLES; i++) {
        obstacles[i].active = 0;
        obstacles[i].x = 0;
        obstacles[i].type = 0;
    }
}

static void do_jump(void)
{
    if (dino_y >= ground_y - 6) {
        dino_vy = JUMP_VELOCITY;
    }
}

static void spawn_obstacle(void)
{
    int i;
    for (i = 0; i < MAX_OBSTACLES; i++) {
        if (!obstacles[i].active) {
            obstacles[i].x      = (int16_t)lcddev.width;
            obstacles[i].active = 1;
            obstacles[i].type   = (simple_rand() % 4 == 0) ? 1 : 0;
            return;
        }
    }
}

/**
 * @brief   AABB collision: dino vs obstacle
 */
static uint8_t check_collision(int16_t ox, uint8_t otype)
{
    uint16_t oh   = otype ? 24 : 18;
    int16_t  ostr = ox + 10;
    uint16_t ost  = ground_y - oh - 2;
    uint16_t osb  = ground_y;
    int16_t  dl   = DINO_X - 5;
    int16_t  dr_  = DINO_X + 18;
    int16_t  dt   = dino_y - 22;
    int16_t  db   = dino_y + 6;

    return (dl < ostr && dr_ > ox && dt < (int16_t)osb && db > (int16_t)ost);
}

/**
 * @brief   Main frame update
 */
static void game_update(void)
{
    int i;

    frame_count++;

    /* ---- Input ---- */
    if (check_jump_input()) {
        do_jump();
    }

    /* ---- Dino physics ---- */
    dino_old_y = dino_y;
    dino_y += dino_vy;
    dino_vy += GRAVITY;
    if (dino_y > (int16_t)(ground_y - 6)) {
        dino_y = (int16_t)(ground_y - 6);
        dino_vy = 0;
    }

    /* Erase old dino area + redraw ground there */
    {
        int16_t top = (dino_y < dino_old_y) ? dino_y - 22 : dino_old_y - 22;
        int16_t bot = (dino_y > dino_old_y) ? dino_y + 6  : dino_old_y + 6;
        safe_fill(DINO_X - 5, (uint16_t)top, DINO_X + 19, (uint16_t)bot, SKY_COLOR);
        lcd_draw_hline(DINO_X - 5, ground_y, 26, GROUND_COLOR);
    }

    /* ---- Obstacles: erase + move + draw ---- */
    for (i = 0; i < MAX_OBSTACLES; i++) {
        int16_t  ox_old;
        uint16_t oh, cl, cr;

        if (!obstacles[i].active) continue;

        ox_old = obstacles[i].x;
        obstacles[i].x -= game_speed;
        oh = obstacles[i].type ? 24 : 18;

        /* Fully off left edge? */
        if (obstacles[i].x + 10 <= 0) {
            if (ox_old > 0) {
                safe_fill((uint16_t)ox_old, ground_y - oh - 2,
                          (uint16_t)(ox_old + 10), ground_y, SKY_COLOR);
                lcd_draw_hline((uint16_t)ox_old, ground_y, 11, GROUND_COLOR);
            }
            obstacles[i].active = 0;
            score += 10;
            continue;
        }

        /* Erase swipe region + draw */
        cl = (obstacles[i].x < 0) ? 0 : (uint16_t)obstacles[i].x;
        cr = (ox_old + 10 > (int16_t)lcddev.width - 1)
                ? lcddev.width - 1
                : (uint16_t)(ox_old + 10);
        safe_fill(cl, ground_y - oh - 2, cr, ground_y, SKY_COLOR);
        lcd_draw_hline(cl, ground_y, cr - cl + 1, GROUND_COLOR);
        draw_cactus(cl, ground_y, CACTUS_COLOR, obstacles[i].type);
    }

    /* Draw dino at new position */
    draw_dino(DINO_X, dino_y, DINO_COLOR);

    /* ---- Spawn obstacles (with random jitter) ---- */
    {
        uint16_t target = spawn_interval + (simple_rand() % 20) - 10;
        if (spawn_timer >= target) {
            spawn_timer = 0;
            spawn_obstacle();
        } else {
            spawn_timer++;
        }
    }

    /* ---- Collision ---- */
    for (i = 0; i < MAX_OBSTACLES; i++) {
        if (obstacles[i].active && check_collision(obstacles[i].x, obstacles[i].type)) {
            game_state = STATE_OVER;
            return;
        }
    }

    /* ---- Score & difficulty ---- */
    if (frame_count % 6 == 0) score++;
    if (score > 0 && score % 100 == 0 && game_speed < MAX_SPEED)   game_speed++;
    if (score > 0 && score % 200 == 0 && spawn_interval > MIN_SPAWN_INTERVAL) spawn_interval -= 5;
    draw_score();

    /* Heartbeat LED */
    if (frame_count % 20 == 0) LED0_TOGGLE();
}

/* ======================== Main ======================== */

int main(void)
{
    sys_stm32_clock_init(9);
    delay_init(72);
    usart_init(72, 115200);
    led_init();
    lcd_init();
    key_init();
    tp_dev.init();

    ground_y   = lcddev.height - 30;
    game_state = STATE_READY;

    while (1)
    {
        switch (game_state)
        {
        /* -------------- READY -------------- */
        case STATE_READY:
            lcd_clear(SKY_COLOR);
            draw_ground();

            lcd_show_string(55, 20,  220, 32, 32, "DINO GAME", TITLE_COLOR);
            lcd_show_string(50, 70,  240, 24, 24, "Press KEY1 or",   TEXT_COLOR);
            lcd_show_string(50, 100, 240, 24, 24, "Touch to Start",  TEXT_COLOR);

            draw_dino(DINO_X, ground_y - 6, DINO_COLOR);
            draw_cactus(130, ground_y, CACTUS_COLOR, 0);

            lcd_show_string(25, 140, 260, 16, 16, "Jump over cacti!", TEXT_COLOR);

            while (1) {
                if (check_jump_input()) { delay_ms(200); break; }
                delay_ms(30);
                LED0_TOGGLE();
            }

            game_init();
            clear_play_area();
            draw_ground();
            draw_score();
            game_state = STATE_PLAYING;
            break;

        /* -------------- PLAYING -------------- */
        case STATE_PLAYING:
            game_update();

            if (game_state == STATE_OVER) {
                int i;
                for (i = 0; i < MAX_OBSTACLES; i++) {
                    if (obstacles[i].active) {
                        uint16_t h = obstacles[i].type ? 24 : 18;
                        safe_fill((uint16_t)obstacles[i].x, ground_y - h - 2,
                                  (uint16_t)(obstacles[i].x + 11), ground_y, SKY_COLOR);
                        lcd_draw_hline((uint16_t)obstacles[i].x, ground_y, 12, GROUND_COLOR);
                    }
                }
                safe_fill(DINO_X - 5, (uint16_t)(dino_y - 22), DINO_X + 19,
                          (uint16_t)(dino_y + 6), SKY_COLOR);
                lcd_draw_hline(DINO_X - 5, ground_y, 26, GROUND_COLOR);
                lcd_fill(lcddev.width - 110, 0, lcddev.width - 1, 20, SKY_COLOR);
            } else {
                delay_ms(FRAME_DELAY_MS);
            }
            break;

        /* -------------- GAME OVER -------------- */
        case STATE_OVER:
        {
            char buf[32];

            lcd_show_string(45, 25,  240, 32, 32, "GAME OVER", RED);
            sprintf(buf, "Score: %u", (unsigned int)score);
            lcd_show_string(75, 70,  200, 24, 24, buf, BLACK);
            lcd_show_string(70, 105, 200, 24, 24, "Nice try!", BLUE);
            lcd_show_string(25, 145, 260, 24, 24, "Press KEY1 or Touch", BLACK);
            lcd_show_string(55, 175, 200, 24, 24, "to Restart",         BLACK);

            LED0(0);

            while (1) {
                if (check_jump_input()) { delay_ms(200); break; }
                delay_ms(30);
            }

            clear_play_area();
            draw_ground();
            game_init();
            draw_score();
            game_state = STATE_PLAYING;
            break;
        }
        }
    }
}


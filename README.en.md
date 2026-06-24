**[中文](README.md)**

# Dino Game for STM32F103ZE

A Chrome-style dinosaur runner game running on the ALIENTEK STM32F103ZE development board with TFT LCD touch screen.

## Hardware Requirements

- ALIENTEK STM32F103ZE (Elite / Warship) development board
- TFT LCD display (2.8-inch / 3.5-inch / 4.3-inch / 7-inch MCU screen)
- Touch screen (resistive or capacitive)

## Gameplay

| Control | Action |
|---------|--------|
| KEY1 button | Dino jumps |
| Touch screen (anywhere) | Dino jumps |

The dinosaur runs automatically. Press KEY1 or tap the screen to jump over cacti. Score increases over time. The game speeds up as your score grows.

## Project Structure

```
Dinogame/
├── Drivers/
│   ├── BSP/
│   │   ├── KEY/        Key input driver
│   │   ├── LCD/        TFT LCD display driver
│   │   ├── LED/        LED driver
│   │   └── TOUCH/      Touch screen driver
│   ├── CMSIS/          ARM Cortex-M3 core support
│   └── SYSTEM/         System utilities (delay, sys, usart)
├── Middlewares/
│   └── USMART/         Serial debug component (unused by game)
├── Projects/
│   └── MDK-ARM/        Keil MDK project files
├── User/
│   └── main.c          Game source code
└── README.md
```

## How to Build

1. Open `Projects\MDK-ARM\atk_f103.uvprojx` with Keil MDK (uVision 5)
2. Press F7 to compile
3. Flash the generated hex file to the board via serial or DAP debugger

## Configuration

Key parameters are defined at the top of `User\main.c`:

| Parameter | Default | Description |
|-----------|---------|-------------|
| `GRAVITY` | 1 | Gravity pulling dino down per frame |
| `JUMP_VELOCITY` | -11 | Initial upward speed on jump (more negative = higher jump) |
| `INITIAL_SPEED` | 4 | Initial obstacle scrolling speed |
| `MAX_SPEED` | 12 | Maximum obstacle scrolling speed |
| `SPAWN_INTERVAL` | 65 | Base frames between obstacle spawns |
| `FRAME_DELAY_MS` | 20 | Delay per frame in milliseconds |
| `DINO_X` | 25 | Dino horizontal position on screen |

## Game States

- **READY**: Title screen with instructions, waiting for jump input to start
- **PLAYING**: Active gameplay with scrolling obstacles and scoring
- **OVER**: Game over screen showing final score, press jump to restart

## Difficulty Scaling

- Every 100 points: obstacle speed increases
- Every 200 points: obstacle spawn interval shortens
- Obstacle type is randomized (small or tall cactus)

## LED Indicator

LED0 blinks during gameplay as a heartbeat indicator. It stays on during the game-over screen.

## Credits

Based on ALIENTEK STM32F103 BSP libraries (LCD, TOUCH, KEY, LED drivers). Original BSP by Guangzhou Xingyi Electronic Technology Co., Ltd.


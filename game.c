#include "GLCD.h"
#include "KBD.h"
#include "LPC17xx.h"
#include <stdio.h>
#include <stdlib.h>

#define __FI        1                      /* Font index 16x24               */

/* GLCD Screen dimensions */
#define SCREEN_WIDTH  240
#define SCREEN_HEIGHT 320

#define GRID_WIDTH   20
#define GRID_HEIGHT  15
#define CELL_SIZE    10
#define OFFSET_X     20
#define TEXT_ROWS     4                       // Reserve top 4 rows for text
#define OFFSET_Y     (20 + TEXT_ROWS * 16)   // Shift grid down below text

#define MAX_SNAKE_LENGTH 200

typedef struct {
    int x;
    int y;
} Point;

static Point snake[MAX_SNAKE_LENGTH];
static int snakeLength;
static Point food;
static int direction;       // 0=UP, 1=RIGHT, 2=DOWN, 3=LEFT
static int nextDirection;
static int score;

/* ------------------------------------------------------------
   drawRectFast: portable line-by-line fill using PutPixel
   ------------------------------------------------------------ */
void drawRectFast(int x, int y, int width, int height, unsigned short color) {
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (x + width > SCREEN_WIDTH) width = SCREEN_WIDTH - x;
    if (y + height > SCREEN_HEIGHT) height = SCREEN_HEIGHT - y;
    if (width <= 0 || height <= 0) return;

    GLCD_SetTextColor(color);

    for (int row = 0; row < height; row++) {
        int py = y + row;
        for (int col = 0; col < width; col++) {
            int px = x + col;
            GLCD_PutPixel(px, py);
        }
    }
}

/* draw single cell in grid coordinates */
void drawCell(int gridX, int gridY, unsigned short color) {
    int x = OFFSET_X + gridX * CELL_SIZE;
    int y = OFFSET_Y + gridY * CELL_SIZE;
    drawRectFast(x, y, CELL_SIZE - 1, CELL_SIZE - 1, color);
}

/* draw visible border around the grid */
void drawGameBorder(void) {
    int width  = GRID_WIDTH * CELL_SIZE;
    int height = GRID_HEIGHT * CELL_SIZE;
    unsigned short borderColor = White;

    // Top
    drawRectFast(OFFSET_X - 1, OFFSET_Y - 1, width + 2, 1, borderColor);
    // Bottom
    drawRectFast(OFFSET_X - 1, OFFSET_Y + height, width + 2, 1, borderColor);
    // Left
    drawRectFast(OFFSET_X - 1, OFFSET_Y - 1, 1, height + 2, borderColor);
    // Right
    drawRectFast(OFFSET_X + width, OFFSET_Y - 1, 1, height + 2, borderColor);
}

/* initialize game */
void initSnakeGame(void) {
    snakeLength = 3;
    direction = 1;       // Start moving right
    nextDirection = 1;
    score = 0;

    /* Initialize snake in the middle */
    snake[0].x = GRID_WIDTH / 2;
    snake[0].y = GRID_HEIGHT / 2;
    snake[1].x = snake[0].x - 1;
    snake[1].y = snake[0].y;
    snake[2].x = snake[1].x - 1;
    snake[2].y = snake[1].y;

    /* initial food */
    food.x = GRID_WIDTH - 5;
    food.y = GRID_HEIGHT / 2;
}

/* generate food not on snake */
void generateFood(void) {
    int valid = 0;
    while (!valid) {
        food.x = rand() % GRID_WIDTH;
        food.y = rand() % GRID_HEIGHT;
        valid = 1;
        for (int i = 0; i < snakeLength; i++) {
            if (snake[i].x == food.x && snake[i].y == food.y) {
                valid = 0;
                break;
            }
        }
    }
}

/* check collision with walls or self */
int checkCollision(void) {
    int headX = snake[0].x;
    int headY = snake[0].y;

    if (headX < 0 || headX >= GRID_WIDTH || headY < 0 || headY >= GRID_HEIGHT) {
        return 1;
    }
    for (int i = 1; i < snakeLength; i++) {
        if (snake[i].x == headX && snake[i].y == headY) {
            return 1;
        }
    }
    return 0;
}

/* move snake, return old tail pos so we can erase it */
Point moveSnake(void) {
    direction = nextDirection;
    Point oldTail = snake[snakeLength - 1];

    /* move body backwards */
    for (int i = snakeLength - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }

    /* update head */
    switch (direction) {
        case 0: snake[0].y--; break; /* UP */
        case 1: snake[0].x++; break; /* RIGHT */
        case 2: snake[0].y++; break; /* DOWN */
        case 3: snake[0].x--; break; /* LEFT */
    }

    /* eat food? grow */
    if (snake[0].x == food.x && snake[0].y == food.y) {
        if (snakeLength < MAX_SNAKE_LENGTH) snakeLength++;
        score += 10;
        generateFood();
    }

    return oldTail;
}

/* update only changed parts of the screen */
void updateSnakeDisplay(Point oldTail) {
    drawCell(oldTail.x, oldTail.y, Black);
    drawCell(snake[0].x, snake[0].y, Green);
    if (snakeLength > 1) drawCell(snake[1].x, snake[1].y, DarkGreen);
    drawCell(food.x, food.y, Red);

    char scoreStr[20];
    sprintf(scoreStr, "Score: %d", score);
    GLCD_SetBackColor(Black);
    GLCD_SetTextColor(White);
    GLCD_DisplayString(0, 0, __FI, (unsigned char *)scoreStr);
}

/* simple busy delay */
void delay(volatile int count) {
    for (volatile int i = 0; i < count; i++);
}

/* main game loop */
void runSnakeGame(void) {
    GLCD_Clear(Black);
    GLCD_SetBackColor(Black);
    GLCD_SetTextColor(White);
    GLCD_DisplayString(0, 0, __FI, (unsigned char *)"Snake Game");
    GLCD_DisplayString(1, 0, __FI, (unsigned char *)"Use joystick");
    GLCD_DisplayString(2, 0, __FI, (unsigned char *)"SELECT to quit");

    drawGameBorder();

    delay(3000000); /* intro pause */
    initSnakeGame();

    /* draw initial snake and food */
    for (int i = 0; i < snakeLength; i++) {
        drawCell(snake[i].x, snake[i].y, (i == 0) ? Green : DarkGreen);
    }
    drawCell(food.x, food.y, Red);

    int gameOver = 0;
    int frameCounter = 0;
    int moveInterval = 1500; /* lower => faster */

    while (1) {
        uint32_t key = get_button();

        /* input (prevent 180° turns) */
        if ((key & KBD_UP) && direction != 2) nextDirection = 0;
        else if ((key & KBD_RIGHT) && direction != 3) nextDirection = 1;
        else if ((key & KBD_DOWN) && direction != 0) nextDirection = 2;
        else if ((key & KBD_LEFT) && direction != 1) nextDirection = 3;
        else if (key & KBD_SELECT) return; /* exit */

        if (!gameOver) {
            if (++frameCounter >= moveInterval) {
                Point oldTail = moveSnake();

                if (checkCollision()) {
                    gameOver = 1;
                    
                    // Clear the white text area (score and other info)
                    GLCD_SetBackColor(Black);
                    GLCD_SetTextColor(Black);
                    GLCD_ClearLn(0, __FI);  // Clear line 0 (Score text)
                    GLCD_ClearLn(1, __FI);  // Clear line 1 (if any text)
                    GLCD_ClearLn(2, __FI);  // Clear line 2 (if any text)
                    
                    // Now display only the red game over messages
                    GLCD_SetBackColor(Black);
                    GLCD_SetTextColor(Red);
                    GLCD_DisplayString(10, 0, __FI, (unsigned char *)"GAME OVER!");
                    char finalScore[20];
                    sprintf(finalScore, "Score: %d", score);
                    GLCD_DisplayString(11, 0, __FI, (unsigned char *)finalScore);
                    GLCD_DisplayString(12, 0, __FI, (unsigned char *)"SELECT to exit");
                } else {
                    updateSnakeDisplay(oldTail);
                }

                frameCounter = 0;
            }
        } else {
            if (key & KBD_SELECT) return;
        }

        delay(2000);
    }
}

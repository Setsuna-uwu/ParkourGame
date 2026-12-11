#pragma once
#include "game.h"

enum { ROUND_NAME, ROUND_PLAY, ROUND_OVER, ROUND_HISTORY };
typedef struct Round {
    int mode;
    char name[25];
    int name_length;
    int coins, spare_lives, flips, flip_points;
    int distance_points, coin_points, score;
    int best_score, history_count;
    int recent_scores[5];
    float farthest;
    int grace_frames;  /* 复活保护的剩余帧数，也供绘图闪烁使用。 */
    int saved;
    char notice[96];
} Round;

void round_init(Round *round);
void round_choose_name(Round *round, Keys keys);
void round_start(Round *round);
void round_step(Round *round, Player *player);
void round_show_history(Round *round);

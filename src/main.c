#include "game.h"
#include <stdio.h>

#define SAFE_DISTANCE 820.0f
#define LIFE_PICKUP_DISTANCE 500.0f
#define FLIP_SCORE 100

static int load_high_score(void){
    FILE *file=fopen("highscore.dat","r");
    int score=0;
    if(file){
        if(fscanf(file,"%d",&score)!=1) score=0;
        fclose(file);
    }
    return score;
}

static void save_high_score(int score){
    FILE *file=fopen("highscore.dat","w");
    if(file){
        fprintf(file,"%d\n",score);
        fclose(file);
    }
}

int main(void){
    Player player=start_player(0);
    int score=0;
    int spare_lives=0;
    int high_score=load_high_score();
    int game_over=0;
    int life_collected=0;
    float farthest_distance=0;
    if(!open_window()) return 1;

    /* 循环一次就是一帧：先读键，再算新位置，最后把这一帧画出来。 */
    while(1){
        Keys keys=read_key();
        if(keys.quit) break;
        if(keys.retry){
            score=0;
            spare_lives=0;
            life_collected=0;
            farthest_distance=0;
            game_over=0;
            player=start_player(0);
        }else{
            if(!game_over){
                float old_distance=player.distance;
                player=update_player(player,keys);

                if(!life_collected && old_distance<LIFE_PICKUP_DISTANCE &&
                   player.distance>=LIFE_PICKUP_DISTANCE){
                    life_collected=1;
                    spare_lives++;
                    score+=50;
                }
                if(player.distance>farthest_distance){
                    score+=(int)(player.distance-farthest_distance);
                    farthest_distance=player.distance;
                }
                if(player.event==LAND_FLIP){
                    score+=flip_count(player)*FLIP_SCORE;
                }else if(player.event==LAND_CRASH){
                    if(spare_lives>0){
                        spare_lives--;
                        player=start_player(SAFE_DISTANCE);
                    }else{
                        game_over=1;
                    }
                }
                if(score>high_score){
                    high_score=score;
                    save_high_score(high_score);
                }
            }
        }
        draw_frame(player,score,spare_lives,game_over,high_score);
    }
    close_window();
    return 0;
}

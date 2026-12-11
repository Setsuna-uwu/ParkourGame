#include "round.h"
#include <stdlib.h>
#include <time.h>

#define CAMERA_SCREEN_Y 260.0f
#define CAMERA_FOLLOW 0.16f

static Player new_route(float *camera_y){
    unsigned seed=((unsigned)rand()<<16) ^ (unsigned)rand();
    terrain_init(seed ? seed : 1u);
    Player player=start_player(0);
    *camera_y=player.feet_y-CAMERA_SCREEN_Y;
    return player;
}

int main(void){
    Round round;
    float camera_y;
    srand((unsigned)time(NULL));
    Player player=new_route(&camera_y);
    round_init(&round);
    if(!open_window()) return 1;

    while(1){
        Keys keys=read_key();
        if(keys.quit) break;
        if(round.mode==ROUND_NAME){
            if(keys.history && round.name_length) round_show_history(&round);
            else round_choose_name(&round,keys);
        }else if(round.mode==ROUND_OVER && keys.history){
            round_show_history(&round);
        }else if(keys.retry || (round.mode!=ROUND_PLAY && keys.enter)){
            player=new_route(&camera_y);
            round_start(&round);
        }else if(round.mode==ROUND_PLAY){
            player=update_player(player,keys,camera_y);
            terrain_update(player.distance,player.speed_x);
            float before=player.distance;
            round_step(&round,&player);
            if(player.distance!=before) camera_y=player.feet_y-CAMERA_SCREEN_Y;
            else if(player.on_ground) camera_y+=(player.feet_y-CAMERA_SCREEN_Y-camera_y)*CAMERA_FOLLOW;
        }
        draw_frame(player,camera_y,&round);
    }
    close_window();
    return 0;
}

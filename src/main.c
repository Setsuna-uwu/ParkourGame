#include "round.h"
#include <stdlib.h>
#include <time.h>
#include <math.h>

#define CAMERA_SCREEN_Y 260.0f
#define CAMERA_FOLLOW 0.30f
#define CAMERA_LOOK_FRAMES 16.0f

static float follow_camera(Player p,float current){
    Ground here=ground_at(p.distance);
    Ground ahead=ground_at(p.distance+p.speed_x*CAMERA_LOOK_FRAMES);
    /* 沟内的 y 是出发岸高度；跟随雪道，不把镜头拖进沟底。 */
    float focus=fmaxf(here.y,ahead.y)-CAMERA_SCREEN_Y;
    float next=current+(focus-current)*CAMERA_FOLLOW;
    /* 腾空时给角色头顶留空间，滑行时给脚下留出预览距离。 */
    next=fminf(next,p.feet_y-70);
    if(p.on_ground) next=fmaxf(next,p.feet_y-290);
    return next;
}

static Player new_route(float *camera_y){
    unsigned seed=((unsigned)rand()<<16) ^ (unsigned)rand();
    terrain_init(seed);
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
            player=update_player(player,keys);
            terrain_update(player.distance,player.speed_x,round.spare_lives);
            float before=player.distance;
            round_step(&round,&player);
            if(player.distance!=before) camera_y=player.feet_y-CAMERA_SCREEN_Y;
            else camera_y=follow_camera(player,camera_y);
        }
        draw_frame(player,camera_y,&round);
    }
    close_window();
    return 0;
}

#include "round.h"

/* 复现某条随机路线时，把这里改成 HUD 上记录的种子，再运行 run.bat。 */
#define INITIAL_TERRAIN_SEED 0u

int main(void){
    Round round;
    Player player;
    terrain_init(INITIAL_TERRAIN_SEED);
    player=start_player(0);
    round_init(&round);
    if(!open_window()) return 1;
    while(1){
        Keys keys=read_key();
        if(keys.quit) break;
        if(round.mode==ROUND_NAME){
            if(keys.history && round.name_length) round_show_history(&round);
            else round_choose_name(&round,keys);
        }else if(round.mode==ROUND_HISTORY){
            if(keys.retry || keys.enter){
                terrain_init(terrain_seed());
                player=start_player(0);
                round_start(&round);
            }
        }else if(round.mode==ROUND_OVER){
            if(keys.history) round_show_history(&round);
            else if(keys.retry || keys.enter){
                terrain_init(terrain_seed());
                player=start_player(0);
                round_start(&round);
            }
        }else if(keys.reseed || keys.retry){
            terrain_init(keys.reseed?terrain_seed()+1u:terrain_seed());
            player=start_player(0);
            round_start(&round);
        }else{
            player=update_player(player,keys);
            round_step(&round,&player);
        }
        draw_frame(player,&round);
    }
    close_window();
    return 0;
}

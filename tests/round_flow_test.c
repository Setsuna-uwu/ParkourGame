#include "../src/round.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void start_named(Round *r, const char *name){
    Keys keys={0};
    round_init(r);
    while(*name){ keys.typed=*name++; round_choose_name(r,keys); }
    keys.typed=0; keys.enter=1;
    round_choose_name(r,keys);
    assert(r->mode==ROUND_PLAY);
}

int main(int argc,char **argv){
    Round r;
    Player p;
    assert(argc==2);
    if(strcmp(argv[1],"first")==0){
        terrain_init(0);
        start_named(&r,"A");
        p=start_player(25); round_step(&r,&p); /* 真实拾取第一枚金币。 */
        assert(r.coins==1);
        p=start_player(500); p.event=LAND_FLIP; p.turn=360;
        round_step(&r,&p);
        assert(r.score==625); /* 500 距离 + 25 金币 + 100 后翻。 */
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_OVER && r.history_count==1 && r.best_score==625);
        round_step(&r,&p); assert(r.history_count==1);

        terrain_init(0);
        start_named(&r,"B");
        p=start_player(500); round_step(&r,&p);
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_OVER && r.history_count==1 && r.best_score==500);
        puts("first launch: A=625, B=500");
    }else{
        terrain_init(0);
        start_named(&r,"A");
        assert(r.history_count==1 && r.best_score==625);
        p=start_player(1290); round_step(&r,&p); /* 地形上的真实备用命。 */
        assert(r.spare_lives==1);
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_PLAY && r.spare_lives==0 && p.distance>1290);
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_OVER && r.history_count==2);
        terrain_init(0);
        start_named(&r,"B");
        assert(r.history_count==1 && r.best_score==500);
        puts("second launch: A has 2 runs, B has 1 run");
    }
    return 0;
}

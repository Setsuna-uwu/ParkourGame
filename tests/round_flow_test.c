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

static Pickup find_item(unsigned kind){
    for(int distance=0;distance<20000;distance+=500){
        int count;
        terrain_update(distance,4);
        const Pickup *items=terrain_pickups(&count);
        for(int i=0;i<count;i++) if(items[i].kind==kind) return items[i];
    }
    assert(0 && "expected a generated item");
    return (Pickup){0};
}

static void check_collisions(void){
    Round r;
    Keys keys={0};
    terrain_init(73);
    Pickup rock=find_item(ITEM_ROCK);
    Player p=start_player(rock.distance-4);
    p.on_ground=0;
    p.feet_y=rock.y-8;
    p.speed_y=6;
    p=update_player(p,keys,p.feet_y-260);
    assert(!p.on_ground && !p.crashed && p.speed_y<0);
    assert(!(terrain_collect_events(p.distance,p.feet_y)&HIT_ROCK));
    assert(terrain_collect_events(rock.distance,rock.y+8)&HIT_ROCK);

    terrain_init(73);
    Pickup life=find_item(ITEM_LIFE);
    start_named(&r,"Collision");
    p=start_player(life.distance);
    p.event=LAND_CRASH;
    round_step(&r,&p);
    assert(r.mode==ROUND_PLAY && r.spare_lives==0 && r.grace_frames==90);
    assert(!(terrain_collect_events(life.distance,life.y)&PICKED_LIFE));
}

int main(int argc,char **argv){
    Round r;
    Player p;
    assert(argc==2);
    check_collisions();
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
        Pickup life=find_item(ITEM_LIFE);
        p=start_player(life.distance); round_step(&r,&p); /* 地形上的真实备用命。 */
        assert(r.spare_lives==1);
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_PLAY && r.spare_lives==0 && p.distance>life.distance);
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_PLAY && r.spare_lives==0 && r.grace_frames==89);
        while(r.grace_frames>0) round_step(&r,&p);
        p.event=LAND_CRASH; round_step(&r,&p);
        assert(r.mode==ROUND_OVER && r.history_count==2);
        terrain_init(0);
        start_named(&r,"B");
        assert(r.history_count==1 && r.best_score==500);
        puts("second launch: A has 2 runs, B has 1 run");
    }
    return 0;
}

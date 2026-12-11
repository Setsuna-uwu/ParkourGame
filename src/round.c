#include "round.h"
#include <stdio.h>
#include <string.h>

/* 分值集中在这里：距离每整像素 1 分，金币每枚 25 分，
   成功落地的第一圈 100 分，此后每多一圈再多 50 分。 */
enum { COIN_VALUE=25, FIRST_FLIP=100, EXTRA_FLIP=50 };
#define RECORD_FILE "scores.tsv"

static void read_history(Round *r){
    FILE *f=fopen(RECORD_FILE,"r");
    char name[25];
    int distance,coins,flips,flip_points,score,i;
    r->best_score=r->history_count=0;
    for(i=0;i<5;i++) r->recent_scores[i]=0;
    if(!f) return;  /* 第一次运行没有存档是正常的。 */
    while(fscanf(f,"%24s\t%d\t%d\t%d\t%d\t%d",name,&distance,&coins,
                 &flips,&flip_points,&score)==6){
        if(strcmp(name,r->name)!=0) continue;
        if(score>r->best_score) r->best_score=score;
        r->recent_scores[r->history_count%5]=score;
        r->history_count++;
    }
    fclose(f);
}

void round_init(Round *r){
    memset(r,0,sizeof(*r));
    r->mode=ROUND_NAME;
}

void round_choose_name(Round *r,Keys keys){
    char c=keys.typed;
    if(keys.backspace && r->name_length){
        r->name[--r->name_length]=0;
    }
    if(((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
        (c>='0'&&c<='9')||c=='_') && r->name_length<24){
        r->name[r->name_length++]=c;
        r->name[r->name_length]=0;
    }
    if(keys.enter && r->name_length){
        read_history(r);
        round_start(r);
    }
}

void round_start(Round *r){
    r->mode=ROUND_PLAY;
    r->coins=r->spare_lives=r->flips=r->flip_points=0;
    r->distance_points=r->coin_points=r->score=0;
    r->farthest=0;
    r->grace_frames=0;
    r->saved=0;
    r->notice[0]=0;
}

static void settle(Round *r){
    FILE *f;
    int wrote,closed;
    if(r->saved) return;
    r->mode=ROUND_OVER;
    r->saved=1;
    f=fopen(RECORD_FILE,"a");
    if(!f){
        strcpy(r->notice,"Save failed: scores.tsv unavailable");
        return;
    }
    wrote=fprintf(f,"%s\t%d\t%d\t%d\t%d\t%d\n",r->name,
                  r->distance_points,r->coins,r->flips,r->flip_points,r->score);
    closed=fclose(f);
    if(wrote<0 || closed==EOF){
        strcpy(r->notice,"Save failed: scores.tsv write error");
        return;
    }
    read_history(r);
    strcpy(r->notice,"Score saved");
}

void round_step(Round *r,Player *player){
    int events,coins,crash,turns;
    float safe;
    if(r->mode!=ROUND_PLAY) return;
    int protected_now=r->grace_frames>0;
    if(protected_now) r->grace_frames--;
    if(player->distance>r->farthest) r->farthest=player->distance;
    r->distance_points=(int)r->farthest;
    coins=terrain_collect_coins(player->distance,player->feet_y);
    if(coins>r->coins) r->coins=coins;
    r->coin_points=r->coins*COIN_VALUE;
    events=terrain_collect_events(player->distance,player->feet_y);
    if(events&PICKED_LIFE) r->spare_lives++;
    if(player->event==LAND_FLIP){
        turns=flip_count(*player);
        if(turns>0){
            r->flips+=turns;
            r->flip_points+=FIRST_FLIP*turns+EXTRA_FLIP*turns*(turns-1)/2;
        }
    }
    r->score=r->distance_points+r->coin_points+r->flip_points;
    crash=(player->event==LAND_CRASH)||(events&HIT_ROCK);
    if(!crash) return;
    if(protected_now && !player->crashed && player->event!=LAND_CRASH) return;
    if(protected_now || r->spare_lives>0){
        safe=terrain_safe_distance(player->distance);
        if(ground_at(safe).has_ground){
            if(!protected_now){
                r->spare_lives--;
                r->grace_frames=90;
            }
            *player=start_player(safe);
            return;
        }
    }
    settle(r);
}

void round_show_history(Round *r){
    read_history(r);
    r->mode=ROUND_HISTORY;
}

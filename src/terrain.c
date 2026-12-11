/*
 * #15 持续雪道：按玩家距离向前生成，并把身后的段/物品回收。
 * 世界距离向右增加，屏幕 y 向下增加；坡度为正在下坡，为负在上坡。
 * 生成只发生在地形更新时，绘制/物理查询同一帧看到同一份数据。
 */
#include "game.h"
#include <string.h>
#include <math.h>

#define MAX_SEG 256          /* 固定窗口，够覆盖约数万距离；满了就回收最老段 */
#define MAX_ITEM 512         /* 金币/备用命/石头的固定表，随段生成、随段回收 */
#define FIRST 720.0f         /* 随机路线开局安全区结束的位置 */
#define MIN_SPEED 3.0f       /* 最慢速度，用于保守校验沟宽 */
#define RUNWAY 360.0f        /* 沟后恢复跑道 */
#define GEN_AHEAD 2200.0f    /* 至少生成到玩家前方这么远 */
#define KEEP_BEHIND 600.0f   /* 回收时保留身后这么多，覆盖屏幕和复活查询 */
#define FLAT_LIMIT 180.0f    /* 连续平地超过它就必须换地形 */

enum { FLAT, SLOPE, CURVE, GAP, DROP };
typedef struct {
    int type;
    float start, end, y, y1, slope;
    int ground;
} Seg;

static Seg segs[MAX_SEG];
static Pickup items[MAX_ITEM];
static int seg_count, item_count, coin_count;
static unsigned cur_seed, rng, next_item_id;
static float ramp_start, ramp_end, ramp_y, ramp_slope;

/* 生成器状态：gen_end/gen_y 是下一段起点，plan 控制长下坡后的节奏。 */
static float gen_end, gen_y, gen_slope, gen_speed, gen_flat;
static float last_gap, last_life, last_rock, last_down_end;
static int plan;

static int find_seg(float distance);
static void ensure(void);
static int rock_near(float distance);

static float clampf(float v, float lo, float hi){
    return v<lo?lo:v>hi?hi:v;
}

/* xorshift32：同一种子必须生成相同路线；0 会卡死在 0，需要换掉。 */
static unsigned rnd(void){
    unsigned x=rng;
    x^=x<<13; x^=x>>17; x^=x<<5;
    if(!x) x=0x6D2B79F5u;
    rng=x;
    return x;
}

/* [lo,hi) 的生成期随机数；取高 24 位，低位循环质量较差。 */
static float rf(float lo, float hi){
    return lo+(hi-lo)*(float)(rnd()>>8)*(1.0f/16777216.0f);
}

/* 加物品时 id 递增，不因回收而重号；单局模块只消费一次性事件。 */
static void add_item(int kind, float d, float y){
    if(item_count>=MAX_ITEM) return;
    items[item_count].id=next_item_id++;
    items[item_count].kind=(unsigned)kind;
    items[item_count].distance=d;
    items[item_count].y=y;
    item_count++;
}

/* 按段放物品：沟/断崖上放跳跃弧，实地放贴地金币，平坦地偶尔放命/石头。 */
static void add_items_for_seg(int index){
    Seg *s=&segs[index];
    float len=s->end-s->start;
    int j;
    if(s->type==GAP || s->type==DROP){
        for(j=0;j<3;j++)
            add_item(ITEM_COIN,s->start+len*(j+1)/4.0f,s->y-40-(j==1?14:0));
        return;
    }
    if(!s->ground) return;
    if(len>=110 && (index%2==0 || len>300)){
        for(j=0;j<3;j++){
            float d=s->start+25+j*24;
            add_item(ITEM_COIN,d,ground_at(d).y-12);
        }
    }
    if(len>=120 && s->start>700 && s->start-last_rock>900){
        add_item(ITEM_ROCK,s->start+90,ground_at(s->start+90).y-8);
        last_rock=s->start;
    }
    if(s->ground && len>=140 && s->start>700 && s->start!=last_rock && s->start-last_life>2200){
        add_item(ITEM_LIFE,s->start+70,ground_at(s->start+70).y-18);
        last_life=s->start;
    }
}

/* 追加一段并立即生成它的物品；只许向后追加，保证窗口内 start 递增。 */
static void add_seg(int type, float start, float end, float y, float y1, float slope, int ground){
    Seg *s;
    if(seg_count>=MAX_SEG || end<=start) return;
    s=&segs[seg_count];
    s->type=type; s->start=start; s->end=end;
    s->y=y; s->y1=y1; s->slope=slope; s->ground=ground;
    seg_count++;
    add_items_for_seg(seg_count-1);
}

/* 回收玩家身后已经看不到的段和物品；保留 KEEP_BEHIND 覆盖屏幕左边。 */
static void compact(float player_distance){
    int i,out;
    while(seg_count>2 && segs[0].end<player_distance-KEEP_BEHIND){
        memmove(segs,segs+1,(size_t)(seg_count-1)*sizeof(Seg));
        seg_count--;
    }
    for(i=0,out=0;i<item_count;i++){
        if(items[i].distance>=player_distance-KEEP_BEHIND && items[i].kind!=0xFFu)
            items[out++]=items[i];
    }
    item_count=out;
}

/* 沟/断崖：deep=1 是更宽更深的沟；先按速度和坡度校验，再放对岸落坡。 */
static void add_gap(int natural, int deep){
    float width=natural?rf(18,32):deep?rf(110,160):rf(70,100);
    float drop=natural?rf(55,85):deep?rf(90,140):rf(35,60);
    float len,y1;
    if(!terrain_gap_is_passable(width,gen_speed,gen_slope,drop))
        width=natural?30.0f:(deep?100.0f:85.0f);
    if(!terrain_gap_is_passable(width,gen_speed,gen_slope,drop))
        width=70.0f;  /* 最慢速度下仍保证一个可落脚的保守宽度 */
    add_seg(natural?DROP:GAP,gen_end,gen_end+width,gen_y,gen_y,0,0);
    gen_end+=width;
    gen_y+=drop;  /* 相机跟随绝对高度，这里不再夹到屏幕高度 */
    len=rf(100,170);
    y1=gen_y+rf(-15,20);
    add_seg(CURVE,gen_end,gen_end+len,gen_y,y1,0,1);
    gen_end+=len;
    gen_slope=(y1-gen_y)/len;
    gen_y=y1;
    gen_flat=0;
    last_gap=gen_end;
}

/* 原地形里的“平地”改成小幅起伏：先抬 6~14 像素再落回，肉眼仍是缓冲段。 */
static void add_roll(float len){
    float half=len*0.5f;
    float bump=rf(6,14);
    if(rnd()&1u) bump=-bump;
    add_seg(CURVE,gen_end,gen_end+half,gen_y,gen_y+bump,0,1);
    add_seg(CURVE,gen_end+half,gen_end+len,gen_y+bump,gen_y,0,1);
    gen_end+=len;
    gen_slope=0;
    gen_flat+=len;
}

/* 生成长下坡、缓上坡、沟和普通起伏；相机让世界高度可以持续下降。 */
static void generate_segment(void){
    int pick;
    float len,y1,drop;
    if(plan==0 && gen_end>1200 && gen_end-last_down_end>1100){
        plan=1;  /* 定期插入一段长下坡，保证持续加速机会 */
    }
    if(plan==1){
        len=rf(850,1050);
        drop=rf(320,420);  /* 相机吸收高度，长下坡再陡一档 */
        y1=gen_y+drop;
        add_seg(CURVE,gen_end,gen_end+len,gen_y,y1,0,1);
        gen_end+=len; gen_slope=(y1-gen_y)/len; gen_y=y1; gen_flat=0;
        plan=2; last_down_end=gen_end;
        return;
    }
    if(plan==2){
        pick=(int)(rnd()%100u);
        if(pick<50){  /* 50% 长缓上坡 */
            len=rf(650,850); drop=rf(30,50);
            y1=gen_y-drop;
            add_seg(CURVE,gen_end,gen_end+len,gen_y,y1,0,1);
            gen_end+=len; gen_slope=(y1-gen_y)/len; gen_y=y1; gen_flat=0;
        }else if(pick<90 && gen_end-last_gap>150){
            add_gap(0, 1);  /* 长下坡后可以接深沟 */
        }else{
            add_roll(rf(180,260));
        }
        plan=0;
        return;
    }
    if(gen_flat>FLAT_LIMIT){  /* 起伏平地太久：强制接一段下坡 */
        len=rf(320,480); drop=rf(110,180);
        y1=gen_y+drop;
        add_seg(CURVE,gen_end,gen_end+len,gen_y,y1,0,1);
        gen_end+=len; gen_slope=(y1-gen_y)/len; gen_y=y1; gen_flat=0;
        return;
    }
    pick=(int)(rnd()%10u);
    if(pick<3){  /* 30% 普通陡下坡，长下坡之外仍持续加速 */
        len=rf(300,460); drop=rf(100,170);
        y1=gen_y+drop;
        add_seg(CURVE,gen_end,gen_end+len,gen_y,y1,0,1);
        gen_end+=len; gen_slope=(y1-gen_y)/len; gen_y=y1; gen_flat=0;
    }else if(pick<7){  /* 40% 长缓上坡 */
        len=rf(650,850); drop=rf(30,50);
        y1=gen_y-drop;
        add_seg(CURVE,gen_end,gen_end+len,gen_y,y1,0,1);
        gen_end+=len; gen_slope=(y1-gen_y)/len; gen_y=y1; gen_flat=0;
    }else if(pick<9){  /* 20% 深沟，可能接在任何地形后 */
        if(gen_end-last_gap>150) add_gap(0, 1);
        else add_roll(rf(180,260));
    }else{
        add_roll(rf(180,260));  /* 10% 起伏平地 */
    }
}

/* 固定样例 0..1500 保留 #7 的坡/跳台/断崖，之后继续用生成器延伸。 */
static void fixed_intro(void){
    rng=1u;  /* 固定样例之后的延伸也必须每次相同，不能沿用上一局随机数 */
    add_seg(FLAT,0,300,250,250,0,1);
    add_seg(SLOPE,300,700,250,350,0.25f,1);
    ramp_start=560; ramp_end=680; ramp_y=315; ramp_slope=-0.25f;
    add_seg(GAP,700,750,350,350,0,0);
    add_seg(SLOPE,750,1150,345,395,0.125f,1);
    add_seg(FLAT,1150,1500,395,395,0,1);
    gen_end=1500; gen_y=395; gen_slope=0; gen_flat=0;
    last_gap=750; last_down_end=gen_end;
}

/* 随机路线安全区 0..720，之后全部由生成器接上。 */
static void random_intro(unsigned seed){
    rng=seed;
    float length=rf(320,600);
    float drop=rf(45,125);
    add_seg(CURVE,0,length,250,250+drop,0,1);
    gen_end=length; gen_y=250+drop; gen_slope=0; gen_flat=0;
    last_gap=-10000; last_down_end=gen_end;
}

/* 主循环每帧调用：先回收身后，再保证前方至少 GEN_AHEAD。 */
void terrain_update(float distance, float speed){
    int guard=0;
    ensure();
    compact(distance);
    gen_speed=clampf(speed,MIN_SPEED,8.0f);
    while(gen_end<distance+GEN_AHEAD && guard<80){
        if(seg_count>=MAX_SEG-2) compact(distance);
        if(seg_count>=MAX_SEG-2) break;
        generate_segment();
        guard++;
    }
}

void terrain_init(unsigned seed){
    seg_count=item_count=coin_count=0;
    next_item_id=0; cur_seed=seed;
    ramp_start=ramp_end=ramp_y=ramp_slope=0;
    plan=0; gen_flat=0;
    last_gap=last_life=last_rock=last_down_end=-10000;
    if(seed) random_intro(seed); else fixed_intro();
    terrain_update(0,4.0f);  /* 首帧就有前方地形，不等玩家走到边缘 */
}

unsigned terrain_seed(void){ return cur_seed; }

/* 按最慢速度/滞空时间初筛；超限时调用方会缩窄沟。 */
int terrain_gap_is_passable(float width, float speed, float slope, float drop){
    float air=34.0f+drop*0.06f-slope*10.0f;
    if(air<30) air=30;
    return width>0 && speed>0 && width<=speed*air;
}

/* 查询雪面：直线段 y+slope*dx；曲线段 smoothstep 高度及其导数。 */
Ground ground_at(float distance){
    Seg *s;
    Ground g={0,0,0};
    ensure();
    s=&segs[find_seg(distance)];
    if(!s->ground){ g.y=s->y; return g; }
    g.has_ground=1;
    if(s->type==CURVE){
        float t=(distance-s->start)/(s->end-s->start);
        float u=t*t*(3-2*t);
        g.y=s->y+(s->y1-s->y)*u;
        g.slope=(s->y1-s->y)*6*t*(1-t)/(s->end-s->start);
    }else{
        g.y=s->y+(distance-s->start)*s->slope;
        g.slope=s->slope;
    }
    return g;
}

/* 固定样例木跳台；随机路线不使用，但保留给 #7 的起跳体验。 */
Ground ramp_at(float distance){
    Ground g={0,0,0};
    ensure();
    if(ramp_end>ramp_start && distance>=ramp_start && distance<ramp_end){
        g.has_ground=1;
        g.y=ramp_y+(distance-ramp_start)*ramp_slope;
        g.slope=ramp_slope;
    }
    return g;
}

/* 找当前窗口里最后一个 start<=distance 的段；256 段线性扫描足够。 */
static int find_seg(float distance){
    int i=0;
    while(i+1<seg_count && segs[i+1].start<=distance) i++;
    return i;
}

/* 首次查询可能在 terrain_init 前发生，自动补默认路线。 */
static void ensure(void){
    if(!seg_count) terrain_init(0);
}

/* 安全复活点：只选连续 100+ 的实地段，避开岩石，最多试 3 个候选。 */
float terrain_safe_distance(float from){
    int i,k;
    ensure();
    for(i=0;i<seg_count;i++){
        Seg *s=&segs[i];
        float d;
        if(!s->ground || s->type==GAP || s->type==DROP || s->end-s->start<100) continue;
        d=fmaxf(s->start+30,from+20);
        for(k=0;k<3;k++,d+=70)
            if(d+40<s->end && !rock_near(d)) return d;
    }
    /* 无敌期允许在较短雪面或障碍附近落脚。 */
    for(i=find_seg(from);i<seg_count;i++){
        float d=fmaxf(from+1,segs[i].start+1);
        if(segs[i].ground && d<segs[i].end) return d;
    }
    for(i=seg_count-1;i>=0;i--)
        if(segs[i].ground) return (segs[i].start+segs[i].end)*0.5f;
    return 0;
}

static int rock_near(float d){
    int i;
    for(i=0;i<item_count;i++)
        if(items[i].kind==ITEM_ROCK && items[i].distance>d-80 && items[i].distance<d+80) return 1;
    return 0;
}

const Pickup *terrain_pickups(int *count){
    ensure();
    if(count) *count=item_count;
    return items;
}

/* 本帧捡到备用命(bit0)/撞到石头(bit1)：一次性事件，供单局模块消费。 */
int terrain_collect_events(float d, float feet_y){
    int i,event=0;
    for(i=0;i<item_count;i++){
        if(items[i].distance<=d-18 || items[i].distance>=d+18) continue;
        if(items[i].y<=feet_y-80 || items[i].y>=feet_y+10) continue;
        if(items[i].kind==ITEM_LIFE){
            items[i].kind=0xFFu;  /* 立刻标记收取，避免同帧重复 */
            event|=PICKED_LIFE;
        }else if(items[i].kind==ITEM_ROCK && feet_y>items[i].y-5){
            event|=HIT_ROCK;             /* 石头保留，单局模块立即扣命/复活 */
        }
    }
    return event;
}

int terrain_collect_coins(float d, float feet_y){
    int i;
    for(i=0;i<item_count;i++) if(items[i].kind==ITEM_COIN &&
        items[i].distance>d-18 && items[i].distance<d+18 &&
        items[i].y>feet_y-70 && items[i].y<feet_y+10){
        items[i].kind=0xFFu; coin_count++;
    }
    return coin_count;
}

int terrain_coin_count(void){ return coin_count; }

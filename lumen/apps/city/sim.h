#ifndef LUMEN_CITY_SIM_H
#define LUMEN_CITY_SIM_H

enum { SIDE=10, CELLS=SIDE*SIDE, ROAD_GATE=4*SIDE, OLD_SIDE=8, OLD_CELLS=64,
       CASH_LIMIT=999999, MONTH_LIMIT=99999, SCENARIOS=3, TIERS=5 };
/* Old map IDs are retained so a parcel can move to the expanded grid intact. */
enum { EMPTY, ROAD, HOME, SHOP, PARK, FACTORY, POWER, CLINIC, REMOVE };
enum { LAND, WATER, FLOODPLAIN, BROWNFIELD };
enum { MEADOW, RIVER, INDUSTRIAL };
enum { LOW_TAX, MID_TAX, HIGH_TAX };
enum { PRIORITY_NEAREST, PRIORITY_HOMES, PRIORITY_JOBS };
enum { NO_EVENT, EVENT_GRID, EVENT_WEATHER, EVENT_CONTRACT, EVENT_HOUSING };
enum { NO_EFFECT, OUTAGE, FLOOD, HEAT, SMOG, HOUSING_BOOST };

static const int prices[]={0,12,65,90,50,115,155,140,0};
static const int rates[]={5,10,15};
static const int targets[SCENARIOS][TIERS]={{16,36,64,100,150},{16,34,60,95,140},{18,40,70,110,160}};
static const int grants[]={180,300,450,650,850};
static const int jobs_targets[]={0,12,24,42,64};
static const int loads[]={0,0,1,2,0,3,0,2};
static const int upkeep[]={0,1,0,0,2,0,8,7};
static const int upgrade_prices[]={0,0,110,135,80,160,210,165};

typedef struct {
    uint32_t version, month, cash;
    unsigned char tile[OLD_CELLS], people[OLD_CELLS];
} CityV1;
typedef struct {
    uint32_t version, month, cash;
    unsigned char tile[OLD_CELLS], people[OLD_CELLS];
    unsigned char taxes, stage, reserved[2];
    int32_t ledger_income,ledger_upkeep,ledger_grant;
} CityV2;

typedef struct {
    uint32_t month,cash;
    unsigned char tile[CELLS],people[CELLS],level[CELLS];
    unsigned char taxes,stage,priority,pending,effect,remaining,serial,last_event;
    int32_t ledger_income,ledger_upkeep,ledger_grant;
} City;
typedef struct {
    uint32_t version,active;
    City towns[SCENARIOS];
} Region;

typedef struct {
    unsigned char road[CELLS],powered[CELLS],parks[CELLS],clinics[CELLS],covered[CELLS],flooded[CELLS];
    unsigned char pollution[CELLS],jobs[CELLS],housing[CELLS];
    int residents,capacity,jobs_total,employed,shops,factories,power_supply,power_used,unpowered;
    int upkeep,income,balance,demand[3],flood_cost;
} Totals;

static int smaller(int a,int b){return a<b ? a : b;}
static int larger(int a,int b){return a>b ? a : b;}
static int distance(int a,int b){return abs(a/SIDE-b/SIDE)+abs(a%SIDE-b%SIDE);}

static int terrain_at(int scenario,int at) {
    int col=at%SIDE,row=at/SIDE;
    if(scenario==RIVER) {
        /* Crossable river with narrow banks. Starter parcels stay dry. */
        static const int bank[SIDE]={6,6,6,7,7,7,6,6,5,5};
        if(col==bank[row])return WATER;
        if(abs(col-bank[row])==1)return FLOODPLAIN;
    }
    if(scenario==INDUSTRIAL && col>=5 && row>=2 && row<=7 && (col+row)%4!=0)
        return BROWNFIELD;
    return LAND;
}
static int build_cost(int scenario,int at,int type) {
    if(type==ROAD && terrain_at(scenario,at)==WATER)return 44;
    if(type==FACTORY && terrain_at(scenario,at)==BROWNFIELD)return prices[FACTORY]-30;
    return prices[type];
}
static int upgrade_cost(const City *s,int at) {
    return upgrade_prices[s->tile[at]]*(s->level[at]==2 ? 2 : 1);
}
static int upgrade_stage(int level){return level==1 ? 1 : 3;}

static City city_new(int scenario) {
    City s={.month=1,.cash=scenario==RIVER ? 1080 : scenario==INDUSTRIAL ? 840 : 920,.taxes=MID_TAX};
    s.tile[ROAD_GATE]=s.tile[ROAD_GATE+1]=s.tile[ROAD_GATE+2]=ROAD;
    s.tile[ROAD_GATE+SIDE+1]=HOME;
    s.people[ROAD_GATE+SIDE+1]=4;
    s.level[ROAD_GATE]=s.level[ROAD_GATE+1]=s.level[ROAD_GATE+2]=s.level[ROAD_GATE+SIDE+1]=1;
    return s;
}
static Region region_new(void) {
    Region r={.version=3};
    for(int i=0;i<SCENARIOS;i++)r.towns[i]=city_new(i);
    return r;
}
static int city_valid(const City *s,int scenario) {
    if(!s->month || s->month>MONTH_LIMIT || s->cash>CASH_LIMIT || s->tile[ROAD_GATE]!=ROAD ||
       s->taxes>HIGH_TAX || s->stage>TIERS || s->priority>PRIORITY_JOBS || s->pending>EVENT_HOUSING ||
       s->effect>HOUSING_BOOST || s->remaining>3 || s->last_event>EVENT_HOUSING ||
       s->ledger_income<0 || s->ledger_income>30000 || s->ledger_upkeep<0 || s->ledger_upkeep>CELLS*50 ||
       s->ledger_grant<0 || s->ledger_grant>850)return 0;
    for(int i=0;i<CELLS;i++) {
        int type=s->tile[i];
        if(type>CLINIC || s->people[i]>(type==HOME ? 31 : 0) ||
           s->level[i]>(type==EMPTY ? 0 : type==ROAD ? 1 : 3) || (!s->level[i] && type) ||
           (terrain_at(scenario,i)==WATER && type!=EMPTY && type!=ROAD))return 0;
    }
    return 1;
}
static int region_valid(const Region *region) {
    if(region->version!=3 || region->active>=SCENARIOS)return 0;
    for(int i=0;i<SCENARIOS;i++)if(!city_valid(&region->towns[i],i))return 0;
    return 1;
}
static int import_grid(City *to,int version,uint32_t month,uint32_t cash,
                       const unsigned char *tile,const unsigned char *people) {
    if(!month || month>MONTH_LIMIT || cash>CASH_LIMIT || tile[4*OLD_SIDE]!=ROAD)return 0;
    City copy={.month=month,.cash=cash,.taxes=MID_TAX};
    for(int i=0;i<OLD_CELLS;i++) {
        int d=(i/OLD_SIDE)*SIDE+i%OLD_SIDE, type=tile[i];
        if(type>(version==1 ? PARK : CLINIC) || people[i]>(type==HOME ? (version==1 ? 8 : 12) : 0))
            return 0;
        copy.tile[d]=(unsigned char)type;
        copy.people[d]=people[i];
        copy.level[d]=type!=EMPTY;
    }
    *to=copy;
    return 1;
}
static int city_import(City *to,const CityV1 *from) {
    return from->version==1 &&
        import_grid(to,1,from->month,from->cash,from->tile,from->people);
}
static int city_import2(City *to,const CityV2 *from) {
    if(from->version!=2 || from->taxes>HIGH_TAX || from->stage>3 ||
       from->ledger_income<0 || from->ledger_income>12000 || from->ledger_upkeep<0 ||
       from->ledger_upkeep>OLD_CELLS*8 || from->ledger_grant<0 || from->ledger_grant>450 ||
       !import_grid(to,2,from->month,from->cash,from->tile,from->people))
        return 0;
    to->taxes=from->taxes;
    to->stage=from->stage;
    to->ledger_income=from->ledger_income;
    to->ledger_upkeep=from->ledger_upkeep;
    to->ledger_grant=from->ledger_grant;
    return 1;
}

static int neighbor(int i,int direction) {
    switch(direction) {
    case 0:return i>=SIDE ? i-SIDE : -1;
    case 1:return i%SIDE<SIDE-1 ? i+1 : -1;
    case 2:return i<CELLS-SIDE ? i+SIDE : -1;
    default:return i%SIDE>0 ? i-1 : -1;
    }
}
static int grid_load(const City *s,int at) {
    int type=s->tile[at];
    return loads[type] ? loads[type]+s->level[at]-1 : 0;
}
static int plant_output(const City *s,int at){return 18+12*(s->level[at]-1);}
static int service_radius(const City *s,int at,int base){return base+(s->level[at]>1);}
static int tile_upkeep(const City *s,int scenario,int at) {
    int type=s->tile[at];
    if(type==ROAD && terrain_at(scenario,at)==WATER)return 3;
    return upkeep[type]+(s->level[at]>1 ? (s->level[at]-1)*(upkeep[type] ? 3 : 1) : 0);
}
static int priority_group(const City *s,int type) {
    if(s->priority==PRIORITY_HOMES)return type==HOME || type==CLINIC ? 0 : 1;
    if(s->priority==PRIORITY_JOBS)return type==SHOP || type==FACTORY ? 0 : 1;
    return 0;
}

static Totals measure(const City *s,int scenario) {
    Totals t={.power_supply=6};
    int q[CELLS],read=0,end=0;
    t.road[ROAD_GATE]=1;q[end++]=ROAD_GATE;
    while(read<end) {
        int i=q[read++];
        for(int d=0;d<4;d++) {
            int n=neighbor(i,d);
            if(n<0 || t.road[n])continue;
            t.road[n]=1;
            if(s->tile[n]==ROAD)q[end++]=n;
        }
    }
    for(int i=0;i<CELLS;i++) {
        const int terrain=terrain_at(scenario,i);
        t.flooded[i]=s->effect==FLOOD && terrain==FLOODPLAIN;
        if(t.flooded[i] && s->tile[i]!=EMPTY && s->tile[i]!=ROAD)t.flood_cost+=3;
        t.upkeep+=tile_upkeep(s,scenario,i);
        t.residents+=s->people[i];
        t.covered[i]=distance(i,ROAD_GATE)<=3;
        if(terrain==BROWNFIELD)t.pollution[i]=1;
    }
    for(int i=0;i<CELLS;i++)if(s->tile[i]==POWER && t.road[i] && !t.flooded[i]) {
        t.power_supply+=plant_output(s,i);
        for(int j=0;j<CELLS;j++)t.covered[j]|=distance(i,j)<=service_radius(s,i,3);
    }
    if(s->effect==OUTAGE)t.power_supply=larger(2,t.power_supply-8);
    if(s->effect==HEAT)t.power_supply=larger(2,t.power_supply-5);
    t.upkeep+=t.flood_cost;
    for(int group=0;group<=1;group++)for(int ring=0;ring<=2*(SIDE-1);ring++)for(int i=0;i<CELLS;i++) {
        int type=s->tile[i],load=grid_load(s,i);
        if(!load || distance(i,ROAD_GATE)!=ring || priority_group(s,type)!=group)continue;
        if(t.road[i] && t.covered[i] && !t.flooded[i] && t.power_used+load<=t.power_supply) {
            t.powered[i]=1;t.power_used+=load;
        } else t.unpowered++;
    }
    int workforce=(2*t.residents+2)/3,factory_jobs=0,shop_jobs=0;
    for(int i=0;i<CELLS;i++) {
        int level=s->level[i];
        if(s->tile[i]==PARK && t.road[i] && !t.flooded[i])
            for(int j=0;j<CELLS;j++)t.parks[j]|=distance(i,j)<=service_radius(s,i,2);
        if(s->tile[i]==CLINIC && t.powered[i])
            for(int j=0;j<CELLS;j++)t.clinics[j]|=distance(i,j)<=service_radius(s,i,3);
        if(s->tile[i]==FACTORY && t.powered[i]) {
            t.jobs[i]=(unsigned char)(12+(level-1)*7+(terrain_at(scenario,i)==BROWNFIELD ? 3 : 0));
            factory_jobs+=t.jobs[i];t.factories++;
            int radius=2+(s->effect==SMOG);
            for(int j=0;j<CELLS;j++)if(distance(i,j)<=radius)t.pollution[j]++;
        }
        if(s->tile[i]==SHOP && t.powered[i]) {
            t.jobs[i]=(unsigned char)smaller(8+(level-1)*6,3+t.residents/6);
            shop_jobs+=t.jobs[i];t.shops++;
        }
    }
    for(int i=0;i<CELLS;i++)if(s->tile[i]==HOME && t.powered[i]) {
        int cap=8+8*(s->level[i]-1)+2*t.parks[i]+2*t.clinics[i]-(t.pollution[i]>t.parks[i] ? 3 : 0);
        t.housing[i]=(unsigned char)cap;
        t.capacity+=cap;
    }
    t.jobs_total=shop_jobs+factory_jobs;
    t.employed=smaller(workforce,t.jobs_total);
    int workers_factory=t.jobs_total ? t.employed*factory_jobs/t.jobs_total : 0;
    int workers_shops=t.employed-workers_factory;
    t.income=12+(rates[s->taxes]*(2*t.residents+4*workers_shops+6*workers_factory)+9)/10;
    t.balance=t.income-t.upkeep;
    t.demand[0]=larger(0,8+3*t.jobs_total/2-t.capacity);
    t.demand[1]=larger(0,t.residents/8+1-t.shops);
    t.demand[2]=larger(0,(workforce-t.employed+5)/6);
    return t;
}

static int event_price(int event,int scenario) {
    switch(event) {
    case EVENT_GRID:return 105;
    case EVENT_WEATHER:return scenario==RIVER ? 135 : 90;
    case EVENT_HOUSING:return 120;
    default:return 0;
    }
}
static int city_resolve(City *s,int scenario,int choice) {
    int event=s->pending;
    if(!event || (choice!=0 && choice!=1))return 0;
    int cost=event_price(event,scenario);
    if(choice==0 && s->cash<(uint32_t)cost)return 0;
    s->last_event=s->pending;s->pending=0;
    if(choice==0)s->cash-=(uint32_t)cost;
    if(event==EVENT_CONTRACT) {
        s->cash=(uint32_t)smaller(CASH_LIMIT,(int)s->cash+(choice==0 ? 70 : 235));
        if(choice==1){s->effect=SMOG;s->remaining=3;}
    } else if(event==EVENT_HOUSING) {
        if(choice==0){s->effect=HOUSING_BOOST;s->remaining=3;}
    } else if(choice==1) {
        s->effect=event==EVENT_GRID ? OUTAGE : scenario==RIVER ? FLOOD : HEAT;
        s->remaining=event==EVENT_WEATHER && scenario==RIVER ? 3 : 2;
    }
    return 1;
}

static int city_advance(City *s,int scenario,Totals *ledger) {
    if(s->pending || s->month==MONTH_LIMIT)return 0;
    Totals before=measure(s,scenario);
    int target=8+3*before.jobs_total/2;
    int residents=before.residents;
    for(int i=0;i<CELLS;i++)if(s->tile[i]==HOME && s->people[i]>before.housing[i]) {
        int move=before.flooded[i] ? smaller(2,s->people[i]) : 1;
        s->people[i]-=(unsigned char)move;residents-=move;
    }
    if(residents>target) {
        for(int n=0;n<CELLS && residents>target;n++) {
            int i=(n+s->month)%CELLS;
            if(s->people[i] && s->people[i]<=before.housing[i]){s->people[i]--;residents--;}
        }
    }
    for(int pass=0;pass<4 && residents<target;pass++)for(int n=0;n<CELLS && residents<target;n++) {
        int i=(n+s->month)%CELLS;
        int growth=2+before.parks[i]+before.clinics[i]-(s->taxes==HIGH_TAX ? 1 : 0)+
                   (s->taxes==LOW_TAX ? 1 : 0)-(before.pollution[i]>before.parks[i] ? 1 : 0)+
                   (s->effect==HOUSING_BOOST);
        if(s->people[i]<before.housing[i] && pass<larger(1,growth)) {
            s->people[i]++;residents++;
        }
    }
    *ledger=measure(s,scenario);
    int grant=0,stage=s->stage;
    if(stage<TIERS && residents>=targets[scenario][stage] && ledger->balance>=0 &&
       ledger->employed>=jobs_targets[stage] && (stage<2 || ledger->unpowered==0))
        grant=grants[s->stage++];
    s->ledger_income=ledger->income;
    s->ledger_upkeep=ledger->upkeep;
    s->ledger_grant=grant;
    s->cash=(uint32_t)smaller(CASH_LIMIT,larger(0,(int)s->cash+ledger->balance+grant));
    if(s->remaining && --s->remaining==0)s->effect=NO_EFFECT;
    s->month++;
    /* Decisions are deterministic, persistent and block the next month until
       answered. They appear first in month four, then every five months. */
    if((s->month+1)%5==0) {
        const unsigned char schedule[]={EVENT_GRID,EVENT_CONTRACT,EVENT_WEATHER,EVENT_HOUSING};
        s->pending=schedule[(s->serial+scenario*2)%4];
        s->serial=(unsigned char)((s->serial+1)%4);
    }
    return grant;
}
#endif

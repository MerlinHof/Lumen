#ifndef LUMEN_CITY_SIM_H
#define LUMEN_CITY_SIM_H

enum { SIDE=8, CELLS=SIDE*SIDE, ROAD_GATE=4*SIDE, CASH_LIMIT=999999, MONTH_LIMIT=99999 };
/* Old map IDs are retained so a v1 parcel can be copied without conversion. */
enum { EMPTY, ROAD, HOME, SHOP, PARK, FACTORY, POWER, CLINIC, REMOVE };
enum { LOW_TAX, MID_TAX, HIGH_TAX };
static const int prices[]={0,12,65,90,50,115,155,140,0};
static const int rates[]={5,10,15};
static const int targets[]={16,36,64};
static const int grants[]={180,300,450};
static const int loads[]={0,0,1,2,0,3,0,2};
static const int upkeep[]={0,1,0,0,2,0,8,7};

typedef struct {
    uint32_t version, month, cash;
    unsigned char tile[CELLS], people[CELLS];
} CityV1;

typedef struct {
    uint32_t version, month, cash;
    unsigned char tile[CELLS], people[CELLS];
    unsigned char taxes, stage, reserved[2];
    int32_t ledger_income,ledger_upkeep,ledger_grant;
} City;

typedef struct {
    unsigned char road[CELLS], powered[CELLS], parks[CELLS], clinics[CELLS];
    unsigned char pollution[CELLS], jobs[CELLS], housing[CELLS];
    int residents, capacity, jobs_total, employed, shops, factories, power_supply, power_used, unpowered;
    int upkeep, income, balance, demand[3];
} Totals;

static City city_new(void) {
    City s={.version=2,.month=1,.cash=920,.taxes=MID_TAX};
    s.tile[ROAD_GATE]=s.tile[ROAD_GATE+1]=s.tile[ROAD_GATE+2]=ROAD;
    s.tile[ROAD_GATE+SIDE+1]=HOME;
    s.people[ROAD_GATE+SIDE+1]=4;
    return s;
}

static int city_valid(const City *s) {
    if(s->version!=2 || !s->month || s->month>MONTH_LIMIT || s->cash>CASH_LIMIT ||
       s->tile[ROAD_GATE]!=ROAD || s->taxes>HIGH_TAX || s->stage>3 ||
       s->ledger_income<0 || s->ledger_income>12000 || s->ledger_upkeep<0 || s->ledger_upkeep>CELLS*8 ||
       s->ledger_grant<0 || s->ledger_grant>450)return 0;
    for(int i=0;i<CELLS;i++)
        if(s->tile[i]>CLINIC || s->people[i]>(s->tile[i]==HOME ? 12 : 0))return 0;
    return 1;
}

static int city_import(City *to,const CityV1 *from) {
    if(from->version!=1 || !from->month || from->month>MONTH_LIMIT ||
       from->cash>CASH_LIMIT || from->tile[ROAD_GATE]!=ROAD)return 0;
    for(int i=0;i<CELLS;i++)
        if(from->tile[i]>PARK || from->people[i]>(from->tile[i]==HOME ? 8 : 0))return 0;
    City copy={.version=2,.month=from->month,.cash=from->cash,.taxes=MID_TAX};
    memcpy(copy.tile,from->tile,CELLS);
    memcpy(copy.people,from->people,CELLS);
    *to=copy;
    return 1;
}

static int smaller(int a,int b){return a<b ? a : b;}
static int larger(int a,int b){return a>b ? a : b;}
static int distance(int a,int b){return abs(a/SIDE-b/SIDE)+abs(a%SIDE-b%SIDE);}

static int neighbor(int i,int direction) {
    switch(direction) {
    case 0:return i>=SIDE ? i-SIDE : -1;
    case 1:return i%SIDE<SIDE-1 ? i+1 : -1;
    case 2:return i<CELLS-SIDE ? i+SIDE : -1;
    default:return i%SIDE>0 ? i-1 : -1;
    }
}

static Totals measure(const City *s) {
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
        t.upkeep+=upkeep[s->tile[i]];
        t.residents+=s->people[i];
        if(s->tile[i]==POWER && t.road[i])t.power_supply+=18;
    }
    /* Spend grid capacity nearest the gate first. Out-of-range loads do not
       consume power. Connected stations extend the same municipal grid. */
    for(int ring=0;ring<=2*(SIDE-1);ring++)for(int i=0;i<CELLS;i++) {
        int type=s->tile[i],load=loads[type];
        if(!load || distance(i,ROAD_GATE)!=ring)continue;
        int covered=ring<=3;
        for(int j=0;!covered && j<CELLS;j++)
            covered=s->tile[j]==POWER && t.road[j] && distance(i,j)<=3;
        if(t.road[i] && covered && t.power_used+load<=t.power_supply) {
            t.powered[i]=1;
            t.power_used+=load;
        } else t.unpowered++;
    }
    int workforce=(2*t.residents+2)/3, factory_jobs=0, shop_jobs=0;
    for(int i=0;i<CELLS;i++) {
        if(s->tile[i]==PARK && t.road[i])
            for(int j=0;j<CELLS;j++)t.parks[j]|=distance(i,j)<=2;
        if(s->tile[i]==CLINIC && t.powered[i])
            for(int j=0;j<CELLS;j++)t.clinics[j]|=distance(i,j)<=3;
        if(s->tile[i]==FACTORY && t.powered[i]) {
            t.jobs[i]=12;factory_jobs+=12;t.factories++;
            for(int j=0;j<CELLS;j++)if(distance(i,j)<=2)t.pollution[j]++;
        }
        if(s->tile[i]==SHOP && t.powered[i]) {
            t.jobs[i]=(unsigned char)smaller(8,3+t.residents/6);
            shop_jobs+=t.jobs[i];t.shops++;
        }
    }
    for(int i=0;i<CELLS;i++)if(s->tile[i]==HOME && t.powered[i]) {
        int cap=8+2*t.parks[i]+2*t.clinics[i]-(t.pollution[i]>t.parks[i] ? 3 : 0);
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

static int city_advance(City *s,Totals *ledger) {
    Totals before=measure(s);
    int target=8+3*before.jobs_total/2;
    int residents=before.residents;
    for(int i=0;i<CELLS;i++)if(s->tile[i]==HOME) {
        if(s->people[i]>before.housing[i]){s->people[i]--;residents--;}
    }
    if(residents>target) {
        for(int n=0;n<CELLS && residents>target;n++) {
            int i=(n+s->month)%CELLS;
            if(s->people[i] && s->people[i]<=before.housing[i]){s->people[i]--;residents--;}
        }
    }
    /* Rotate the first district each month; no persistent spatial advantage. */
    for(int pass=0;pass<3 && residents<target;pass++)for(int n=0;n<CELLS && residents<target;n++) {
        int i=(n+s->month)%CELLS;
        int growth=2+before.parks[i]+before.clinics[i]-(s->taxes==HIGH_TAX ? 1 : 0)+
                   (s->taxes==LOW_TAX ? 1 : 0)-(before.pollution[i]>before.parks[i] ? 1 : 0);
        if(s->people[i]<before.housing[i] && pass<larger(1,growth)) {
            s->people[i]++;residents++;
        }
    }
    *ledger=measure(s);
    int grant=0;
    if(s->stage<3 && residents>=targets[s->stage] && ledger->balance>=0 &&
       (s->stage<1 || ledger->employed>=12) && (s->stage<2 || (ledger->employed>=24 && ledger->unpowered==0))) {
        grant=grants[s->stage++];
    }
    s->ledger_income=ledger->income;
    s->ledger_upkeep=ledger->upkeep;
    s->ledger_grant=grant;
    s->cash=(uint32_t)smaller(CASH_LIMIT,larger(0,(int)s->cash+ledger->balance+grant));
    if(s->month<MONTH_LIMIT)s->month++;
    return grant;
}
#endif

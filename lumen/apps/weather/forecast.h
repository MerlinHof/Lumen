/* Open-Meteo data and cache belong to this package. */
#include "lumen_http.h"
#include <math.h>

typedef struct {char date[64];int code,high,low,rain;} WeatherDay;
typedef struct {
    char city[256],place[256],stamp[64],rise[64],set[64];
    int temp,feel,wind,code,is_day,light;
    WeatherDay days[5];
} Forecast;
static Forecast forecast;
static WireObject weather_json;

static double weather_number(const char *value) {
    if(!value || (*value!='-' && !wire_digit(*value)))return NAN;
    char *end;
    double number=strtod(value,&end);
    return end!=value && isfinite(number) ? number : NAN;
}
static int weather_integer(const char *value) {
    double number=weather_number(value);
    return isfinite(number) && fabs(number)<10000 ? (int)lround(number) : 0;
}
static const char *weather_value(const char *key) {
    const WireField *field=wire_object_get(&weather_json,key);
    return field ? field->value : NULL;
}
static const char *weather_item(const char *array,int index) {
    if(!array || *array!='[')return NULL;
    const char *at=wire_skip_space(array+1);
    for(int i=0;i<index;i++) {
        at=wire_value(at,0);
        if(!at || *(at=wire_skip_space(at))!=',')return NULL;
        at=wire_skip_space(at+1);
    }
    return *at==']' ? NULL : at;
}
static int weather_object(const char *at,char *object,size_t capacity) {
    if(!at || *at!='{')return 0;
    const char *end=wire_value(at,0);
    if(!end || (size_t)(end-at)>=capacity)return 0;
    memcpy(object,at,(size_t)(end-at));
    object[end-at]=0;
    return wire_read_object(&weather_json,object);
}
static int geocoding(const char *json,Forecast *out,double *latitude,double *longitude) {
    char object[8192];
    if(!wire_read_object(&weather_json,json) || !weather_object(weather_item(weather_value("results"),0),object,sizeof(object)))return 0;
    *latitude=weather_number(weather_value("latitude"));
    *longitude=weather_number(weather_value("longitude"));
    wire_field_string(wire_object_get(&weather_json,"name"),out->place,sizeof(out->place));
    return isfinite(*latitude) && fabs(*latitude)<=90 && isfinite(*longitude) && fabs(*longitude)<=180;
}
static int decode_forecast(const char *json,Forecast *out) {
    char object[8192];
    if(!wire_read_object(&weather_json,json))return 0;
    const char *current=weather_value("current"),*daily=weather_value("daily");
    if(!weather_object(current,object,sizeof(object)))return 0;
    double temp=weather_number(weather_value("temperature_2m"));
    double code=weather_number(weather_value("weather_code"));
    if(!(temp>=-100 && temp<=100) || !(code>=0 && code<=99) || round(code)!=code)return 0;
    out->temp=(int)lround(temp);
    out->feel=weather_integer(weather_value("apparent_temperature"));
    out->wind=weather_integer(weather_value("wind_speed_10m"));
    out->code=(int)code;
    out->is_day=weather_integer(weather_value("is_day"));
    wire_field_string(wire_object_get(&weather_json,"time"),out->stamp,sizeof(out->stamp));
    if(!weather_object(daily,object,sizeof(object)))return 0;
    const char *rise=weather_item(weather_value("sunrise"),0),*set=weather_item(weather_value("sunset"),0);
    if(rise)wire_string(rise,out->rise,sizeof(out->rise));
    if(set)wire_string(set,out->set,sizeof(out->set));
    double light=weather_number(weather_item(weather_value("daylight_duration"),0));
    out->light=isfinite(light) && light>=0 && light<=86400 ? (int)light : 0;
    for(int i=0;i<5;i++) {
        WeatherDay *day=&out->days[i];
        const char *date=weather_item(weather_value("time"),i);
        if(date)wire_string(date,day->date,sizeof(day->date));
        day->code=weather_integer(weather_item(weather_value("weather_code"),i));
        day->high=weather_integer(weather_item(weather_value("temperature_2m_max"),i));
        day->low=weather_integer(weather_item(weather_value("temperature_2m_min"),i));
        day->rain=weather_integer(weather_item(weather_value("precipitation_probability_max"),i));
    }
    return *out->days[0].date!=0;
}
enum { WEATHER_CURRENT_TTL=15*60, WEATHER_MAX_STALE=2*60*60 };
static int weather_city_read(int legacy_only,char out[256]) {
    size_t n=0;
    int ok=!legacy_only && lumen_storage_read("city.txt",out,255,&n);
    if(!ok)ok=lumen_legacy_read("weather-city.txt",out,255,&n);
    if(!ok || !n || memchr(out,0,n))return 0;
    while(n && (out[n-1]=='\r' || out[n-1]=='\n'))n--;
    out[n]=0;
    return n>0;
}
static long forecast_age(void) {
    const char *state=getenv(*forecast.city ? "LUMEN_APP_DATA" : "LUMEN_LEGACY_DATA");
    const char *file=*forecast.city ? "forecast-v1.bin" : "weather.json";
    if(!state || !*state)return -1;
    char name[256];
    int dir=lumen_storage_parent_at(state,file,0,name);
    if(dir<0)return -1;
    struct stat info;
    int ok=fstatat(dir,name,&info,AT_SYMLINK_NOFOLLOW)==0 && S_ISREG(info.st_mode);
    close(dir);
    time_t now=time(NULL);
    if(!ok || now<=0 || info.st_mtime<=0 || info.st_mtime>now)return -1;
    return (long)(now-info.st_mtime);
}
static int load_forecast(void) {
    Forecast cached;
    if(app_state_load("forecast-v1.bin",&cached,sizeof(cached)) &&
       memchr(cached.city,0,sizeof(cached.city)) && !strcmp(city,cached.city)) {
        cached.place[sizeof(cached.place)-1]=0;
        cached.stamp[sizeof(cached.stamp)-1]=0;
        cached.rise[sizeof(cached.rise)-1]=0;
        cached.set[sizeof(cached.set)-1]=0;
        for(int i=0;i<5;i++)cached.days[i].date[sizeof(cached.days[i].date)-1]=0;
        forecast=cached;
        return 1;
    }
    // Legacy storage has no location in the forecast itself. Do not mix
    // forecasts from a former location with the selected city.
    char legacy_city[256];
    if(weather_city_read(1,legacy_city)) {
        if(strcmp(city,legacy_city))return 0;
    } else {
        /* Old installs with no location file used the original default. */
        size_t configured=0;
        if(strcmp(city,"Rosenheim") || lumen_storage_read("city.txt",legacy_city,255,&configured))return 0;
    }
    static char legacy[100001];
    size_t n;
    if(!lumen_legacy_read("weather.json",legacy,sizeof(legacy)-1,&n))return 0;
    legacy[n]=0;
    Forecast old={0};
    if(!decode_forecast(legacy,&old))return 0;
    if(lumen_legacy_read("weather-place.json",legacy,sizeof(legacy)-1,&n)) {
        double lat,lon;
        legacy[n]=0;
        geocoding(legacy,&old,&lat,&lon);
    }
    forecast=old;
    return 1;
}
static int refresh_forecast(const char *data) {
    if(!*data || strlen(data)>=sizeof(forecast.city))return 0;
    static char body[100001];
    char url[1024],escaped[sizeof(forecast.city)*3];
    if(!lumen_url_encode(data,escaped,sizeof(escaped)))return 0;
    const char *language=lumen_language==1 ? "en" : lumen_language==2 ? "fr" : "de";
    snprintf(url,sizeof(url),"https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=%s&format=json",escaped,language);
    double latitude,longitude;
    Forecast result={0};
    snprintf(result.city,sizeof(result.city),"%s",data);
    int ok=lumen_https_get(url,body,sizeof(body)) && geocoding(body,&result,&latitude,&longitude);
    if(ok) {
        snprintf(url,sizeof(url),
            "https://api.open-meteo.com/v1/forecast?latitude=%.5f&longitude=%.5f"
            "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,is_day"
            "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,daylight_duration,precipitation_probability_max"
            "&timezone=auto&forecast_days=5",latitude,longitude);
        ok=lumen_https_get(url,body,sizeof(body)) && decode_forecast(body,&result);
        if(ok && !app_state_save("forecast-v1.bin",&result,sizeof(result)))ok=2;
    }
    if(ok)forecast=result;
    return ok;
}
static void forecast_operation(const char *operation,const char *data) {
    if(!strcmp(operation,"refresh_forecast")) {
        lumen_app_service_result(refresh_forecast(data)==1,"");
        return;
    }
    if(strcmp(operation,"current") || *data) {
        lumen_app_service_result(0,"");
        return;
    }
    char selected[256];
    if(weather_city_read(0,selected))snprintf(city,sizeof(city),"%s",selected);
    int available=load_forecast();
    long age=available ? forecast_age() : -1;
    if(age<0 || age>=WEATHER_CURRENT_TTL) {
        if(refresh_forecast(city)){available=1;age=0;}
    }
    if(!available || age<0 || age>WEATHER_MAX_STALE ||
       forecast.temp < -100 || forecast.temp>100 || forecast.code<0 || forecast.code>99) {
        lumen_app_service_result(0,"");
        return;
    }
    long refresh_after=age<WEATHER_CURRENT_TTL ? WEATHER_CURRENT_TTL-age : WEATHER_CURRENT_TTL;
    char reply[160];
    snprintf(reply,sizeof(reply),
        "{\"temperature\":\"%d °C\",\"condition\":%d,\"is_day\":%d,\"icon\":%d,\"age_seconds\":%ld,\"refresh_after_seconds\":%ld}",
        forecast.temp,forecast.code,!!forecast.is_day,lumen_weather_icon(forecast.code,!!forecast.is_day),
        age,refresh_after);
    lumen_app_service_result(1,reply);
}

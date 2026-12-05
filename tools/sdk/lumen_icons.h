#ifndef LUMEN_ICONS_H
#define LUMEN_ICONS_H
enum {
    IC_HOME,
    IC_PLUS,
    IC_BACK,
    IC_SEARCH,
    IC_STORE,
    IC_SETTINGS,
    IC_CONNECT,
    IC_POWER,
    IC_PREV,
    IC_NEXT,
    IC_BOOK,
    IC_TYPE,
    IC_CONTENTS,
    IC_MORE,
    IC_GRID,
    IC_DELETE,
    IC_DONE,
    IC_SPACE,
    IC_SHIFT,
    IC_TRASH,
    IC_UP,
    IC_DOWN,
    IC_ROTATE,
    IC_RESTART,
    IC_FLAG,
    IC_CLOSE,
    IC_HISTORY,
    IC_UNDO,
    IC_CLOCK,
    IC_ENTER,
    IC_GRAPH,
    IC_FOLDER,
    IC_MOVE,
    IC_MARKDOWN,
    IC_FULLSCREEN,
    IC_DEVICES,
    IC_ROTATE_PHOTO,
    IC_FIT,
    IC_REBOOT,
    IC_SHUTDOWN,
    IC_EDIT,
    IC_LOCK,
    IC_FOLDER_PLUS,
    IC_NOTE_PLUS,
    IC_TODAY,
    IC_NOTE,
    IC_PIN,
    IC_PERCENT,
    IC_DIGITAL,
    IC_GLOBE,
    IC_ALIGN,
    IC_BARS,
    IC_CHAT,
    IC_SEND,
    IC_FLAG_FILLED,
    IC_DISH,
    IC_MORE_VERTICAL,
    IC_BOOKMARK,
    IC_WIFI,
    IC_COPY,
    IC_PASTE,
    IC_SPARKLE,
    IC_HIGHLIGHT,
    IC_AIRPLANE,
    IC_MOON,
    IC_BLUETOOTH,
    IC_BRIGHTNESS,
    IC_DICTIONARY,
    IC_CONTEXT,
    IC_BATTERY,
    IC_WEB,
    IC_REFRESH_SCREEN,
    IC_WEATHER_SUN,
    IC_WEATHER_CLOUD,
    IC_WEATHER_PARTLY,
    IC_WEATHER_RAIN,
    IC_WEATHER_SNOW,
    IC_WEATHER_STORM,
    IC_WEATHER_FOG,
    IC_LAST = IC_WEATHER_FOG
};

/* WMO weather interpretation for apps which own meteorological data.
 * A consumer should display the returned semantic symbol, not map WMO itself. */
static inline int lumen_weather_icon(int condition,int is_day) {
    if(condition==0)return is_day ? IC_WEATHER_SUN : IC_MOON;
    if(condition==1 || condition==2)return is_day ? IC_WEATHER_PARTLY : IC_WEATHER_CLOUD;
    if(condition==3)return IC_WEATHER_CLOUD;
    if(condition==45 || condition==48)return IC_WEATHER_FOG;
    if(condition==71 || condition==73 || condition==75 || condition==77 ||
       condition==85 || condition==86)return IC_WEATHER_SNOW;
    if(condition>=95)return IC_WEATHER_STORM;
    if(condition>=51)return IC_WEATHER_RAIN;
    return IC_WEATHER_CLOUD;
}
#endif

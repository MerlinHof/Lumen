#include "../../lumen/system/power_button.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    PowerButton button={0};
    int wake;
    assert(power_button_key(&button,0,50,50)==POWER_KEY_NONE);
    assert(power_button_key(&button,1,100,100)==POWER_KEY_DOWN);
    assert(power_button_key(&button,1,130,130)==POWER_KEY_NONE);
    assert(power_button_key(&button,2,170,170)==POWER_KEY_NONE);
    assert(power_button_observe(&button,POWER_ASLEEP,180,&wake)==POWER_UNKNOWN && !wake);
    assert(power_button_key(&button,0,200,200)==POWER_KEY_SHORT_UP);
    assert(power_button_observe(&button,POWER_UNKNOWN,201,&wake)==POWER_ASLEEP && !wake);
    assert(power_button_key(&button,0,202,202)==POWER_KEY_NONE);
    assert(power_button_observe(&button,POWER_AWAKE,300,&wake)==POWER_AWAKE && !wake);

    /* A delayed EV_KEY release must not become a timer-driven long press. */
    assert(power_button_key(&button,1,1000,1860)==POWER_KEY_DOWN);
    assert(power_button_key(&button,0,1050,1920)==POWER_KEY_SHORT_UP);
    assert(power_button_tick(&button,1920)==POWER_KEY_NONE);

    assert(power_button_key(&button,1,2000,2000)==POWER_KEY_DOWN);
    assert(power_button_tick(&button,2899)==POWER_KEY_NONE);
    assert(power_button_observe(&button,POWER_ASLEEP,2899,&wake)==POWER_UNKNOWN && !wake);
    assert(power_button_tick(&button,2900)==POWER_KEY_LONG);
    assert(power_button_tick(&button,2910)==POWER_KEY_NONE);
    assert(power_button_observe(&button,POWER_UNKNOWN,2910,&wake)==POWER_UNKNOWN && wake);
    assert(power_button_key(&button,0,3000,3000)==POWER_KEY_LONG_UP);
    assert(power_button_key(&button,0,3010,3010)==POWER_KEY_NONE);
    assert(power_button_observe(&button,POWER_ASLEEP,3010,&wake)==POWER_UNKNOWN && !wake);
    assert(power_button_observe(&button,POWER_ASLEEP,3310,&wake)==POWER_UNKNOWN && wake);
    assert(power_button_observe(&button,POWER_ASLEEP,4100,&wake)==POWER_UNKNOWN && !wake);
    assert(power_button_observe(&button,POWER_AWAKE,4120,&wake)==POWER_AWAKE && !wake);
    assert(!button.pending_sleep && !button.interrupted);

    /* A new intentional short press ends the previous hold guard. */
    assert(power_button_key(&button,1,4200,4200)==POWER_KEY_DOWN);
    assert(power_button_key(&button,0,4250,4250)==POWER_KEY_SHORT_UP);
    assert(power_button_observe(&button,POWER_ASLEEP,4300,&wake)==POWER_ASLEEP && !wake);
    assert(power_button_key(&button,1,4400,4400)==POWER_KEY_DOWN);
    power_button_lost(&button);
    assert(power_button_key(&button,0,4450,4450)==POWER_KEY_NONE);

    /* If processing stalled through a real hold, still open the menu once.
       Confirmed sleep is not hidden forever if neither wake succeeds. */
    assert(power_button_key(&button,1,5000,6000)==POWER_KEY_DOWN);
    assert(power_button_key(&button,0,5999,6050)==POWER_KEY_LONG);
    assert(power_button_observe(&button,POWER_ASLEEP,6090,&wake)==POWER_UNKNOWN && wake);
    assert(power_button_observe(&button,POWER_UNKNOWN,7451,&wake)==POWER_ASLEEP && !wake);
    assert(power_button_key(&button,1,8000,8000)==POWER_KEY_DOWN);
    assert(power_button_tick(&button,8900)==POWER_KEY_LONG);
    assert(power_button_key(&button,0,8901,8901)==POWER_KEY_LONG_UP);
    power_button_request_sleep(&button); /* User chose Lock from the menu. */
    assert(power_button_observe(&button,POWER_ASLEEP,8902,&wake)==POWER_ASLEEP && !wake);
    puts("PASS physical power: short, hold, queued events, repeats, duplicate states and wake reconciliation");
}

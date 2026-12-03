#include "../../lumen/system/battery_warning.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    BatteryWarning state={0};
    assert(battery_warning_level("")==-1);
    assert(battery_warning_level("unknown")==-1);
    assert(battery_warning_level("101")==-1);
    assert(battery_warning_level("1.f")==-1);
    assert(battery_warning_level("0")==0);
    assert(battery_warning_level("  4 %\n")==4);
    assert(battery_warning_level("100")==100);
    assert(battery_warning_sample(&state,-1,0,1)==-1 && !state.warned);
    assert(battery_warning_sample(&state,0,-1,1)==-1 && !state.warned);
    assert(battery_warning_sample(&state,20,1,1)==-1 && !state.warned);
    assert(battery_warning_sample(&state,22,0,1)==-1);
    const int thresholds[]={20,10,5,4,3,2,1,0};
    for(unsigned i=0;i<sizeof(thresholds)/sizeof(*thresholds);i++) {
        int level=thresholds[i];
        assert(battery_warning_sample(&state,level,0,1)==level);
        assert(battery_warning_sample(&state,level,0,1)==-1);
    }
    assert(battery_warning_sample(&state,1,0,1)==-1);
    assert(battery_warning_sample(&state,0,0,1)==-1);
    assert(battery_warning_sample(&state,6,1,1)==-1);
    assert(battery_warning_sample(&state,5,0,1)==5);
    assert(battery_warning_sample(&state,4,0,1)==4);
    assert(battery_warning_sample(&state,22,1,1)==-1);
    assert(battery_warning_sample(&state,8,0,1)==8);
    assert(battery_warning_sample(&state,8,0,1)==-1);
    assert(battery_warning_sample(&state,5,0,1)==5);

    /* A first valid low sample and notifications deferred behind a modal */
    state=(BatteryWarning){0};
    assert(battery_warning_sample(&state,2,0,0)==-1 && !state.warned);
    assert(battery_warning_sample(&state,2,0,1)==2);
    assert(battery_warning_sample(&state,2,0,1)==-1);
    assert(battery_warning_sample(&state,1,0,1)==1);
    assert(battery_warning_sample(&state,0,0,1)==0);
    puts("PASS battery warnings: all thresholds, unknown/zero, skipped samples, charging, rearming, and deferred alerts");
}

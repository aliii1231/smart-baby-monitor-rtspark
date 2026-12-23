#include <unity.h>
#include <string.h>
#include "telemetry_http.h"

void setUp(void) {}
void tearDown(void) {}

void test_snapshot_and_faults(void)
{
    char out[1200];
    TelemetrySnapshot s = {0};
    s.environment_seen=1; s.light_seen=1; s.motion_seen=1;
    s.temperature_x100=-250; s.humidity_x100=4500;
    s.lux_x100=8000; s.proximity_raw=17; s.tilt_cdeg=500; s.moving=1;
    int n=Telemetry_Format(out,sizeof(out),"192.168.1.2",8000,"board_1","0123456789abcdef0123456789abcdef",1,1000,1000,&s);
    TEST_ASSERT_GREATER_THAN(0,n);
    TEST_ASSERT_NOT_NULL(strstr(out,"\"temperature_x100\":-250"));
    TEST_ASSERT_NOT_NULL(strstr(out,"\"moving\":true"));
    s.motion_status=1;
    n=Telemetry_Format(out,sizeof(out),"192.168.1.2",8000,"board_1","0123456789abcdef0123456789abcdef",2,1000,1000,&s);
    TEST_ASSERT_GREATER_THAN(0,n);
    TEST_ASSERT_NOT_NULL(strstr(out,"\"tilt_cdeg\":null,\"moving\":null"));
    TEST_ASSERT_EQUAL_INT(0,Telemetry_Format(out,128,"192.168.1.2",8000,"board_1","0123456789abcdef0123456789abcdef",1,0,1000,&s));
}
int main(void) { UNITY_BEGIN(); RUN_TEST(test_snapshot_and_faults); return UNITY_END(); }

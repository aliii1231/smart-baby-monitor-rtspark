#include "telemetry_http.h"
#include <stdio.h>
#include <string.h>

static void number(char *dst, size_t cap, int valid, long value)
{
    if (valid) (void)snprintf(dst, cap, "%ld", value);
    else (void)snprintf(dst, cap, "null");
}

int Telemetry_Format(char *out, size_t capacity, const char *host, unsigned port,
                     const char *device, const char *boot, uint32_t sequence,
                     uint32_t ticks, uint32_t tick_hz, const TelemetrySnapshot *s)
{
    char t[16], h[16], l[16], p[16], tilt[16], ea[16], la[16], ma[16];
    char header[128];
    unsigned es, ls, ms;
    uint32_t env_age, light_age, motion_age;
    int hdr, body;
    size_t i;
    if (!out || !host || !device || !boot || !s || !tick_hz || capacity < 128U || strlen(device) == 0U || strlen(device) > 32U || strlen(boot) != 32U) return 0;
    for (i=0; device[i]; ++i) if (!((device[i]>='a' && device[i]<='z') || (device[i]>='A' && device[i]<='Z') || (device[i]>='0' && device[i]<='9') || device[i]=='_' || device[i]=='-')) return 0;
    env_age = (uint32_t)(((uint64_t)(ticks - s->environment_ticks) * 1000U) / tick_hz);
    light_age = (uint32_t)(((uint64_t)(ticks - s->light_ticks) * 1000U) / tick_hz);
    motion_age = (uint32_t)(((uint64_t)(ticks - s->motion_ticks) * 1000U) / tick_hz);
    if (env_age > 2147483647U) env_age = 2147483647U;
    if (light_age > 2147483647U) light_age = 2147483647U;
    if (motion_age > 2147483647U) motion_age = 2147483647U;
    es = s->environment_seen && env_age <= 6000U ? s->environment_status : 255U;
    ls = s->light_seen && light_age <= 3000U ? s->light_status : 255U;
    ms = s->motion_seen && motion_age <= 3000U ? s->motion_status : 255U;
    number(t,sizeof(t),es==0,(long)s->temperature_x100); number(h,sizeof(h),es==0,(long)s->humidity_x100);
    number(l,sizeof(l),ls==0,(long)s->lux_x100); number(p,sizeof(p),ls==0,(long)s->proximity_raw);
    number(tilt,sizeof(tilt),ms==0,(long)s->tilt_cdeg);
    number(ea,sizeof(ea),s->environment_seen,(long)env_age); number(la,sizeof(la),s->light_seen,(long)light_age); number(ma,sizeof(ma),s->motion_seen,(long)motion_age);
    body=snprintf(out+127,capacity-127,
        "{\"schema_version\":1,\"device_id\":\"%s\",\"boot_id\":\"%s\",\"sequence\":%lu,\"uptime_ms\":%lu,\"temperature_x100\":%s,\"humidity_x100\":%s,\"environment_age_ms\":%s,\"environment_status\":%u,\"lux_x100\":%s,\"proximity_raw\":%s,\"light_age_ms\":%s,\"light_status\":%u,\"tilt_cdeg\":%s,\"moving\":%s,\"motion_age_ms\":%s,\"motion_status\":%u,\"wifi_state\":%u,\"network_state\":%u,\"audio_state\":%u,\"fault_mask\":%lu}",
        device,boot,(unsigned long)sequence,(unsigned long)(((uint64_t)ticks*1000U)/tick_hz),t,h,ea,es,l,p,la,ls,tilt,ms==0 ? (s->moving ? "true" : "false") : "null",ma,ms,(unsigned)s->wifi_state,(unsigned)s->network_state,(unsigned)s->audio_state,(unsigned long)s->fault_mask);
    if (body < 0 || (size_t)body >= capacity-127 || body > 1024) return 0;
    hdr=snprintf(header,sizeof(header),"POST /telemetry HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n",host,port,body);
    if (hdr < 0 || (size_t)hdr >= sizeof(header) || (size_t)(hdr+body) >= capacity) return 0;
    memmove(out+hdr,out+127,(size_t)body); memcpy(out,header,(size_t)hdr); out[hdr+body]='\0';
    return hdr+body;
}

#include "rw007_lwip_frame.h"
#include <string.h>

RwStatus RwLwipFrame_ClassifyRx(const uint8_t *packet, size_t packet_length,
                                RwLwipRxKind *kind, size_t *frame_length,
                                RwCallback *callback)
{
    if (kind == NULL || frame_length == NULL || callback == NULL)
        return RW_BAD_LENGTH;
    *kind = RW_LWIP_RX_INVALID;
    *frame_length = 0U;
    memset(callback, 0, sizeof(*callback));

    RwStatus status = Rw_ParseStationEthernet(packet, packet_length,
                                               frame_length);
    if (status == RW_OK) {
        *kind = RW_LWIP_RX_STATION_ETHERNET;
        return RW_OK;
    }
    if (status != RW_UNEXPECTED) return status;

    status = Rw_ParseCallback(packet, packet_length, callback);
    if (status == RW_OK) *kind = RW_LWIP_RX_CALLBACK;
    return status;
}

RwStatus RwLwipFrame_EncodeTx(RwWifiState state, const uint8_t *frame,
                              size_t frame_length, uint8_t *packet,
                              size_t packet_capacity, size_t *packet_length)
{
    uint8_t padded_frame[RW_ARP_MIN_ETHERNET_FRAME_LENGTH];
    if (packet_length == NULL) return RW_BAD_LENGTH;
    *packet_length = 0U;
    if (state != RW_WIFI_STATE_CONNECTED) return RW_NOT_READY;
    if (frame == NULL || frame_length < RW_STA_ETH_MIN_FRAME_SIZE ||
        frame_length > RW_STA_ETH_MAX_FRAME_SIZE)
        return RW_BAD_LENGTH;

    if (frame_length < RW_ARP_MIN_ETHERNET_FRAME_LENGTH) {
        memset(padded_frame, 0, sizeof(padded_frame));
        memcpy(padded_frame, frame, frame_length);
        frame = padded_frame;
        frame_length = sizeof(padded_frame);
    }

    return Rw_EncodeStationEthernet(packet, packet_capacity, frame,
                                    frame_length, packet_length);
}

RwStatus RwLwipFrame_DecodeRx(RwWifiState state, const uint8_t *packet,
                              size_t packet_length, uint8_t *frame,
                              size_t frame_capacity, size_t *frame_length)
{
    if (frame_length == NULL) return RW_BAD_LENGTH;
    *frame_length = 0U;
    if (state != RW_WIFI_STATE_CONNECTED) return RW_NOT_READY;
    return Rw_DecodeStationEthernet(packet, packet_length, frame,
                                    frame_capacity, frame_length);
}

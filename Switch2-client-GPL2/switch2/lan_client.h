/* Independent implementation of the documented WSU1 LAN wire protocol. */
#ifndef VANILLA_LAN_CLIENT_H
#define VANILLA_LAN_CLIENT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Canonical console bit positions: A B X Y UP DOWN LEFT RIGHT L R ZL ZR + - HOME LS RS TV. */
typedef struct {
    uint32_t buttons;
    int16_t lx,ly,rx,ry;
    bool touching;
    uint16_t touch_x,touch_y; /* 0..4095 */
    bool motion_report,motion_valid; /* only Cemu mode sends optional kind 13 */
    uint64_t motion_time_us; /* timestamp of actual HID sample */
    int16_t accel[3],gyro[3]; /* DSU xyz G*2048, pitch/yaw/roll deg/s*16 */
} LanInput;
typedef struct {
    void (*status)(const char *message);
    void (*config)(unsigned width,unsigned height,unsigned fps,unsigned codec,unsigned audio_rate);
    void (*video)(const uint8_t *data,size_t size,unsigned codec);
    void (*audio)(const int16_t *samples,size_t bytes,unsigned rate);
} LanCallbacks;
/* IP address in network byte order; RFC1918 only, never internet endpoints. */
bool lan_start(uint32_t address_be);
void lan_stop(void);
bool lan_active(void);
bool lan_connected(void);
/* Main-thread receive counters; no address, payload or credential logging. */
typedef struct {
    uint32_t complete,gaps,missing_ids,incomplete,late_fragments,bad,
             wait_drop,recoveries,decoder_errors,reordered;
    uint32_t stream_rcvbuf_requested,stream_rcvbuf_actual; /* bytes, 0 unknown */
    int32_t stream_rcvbuf_set_error,stream_rcvbuf_get_error; /* errno or 0 */
    uint32_t video_datagrams,video_payload_bytes,stream_recv_errors;
    bool clock_valid,capture_valid;
    uint32_t stream_rtt_ms,capture_local_ms;
    uint32_t update_calls,stream_packets,stream_limit_hits;
} LanStats;
LanStats lan_get_stats(void);
/* Valid only during current audio callback; true for negotiated indexed PCM. */
bool lan_audio_index(uint32_t *frame_index);
/* Optional independent input sender. Enable only while a caller-owned input
 * worker samples controls. Socket/sequence/stop are synchronized internally. */
void lan_enable_external_input(bool enabled);
void lan_input_tick(uint32_t now_ms,const LanInput *input);
/* Codec 2 extension: one complete Annex-B H264 access unit per frame.
 * Call on decoder error; the receiver waits for a new IDR with SPS/PPS.
 * Query the one-shot reset flag from the video callback before decoding. */
void lan_h264_resync(void);
void lan_h264_require_idr(void);
bool lan_take_decoder_reset(void);
/* Monotonic milliseconds (wrap safe). Returns datagrams consumed by this
 * update, for adaptive polling; call often from the main thread. */
unsigned lan_update(uint32_t now_ms,const LanInput *input,const LanCallbacks *callbacks);
#endif

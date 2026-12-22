// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <malloc.h>
#include <stdatomic.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
#include <libavutil/channel_layout.h>
#include "vanilla.h"
#include "ui.h"
#include "direct_probe.h"
#include "lan_client.h"
#include "motion_sensor.h"
#include "pipe_motion.h"
#include "menu_music.h"
#include "system_buttons.h"
#include "menu_nav.h"
#include "settings.h"
#include "qol_settings.h"
#include "pipe_batch.h"
#include "perf_hist.h"
#include "latest_frame.h"
#include "rgba_copy.h"
#include <libavutil/buffer.h>
#include "stream_log.h"
#include "audio_jitter.h"

#define W UI_WIDTH
#define H UI_HEIGHT
#define SAVE "sdmc:/switch/vanilla-nx2.cfg"
#define AC 8
#define AB 8192
static AudioOutBuffer ab[AC];
static bool used[AC], sound;
static AudioJitter jitter;
static Mutex audio_mutex;
static Thread audio_thread;
static atomic_bool audio_running;
static bool audio_thread_open;
static unsigned audio_hw(void);
static AJStats audio_stats(uint64_t now);
static void audio_worker_stop(void);
static bool menu_sound_active,menu_sound_tried,system_buttons_attempted;
static Framebuffer fb;
static bool display, video, dirty=true, net_ready, network_connected;
static AVCodecContext *decoder;
static AVFrame *frame,*h264_latest;
static struct SwsContext *scale;
static SwrContext *resample;
static unsigned resample_rate;
static vanilla_connection_t pairing;
static bool paired;
static SettingsJournal settings_journal={.slot=-1};
static bool settings_write_failed,qol_write_failed,sharp_filter=true,stats_enabled;
#define QOL_SAVE "sdmc:/switch/vanilla-nx2-qol.cfg"
static QolSettings qol={.filter=QOL_SHARP,.fps=QOL_AUTO,.volume=100,.menu_music=true};
static QolJournal qol_journal={.slot=-1};
static QolPacer pacer;
static int filter_flags(void){
 switch(qol.filter){
 case QOL_SMOOTH:return SWS_FAST_BILINEAR;
 case QOL_BILINEAR:return SWS_BILINEAR;
 case QOL_BICUBIC:return SWS_BICUBIC;
 default:return SWS_POINT;
 }
}
static uint32_t server, wiiu_server, cemu_server;
static char ip[16], wiiu_ip[16], cemu_ip[16], local_ip[16], note[192]="Choose a connection type, then select Connect.";
static int region=VANILLA_REGION_EUROPE;
static UiBackend backend=UI_BACKEND_LAN,connect_backend=UI_BACKEND_LAN;
static unsigned focus=1, pair_focus=1, code, count;
enum AppMode { MODE_HOME, MODE_SETUP, MODE_QOL, MODE_SYMBOLS, MODE_PIPE_PAIR, MODE_PIPE_STREAM, MODE_LAN_STREAM };
static enum AppMode mode=MODE_HOME;
static unsigned lan_width, lan_height, lan_codec=0xff, lan_rate;
static Thread input_thread;
static atomic_bool input_running, input_motion_enabled;
static bool input_thread_open;
static bool lan_decode_failed;
static Thread rx_thread;
static Mutex rx_mutex;
static atomic_bool rx_running;
static bool rx_open,rx_attempted;
static LanStats rx_cached,rx_main_stats;
static LatestFrame rx_mailbox,rx_scaled;
static Thread rx_scale_thread;
static atomic_bool rx_scale_running,rx_scale_failed;
static bool rx_scale_open;
static PerfHist rx_scale_hist;
static uint32_t rx_generation;
static unsigned rx_scaled_count;
static AVFrame *rx_present;
static PerfHist rx_hist;
static unsigned rx_decoded,rx_skipped;
enum RxResult { RX_RUN,RX_END,RX_CONFIG };
static enum RxResult rx_result;
static struct {unsigned w,h,fps,codec,rate;} rx_next;
static char rx_status[192];
static bool rx_reconfigure;
static LanStats main_lan_stats(void){return rx_open?rx_main_stats:lan_get_stats();}
/* Refresh the selected decoded reference after vsync wait. */
static bool rx_refresh_valid;static uint32_t rx_refresh_stamp;
static bool rx_refresh_frame(AVFrame *dst){
 if(!rx_open||!dst||dst!=rx_present)return false;
 bool got=false,valid=false;uint32_t stamp=0;
 mutexLock(&rx_mutex);
 LatestFrame *mailbox=rx_scale_open?&rx_scaled:&rx_mailbox;
 AVFrame *candidate=mailbox->slot;
 if(candidate&&candidate->width==dst->width&&candidate->height==dst->height&&candidate->format==dst->format){
   got=latest_take(mailbox,dst,&valid,&stamp);
   if(got)mailbox->replaced++;
 }
 mutexUnlock(&rx_mutex);
 if(got){rx_refresh_valid=valid;rx_refresh_stamp=stamp;}return got;
}

static void quiet(const char *fmt, va_list args){(void)fmt;(void)args;}

static bool private_ip(const char *s, uint32_t *out){
 struct in_addr a;
 if(inet_pton(AF_INET,s,&a)!=1)return false;
 unsigned x=ntohl(a.s_addr);
 if(!((x>>24)==10||(x>>20)==0xac1||(x>>16)==0xc0a8))return false;
 *out=a.s_addr;return true;
}
static bool restore_ip(uint32_t addr,char *dst,size_t n,uint32_t *out){
 struct in_addr a={.s_addr=addr};
 return inet_ntop(AF_INET,&a,dst,n)&&private_ip(dst,out);
}
static void save(void){
 struct stat st;
 if(stat("sdmc:/",&st)!=0)(void)fsdevMountSdmc();
 (void)mkdir("sdmc:/switch",0777);
 SavedSettings data={.server=server,.wiiu_server=wiiu_server,.cemu_server=cemu_server,
     .region=(uint8_t)region,.backend=(uint8_t)connect_backend,.paired=paired,.sharp_filter=sharp_filter,.pairing=pairing};
 settings_write_failed=!settings_save(SAVE,&data,&settings_journal);
}
static void save_qol(void){
 struct stat st;if(stat("sdmc:/",&st)!=0)(void)fsdevMountSdmc();
 (void)mkdir("sdmc:/switch",0777);
 qol_write_failed=!qol_save(QOL_SAVE,&qol,&qol_journal);
 /* v0.20 rollback keeps addresses/credentials and closest legacy filter. */
 bool legacy=qol.filter==QOL_SHARP;
 if(sharp_filter!=legacy){sharp_filter=legacy;save();}
}
static void load(void){
 struct stat st;
 if(stat("sdmc:/",&st)!=0)(void)fsdevMountSdmc();
 SavedSettings data;
 SettingsLoad loaded=settings_load(SAVE,&data,&settings_journal);
 if(loaded==SETTINGS_CURRENT||loaded==SETTINGS_LEGACY){
   if(data.server&&restore_ip(data.server,ip,sizeof ip,&server)){paired=data.paired;pairing=data.pairing;}
   if(data.wiiu_server)restore_ip(data.wiiu_server,wiiu_ip,sizeof wiiu_ip,&wiiu_server);
   if(data.cemu_server)restore_ip(data.cemu_server,cemu_ip,sizeof cemu_ip,&cemu_server);
   region=data.region;backend=connect_backend=(UiBackend)data.backend;focus=(unsigned)backend;sharp_filter=data.sharp_filter;
   if(net_ready)snprintf(note,sizeof note,"Saved settings loaded. Select Connect.");
   if(loaded==SETTINGS_LEGACY)save();
 }else if(loaded==SETTINGS_DAMAGED&&net_ready)snprintf(note,sizeof note,"Saved settings could not be read. Using defaults.");
 QolLoad q=qol_load(QOL_SAVE,sharp_filter,&qol,&qol_journal);
 if(q==QOL_LOAD_DAMAGED)snprintf(note,sizeof note,"Video/audio settings damaged. Using safe defaults.");
}
static bool ask(char *out, size_t n, const char *title, const char *initial, unsigned max){
 SwkbdConfig k;
 if(R_FAILED(swkbdCreate(&k,0)))return false;
 swkbdConfigMakePresetDefault(&k);swkbdConfigSetHeaderText(&k,title);
 swkbdConfigSetInitialText(&k,initial);swkbdConfigSetStringLenMax(&k,max);
 Result r=swkbdShow(&k,out,n);swkbdClose(&k);dirty=true;return R_SUCCEEDED(r);
}
static void update_network(const DirectProbe *p){
 network_connected=net_ready&&p->ip_known;
 if(p->ip_known)snprintf(local_ip,sizeof local_ip,"%u.%u.%u.%u",p->ipv4[0],p->ipv4[1],p->ipv4[2],p->ipv4[3]);
 else local_ip[0]=0;
}
static void refresh_network(void){
 DirectProbe p;
 direct_probe(&p);
 update_network(&p);
}
static void draw_ui(void);
static void diagnostics(void){
 DirectProbe p;
 direct_probe(&p);
 update_network(&p);
 direct_probe_status(&p,note,sizeof note);
 dirty=true;
}
static void diagnostics_scan(void){
 DirectProbe p;
 snprintf(note,sizeof note,"Scanning Wi-Fi candidates (no authentication or settings changes)...");
 dirty=true;draw_ui();
 direct_probe_scan(&p);
 update_network(&p);
 direct_probe_status(&p,note,sizeof note);
 dirty=true;
}
static UiState make_ui(void){
 static const char *rg[]={"Japan","America","Europe","China","South Korea","Taiwan","Australia"};
 UiState s={0};
 s.page=mode==MODE_HOME?UI_HOME:mode==MODE_SETUP?UI_SETUP:mode==MODE_QOL?UI_QOL:mode==MODE_SYMBOLS?UI_PAIR_SYMBOLS:mode==MODE_PIPE_PAIR?UI_PAIR_WAIT:UI_CONNECT_WAIT;
 s.backend=backend;s.address=backend==UI_BACKEND_CEMU?cemu_ip:backend==UI_BACKEND_LAN?wiiu_ip:ip;s.local_ip=local_ip;
 s.address_set=backend==UI_BACKEND_CEMU?cemu_server!=0:backend==UI_BACKEND_LAN?wiiu_server!=0:server!=0;
 s.paired=backend==UI_BACKEND_PIPE&&paired;
 s.region=rg[region];s.note=note;
 if(settings_write_failed||qol_write_failed){static char save_status[256];snprintf(save_status,sizeof save_status,"%s SD save failed; session only.",note);s.note=save_status;}
 s.code=code;s.count=count;s.focus=mode==MODE_SYMBOLS?pair_focus:focus;s.sharp_filter=sharp_filter;s.qol=qol;s.stats_enabled=stats_enabled;s.network_ready=network_connected;
 s.backend_ready[UI_BACKEND_NATIVE]=false;s.backend_ready[UI_BACKEND_LAN]=net_ready;s.backend_ready[UI_BACKEND_PIPE]=net_ready;s.backend_ready[UI_BACKEND_CEMU]=net_ready;
 s.availability[UI_BACKEND_NATIVE]="Experimental: native Wii U authentication unavailable; diagnostics only.";
 s.availability[UI_BACKEND_LAN]="Requires the compatible Wii U homebrew input and video plugins.";
 s.availability[UI_BACKEND_PIPE]="Requires the existing Vanilla Pipe service on a Linux bridge.";
 s.availability[UI_BACKEND_CEMU]="PC: start Vanilla Cemu Bridge and open Separate GamePad view.";
 return s;
}
static bool display_open(void){
 if(R_FAILED(framebufferCreate(&fb,nwindowGetDefault(),W,H,PIXEL_FORMAT_RGBA_8888,2)))return false;
 if(R_FAILED(framebufferMakeLinear(&fb))){framebufferClose(&fb);return false;}
 display=true;return true;
}
static void draw_ui(void){
 if(!display||!dirty||video)return;
 u32 stride=0;void *p=framebufferBegin(&fb,&stride);
 if(p){UiState s=make_ui();ui_render(p,stride,&s);framebufferEnd(&fb);dirty=false;}
}
static void vid_close(void){
 sws_freeContext(scale);scale=NULL;avcodec_free_context(&decoder);av_frame_free(&frame);av_frame_free(&h264_latest);video=false;dirty=true;
}
static bool vid_open(enum AVCodecID id){
 if(decoder&&decoder->codec_id==id)return true;
 vid_close();
 const AVCodec *c=avcodec_find_decoder(id);
 decoder=c?avcodec_alloc_context3(c):NULL;frame=av_frame_alloc();
 if(!decoder||!frame){vid_close();return false;}
 decoder->flags|=AV_CODEC_FLAG_LOW_DELAY;
 if(id==AV_CODEC_ID_H264&&(mode==MODE_LAN_STREAM||mode==MODE_PIPE_STREAM)){
   if(mode==MODE_LAN_STREAM){decoder->err_recognition=AV_EF_CAREFUL;decoder->max_pixels=1280*720;}
   h264_latest=av_frame_alloc();if(!h264_latest){vid_close();return false;}
 }
 decoder->thread_count=2;decoder->thread_type=FF_THREAD_SLICE;
 if(avcodec_open2(decoder,c,NULL)<0){vid_close();return false;}
 return true;
}
/* Opt-in stream diagnostic: frame-independent 1Hz samples, local capped
 * log containing only relative timestamps and performance counters. */
#define PERF_LOG "sdmc:/switch/vanilla-stream-stats.txt"
#define PERF_LOG_PREV "sdmc:/switch/vanilla-stream-stats-prev.txt"
#define PERF_LOG_NEW "sdmc:/switch/vanilla-stream-stats-new.txt"
#define PERF_LOG_LIMIT 65536u
typedef struct {
 uint64_t start,begin,last_present,decode_max,present_max,frame_delta;
 unsigned decoded,presented;
 PerfHist decode_hist,present_hist,setup_hist,begin_hist,scale_hist,hud_hist,end_hist,worker_scale_hist;
 unsigned scaled_frames;
 uint64_t previous_snapshot_us;
 bool capture_valid;uint32_t capture_local_ms;float capture_age_ms;
 LanStats previous;
 unsigned previous_audio_packets,previous_replaced;
 char one[128],two[128],three[128];
 AVFrame *last_frame;
 FILE *log;
 bool log_attempted;
 size_t log_size;
} StreamPerf;
static StreamPerf perf;
static uint64_t time_us(void){return armTicksToNs(armGetSystemTick())/1000u;}
static bool measure_stream(void){return stats_enabled&&mode==MODE_LAN_STREAM;}
static void perf_close(void){
 av_frame_free(&perf.last_frame);
 if(perf.log){fclose(perf.log);perf.log=NULL;}
}
static void perf_reset(void){
 perf_close();memset(&perf,0,sizeof perf);
 perf.capture_age_ms=-1.f;perf.start=perf.begin=time_us();perf.previous=lan_get_stats();
 perf.last_frame=av_frame_alloc();
 snprintf(perf.one,sizeof perf.one,"LAN stream statistics - collecting...");
 snprintf(perf.two,sizeof perf.two,"No IP addresses or credentials recorded.");
 snprintf(perf.three,sizeof perf.three,"Log waits for first real frame; previous session retained.");
}
static void perf_open_log(void){
 if(perf.log_attempted||!perf.last_present)return;
 perf.log_attempted=true;
 (void)mkdir("sdmc:/switch",0777);
 static const char header[]="elapsed_s codec rx_fps decode_fps display_fps bytes_s datagrams_s gap missing partial idr_wait recovery decode_error bad late reorder recv_error decode_max_ms display_max_ms stale_ms rcvbuf_req rcvbuf_actual set_errno get_errno audio_packets_s audio_packets_total audio_missing_total audio_reordered_total audio_late_total audio_drop_total audio_underrun_total audio_submit_err_total audio_concealed_total audio_target_blocks audio_queued_blocks audio_queue_age_ms clock_valid rtt_ms est_capture_age_ms update_calls_s stream_packets_s stream_limit_hits stage_samples dec_avg_ms dec_p95_ms present_avg_ms present_p95_ms setup_avg_ms setup_p95_ms begin_avg_ms begin_p95_ms scale_avg_ms scale_p95_ms hud_avg_ms hud_p95_ms end_avg_ms end_p95_ms prev_snapshot_ms async_rx decoded_replaced audio_hw_empty_total async_scale scaled_fps worker_scale_avg_ms worker_scale_p95_ms audio_rx_gap_max_ms audio_pump_gap_max_ms audio_starve_max_ms audio_starve_total_ms\n";
 perf.log=stream_log_begin(PERF_LOG,PERF_LOG_PREV,PERF_LOG_NEW,header,PERF_LOG_LIMIT,&perf.log_size);
}
static bool perf_snapshot(uint64_t now){
 uint64_t period=now-perf.begin;
 if(period<1000000)return false;
 uint64_t snapshot_started=time_us();
 perf_open_log();
 LanStats cur=main_lan_stats(),p=perf.previous;
 float seconds=period/1000000.f;
 const char *codec_name=lan_codec==2?"H264":lan_codec==0?"MJPEG":lan_codec==1?"RGB":"WAIT";
 float rx=(cur.complete-p.complete)/seconds,dec=perf.decoded/seconds,disp=perf.presented/seconds;
 float bytes=(cur.video_payload_bytes-p.video_payload_bytes)/seconds,datagrams=(cur.video_datagrams-p.video_datagrams)/seconds;
 float stale=perf.last_present?(now-perf.last_present)/1000.f:-1.f;
 if(cur.clock_valid&&perf.capture_age_ms>=0.f)
   snprintf(perf.one,sizeof perf.one,"%s | RX %.1f Dec %.1f Disp %.1f | Age~ %.0f ms / stale %.0f ms / RTT %u",codec_name,rx,dec,disp,perf.capture_age_ms,stale,cur.stream_rtt_ms);
 else snprintf(perf.one,sizeof perf.one,"%s | RX %.1f  Decode %.1f  Display %.1f fps | Stale %.0f ms",codec_name,rx,dec,disp,stale);
 snprintf(perf.two,sizeof perf.two,"Gap %u / Missing %u / Partial %u / IDR wait %u / Recovery %u / Err %u",
   cur.gaps-p.gaps,cur.missing_ids-p.missing_ids,cur.incomplete-p.incomplete,cur.wait_drop-p.wait_drop,cur.recoveries-p.recoveries,cur.decoder_errors-p.decoder_errors);
 snprintf(perf.three,sizeof perf.three,"Decode %.1f ms / Display %.1f ms max | %.0f KB/s | UDP buffer %u KiB (%d/%d)",
   perf.decode_max/1000.f,perf.present_max/1000.f,bytes/1024.f,cur.stream_rcvbuf_actual/1024u,cur.stream_rcvbuf_set_error,cur.stream_rcvbuf_get_error);
 if(perf.log){
   AJStats au=audio_stats(now);
   char line[1536];
   int n=snprintf(line,sizeof line,"%.1f %s %.1f %.1f %.1f %.0f %.0f %u %u %u %u %u %u %u %u %u %u %.2f %.2f %.1f %u %u %d %d %.1f %u %u %u %u %u %u %u %u %u %u %u %u %u %.1f %.1f %.1f %u %u %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %u %u %u %u %.1f %.2f %.2f %.2f %.2f %.2f %.2f\n",
     (now-perf.start)/1000000.f,codec_name,rx,dec,disp,bytes,datagrams,
     cur.gaps-p.gaps,cur.missing_ids-p.missing_ids,cur.incomplete-p.incomplete,cur.wait_drop-p.wait_drop,
     cur.recoveries-p.recoveries,cur.decoder_errors-p.decoder_errors,cur.bad-p.bad,cur.late_fragments-p.late_fragments,
     cur.reordered-p.reordered,cur.stream_recv_errors-p.stream_recv_errors,perf.decode_max/1000.f,
     perf.present_max/1000.f,stale,cur.stream_rcvbuf_requested,cur.stream_rcvbuf_actual,
     cur.stream_rcvbuf_set_error,cur.stream_rcvbuf_get_error,(au.packets>=perf.previous_audio_packets?au.packets-perf.previous_audio_packets:au.packets)/seconds,au.packets,au.missing,au.reordered,au.late,au.dropped,au.underruns,au.submit_errors,au.concealed,au.target,au.buffered,au.age_ms,(unsigned)cur.clock_valid,cur.stream_rtt_ms,perf.capture_age_ms,
     (cur.update_calls-p.update_calls)/seconds,(cur.stream_packets-p.stream_packets)/seconds,cur.stream_limit_hits-p.stream_limit_hits,
     perf.present_hist.count,
     perf_hist_avg_ms(&perf.decode_hist),perf_hist_p95_ms(&perf.decode_hist),
     perf_hist_avg_ms(&perf.present_hist),perf_hist_p95_ms(&perf.present_hist),
     perf_hist_avg_ms(&perf.setup_hist),perf_hist_p95_ms(&perf.setup_hist),
     perf_hist_avg_ms(&perf.begin_hist),perf_hist_p95_ms(&perf.begin_hist),
     perf_hist_avg_ms(&perf.scale_hist),perf_hist_p95_ms(&perf.scale_hist),
     perf_hist_avg_ms(&perf.hud_hist),perf_hist_p95_ms(&perf.hud_hist),
     perf_hist_avg_ms(&perf.end_hist),perf_hist_p95_ms(&perf.end_hist),
     perf.previous_snapshot_us/1000.f,(unsigned)rx_open,rx_skipped-perf.previous_replaced,au.hw_empty,
     (unsigned)rx_scale_open,perf.scaled_frames/seconds,perf_hist_avg_ms(&perf.worker_scale_hist),perf_hist_p95_ms(&perf.worker_scale_hist),au.rx_gap_max_us/1000.f,au.pump_gap_max_us/1000.f,au.starve_max_us/1000.f,au.starve_total_us/1000.f);
   perf.previous_replaced=rx_skipped;
   perf.previous_audio_packets=au.packets;
   if(n<0||(size_t)n>=sizeof line||!stream_log_append(perf.log,line,(size_t)n,PERF_LOG_LIMIT,&perf.log_size)){
      fclose(perf.log);perf.log=NULL;
   }
 }
 perf.previous=cur;perf.begin=now;perf.decoded=perf.presented=0;perf.decode_max=perf.present_max=0;
 perf_hist_reset(&perf.decode_hist);perf_hist_reset(&perf.present_hist);
 perf_hist_reset(&perf.setup_hist);perf_hist_reset(&perf.begin_hist);perf_hist_reset(&perf.scale_hist);
 perf_hist_reset(&perf.hud_hist);perf_hist_reset(&perf.end_hist);perf_hist_reset(&perf.worker_scale_hist);perf.scaled_frames=0;
 perf.previous_snapshot_us=time_us()-snapshot_started;
 return true;
}
static void present_internal(const uint8_t *const *src,const int *ss,int width,int height,int format,AVFrame *retain,bool repaint){
 if(width<1||width>1920||height<1||height>1080||!display)return;
 uint64_t paced_at=(!repaint&&qol.fps)?time_us():0;
 if(!repaint&&qol.fps&&!qol_frame_due(&pacer,qol.fps,paced_at))return;
 bool measuring=measure_stream(),sample=measuring&&!repaint;
 /* Snapshot/log outside the acquired framebuffer. The opt-in SD flush must
  * not hold a display buffer or masquerade as renderer work. */
 if(sample)perf_snapshot(time_us());
 uint64_t started=sample?time_us():0;
 bool preconverted=(format==AV_PIX_FMT_RGBA&&width==W&&height==H&&ss[0]>=W*4);
 if(!preconverted){
   scale=sws_getCachedContext(scale,width,height,format,W,H,AV_PIX_FMT_RGBA,filter_flags(),NULL,NULL,NULL);
   if(!scale)return;
 }
 uint64_t setup_done=sample?time_us():0;
 u32 stride=0;uint8_t *ptr=framebufferBegin(&fb,&stride);
 uint64_t begin_done=sample?time_us():0;
 if(ptr){uint8_t *dst[4]={ptr};int ds[4]={(int)stride};
   if(!repaint&&rx_refresh_frame(retain)){
     src=(const uint8_t *const*)retain->data;ss=retain->linesize;
     perf.capture_valid=rx_refresh_valid;perf.capture_local_ms=rx_refresh_stamp;
   }
   if(measuring&&!repaint&&retain&&perf.last_frame){
     av_frame_unref(perf.last_frame);(void)av_frame_ref(perf.last_frame,retain);
   }
   uint64_t scale_started=sample?time_us():0;
   if(preconverted)rgba_copy_rows(ptr,stride,src[0],ss[0],W,H);
   else sws_scale(scale,src,ss,0,height,dst,ds);
   uint64_t scale_done=sample?time_us():0;
   if(measuring)ui_stream_stats(ptr,stride,perf.one,perf.two,perf.three);
   uint64_t hud_done=sample?time_us():0;
   framebufferEnd(&fb);if(!repaint){video=true;if(qol.fps)qol_frame_commit(&pacer,qol.fps,paced_at);}
   if(sample){
     uint64_t ended=time_us(),elapsed=ended-started;
     perf_hist_add(&perf.setup_hist,setup_done-started+scale_started-begin_done);
     perf_hist_add(&perf.begin_hist,begin_done-setup_done);
     perf_hist_add(&perf.scale_hist,scale_done-scale_started);
     perf_hist_add(&perf.hud_hist,hud_done-scale_done);
     perf_hist_add(&perf.end_hist,ended-hud_done);
     perf_hist_add(&perf.present_hist,elapsed);
     if(elapsed>perf.present_max)perf.present_max=elapsed;
     if(perf.last_present)perf.frame_delta=ended-perf.last_present;
     perf.last_present=ended;perf.presented++;
     if(perf.capture_valid){int32_t age=(int32_t)((uint32_t)(ended/1000u)-perf.capture_local_ms);perf.capture_age_ms=age>=0?age:0.f;}
     else perf.capture_age_ms=-1.f;
   }
 }
}
static void present(const uint8_t *const *src,const int *ss,int width,int height,int format,AVFrame *retain){
 present_internal(src,ss,width,height,format,retain,false);
}
/* Must run even when no new video frame has been received/decoded. A retained
 * decoder reference avoids memcpy of a 720p RGBA surface on every frame.
 * Painting the last image never increments the real presentation counters. */
static void perf_idle(void){
 if(!measure_stream()||!perf_snapshot(time_us())||!display)return;
 AVFrame *last=perf.last_frame;
 if(last&&last->width>0){
   present_internal((const uint8_t *const *)last->data,last->linesize,last->width,last->height,last->format,NULL,true);
 }else{
   u32 stride=0;uint8_t *ptr=framebufferBegin(&fb,&stride);
   if(ptr){UiState state=make_ui();ui_render(ptr,stride,&state);
     ui_stream_stats(ptr,stride,perf.one,perf.two,perf.three);framebufferEnd(&fb);dirty=false;}
 }
}
static bool pixels(const uint8_t *d,size_t n){
 if(!decoder||!n||n>4*1024*1024)return false;
 bool measuring=measure_stream();uint64_t started=measuring?time_us():0;
 AVPacket *p=av_packet_alloc();
 if(!p)return false;
 bool ok=false;
 if(av_new_packet(p,(int)n)>=0){
   memcpy(p->data,d,n);
   if(avcodec_send_packet(decoder,p)>=0){
     int rc;ok=true;
     while((rc=avcodec_receive_frame(decoder,frame))==0){
       if(mode==MODE_LAN_STREAM&&lan_codec==2&&
          ((frame->flags&AV_FRAME_FLAG_CORRUPT)||frame->decode_error_flags)){ok=false;continue;}
       if(measuring){LanStats cur=lan_get_stats();perf.decoded++;perf.capture_valid=cur.capture_valid;perf.capture_local_ms=cur.capture_local_ms;}
       if(h264_latest){
         /* Decode all reference frames, but postpone presentation until the
            receive batch ends. A late burst must not wait on vsync repeatedly. */
         av_frame_unref(h264_latest);
         if(av_frame_ref(h264_latest,frame)<0)ok=false;
       }else present((const uint8_t *const *)frame->data,frame->linesize,frame->width,frame->height,frame->format,frame);
     }
     if(rc!=AVERROR(EAGAIN)&&rc!=AVERROR_EOF)ok=false;
   }
 }
 av_packet_free(&p);
 if(measuring){uint64_t elapsed=time_us()-started;perf_hist_add(&perf.decode_hist,elapsed);if(elapsed>perf.decode_max)perf.decode_max=elapsed;}
 return ok;
}
static void sound_close(void){
 audio_worker_stop();
 swr_free(&resample);resample_rate=0;
 if(!sound)return;
 audoutStopAudioOut();bool flushed;audoutFlushAudioOutBuffers(&flushed);audoutExit();
 for(int i=0;i<AC;i++){free(ab[i].buffer);ab[i].buffer=NULL;}
 sound=false;
}
static void sound_open(void){
 if(sound)return;
 memset(used,0,sizeof used);memset(ab,0,sizeof ab);
 if(R_FAILED(audoutInitialize()))return;
 if(R_FAILED(audoutStartAudioOut())){audoutExit();return;}
 sound=true;
 for(int i=0;i<AC;i++){ab[i].buffer=memalign(0x1000,AB);ab[i].buffer_size=AB;}
}
static void audio_reap(void){
 if(!sound)return;
 AudioOutBuffer *ret;u32 cnt;
 if(R_SUCCEEDED(audoutGetReleasedAudioOutBuffer(&ret,&cnt))&&cnt){
   if(cnt==1){for(int i=0;i<AC;i++)if(ret==&ab[i]){used[i]=false;return;}}
   for(int i=0;i<AC;i++)if(used[i]){bool has=true;if(R_SUCCEEDED(audoutContainsAudioOutBuffer(&ab[i],&has))&&!has)used[i]=false;}
 }
}
static bool audio_submit(int i,size_t n){
 if(!sound||i<0||i>=AC||used[i]||!ab[i].buffer||!n||n>AB||n%4)return false;
 if((mode==MODE_LAN_STREAM||mode==MODE_PIPE_STREAM)&&qol.volume<100)qol_apply_volume(ab[i].buffer,n/sizeof(int16_t),qol.volume);
 ab[i].data_size=n;ab[i].data_offset=0;
 used[i]=R_SUCCEEDED(audoutAppendAudioOutBuffer(&ab[i]));return used[i];
}
static unsigned audio_hw(void){unsigned count=0;for(int i=0;i<AC;i++)count+=used[i];return count;}
static void audio_pump_ready(void){
 aj_note_pump(&jitter,time_us());
 unsigned hw=audio_hw();
 for(int i=0;i<AC&&hw<aj_hw_limit(&jitter);i++)if(!used[i]&&ab[i].buffer){
   if(!aj_pop(&jitter,ab[i].buffer,hw,time_us()))break;
   if(!audio_submit(i,AJ_BYTES)){jitter.stats.submit_errors++;break;}
   aj_note_submitted(&jitter,time_us());hw++;
 }
}
static void audio_pump(void){audio_reap();audio_pump_ready();}
static void audio_worker(void *arg){
 (void)arg;
 while(atomic_load(&audio_running)){
   mutexLock(&audio_mutex);audio_pump();mutexUnlock(&audio_mutex);
   svcSleepThread(1000000);
 }
}
static void audio_worker_start(void){
 if(!sound||audio_thread_open)return;
 mutexInit(&audio_mutex);aj_reset(&jitter);atomic_store(&audio_running,true);
 if(R_FAILED(threadCreate(&audio_thread,audio_worker,NULL,NULL,0x8000,0x2a,-2))){atomic_store(&audio_running,false);return;}
 if(R_FAILED(threadStart(&audio_thread))){threadClose(&audio_thread);atomic_store(&audio_running,false);return;}
 audio_thread_open=true;
}
static void audio_worker_stop(void){
 if(audio_thread_open){atomic_store(&audio_running,false);threadWaitForExit(&audio_thread);threadClose(&audio_thread);audio_thread_open=false;}
}
static AJStats audio_stats(uint64_t now){
 if(!audio_thread_open)return (AJStats){0};
 mutexLock(&audio_mutex);AJStats result=aj_snapshot(&jitter,audio_hw(),now);mutexUnlock(&audio_mutex);return result;
}
static void audio(const void *d,size_t n);
static void audio_lan_push(const void *p,size_t n,bool indexed,uint32_t index){
 if(!audio_thread_open){audio(p,n);return;}
 mutexLock(&audio_mutex);
 audio_reap();
 aj_push(&jitter,p,(unsigned)n,time_us(),indexed,index);
 /* Total indexed software+hardware backlog capped at 32ms. Legacy packets
  * can contain >32ms alone, so retain their separate bounded allowance. */
 unsigned cap=jitter.indexed?AJ_MAX:AJ_LEGACY_MAX;
 unsigned hw=audio_hw();
 while(aj_count(&jitter)+hw>cap){
   AJSlot *slot=aj_slot(&jitter,jitter.next);
   if(slot->full&&slot->index==jitter.next){slot->full=false;jitter.stats.dropped++;}else if(jitter.indexed)jitter.stats.missing++;
   jitter.next+=AJ_FRAMES;
 }
 audio_pump_ready();mutexUnlock(&audio_mutex);
}
static void audio(const void *d,size_t n){
 if(!sound||n==0||n>AB||(n%4))return;
 audio_reap();
 for(int i=0;i<AC;i++)if(!used[i]&&ab[i].buffer){
   memcpy(ab[i].buffer,d,n);audio_submit(i,n);break;
 }
}
static void menu_stop(void){
 if(menu_sound_active)sound_close();
 menu_sound_active=menu_sound_tried=false;
}
static void menu_update(void){
 if(!qol.menu_music||(mode!=MODE_HOME&&mode!=MODE_SETUP&&mode!=MODE_QOL&&mode!=MODE_SYMBOLS)){menu_stop();return;}
 if(!menu_sound_tried){
   menu_sound_tried=true;
   if(menu_music_open()){sound_open();menu_sound_active=sound;}
 }
 if(!menu_sound_active||!sound)return;
 audio_reap();
 unsigned queued=0;
 for(int i=0;i<AC;i++)if(used[i])queued++;
 // At most about 128 ms ahead, minimizing pause latency and avoiding
 // decoding music faster than the audible output.
 for(int i=0;i<AC&&queued<3;i++)if(!used[i]&&ab[i].buffer){
   size_t n=menu_music_read(ab[i].buffer,AB/4)*4;
   if(!n||!audio_submit(i,n))break;
   queued++;
 }
}
static void lan_audio(const int16_t *d,size_t n,unsigned rate){
 if(!sound||!d||!n||n>8192||n%4)return;
 if(rate==48000){uint32_t index=0;bool indexed=lan_audio_index(&index);audio_lan_push(d,n,indexed,index);return;}
 if(rate!=44100&&rate!=32000)return;
 if(rate!=resample_rate){
   swr_free(&resample);
   AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
   if(swr_alloc_set_opts2(&resample,&stereo,AV_SAMPLE_FMT_S16,48000,&stereo,AV_SAMPLE_FMT_S16,rate,0,NULL)<0||
      swr_init(resample)<0){swr_free(&resample);resample_rate=0;return;}
   resample_rate=rate;
 }
 /* Largest legal packet is 2048 stereo frames; 32k->48k plus delay fits 4096. */
 int16_t converted[8192];
 const uint8_t *src[]={(const uint8_t *)d};uint8_t *dst[]={(uint8_t *)converted};
 int frames=swr_convert(resample,dst,4096,src,n/4);
 if(frames<=0)return;
 size_t bytes=(size_t)frames*4,off=0;
 while(off<bytes){size_t len=bytes-off;if(len>AB)len=AB;audio_lan_push((uint8_t*)converted+off,len,false,0);off+=len;}
}
static bool home_combo(u64 held){const u64 mask=HidNpadButton_StickL|HidNpadButton_StickR;return (held&mask)==mask;}
static void inputs(PadState *pad,u64 held){
 bool remote_home=system_buttons_home()||home_combo(held);
 if(home_combo(held))held&=~(HidNpadButton_StickL|HidNpadButton_StickR);
 static const u64 mask[]={HidNpadButton_A,HidNpadButton_B,HidNpadButton_X,HidNpadButton_Y,HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_Minus,HidNpadButton_Plus,0,0,HidNpadButton_StickL,HidNpadButton_StickR,HidNpadButton_Left,HidNpadButton_Right,HidNpadButton_Down,HidNpadButton_Up};
 for(unsigned i=0;i<sizeof mask/sizeof *mask;i++)vanilla_set_button(i,(held&mask[i])!=0);
 vanilla_set_button(VANILLA_BTN_HOME,remote_home);
 HidAnalogStickState l=padGetStickPos(pad,0),r=padGetStickPos(pad,1);
 vanilla_set_button(VANILLA_AXIS_L_X,l.x);vanilla_set_button(VANILLA_AXIS_L_Y,l.y);
 vanilla_set_button(VANILLA_AXIS_R_X,r.x);vanilla_set_button(VANILLA_AXIS_R_Y,r.y);
 HidTouchScreenState t={0};
 if(hidGetTouchScreenStates(&t,1)>0&&t.count&&t.touches[0].x<W&&t.touches[0].y<H)
   vanilla_set_touch(t.touches[0].x*854/W,t.touches[0].y*480/H);
 else vanilla_set_touch(-1,-1);
 LanInput motion={0};
 if(appletGetFocusState()==AppletFocusState_InFocus)
   motion_sensor_read(pad,armTicksToNs(armGetSystemTick())/1000u,&motion);
 else motion_sensor_stop();
 pipe_motion_submit(&motion);
}
static int16_t axis(int32_t v){return v>32767?32767:v<-32768?-32768:v;}
static LanInput make_lan_input(PadState *pad,u64 held,bool worker){
 bool remote_home=(worker?system_buttons_home_snapshot():system_buttons_home())||home_combo(held);
 if(home_combo(held))held&=~(HidNpadButton_StickL|HidNpadButton_StickR);
 static const u64 mask[]={HidNpadButton_A,HidNpadButton_B,HidNpadButton_X,HidNpadButton_Y,
     HidNpadButton_Up,HidNpadButton_Down,HidNpadButton_Left,HidNpadButton_Right,HidNpadButton_L,HidNpadButton_R,
     HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_Plus,HidNpadButton_Minus,0,HidNpadButton_StickL,HidNpadButton_StickR,0};
 LanInput in={0};
 for(unsigned i=0;i<sizeof mask/sizeof *mask;i++)if(held&mask[i])in.buttons|=1u<<i;
 if(remote_home)in.buttons|=1u<<14;
 HidAnalogStickState l=padGetStickPos(pad,0),r=padGetStickPos(pad,1);
 in.lx=axis(l.x);in.ly=axis(l.y);in.rx=axis(r.x);in.ry=axis(r.y);
 HidTouchScreenState t={0};
 if(hidGetTouchScreenStates(&t,1)>0&&t.count&&t.touches[0].x<W&&t.touches[0].y<H){
   in.touching=true;in.touch_x=t.touches[0].x*4095/(W-1);in.touch_y=t.touches[0].y*4095/(H-1);
 }
 if(atomic_load(&input_motion_enabled)){
   in.motion_report=true;
   if(appletGetFocusState()==AppletFocusState_InFocus)
      motion_sensor_read(pad,armTicksToNs(armGetSystemTick())/1000u,&in);
   else motion_sensor_stop();
 }
 return in;
}
/* Keep controller and touch sampling independent of codec/presentation stalls.
 * No global input/service patches: PadState and HID shared-memory reads only. */
static void input_loop(void *unused){
 (void)unused;
 PadState pad;padInitializeDefault(&pad);
 while(atomic_load(&input_running)){
   LanInput in={0};
   if(appletGetFocusState()==AppletFocusState_InFocus){
     padUpdate(&pad);in=make_lan_input(&pad,padGetButtons(&pad),true);
   }else if(atomic_load(&input_motion_enabled)){
     in.motion_report=true;motion_sensor_stop();
   }
   lan_input_tick((uint32_t)(armTicksToNs(armGetSystemTick())/1000000u),&in);
   svcSleepThread(4000000);
 }
}
static void input_start(void){
 atomic_store(&input_motion_enabled,backend==UI_BACKEND_CEMU||backend==UI_BACKEND_LAN);
 atomic_store(&input_running,true);
 lan_enable_external_input(true);
 if(R_FAILED(threadCreate(&input_thread,input_loop,NULL,NULL,0x10000,0x2b,-2))){
   lan_enable_external_input(false);atomic_store(&input_running,false);return;
 }
 if(R_FAILED(threadStart(&input_thread))){
   threadClose(&input_thread);lan_enable_external_input(false);atomic_store(&input_running,false);return;
 }
 input_thread_open=true;
}
static void input_stop(void){
 if(input_thread_open){
   atomic_store(&input_running,false);
   threadWaitForExit(&input_thread);threadClose(&input_thread);input_thread_open=false;
 }
 motion_sensor_stop();
 atomic_store(&input_motion_enabled,false);
 lan_enable_external_input(false);
}
static void lan_status(const char *message){
 if(backend==UI_BACKEND_CEMU&&strcmp(message,"Connected to Wii U. Waiting for video...")==0)snprintf(note,sizeof note,"Connected to Cemu. Waiting for GamePad video...");
 else snprintf(note,sizeof note,"%s",message);dirty=true;
}
static void lan_config(unsigned w,unsigned h,unsigned fps,unsigned codec,unsigned rate){
 lan_width=w;lan_height=h;lan_codec=codec;lan_rate=rate;vid_close();sound_close();
 if((codec==0||codec==2)&&!vid_open(codec==2?AV_CODEC_ID_H264:AV_CODEC_ID_MJPEG)){lan_decode_failed=true;snprintf(note,sizeof note,"%s decoder could not start.",codec==2?"H264":"MJPEG");}
 else snprintf(note,sizeof note,"%s: %ux%u, %u FPS. Waiting for video...",backend==UI_BACKEND_CEMU?"Cemu bridge":"Wii U plugin",w,h,fps);
 if(rate){sound_open();audio_worker_start();}dirty=true;
}
static void lan_video(const uint8_t *d,size_t n,unsigned codec){
 if(lan_decode_failed||codec!=lan_codec)return;
 if(codec==0)pixels(d,n);
 else if(codec==2){
   if(lan_take_decoder_reset()&&decoder){
     avcodec_flush_buffers(decoder);if(h264_latest)av_frame_unref(h264_latest);
   }
   if(!pixels(d,n)){lan_h264_resync();if(h264_latest)av_frame_unref(h264_latest);}
 }
 else if(codec==1&&n==(size_t)lan_width*lan_height*3){
   if(measure_stream()){LanStats cur=lan_get_stats();perf.decoded++;perf.capture_valid=cur.capture_valid;perf.capture_local_ms=cur.capture_local_ms;}
   const uint8_t *src[4]={d};int ss[4]={lan_width*3};present(src,ss,lan_width,lan_height,AV_PIX_FMT_RGB24,NULL);
 }
}
static const LanCallbacks callbacks={lan_status,lan_config,lan_video,lan_audio};
/* The worker owns lan_update and H264 decoder operations; main alone owns
 * framebuffer and lifecycle. CONFIG hands ownership back before reconfigure. */
static void rx_status_cb(const char *message){snprintf(rx_status,sizeof rx_status,"%s",message);}
static void rx_config_cb(unsigned w,unsigned h,unsigned fps,unsigned codec,unsigned rate){
 rx_next.w=w;rx_next.h=h;rx_next.fps=fps;rx_next.codec=codec;rx_next.rate=rate;rx_reconfigure=true;
}
static void rx_audio_cb(const int16_t *d,size_t n,unsigned rate){if(!rx_reconfigure)lan_audio(d,n,rate);}
static void rx_clear_pending(void){
 av_frame_unref(h264_latest);mutexLock(&rx_mutex);rx_generation++;latest_clear(&rx_mailbox);if(rx_scaled.slot)latest_clear(&rx_scaled);mutexUnlock(&rx_mutex);
}
static void rx_video_cb(const uint8_t *d,size_t n,unsigned codec){
 if(rx_reconfigure||codec!=2||!decoder||!n||n>4*1024*1024)return;
 uint64_t started=stats_enabled?time_us():0;unsigned decoded=0;
 if(lan_take_decoder_reset()){avcodec_flush_buffers(decoder);rx_clear_pending();}
 AVPacket *p=av_packet_alloc();bool ok=false,got=false;
 if(p&&av_new_packet(p,(int)n)>=0){
   memcpy(p->data,d,n);
   if(avcodec_send_packet(decoder,p)>=0){
     int rc;ok=true;
     while((rc=avcodec_receive_frame(decoder,frame))==0){
       if((frame->flags&AV_FRAME_FLAG_CORRUPT)||frame->decode_error_flags){ok=false;continue;}
       decoded++;av_frame_unref(h264_latest);
       if(av_frame_ref(h264_latest,frame)<0)ok=false;else got=true;
     }
     if(rc!=AVERROR(EAGAIN)&&rc!=AVERROR_EOF)ok=false;
   }
 }
 av_packet_free(&p);
 uint64_t elapsed=stats_enabled?time_us()-started:0;
 if(!ok){lan_h264_resync();rx_clear_pending();}
 LanStats stamp=lan_get_stats();
 mutexLock(&rx_mutex);
 if(stats_enabled){rx_decoded+=decoded;perf_hist_add(&rx_hist,elapsed);}
 if(ok&&got)latest_offer(&rx_mailbox,h264_latest,stamp.capture_valid,stamp.capture_local_ms);
 mutexUnlock(&rx_mutex);
}
static const LanCallbacks rx_callbacks={rx_status_cb,rx_config_cb,rx_video_cb,rx_audio_cb};
static void rx_loop(void *unused){
 (void)unused;
 while(atomic_load(&rx_running)){
   unsigned work=lan_update((uint32_t)(time_us()/1000u),NULL,&rx_callbacks);
   bool active=lan_active();LanStats counters=lan_get_stats();
   mutexLock(&rx_mutex);rx_cached=counters;mutexUnlock(&rx_mutex);
   if(!active||rx_reconfigure)break;
   svcSleepThread(work?100000:1000000);
 }
 mutexLock(&rx_mutex);
 if(!lan_active())rx_result=RX_END;
 else if(rx_reconfigure){latest_clear(&rx_mailbox);rx_result=RX_CONFIG;}
 mutexUnlock(&rx_mutex);
}
/* Optional third-core scaler. RX owns the decoder and raw mailbox producer;
 * this worker consumes only the newest decoded reference and independently
 * performs the exact same swscale conversion as main. The RGBA pool is
 * bounded by its worker/output/main/diagnostic references and is recycled. */
static void rx_scale_loop(void *unused){
 (void)unused;
 AVFrame *src=av_frame_alloc(),*dst=av_frame_alloc();
 AVBufferPool *pool=av_buffer_pool_init((size_t)W*H*4+64,NULL);
 struct SwsContext *ctx=NULL;
 if(!src||!dst||!pool)goto fail;
 while(atomic_load(&rx_scale_running)){
   bool valid=false,got=false;uint32_t stamp=0,gen=0;
   mutexLock(&rx_mutex);got=latest_take(&rx_mailbox,src,&valid,&stamp);gen=rx_generation;mutexUnlock(&rx_mutex);
   if(!got){svcSleepThread(1000000);continue;}
   uint64_t started=stats_enabled?time_us():0;
   av_frame_unref(dst);
   dst->buf[0]=av_buffer_pool_get(pool);
   if(!dst->buf[0])goto fail;
   dst->width=W;dst->height=H;dst->format=AV_PIX_FMT_RGBA;
   dst->data[0]=dst->buf[0]->data;dst->linesize[0]=W*4;
   ctx=sws_getCachedContext(ctx,src->width,src->height,src->format,W,H,AV_PIX_FMT_RGBA,
      filter_flags(),NULL,NULL,NULL);
   if(!ctx||sws_scale(ctx,(const uint8_t*const*)src->data,src->linesize,0,src->height,dst->data,dst->linesize)!=H)goto fail;
   av_frame_unref(src);
   mutexLock(&rx_mutex);
   if(stats_enabled)perf_hist_add(&rx_scale_hist,time_us()-started);
   if(gen==rx_generation&&atomic_load(&rx_scale_running)){
     latest_offer(&rx_scaled,dst,valid,stamp);rx_scaled_count++;
   }
   mutexUnlock(&rx_mutex);
   av_frame_unref(dst);
   svcSleepThread(100000);
 }
 goto done;
 fail:atomic_store(&rx_scale_failed,true);
 done:sws_freeContext(ctx);av_frame_free(&src);av_frame_free(&dst);av_buffer_pool_uninit(&pool);
}
static void rx_scale_stop(void){
 if(!rx_scale_open)return;
 atomic_store(&rx_scale_running,false);threadWaitForExit(&rx_scale_thread);threadClose(&rx_scale_thread);
 rx_scale_open=false;
 mutexLock(&rx_mutex);av_frame_free(&rx_scaled.slot);mutexUnlock(&rx_mutex);
}
static void rx_scale_start(int rx_core,unsigned main_core,u64 mask){
 if(rx_core<0||(lan_width==W&&lan_height==H))return; // do not add a full RGBA copy at native display size
 int core=-1;
 for(unsigned i=0;i<3;i++)if(i!=main_core&&(int)i!=rx_core&&(mask&(1ull<<i))){core=(int)i;break;}
 if(core<0)return;
 AVFrame *slot=av_frame_alloc();if(!slot)return;
 mutexLock(&rx_mutex);rx_scaled=(LatestFrame){.slot=slot};mutexUnlock(&rx_mutex);
 perf_hist_reset(&rx_scale_hist);rx_scaled_count=0;atomic_store(&rx_scale_failed,false);
 atomic_store(&rx_scale_running,true);
 Result r=threadCreate(&rx_scale_thread,rx_scale_loop,NULL,NULL,0x80000,0x2d,core);
 if(R_FAILED(r)){atomic_store(&rx_scale_running,false);mutexLock(&rx_mutex);av_frame_free(&rx_scaled.slot);mutexUnlock(&rx_mutex);return;}
 if(R_FAILED(threadStart(&rx_scale_thread))){threadClose(&rx_scale_thread);atomic_store(&rx_scale_running,false);mutexLock(&rx_mutex);av_frame_free(&rx_scaled.slot);mutexUnlock(&rx_mutex);return;}
 rx_scale_open=true;
}
static bool rx_start(void){
 if(rx_attempted||rx_open||!input_thread_open||backend!=UI_BACKEND_CEMU||lan_codec!=2||!decoder||!h264_latest)return false;
 rx_attempted=true;
 rx_mailbox=(LatestFrame){.slot=av_frame_alloc()};rx_present=av_frame_alloc();
 if(!rx_mailbox.slot||!rx_present)goto fail;
 rx_reconfigure=false;rx_result=RX_RUN;rx_status[0]=0;
 rx_cached=rx_main_stats=lan_get_stats();rx_decoded=0;rx_skipped=0;rx_generation=0;rx_scaled_count=0;rx_scaled=(LatestFrame){0};perf.previous_replaced=0;
 perf_hist_reset(&rx_hist);mutexInit(&rx_mutex);atomic_store(&rx_running,true);
 /* Only choose a distinct permitted core within documented application IDs. */
 u64 core_mask=0;int core=-2;unsigned main_core=svcGetCurrentProcessorNumber();
 if(R_SUCCEEDED(svcGetInfo(&core_mask,InfoType_CoreMask,CUR_PROCESS_HANDLE,0))){
   for(unsigned i=0;i<3;i++)if(i!=main_core&&(core_mask&(1ull<<i))){core=(int)i;break;}
 }
 Result thread_rc=threadCreate(&rx_thread,rx_loop,NULL,NULL,0x80000,0x2c,core);
 if(R_FAILED(thread_rc)&&core!=-2){core=-2;thread_rc=threadCreate(&rx_thread,rx_loop,NULL,NULL,0x80000,0x2c,-2);}
 if(R_FAILED(thread_rc))goto fail;
 if(R_FAILED(threadStart(&rx_thread))){threadClose(&rx_thread);goto fail;}
 rx_open=true;rx_scale_start(core,main_core,core_mask);return true;
 fail:
 atomic_store(&rx_running,false);av_frame_free(&rx_mailbox.slot);av_frame_free(&rx_present);return false;
}
static void rx_stop(void){
 if(!rx_open)return;
 atomic_store(&rx_running,false);rx_scale_stop();threadWaitForExit(&rx_thread);threadClose(&rx_thread);
 /* Join before releasing codec, socket, audio or mailbox memory. */
 rx_open=false;av_frame_free(&rx_mailbox.slot);av_frame_free(&rx_present);
}
static enum RxResult rx_collect(bool *got){
 LanStats counters;bool valid=false;uint32_t stamp=0;
 if(rx_scale_open&&atomic_load(&rx_scale_failed))rx_scale_stop();
 mutexLock(&rx_mutex);
 *got=(!qol.fps||qol_frame_due(&pacer,qol.fps,time_us()))&&latest_take(rx_scale_open?&rx_scaled:&rx_mailbox,rx_present,&valid,&stamp);
 counters=rx_cached;
 if(stats_enabled){
   perf.decoded+=rx_decoded;rx_decoded=0;
   perf_hist_merge(&perf.decode_hist,&rx_hist);
   if(rx_hist.max_us>perf.decode_max)perf.decode_max=rx_hist.max_us;
   perf_hist_reset(&rx_hist);
   perf_hist_merge(&perf.worker_scale_hist,&rx_scale_hist);perf_hist_reset(&rx_scale_hist);
   perf.scaled_frames+=rx_scaled_count;rx_scaled_count=0;
 }
 rx_skipped=rx_mailbox.replaced+rx_scaled.replaced;enum RxResult result=rx_result;
 mutexUnlock(&rx_mutex);
 rx_main_stats=counters;if(*got){perf.capture_valid=valid;perf.capture_local_ms=stamp;}
 return result;
}

static void disconnect(void){
 rx_stop();rx_attempted=false;pacer=(QolPacer){0};
 input_stop();perf_close();system_buttons_stop();system_buttons_attempted=false;
 if(mode==MODE_LAN_STREAM)lan_stop();
 else if(mode>=MODE_PIPE_PAIR)vanilla_stop();
 vid_close();sound_close();
 mode=MODE_HOME;focus=5;dirty=true;
}
static void choose_backend(UiBackend b){
 backend=connect_backend=b;focus=(unsigned)b;save();
 snprintf(note,sizeof note,"%s",b==UI_BACKEND_NATIVE?"Native pairing is not available yet. Check radio diagnostics.":b==UI_BACKEND_CEMU?"Start the Cemu bridge and open Separate GamePad view.":b==UI_BACKEND_LAN?"Start the Wii U input and video plugins.":"Set bridge address and pair your Wii U.");dirty=true;
}
static void home_action(UiAction a,bool *quit){
 if(a>=UI_ACTION_NATIVE&&a<=UI_ACTION_CEMU){choose_backend((UiBackend)(a-UI_ACTION_NATIVE));return;}
 switch(a){
 case UI_ACTION_ADDRESS:{
   if(backend==UI_BACKEND_NATIVE){diagnostics();break;}
   char s[32];uint32_t dest;bool is_lan=backend==UI_BACKEND_LAN,is_cemu=backend==UI_BACKEND_CEMU;
   if(ask(s,sizeof s,is_cemu?"Private IPv4 address of your Cemu PC":is_lan?"Private IPv4 address of your Wii U":"Private IPv4 address of your Linux bridge",is_cemu?cemu_ip:is_lan?wiiu_ip:ip,15)){
     if(private_ip(s,&dest)){
       if(is_cemu){cemu_server=dest;snprintf(cemu_ip,sizeof cemu_ip,"%s",s);snprintf(note,sizeof note,"Cemu PC address set. Select Connect.");}
       else if(is_lan){wiiu_server=dest;snprintf(wiiu_ip,sizeof wiiu_ip,"%s",s);snprintf(note,sizeof note,"Wii U address set. Start the compatible Wii U plugins, then Connect.");}
       else{if(dest!=server){paired=false;memset(&pairing,0,sizeof pairing);}server=dest;snprintf(ip,sizeof ip,"%s",s);snprintf(note,sizeof note,"Bridge configured. Pair your Wii U.");}
       save();
     }else snprintf(note,sizeof note,"Enter a private IPv4 address (192.168.x.x, 10.x.x.x or 172.16-31.x.x).");
   }break;
 }
 case UI_ACTION_PREV_REGION:region=(region+6)%7;save();break;
 case UI_ACTION_NEXT_REGION:region=(region+1)%7;save();break;
 case UI_ACTION_PAIR:
   if(backend==UI_BACKEND_NATIVE){diagnostics();break;}
   if(backend==UI_BACKEND_CEMU){snprintf(note,sizeof note,"Run Cemu Bridge on PC, select Vanilla profile and Separate GamePad view.");break;}
   if(backend==UI_BACKEND_LAN){snprintf(note,sizeof note,"LAN mode does not use GamePad pairing. Install/start the Wii U plugins and set the Wii U IP.");break;}
   if(!net_ready||!server){snprintf(note,sizeof note,"Set the Linux bridge address first.");break;}
   mode=MODE_SYMBOLS;count=code=0;pair_focus=1;break;
 case UI_ACTION_CONNECT:
   pacer=(QolPacer){0};
   if(backend==UI_BACKEND_NATIVE){diagnostics();break;}
   if(!net_ready){snprintf(note,sizeof note,"Socket service unavailable.");break;}
   if(backend==UI_BACKEND_LAN||backend==UI_BACKEND_CEMU){
     uint32_t destination=backend==UI_BACKEND_CEMU?cemu_server:wiiu_server;
     if(!destination){snprintf(note,sizeof note,"Set the host address first.");break;}
     rx_attempted=false;lan_decode_failed=false;lan_width=lan_height=lan_rate=0;lan_codec=0xff;
     if(!lan_start(destination)){snprintf(note,sizeof note,"Could not start the LAN connection.");break;}
     menu_stop();mode=MODE_LAN_STREAM;if(stats_enabled)perf_reset();input_start();snprintf(note,sizeof note,backend==UI_BACKEND_CEMU?"Contacting the Cemu bridge...":"Contacting the Wii U input and stream plugins...");
   }else{
     if(!server||!paired){snprintf(note,sizeof note,"Pair this Wii U before connecting.");break;}
     vanilla_set_region(region);int rc=vanilla_start(server,pairing.bssid,pairing.psk);
     if(!rc){menu_stop();mode=MODE_PIPE_STREAM;snprintf(note,sizeof note,"Connecting to the Linux bridge...");}
     else snprintf(note,sizeof note,"Could not start connection (%d).",rc);
   }break;
 case UI_ACTION_DIAGNOSTICS:if(backend==UI_BACKEND_NATIVE)diagnostics_scan();else diagnostics();break;
 case UI_ACTION_STATUS:diagnostics();break;
 case UI_ACTION_QOL:mode=MODE_QOL;focus=0;snprintf(note,sizeof note,"Tap a setting or press A to cycle.");break;
 case UI_ACTION_FILTER:qol_change(&qol,QOL_CHANGE_FILTER);save_qol();snprintf(note,sizeof note,"Filter: %s.",qol_filter_name(qol.filter));break;
 case UI_ACTION_FRAME_LIMIT:qol_change(&qol,QOL_CHANGE_FPS);save_qol();snprintf(note,sizeof note,"Display FPS: %s. Input stays responsive.",qol_fps_name(qol.fps));break;
 case UI_ACTION_VOLUME:qol_change(&qol,QOL_CHANGE_VOLUME);save_qol();snprintf(note,sizeof note,"Game volume: %u%%.",qol.volume);break;
 case UI_ACTION_MENU_MUSIC:qol_change(&qol,QOL_CHANGE_MENU_MUSIC);save_qol();snprintf(note,sizeof note,"Local menu music: %s.",qol.menu_music?"ON":"OFF");break;
 case UI_ACTION_QOL_RESET:qol_change(&qol,QOL_CHANGE_RESET);save_qol();snprintf(note,sizeof note,"Video/audio defaults restored. Connection settings kept.");break;
 case UI_ACTION_SETUP:mode=MODE_SETUP;focus=0;snprintf(note,sizeof note,"Configure this connection.");break;
 case UI_ACTION_CANCEL:if(mode==MODE_QOL){mode=MODE_SETUP;focus=backend==UI_BACKEND_PIPE?4:1;}else{mode=MODE_HOME;focus=4;}break;
 case UI_ACTION_STATS:stats_enabled=!stats_enabled;snprintf(note,sizeof note,"Stream statistics %s. %s",stats_enabled?"ON":"OFF",stats_enabled?"Local log capped at 64 KiB. No IPs/keys.":"No new logs.");break;
 case UI_ACTION_EXIT:*quit=true;break;
 default:break;
 }
 dirty=true;
}
static unsigned action_focus(UiAction a,unsigned current){
 UiState state=make_ui();for(unsigned i=0;i<ui_action_count(&state);i++)if(ui_select_action(&state,i)==a)return i;
 return current;
}
int main(void){
 if(!display_open()){
   consoleInit(NULL);printf("Vanilla: graphical display initialization failed.\nPress + to exit.\n");
   padConfigureInput(1,HidNpadStyleSet_NpadStandard);PadState p;padInitializeDefault(&p);
   while(appletMainLoop()){padUpdate(&p);if(padGetButtonsDown(&p)&HidNpadButton_Plus)break;consoleUpdate(NULL);}
   consoleExit(NULL);return 1;
 }
 Result sock=socketInitializeDefault();net_ready=R_SUCCEEDED(sock);
 if(!net_ready)snprintf(note,sizeof note,"Network initialization failed (%08x).",sock);
 vanilla_install_logger(quiet);load();refresh_network();
 padConfigureInput(1,HidNpadStyleSet_NpadStandard);PadState pad;padInitializeDefault(&pad);hidInitializeTouchScreen();
 bool touch_down=false, quit=false, tried_pipe_audio=false;
 MenuControls menu_nav={0};
 while(appletMainLoop()&&!quit){
   bool lan_work=false;
   padUpdate(&pad);u64 down=padGetButtonsDown(&pad),held=padGetButtons(&pad);
   HidTouchScreenState touch={0};bool touching=hidGetTouchScreenStates(&touch,1)>0&&touch.count;
   UiAction hit=UI_ACTION_NONE;
   if(!video&&touching&&!touch_down){UiState s=make_ui();hit=ui_hit(&s,touch.touches[0].x,touch.touches[0].y);}
   touch_down=touching;
   MenuMove move={0};
   const bool in_menu=mode==MODE_HOME||mode==MODE_SETUP||mode==MODE_QOL||mode==MODE_SYMBOLS;
   if(in_menu&&appletGetFocusState()==AppletFocusState_InFocus){
     HidAnalogStickState stick=padGetStickPos(&pad,0);
     uint32_t menu_ms=(uint32_t)(armTicksToNs(armGetSystemTick())/1000000u);
     /* Both navigation sources repeat with the same timing. D-pad has
        priority even while held, and gameplay still receives raw input. */
     move=menu_controls_update(&menu_nav,stick.x,stick.y,
       !!(held&HidNpadButton_Left),!!(held&HidNpadButton_Right),
       !!(held&HidNpadButton_Up),!!(held&HidNpadButton_Down),menu_ms);
   }else menu_controls_reset(&menu_nav);
   if(mode==MODE_HOME||mode==MODE_SETUP||mode==MODE_QOL){
     UiState state=make_ui();
     if(move.dx||move.dy){focus=ui_move_focus(&state,focus,move.dx,move.dy);dirty=true;}
     UiAction a=hit;
     if(mode==MODE_HOME){
       if(down&HidNpadButton_Plus)a=UI_ACTION_EXIT;
       else if(down&(HidNpadButton_X|HidNpadButton_Y))a=UI_ACTION_SETUP;
       else if((down&HidNpadButton_ZL)&&(backend==UI_BACKEND_LAN||backend==UI_BACKEND_CEMU))a=UI_ACTION_STATS;
     }else if(mode==MODE_QOL){
       if(down&HidNpadButton_B)a=UI_ACTION_CANCEL;
     }else{
       if(down&HidNpadButton_B)a=UI_ACTION_CANCEL;
       else if((down&HidNpadButton_Y)&&backend==UI_BACKEND_PIPE)a=UI_ACTION_PAIR;
       else if((down&HidNpadButton_X)&&backend!=UI_BACKEND_NATIVE)a=UI_ACTION_ADDRESS;
       else if((down&HidNpadButton_ZL)&&(backend==UI_BACKEND_LAN||backend==UI_BACKEND_CEMU))a=UI_ACTION_STATS;
       else if((down&HidNpadButton_L)&&(backend==UI_BACKEND_PIPE||backend==UI_BACKEND_NATIVE))a=UI_ACTION_PREV_REGION;
       else if((down&HidNpadButton_R)&&(backend==UI_BACKEND_PIPE||backend==UI_BACKEND_NATIVE))a=UI_ACTION_NEXT_REGION;
     }
     if(a==UI_ACTION_NONE&&(down&HidNpadButton_A))a=ui_select_action(&state,focus);
     if(a!=UI_ACTION_NONE){focus=action_focus(a,focus);home_action(a,&quit);menu_controls_reset(&menu_nav);tried_pipe_audio=false;}
   }else if(mode==MODE_SYMBOLS){
     if(move.dx||move.dy){pair_focus=menu_pair_move(pair_focus,move);dirty=true;}
     int k=(down&HidNpadButton_X)?0:(down&HidNpadButton_Y)?2:(down&HidNpadButton_R)?3:(down&HidNpadButton_A)?(int)pair_focus:-1;
     if(hit>=UI_ACTION_SPADE&&hit<=UI_ACTION_CLUB)k=hit-UI_ACTION_SPADE;
     if((down&HidNpadButton_B)||hit==UI_ACTION_CANCEL){mode=MODE_SETUP;focus=0;menu_controls_reset(&menu_nav);dirty=true;}
     else if(k>=0){
       code=code*10+(unsigned)k;++count;pair_focus=(unsigned)k;menu_controls_reset(&menu_nav);dirty=true;
       if(count==4){
         vanilla_set_region(region);int rc=vanilla_sync((uint16_t)code,server);
         if(!rc){menu_stop();mode=MODE_PIPE_PAIR;snprintf(note,sizeof note,"Waiting for the Linux bridge to pair with your Wii U...");}
         else{mode=MODE_SETUP;focus=0;snprintf(note,sizeof note,"Pairing could not start (%d).",rc);}
       }
     }
   }else{
     const u64 combo=HidNpadButton_L|HidNpadButton_R|HidNpadButton_Minus;
     if((video&&((held&combo)==combo||system_buttons_take_back()))||(!video&&((down&HidNpadButton_B)||hit==UI_ACTION_CANCEL))){
       disconnect();snprintf(note,sizeof note,"Disconnected.");continue;
     }
     if(mode==MODE_LAN_STREAM){
       if(input_thread_open)(void)system_buttons_home();
       if(rx_open){
         bool got=false;enum RxResult result=rx_collect(&got);
         if(result==RX_END){
           rx_stop();disconnect();if(rx_status[0])snprintf(note,sizeof note,"%s",rx_status);
         }else if(result==RX_CONFIG){
           rx_stop();rx_attempted=false;pacer=(QolPacer){0};
           lan_config(rx_next.w,rx_next.h,rx_next.fps,rx_next.codec,rx_next.rate);
           lan_h264_require_idr();if(lan_decode_failed)disconnect();
         }else if(got){
           lan_work=true;
           present((const uint8_t *const*)rx_present->data,rx_present->linesize,
                   rx_present->width,rx_present->height,rx_present->format,rx_present);
           av_frame_unref(rx_present);
         }
       }else{
         LanInput in={0};if(!input_thread_open)in=make_lan_input(&pad,held,false);
         lan_work=lan_update((uint32_t)(time_us()/1000u),&in,&callbacks)>0;
         if(!lan_active()||lan_decode_failed)disconnect();
         else {
           if(h264_latest&&h264_latest->width>0){
             lan_work=true;
             present((const uint8_t *const*)h264_latest->data,h264_latest->linesize,
                     h264_latest->width,h264_latest->height,h264_latest->format,h264_latest);
             av_frame_unref(h264_latest);
           }
           (void)rx_start();
         }
       }
       perf_idle();
     }else{
       if(mode==MODE_PIPE_STREAM)inputs(&pad,held);
       vanilla_event_t e;
       const bool pipe_stream=mode==MODE_PIPE_STREAM;
       uint64_t batch_started=pipe_stream?time_us():0;
       for(unsigned i=0;pipe_batch_can_poll(i,pipe_stream,batch_started,
                       pipe_stream&&i?time_us():batch_started)&&vanilla_poll_event(&e);++i){
         bool stop=false;
         if(e.type==VANILLA_EVENT_SYNC&&mode==MODE_PIPE_PAIR&&e.size>=sizeof(vanilla_sync_event_t)){
           vanilla_sync_event_t s;memcpy(&s,e.data,sizeof s);
           if(s.status==VANILLA_SUCCESS){pairing=s.data;paired=true;save();snprintf(note,sizeof note,"Paired. Select Connect.");}
           else snprintf(note,sizeof note,"Pairing failed (%d).",s.status);
           stop=true;
         }else if(e.type==VANILLA_EVENT_ERROR&&e.size>=sizeof(int)){
           int err;memcpy(&err,e.data,sizeof err);
           if(err==VANILLA_ERR_CONNECTED){if(!video){snprintf(note,sizeof note,"Connected to bridge; waiting for video.");dirty=true;}}
           else{snprintf(note,sizeof note,"Connection ended (%d). Check the Linux bridge.",err);stop=true;}
         }else if(e.type==VANILLA_EVENT_VIDEO&&mode==MODE_PIPE_STREAM){
           if(!decoder&&!vid_open(AV_CODEC_ID_H264)){snprintf(note,sizeof note,"Could not initialize the H264 decoder.");stop=true;}
           if(decoder)pixels(e.data,e.size);
         }else if(e.type==VANILLA_EVENT_AUDIO&&mode==MODE_PIPE_STREAM){
           /* Upstream Vanilla uses signed 16-bit LE stereo at 48 kHz.
              Accept audio independently of video; reuse bounded unindexed
              PCM reassembly and AudioOut worker, not LAN sequence IDs. */
           if(e.size&&e.size<=AB&&!(e.size%4)){
             if(!tried_pipe_audio){tried_pipe_audio=true;sound_open();audio_worker_start();}
             if(sound)audio_lan_push(e.data,e.size,false,0);
           }
         }
         vanilla_free_event(&e);
         if(stop){disconnect();break;}
       }
       /* Keep decoding every H264 reference packet, but never block on a
          display buffer for each already-queued Pipe frame. Present the newest
          decoded frame once per bounded drain, just like LAN's fallback.
          If no new frame arrives, retain the previous display. */
       if(mode==MODE_PIPE_STREAM&&h264_latest&&h264_latest->width>0){
         present((const uint8_t *const*)h264_latest->data,h264_latest->linesize,
                 h264_latest->width,h264_latest->height,h264_latest->format,h264_latest);
         av_frame_unref(h264_latest);
       }
     }
   }
   if(video&&!system_buttons_attempted&&appletGetFocusState()==AppletFocusState_InFocus){system_buttons_attempted=true;system_buttons_start();}
   // Release all custom system buttons when focus leaves the application.
   if(system_buttons_attempted&&appletGetFocusState()!=AppletFocusState_InFocus){system_buttons_stop();system_buttons_attempted=false;}
   menu_update();
   draw_ui();
   /* Yield after work, but do not add a fixed 3 ms after each LAN frame.
      Keep a real 1 ms wait while idle rather than busy-polling UDP. */
   svcSleepThread(mode==MODE_LAN_STREAM?(lan_work?100000:1000000):(video?3000000:12000000));
 }
 if(mode>=MODE_PIPE_PAIR)disconnect();else {vid_close();sound_close();}
 system_buttons_stop();
 menu_music_close();
 if(net_ready)socketExit();
 if(display)framebufferClose(&fb);
 return 0;
}

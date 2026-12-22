/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef AUDIO_JITTER_H
#define AUDIO_JITTER_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
/* All indices count stereo frames, wrapping uint32_t. Sender and receiver
 * clocks need not agree. Slot age is receiver queue dwell, not network RTT. */
#define AJ_FRAMES 256u
#define AJ_BYTES (AJ_FRAMES*4u)
#define AJ_SLOTS 16u
#define AJ_MIN 2u
#define AJ_MAX 6u
#define AJ_LEGACY_MAX 12u
typedef struct { bool full; uint32_t index; uint64_t arrival; uint8_t pcm[AJ_BYTES]; } AJSlot;
typedef struct {
 uint32_t packets,missing,reordered,late,dropped,underruns,submit_errors,concealed,hw_empty;
 uint32_t rx_gap_max_us,pump_gap_max_us,starve_max_us;
 uint64_t starve_total_us;
 unsigned target,buffered,age_ms;
} AJStats;
typedef struct {
 AJSlot slot[AJ_SLOTS]; AJStats stats;
 bool started,known,indexed,have_newest,hw_empty_latched,ever_started;
 uint32_t next,newest,legacy_next;
 unsigned fill;
 uint8_t partial[AJ_BYTES];
 uint64_t last_bad,last_rx,partial_arrival,last_pump,starve_since;
} AudioJitter;
static inline void aj_reset(AudioJitter *j){memset(j,0,sizeof *j);j->stats.target=3;}
static inline AJSlot *aj_slot(AudioJitter *j,uint32_t index){return &j->slot[(index/AJ_FRAMES)%AJ_SLOTS];}
static inline unsigned aj_count(const AudioJitter *j){unsigned n=0;for(unsigned i=0;i<AJ_SLOTS;i++)n+=j->slot[i].full;return n;}
static inline void aj_bad(AudioJitter *j,uint64_t now){if(j->stats.target<AJ_MAX)j->stats.target++;j->last_bad=now;}
static inline void aj_clear_slots(AudioJitter *j){for(unsigned i=0;i<AJ_SLOTS;i++){j->stats.dropped+=j->slot[i].full;j->slot[i].full=false;}}
static inline void aj_put(AudioJitter *j,uint32_t index,const uint8_t *pcm,uint64_t now,bool indexed){
 if(!j->known||j->indexed!=indexed){aj_clear_slots(j);j->known=true;j->indexed=indexed;j->next=index;j->started=false;j->ever_started=false;j->have_newest=false;}
 if(indexed&&j->have_newest&&(int32_t)(index-j->newest)<0)j->stats.reordered++;
 if(!j->have_newest||(int32_t)(index-j->newest)>0){j->newest=index;j->have_newest=true;}
 int32_t delta=(int32_t)(index-j->next);
 if(delta<0){if(!j->started&&delta>=-(int32_t)(AJ_MAX*AJ_FRAMES)){j->next=index;delta=0;}else{j->stats.late++;return;}}
 if(delta>=(int32_t)(AJ_SLOTS*AJ_FRAMES)){
  if(indexed)j->stats.missing+=(unsigned)delta/AJ_FRAMES-aj_count(j);
  aj_clear_slots(j);j->next=index;j->started=false;j->ever_started=false;delta=0;
 }
 unsigned cap=indexed?AJ_MAX:AJ_LEGACY_MAX;
 while((uint32_t)delta/AJ_FRAMES>=cap){AJSlot *s=aj_slot(j,j->next);
  if(s->full&&s->index==j->next){s->full=false;j->stats.dropped++;}else if(indexed)j->stats.missing++;
  j->next+=AJ_FRAMES;delta-=AJ_FRAMES;
 }
 AJSlot *s=aj_slot(j,index);
 if(s->full){j->stats.late++;return;}
 s->full=true;s->index=index;s->arrival=now;memcpy(s->pcm,pcm,AJ_BYTES);
}
static inline void aj_push(AudioJitter *j,const void *pcm,unsigned bytes,uint64_t now,bool indexed,uint32_t index){
 j->stats.packets++;
 if(j->last_rx&&now>=j->last_rx&&now-j->last_rx>j->stats.rx_gap_max_us)j->stats.rx_gap_max_us=(uint32_t)(now-j->last_rx);
 j->last_rx=now;
 if(indexed&&bytes==AJ_BYTES&&!(index&(AJ_FRAMES-1u))){aj_put(j,index,pcm,now,true);return;}
 /* Legacy variable packet sizes, including resampled native Wii U, are
  * fragmented into fixed playout blocks on the receiving clock. */
 if(j->indexed){j->fill=0;j->legacy_next=0;}
 const uint8_t *p=pcm;
 while(bytes){unsigned n=AJ_BYTES-j->fill;if(n>bytes)n=bytes;
  if(!j->fill)j->partial_arrival=now;
  memcpy(j->partial+j->fill,p,n);j->fill+=n;p+=n;bytes-=n;
  if(j->fill==AJ_BYTES){aj_put(j,j->legacy_next,j->partial,j->partial_arrival,false);j->legacy_next+=AJ_FRAMES;j->fill=0;}
 }
}
/* Let the already-bounded adaptive reserve live in DMA when CPU polling is
 * delayed. Only chronological blocks enter DMA; missing predecessors stay
 * reorderable until deadline. Total HW+SW still capped by the caller. */
static inline unsigned aj_hw_limit(const AudioJitter *j){return j->stats.target;}
/* No artificial clock; actual AudioOut release determines playout. */
static inline void aj_note_pump(AudioJitter *j,uint64_t now){
 if(j->last_pump&&now>=j->last_pump&&now-j->last_pump>j->stats.pump_gap_max_us)j->stats.pump_gap_max_us=(uint32_t)(now-j->last_pump);
 j->last_pump=now;
}
static inline void aj_note_submitted(AudioJitter *j,uint64_t now){
 j->hw_empty_latched=false;
 if(j->starve_since&&now>=j->starve_since){uint64_t duration=now-j->starve_since;j->stats.starve_total_us+=duration;if(duration>j->stats.starve_max_us)j->stats.starve_max_us=(uint32_t)duration;j->starve_since=0;}
}
static inline bool aj_pop(AudioJitter *j,uint8_t *dest,unsigned hw,uint64_t now){
 if(hw>=aj_hw_limit(j))return false;
 unsigned count=aj_count(j);
 if(hw)aj_note_submitted(j,now);
 if(j->started&&hw==0&&!j->hw_empty_latched){
   j->stats.hw_empty++;j->hw_empty_latched=true;aj_bad(j,now);
   /* DMA empty isn't the same as absent PCM. Refill immediately when any
    * chronological block remains rather than forcing a second full prefill. */
   if(!count){j->stats.underruns++;j->started=false;j->starve_since=now;}
 }
 if(!j->started){
   /* First connection needs the adaptive startup reserve. After a short
    * starvation, a two-block re-prime is enough; waiting for 6 guarantees
    * an additional ~32ms of silence even when new PCM has arrived. */
   unsigned threshold=j->ever_started?AJ_MIN:j->stats.target;
   if(count+hw<threshold)return false;
   j->started=true;j->ever_started=true;j->last_bad=now;
 }
 if(now-j->last_bad>5000000u&&j->stats.target>AJ_MIN){j->stats.target--;j->last_bad=now;}
 AJSlot *s=aj_slot(j,j->next);
 if(s->full&&s->index==j->next){memcpy(dest,s->pcm,AJ_BYTES);s->full=false;j->next+=AJ_FRAMES;return true;}
 /* A demonstrated missing block gets one silent replacement once the
  * playout deadline is close. Never invent indefinite audio during silence. */
 if(!count||hw>1){return false;}
 if(j->indexed){j->stats.missing++;j->stats.concealed++;}
 memset(dest,0,AJ_BYTES);j->next+=AJ_FRAMES;aj_bad(j,now);return true;
}
static inline AJStats aj_snapshot(AudioJitter *j,unsigned hw,uint64_t now){
 AJStats s=j->stats;s.buffered=aj_count(j)+hw;
 uint64_t oldest=now;for(unsigned i=0;i<AJ_SLOTS;i++)if(j->slot[i].full&&j->slot[i].arrival<oldest)oldest=j->slot[i].arrival;
 s.age_ms=(unsigned)((now-oldest)/1000u);
 if(j->starve_since&&now>=j->starve_since){uint64_t duration=now-j->starve_since;s.starve_total_us+=duration;if(duration>s.starve_max_us)s.starve_max_us=(uint32_t)duration;}
 j->stats.rx_gap_max_us=0;j->stats.pump_gap_max_us=0;j->stats.starve_max_us=0;
 return s;
}
#endif

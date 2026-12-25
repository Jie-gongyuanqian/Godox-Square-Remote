// st.cfg is the normal scene. SOLO uses a RAM overlay. Neither a power repeat
// nor a serial query can accidentally commit the temporary OFF mask to NVS.
static const char *send_scene(Profile next,bool store_scene){
 if(!valid_profile(&next))return "PROFILE_CONFLICT";
 Profile old=operating(&st);
 unsigned mask=visible(&old)|visible(&next);
 Profile wire=next;
 // Include retired addresses as OFF for this transition only. Broadcast sends
 // OFF before M, and B3 00 first on exit / B3 01 last when HSS is requested.
 wire.active=mask;wire.n=group_count(mask);
 st.sent=0;
 const char *err=broadcast(&wire,mask,true,false,emit_frame,pause_ms)?NULL:"TX_FAILED";
 if(!err&&store_scene)err=persist(next);
 if(err){
   // A failed switch must not strand an invisible lamp in M. Restore the
   // previous outputs including temporary mutes. No trigger command is used.
   old.active=mask;old.n=group_count(mask);
   pause_ms(GROUP_GAP);
   if(!broadcast(&old,mask,true,false,emit_frame,pause_ms))return "CHECK_LIGHTS";
   return err;
 }
 st.sent=visible(&next);
 return NULL;
}
static const char *audition(unsigned selected){
 if(selected&~visible(&st.cfg))return "GROUP";
 if(!selected&&!st.solo)return NULL;
 Profile out=st.cfg;
 if(selected){
    out.live.on=selected;
    if(selected==st.solo)out.live=st.audition;
    effective(&out);
 }
 const char *err=send_scene(out,false);
 if(!err){
    st.solo=selected;
    st.audition=selected?out.live:(Levels){0};
 }
 return err;
}
static const char *save_scene(int k){
 Profile next=st.cfg;
 next.slot[k]=operating(&st).live;
 next.slot_active[k]=next.active;
 next.slot_hss=(next.slot_hss&~(1u<<k))|(next.hss<<k);
 return persist(next);
}
static const char *recall_scene(int k){
 Profile next=st.cfg;
 // Use the pre-solo snapshot directly. No bright intermediate state between
 // SOLO and a new preset. A new HSS session remembers the original powers.
 transition(&next,(next.slot_hss&(1u<<k))!=0);
 next.active=next.slot_active[k];next.n=group_count(next.active);
 next.live=next.slot[k];effective(&next);
 const char *err=send_scene(next,true);
 if(!err){st.solo=0;st.audition=(Levels){0};}
 return err;
}
static const char *send_audition(Profile out,unsigned mask,bool sync,bool fast){
 if(!valid_profile(&out)||out.live.on!=st.solo)return "SOLO_ACTIVE";
 st.sent&=~mask;
 if(!broadcast(&out,mask,sync,fast,emit_frame,pause_ms))return "TX_FAILED";
 st.audition=out.live;st.sent|=mask;return NULL;
}

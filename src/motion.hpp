#pragma once
#include "cartridge.hpp"
#include <algorithm>
#include <cmath>

namespace motion {
inline const MotionClip* Find(const ModelDef& model,const std::string& name) {
    for (auto& clip:model.clips) if (clip.name==name) return &clip;
    return nullptr;
}

inline void Put(std::vector<PartKey>& track,const PartKey& key) {
    auto it=std::lower_bound(track.begin(),track.end(),key.frame,
        [](const PartKey& k,int frame){return k.frame<frame;});
    if (it!=track.end() && it->frame==key.frame) *it=key;
    else track.insert(it,key);
}

inline bool Advance(float& frame,float dt,float speed,const MotionClip& clip,bool loop) {
    frame+=dt*speed*clip.fps;
    if (frame<clip.frames) return true;
    frame=loop ? std::fmod(frame,float(clip.frames)) : float(clip.frames);
    return loop;
}

// Tracks hold their first and last poses outside the keyed interval.
// Angles interpolate unwrapped so keys at 0 and 360 make a full turn.
inline PartKey Sample(const MotionClip& clip,size_t part,float frame) {
    if (part>=clip.tracks.size() || clip.tracks[part].empty()) return {};
    const auto& track=clip.tracks[part];
    auto hi=std::upper_bound(track.begin(),track.end(),frame,
        [](float f,const PartKey& k){return f<k.frame;});
    if (hi==track.begin()) return track.front();
    auto value=*(hi-1);
    if (hi==track.end() || clip.easing==2) return value;
    float t=(frame-value.frame)/float(hi->frame-value.frame);
    if (clip.easing==1) t=t*t*(3-2*t);
    for (int i=0;i<3;++i) {
        value.offset[i]+=t*(hi->offset[i]-value.offset[i]);
        value.angles[i]+=t*(hi->angles[i]-value.angles[i]);
        value.stretch[i]+=t*(hi->stretch[i]-value.stretch[i]);
    }
    return value;
}
inline void Apply(ModelPrimitive& part,const PartKey& key) {
    for (int i=0;i<3;++i) {
        part.pos[i]+=key.offset[i];
        part.rot[i]+=key.angles[i];
        part.scale[i]*=key.stretch[i];
    }
}
}

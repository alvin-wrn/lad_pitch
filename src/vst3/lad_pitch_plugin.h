#ifndef LAD_PITCH_PLUGIN_H
#define LAD_PITCH_PLUGIN_H

#include "vst3/vst3_c_api.h"
#include "dsp/lad_pitch.h"
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

enum {
    kParamPitch  = 0,
    kParamSnap   = 1,
    kParamMix    = 2,
    kParamBypass = 3,
    kNumParams   = 4
};

#define LAD_VST3_W 540
#define LAD_VST3_H 250

typedef struct LadPitchPlugin {
    Steinberg_Vst_IComponent      comp;
    Steinberg_Vst_IAudioProcessor proc;
    Steinberg_Vst_IEditController ctrl;
    volatile LONG                 ref_count;

    Steinberg_Vst_IComponentHandler* handler;
    Steinberg_TBool                  active;
    Steinberg_TBool                  processing;
    double                           sample_rate;
    int32_t                          max_block;

    LadPitch* dsp_l;
    LadPitch* dsp_r;
    float*    tmp_l;
    float*    tmp_r;
    int32_t   tmp_cap;

    /* Live parameters */
    volatile float pitch_st;  /* -48.0 .. +48.0 (or manual limits) */
    volatile float pitch_lo;  /* UI display/slider min */
    volatile float pitch_hi;  /* UI display/slider max */
    volatile int   snap;      /* 0 or 1 */
    volatile float dry_wet;   /* 0.0 .. 1.0 */
    volatile int   bypass;    /* 0 or 1 */

    /* Live metering */
    volatile float in_peak;
    volatile float out_peak;
} LadPitchPlugin;

void lad_pitch_notify_host_param(LadPitchPlugin* p, Steinberg_Vst_ParamID id, double norm, int phase);
double lad_pitch_get_param_norm(const LadPitchPlugin* p, Steinberg_Vst_ParamID id);
struct Steinberg_IPlugView* lad_pitch_create_view(LadPitchPlugin* p);

#endif /* LAD_PITCH_PLUGIN_H */

#include "vst3/lad_pitch_plugin.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#define IMPL_FROM(ptr, type, member) ((type*)((char*)(ptr) - offsetof(type, member)))

/* Unique 16-byte Class IDs for LAD Pitch */
static const Steinberg_TUID kCidProcessor = SMTG_INLINE_UID(0x4C414450, 0x49544348, 0x9A12B4C8, 0x00000001);

static void ascii_to_utf16(const char* src, Steinberg_char16* dst, int max_chars) {
    int i = 0;
    while (src[i] && i < max_chars - 1) {
        dst[i] = (Steinberg_char16)(unsigned char)src[i];
        i++;
    }
    dst[i] = 0;
}

static bool tuid_eq(const Steinberg_TUID a, const Steinberg_TUID b) {
    return memcmp(a, b, 16) == 0;
}

/* ---------------- Parameter Normalization Helpers ---------------- */

double lad_pitch_get_param_norm(const LadPitchPlugin* p, Steinberg_Vst_ParamID id) {
    if (!p) return 0.0;
    if (id == kParamPitch) {
        double v = ((double)p->pitch_st + 48.0) / 96.0;
        if (v < 0.0) v = 0.0;
        if (v > 1.0) v = 1.0;
        return v;
    } else if (id == kParamSnap) {
        return p->snap ? 1.0 : 0.0;
    } else if (id == kParamMix) {
        double v = (double)p->dry_wet;
        if (v < 0.0) v = 0.0;
        if (v > 1.0) v = 1.0;
        return v;
    } else if (id == kParamBypass) {
        return p->bypass ? 1.0 : 0.0;
    }
    return 0.0;
}

static void apply_param_norm(LadPitchPlugin* p, Steinberg_Vst_ParamID id, double norm) {
    if (!p) return;
    if (norm < 0.0) norm = 0.0;
    if (norm > 1.0) norm = 1.0;
    if (id == kParamPitch) {
        p->pitch_st = (float)(-48.0 + norm * 96.0);
    } else if (id == kParamSnap) {
        p->snap = (norm >= 0.5) ? 1 : 0;
    } else if (id == kParamMix) {
        p->dry_wet = (float)norm;
    } else if (id == kParamBypass) {
        p->bypass = (norm >= 0.5) ? 1 : 0;
    }
}

void lad_pitch_notify_host_param(LadPitchPlugin* p, Steinberg_Vst_ParamID id, double norm, int phase) {
    if (!p || !p->handler) return;
    if (phase == 0)      p->handler->lpVtbl->beginEdit(p->handler, id);
    else if (phase == 1) p->handler->lpVtbl->performEdit(p->handler, id, norm);
    else if (phase == 2) p->handler->lpVtbl->endEdit(p->handler, id);
}

/* ---------------- Shared FUnknown for LadPitchPlugin ---------------- */

static Steinberg_tresult SMTG_STDMETHODCALLTYPE plug_qi(LadPitchPlugin* p, const Steinberg_TUID iid, void** obj) {
    if (!obj) return Steinberg_kInvalidArgument;
    if (tuid_eq(iid, Steinberg_FUnknown_iid) ||
        tuid_eq(iid, Steinberg_IPluginBase_iid) ||
        tuid_eq(iid, Steinberg_Vst_IComponent_iid)) {
        *obj = &p->comp;
        InterlockedIncrement(&p->ref_count);
        return Steinberg_kResultOk;
    }
    if (tuid_eq(iid, Steinberg_Vst_IAudioProcessor_iid)) {
        *obj = &p->proc;
        InterlockedIncrement(&p->ref_count);
        return Steinberg_kResultOk;
    }
    if (tuid_eq(iid, Steinberg_Vst_IEditController_iid)) {
        *obj = &p->ctrl;
        InterlockedIncrement(&p->ref_count);
        return Steinberg_kResultOk;
    }
    *obj = NULL;
    return Steinberg_kNoInterface;
}

static Steinberg_uint32 SMTG_STDMETHODCALLTYPE plug_addref(LadPitchPlugin* p) {
    return (Steinberg_uint32)InterlockedIncrement(&p->ref_count);
}

static Steinberg_uint32 SMTG_STDMETHODCALLTYPE plug_release(LadPitchPlugin* p) {
    LONG r = InterlockedDecrement(&p->ref_count);
    if (r == 0) {
        if (p->dsp_l) lad_pitch_destroy(p->dsp_l);
        if (p->dsp_r) lad_pitch_destroy(p->dsp_r);
        free(p->tmp_l);
        free(p->tmp_r);
        if (p->handler) p->handler->lpVtbl->release(p->handler);
        free(p);
    }
    return (Steinberg_uint32)r;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_qi(void* T, const Steinberg_TUID iid, void** obj) { return plug_qi(IMPL_FROM(T, LadPitchPlugin, comp), iid, obj); }
static Steinberg_uint32  SMTG_STDMETHODCALLTYPE comp_addref(void* T)  { return plug_addref(IMPL_FROM(T, LadPitchPlugin, comp)); }
static Steinberg_uint32  SMTG_STDMETHODCALLTYPE comp_release(void* T) { return plug_release(IMPL_FROM(T, LadPitchPlugin, comp)); }

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_qi(void* T, const Steinberg_TUID iid, void** obj) { return plug_qi(IMPL_FROM(T, LadPitchPlugin, proc), iid, obj); }
static Steinberg_uint32  SMTG_STDMETHODCALLTYPE proc_addref(void* T)  { return plug_addref(IMPL_FROM(T, LadPitchPlugin, proc)); }
static Steinberg_uint32  SMTG_STDMETHODCALLTYPE proc_release(void* T) { return plug_release(IMPL_FROM(T, LadPitchPlugin, proc)); }

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_qi(void* T, const Steinberg_TUID iid, void** obj) { return plug_qi(IMPL_FROM(T, LadPitchPlugin, ctrl), iid, obj); }
static Steinberg_uint32  SMTG_STDMETHODCALLTYPE ctrl_addref(void* T)  { return plug_addref(IMPL_FROM(T, LadPitchPlugin, ctrl)); }
static Steinberg_uint32  SMTG_STDMETHODCALLTYPE ctrl_release(void* T) { return plug_release(IMPL_FROM(T, LadPitchPlugin, ctrl)); }

/* ---------------- IComponent ---------------- */

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_init(void* T, struct Steinberg_FUnknown* context) {
    (void)T; (void)context;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_term(void* T) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, comp);
    if (p->dsp_l) { lad_pitch_destroy(p->dsp_l); p->dsp_l = NULL; }
    if (p->dsp_r) { lad_pitch_destroy(p->dsp_r); p->dsp_r = NULL; }
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_get_ctrl_cid(void* T, Steinberg_TUID classId) {
    (void)T;
    memcpy(classId, kCidProcessor, 16);
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_set_io_mode(void* T, Steinberg_Vst_IoMode mode) {
    (void)T; (void)mode;
    return Steinberg_kResultOk;
}

static Steinberg_int32 SMTG_STDMETHODCALLTYPE comp_get_bus_count(void* T, Steinberg_Vst_MediaType type, Steinberg_Vst_BusDirection dir) {
    (void)T; (void)dir;
    return (type == Steinberg_Vst_MediaTypes_kAudio) ? 1 : 0;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_get_bus_info(void* T, Steinberg_Vst_MediaType type, Steinberg_Vst_BusDirection dir, Steinberg_int32 index, struct Steinberg_Vst_BusInfo* bus) {
    (void)T;
    if (!bus || type != Steinberg_Vst_MediaTypes_kAudio || index != 0) return Steinberg_kInvalidArgument;
    memset(bus, 0, sizeof(*bus));
    bus->mediaType = Steinberg_Vst_MediaTypes_kAudio;
    bus->direction = dir;
    bus->channelCount = 2;
    ascii_to_utf16(dir == Steinberg_Vst_BusDirections_kInput ? "Stereo In" : "Stereo Out", bus->name, 128);
    bus->busType = Steinberg_Vst_BusTypes_kMain;
    bus->flags = Steinberg_Vst_BusInfo_BusFlags_kDefaultActive;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_get_routing_info(void* T, struct Steinberg_Vst_RoutingInfo* inInfo, struct Steinberg_Vst_RoutingInfo* outInfo) {
    (void)T;
    if (!inInfo || !outInfo) return Steinberg_kInvalidArgument;
    *outInfo = *inInfo;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_activate_bus(void* T, Steinberg_Vst_MediaType type, Steinberg_Vst_BusDirection dir, Steinberg_int32 index, Steinberg_TBool state) {
    (void)T; (void)type; (void)dir; (void)index; (void)state;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_set_active(void* T, Steinberg_TBool state) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, comp);
    p->active = state;
    if (state) {
        if (p->dsp_l) lad_pitch_reset(p->dsp_l);
        if (p->dsp_r) lad_pitch_reset(p->dsp_r);
    }
    return Steinberg_kResultOk;
}

typedef struct LadPitchStateBlob {
    uint32_t magic; /* 'LPCH' */
    uint32_t version;
    float    pitch_st;
    float    pitch_lo;
    float    pitch_hi;
    int32_t  snap;
    float    dry_wet;
    int32_t  bypass;
} LadPitchStateBlob;

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_set_state(void* T, struct Steinberg_IBStream* state) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, comp);
    if (!state) return Steinberg_kInvalidArgument;
    LadPitchStateBlob b;
    Steinberg_int32 read_bytes = 0;
    if (state->lpVtbl->read(state, &b, (Steinberg_int32)sizeof(b), &read_bytes) != Steinberg_kResultOk ||
        read_bytes != (Steinberg_int32)sizeof(b) || b.magic != 0x4843504Cu) {
        return Steinberg_kResultFalse;
    }
    p->pitch_st = b.pitch_st;
    p->pitch_lo = (b.pitch_lo < b.pitch_hi) ? b.pitch_lo : -48.0f;
    p->pitch_hi = (b.pitch_hi > b.pitch_lo) ? b.pitch_hi :  48.0f;
    p->snap     = b.snap ? 1 : 0;
    p->dry_wet  = (b.dry_wet < 0.0f) ? 0.0f : (b.dry_wet > 1.0f ? 1.0f : b.dry_wet);
    p->bypass   = b.bypass ? 1 : 0;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE comp_get_state(void* T, struct Steinberg_IBStream* state) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, comp);
    if (!state) return Steinberg_kInvalidArgument;
    LadPitchStateBlob b;
    b.magic    = 0x4843504Cu;
    b.version  = 1;
    b.pitch_st = p->pitch_st;
    b.pitch_lo = p->pitch_lo;
    b.pitch_hi = p->pitch_hi;
    b.snap     = p->snap;
    b.dry_wet  = p->dry_wet;
    b.bypass   = p->bypass;
    Steinberg_int32 written = 0;
    return state->lpVtbl->write(state, &b, (Steinberg_int32)sizeof(b), &written);
}

/* ---------------- IAudioProcessor ---------------- */

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_set_bus_arr(void* T, Steinberg_Vst_SpeakerArrangement* inputs, Steinberg_int32 numIns, Steinberg_Vst_SpeakerArrangement* outputs, Steinberg_int32 numOuts) {
    (void)T;
    if (numIns == 1 && numOuts == 1 && inputs && outputs) {
        if ((inputs[0] == Steinberg_Vst_SpeakerArr_kStereo || inputs[0] == Steinberg_Vst_SpeakerArr_kMono) &&
            (outputs[0] == Steinberg_Vst_SpeakerArr_kStereo || outputs[0] == Steinberg_Vst_SpeakerArr_kMono)) {
            return Steinberg_kResultOk;
        }
    }
    return Steinberg_kResultFalse;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_get_bus_arr(void* T, Steinberg_Vst_BusDirection dir, Steinberg_int32 index, Steinberg_Vst_SpeakerArrangement* arr) {
    (void)T; (void)dir;
    if (!arr || index != 0) return Steinberg_kInvalidArgument;
    *arr = Steinberg_Vst_SpeakerArr_kStereo;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_can_sample_size(void* T, Steinberg_int32 symbolicSampleSize) {
    (void)T;
    return (symbolicSampleSize == Steinberg_Vst_SymbolicSampleSizes_kSample32) ? Steinberg_kResultOk : Steinberg_kResultFalse;
}

static Steinberg_uint32 SMTG_STDMETHODCALLTYPE proc_get_latency(void* T) {
    (void)T;
    return 0;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_setup(void* T, struct Steinberg_Vst_ProcessSetup* setup) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, proc);
    if (!setup) return Steinberg_kInvalidArgument;
    p->sample_rate = setup->sampleRate > 0.0 ? setup->sampleRate : 48000.0;
    p->max_block   = setup->maxSamplesPerBlock > 0 ? setup->maxSamplesPerBlock : 4096;
    uint32_t sr = (uint32_t)(p->sample_rate + 0.5);

    if (p->dsp_l) lad_pitch_destroy(p->dsp_l);
    if (p->dsp_r) lad_pitch_destroy(p->dsp_r);
    p->dsp_l = lad_pitch_create(sr);
    p->dsp_r = lad_pitch_create(sr);

    if (p->tmp_cap < p->max_block) {
        free(p->tmp_l); free(p->tmp_r);
        p->tmp_cap = p->max_block;
        p->tmp_l = (float*)calloc((size_t)p->tmp_cap, sizeof(float));
        p->tmp_r = (float*)calloc((size_t)p->tmp_cap, sizeof(float));
    }
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_set_processing(void* T, Steinberg_TBool state) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, proc);
    p->processing = state;
    if (!state) {
        p->in_peak = 0.0f;
        p->out_peak = 0.0f;
    }
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE proc_process(void* T, struct Steinberg_Vst_ProcessData* data) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, proc);
    if (!data) return Steinberg_kInvalidArgument;

    if (data->inputParameterChanges) {
        Steinberg_int32 nparams = data->inputParameterChanges->lpVtbl->getParameterCount(data->inputParameterChanges);
        for (Steinberg_int32 i = 0; i < nparams; ++i) {
            struct Steinberg_Vst_IParamValueQueue* q = data->inputParameterChanges->lpVtbl->getParameterData(data->inputParameterChanges, i);
            if (!q) continue;
            Steinberg_int32 pts = q->lpVtbl->getPointCount(q);
            if (pts > 0) {
                Steinberg_int32 off = 0;
                Steinberg_Vst_ParamValue val = 0.0;
                if (q->lpVtbl->getPoint(q, pts - 1, &off, &val) == Steinberg_kResultOk) {
                    apply_param_norm(p, q->lpVtbl->getParameterId(q), val);
                }
            }
        }
    }

    if (data->numSamples <= 0 || data->numInputs <= 0 || data->numOutputs <= 0 || !data->inputs || !data->outputs) {
        return Steinberg_kResultOk;
    }

    int32_t n = data->numSamples;
    int32_t in_ch  = data->inputs[0].numChannels;
    int32_t out_ch = data->outputs[0].numChannels;
    float** in_b   = data->inputs[0].Steinberg_Vst_AudioBusBuffers_channelBuffers32;
    float** out_b  = data->outputs[0].Steinberg_Vst_AudioBusBuffers_channelBuffers32;
    if (!in_b || !out_b || in_ch <= 0 || out_ch <= 0) return Steinberg_kResultOk;

    if (n > p->tmp_cap) {
        free(p->tmp_l); free(p->tmp_r);
        p->tmp_cap = n;
        p->tmp_l = (float*)calloc((size_t)n, sizeof(float));
        p->tmp_r = (float*)calloc((size_t)n, sizeof(float));
    }

    float in_pk = 0.0f, out_pk = 0.0f;
    for (int32_t i = 0; i < n; ++i) {
        float a = fabsf(in_b[0][i]);
        if (a > in_pk) in_pk = a;
        if (in_ch > 1) {
            float b = fabsf(in_b[1][i]);
            if (b > in_pk) in_pk = b;
        }
    }
    p->in_peak = in_pk;

    float st = p->pitch_st;
    bool snap = (p->snap != 0);
    bool byp  = (p->bypass != 0);
    float wet = p->dry_wet;
    if (wet < 0.0f) wet = 0.0f;
    if (wet > 1.0f) wet = 1.0f;
    float dry = 1.0f - wet;

    if (byp || fabsf(st) < 0.001f || !p->dsp_l) {
        for (int32_t c = 0; c < out_ch; ++c) {
            int32_t sc = (c < in_ch) ? c : 0;
            if (out_b[c] != in_b[sc]) memcpy(out_b[c], in_b[sc], (size_t)n * sizeof(float));
        }
        p->out_peak = in_pk;
        return Steinberg_kResultOk;
    }

    lad_pitch_set_params(p->dsp_l, st, snap);
    lad_pitch_process(p->dsp_l, in_b[0], p->tmp_l, (uint32_t)n);

    if (in_ch > 1 && out_ch > 1 && p->dsp_r) {
        lad_pitch_set_params(p->dsp_r, st, snap);
        lad_pitch_process(p->dsp_r, in_b[1], p->tmp_r, (uint32_t)n);
    }

    for (int32_t i = 0; i < n; ++i) {
        float l = dry * in_b[0][i] + wet * p->tmp_l[i];
        out_b[0][i] = l;
        float al = fabsf(l);
        if (al > out_pk) out_pk = al;
        if (out_ch > 1) {
            float r = (in_ch > 1 && p->dsp_r) ? (dry * in_b[1][i] + wet * p->tmp_r[i]) : l;
            out_b[1][i] = r;
            float ar = fabsf(r);
            if (ar > out_pk) out_pk = ar;
        }
    }
    p->out_peak = out_pk;
    return Steinberg_kResultOk;
}

static Steinberg_uint32 SMTG_STDMETHODCALLTYPE proc_get_tail(void* T) {
    (void)T;
    return 0;
}

/* ---------------- IEditController ---------------- */

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_init(void* T, struct Steinberg_FUnknown* context) { (void)T; (void)context; return Steinberg_kResultOk; }
static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_term(void* T) { (void)T; return Steinberg_kResultOk; }

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_set_comp_state(void* T, struct Steinberg_IBStream* state) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, ctrl);
    return comp_set_state(&p->comp, state);
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_set_state(void* T, struct Steinberg_IBStream* state) {
    (void)T; (void)state;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_get_state(void* T, struct Steinberg_IBStream* state) {
    (void)T; (void)state;
    return Steinberg_kResultOk;
}

static Steinberg_int32 SMTG_STDMETHODCALLTYPE ctrl_get_param_count(void* T) {
    (void)T;
    return kNumParams;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_get_param_info(void* T, Steinberg_int32 paramIndex, struct Steinberg_Vst_ParameterInfo* info) {
    (void)T;
    if (!info || paramIndex < 0 || paramIndex >= kNumParams) return Steinberg_kInvalidArgument;
    memset(info, 0, sizeof(*info));
    info->id = (Steinberg_Vst_ParamID)paramIndex;
    if (paramIndex == kParamPitch) {
        ascii_to_utf16("Pitch", info->title, 128);
        ascii_to_utf16("Pitch", info->shortTitle, 128);
        ascii_to_utf16("st", info->units, 128);
        info->stepCount = 0;
        info->defaultNormalizedValue = 0.5;
        info->flags = Steinberg_Vst_ParameterInfo_ParameterFlags_kCanAutomate;
    } else if (paramIndex == kParamSnap) {
        ascii_to_utf16("Snap Semitone", info->title, 128);
        ascii_to_utf16("Snap", info->shortTitle, 128);
        info->stepCount = 1;
        info->defaultNormalizedValue = 0.0;
        info->flags = Steinberg_Vst_ParameterInfo_ParameterFlags_kCanAutomate;
    } else if (paramIndex == kParamMix) {
        ascii_to_utf16("Dry / Wet", info->title, 128);
        ascii_to_utf16("Mix", info->shortTitle, 128);
        ascii_to_utf16("%", info->units, 128);
        info->stepCount = 0;
        info->defaultNormalizedValue = 1.0;
        info->flags = Steinberg_Vst_ParameterInfo_ParameterFlags_kCanAutomate;
    } else if (paramIndex == kParamBypass) {
        ascii_to_utf16("Bypass", info->title, 128);
        ascii_to_utf16("Bypass", info->shortTitle, 128);
        info->stepCount = 1;
        info->defaultNormalizedValue = 0.0;
        info->flags = Steinberg_Vst_ParameterInfo_ParameterFlags_kCanAutomate | Steinberg_Vst_ParameterInfo_ParameterFlags_kIsBypass;
    }
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_get_param_str(void* T, Steinberg_Vst_ParamID id, Steinberg_Vst_ParamValue valNorm, Steinberg_Vst_String128 str) {
    (void)T;
    if (!str) return Steinberg_kInvalidArgument;
    char buf[64] = "";
    if (id == kParamPitch)       snprintf(buf, sizeof(buf), "%+.2f st", -48.0 + valNorm * 96.0);
    else if (id == kParamSnap)   snprintf(buf, sizeof(buf), "%s", valNorm >= 0.5 ? "Snap" : "Free");
    else if (id == kParamMix)    snprintf(buf, sizeof(buf), "%.0f %%", valNorm * 100.0);
    else if (id == kParamBypass) snprintf(buf, sizeof(buf), "%s", valNorm >= 0.5 ? "On" : "Off");
    else return Steinberg_kInvalidArgument;
    ascii_to_utf16(buf, str, 128);
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_get_param_val(void* T, Steinberg_Vst_ParamID id, Steinberg_Vst_TChar* str, Steinberg_Vst_ParamValue* valNorm) {
    (void)T;
    if (!str || !valNorm) return Steinberg_kInvalidArgument;
    char buf[64];
    int i = 0;
    while (str[i] && i < 63) { buf[i] = (char)str[i]; i++; }
    buf[i] = '\0';
    double v = atof(buf);
    if (id == kParamPitch) {
        double n = (v + 48.0) / 96.0;
        if (n < 0.0) n = 0.0;
        if (n > 1.0) n = 1.0;
        *valNorm = n;
        return Steinberg_kResultOk;
    } else if (id == kParamMix) {
        double n = v / 100.0;
        if (n < 0.0) n = 0.0;
        if (n > 1.0) n = 1.0;
        *valNorm = n;
        return Steinberg_kResultOk;
    }
    return Steinberg_kResultFalse;
}

static Steinberg_Vst_ParamValue SMTG_STDMETHODCALLTYPE ctrl_norm_to_plain(void* T, Steinberg_Vst_ParamID id, Steinberg_Vst_ParamValue valNorm) {
    (void)T;
    if (id == kParamPitch) return -48.0 + valNorm * 96.0;
    if (id == kParamMix)   return valNorm * 100.0;
    return valNorm >= 0.5 ? 1.0 : 0.0;
}

static Steinberg_Vst_ParamValue SMTG_STDMETHODCALLTYPE ctrl_plain_to_norm(void* T, Steinberg_Vst_ParamID id, Steinberg_Vst_ParamValue plain) {
    (void)T;
    if (id == kParamPitch) {
        double n = (plain + 48.0) / 96.0;
        return n < 0.0 ? 0.0 : (n > 1.0 ? 1.0 : n);
    }
    if (id == kParamMix) {
        double n = plain / 100.0;
        return n < 0.0 ? 0.0 : (n > 1.0 ? 1.0 : n);
    }
    return plain >= 0.5 ? 1.0 : 0.0;
}

static Steinberg_Vst_ParamValue SMTG_STDMETHODCALLTYPE ctrl_get_param_norm(void* T, Steinberg_Vst_ParamID id) {
    return lad_pitch_get_param_norm(IMPL_FROM(T, LadPitchPlugin, ctrl), id);
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_set_param_norm(void* T, Steinberg_Vst_ParamID id, Steinberg_Vst_ParamValue val) {
    apply_param_norm(IMPL_FROM(T, LadPitchPlugin, ctrl), id, val);
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE ctrl_set_handler(void* T, struct Steinberg_Vst_IComponentHandler* handler) {
    LadPitchPlugin* p = IMPL_FROM(T, LadPitchPlugin, ctrl);
    if (p->handler) p->handler->lpVtbl->release(p->handler);
    p->handler = handler;
    if (p->handler) p->handler->lpVtbl->addRef(p->handler);
    return Steinberg_kResultOk;
}

static struct Steinberg_IPlugView* SMTG_STDMETHODCALLTYPE ctrl_create_view(void* T, Steinberg_FIDString name) {
    if (!name || strcmp(name, "editor") != 0) return NULL;
    return lad_pitch_create_view(IMPL_FROM(T, LadPitchPlugin, ctrl));
}

static Steinberg_Vst_IComponentVtbl g_comp_vtbl = {
    comp_qi, comp_addref, comp_release,
    comp_init, comp_term,
    comp_get_ctrl_cid, comp_set_io_mode,
    comp_get_bus_count, comp_get_bus_info, comp_get_routing_info,
    comp_activate_bus, comp_set_active, comp_set_state, comp_get_state
};

static Steinberg_Vst_IAudioProcessorVtbl g_proc_vtbl = {
    proc_qi, proc_addref, proc_release,
    proc_set_bus_arr, proc_get_bus_arr, proc_can_sample_size,
    proc_get_latency, proc_setup, proc_set_processing, proc_process, proc_get_tail
};

static Steinberg_Vst_IEditControllerVtbl g_ctrl_vtbl = {
    ctrl_qi, ctrl_addref, ctrl_release,
    ctrl_init, ctrl_term,
    ctrl_set_comp_state, ctrl_set_state, ctrl_get_state,
    ctrl_get_param_count, ctrl_get_param_info, ctrl_get_param_str, ctrl_get_param_val,
    ctrl_norm_to_plain, ctrl_plain_to_norm, ctrl_get_param_norm, ctrl_set_param_norm,
    ctrl_set_handler, ctrl_create_view
};

/* ---------------- IPluginFactory2 ---------------- */

typedef struct LadPitchFactory {
    Steinberg_IPluginFactory2 iface;
    volatile LONG             ref_count;
} LadPitchFactory;

static Steinberg_tresult SMTG_STDMETHODCALLTYPE fac_qi(void* T, const Steinberg_TUID iid, void** obj) {
    if (!obj) return Steinberg_kInvalidArgument;
    if (tuid_eq(iid, Steinberg_FUnknown_iid) ||
        tuid_eq(iid, Steinberg_IPluginFactory_iid) ||
        tuid_eq(iid, Steinberg_IPluginFactory2_iid)) {
        *obj = T;
        InterlockedIncrement(&((LadPitchFactory*)T)->ref_count);
        return Steinberg_kResultOk;
    }
    *obj = NULL;
    return Steinberg_kNoInterface;
}
static Steinberg_uint32 SMTG_STDMETHODCALLTYPE fac_addref(void* T) { return (Steinberg_uint32)InterlockedIncrement(&((LadPitchFactory*)T)->ref_count); }
static Steinberg_uint32 SMTG_STDMETHODCALLTYPE fac_release(void* T) {
    LONG r = InterlockedDecrement(&((LadPitchFactory*)T)->ref_count);
    if (r == 0) free(T);
    return (Steinberg_uint32)r;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE fac_get_info(void* T, struct Steinberg_PFactoryInfo* info) {
    (void)T;
    if (!info) return Steinberg_kInvalidArgument;
    memset(info, 0, sizeof(*info));
    snprintf(info->vendor, 64, "Light Audio Driver");
    snprintf(info->url,   256, "https://github.com/alvin-wrn/lad");
    snprintf(info->email, 128, "support@lightaudiodriver.local");
    info->flags = Steinberg_PFactoryInfo_FactoryFlags_kUnicode;
    return Steinberg_kResultOk;
}

static Steinberg_int32 SMTG_STDMETHODCALLTYPE fac_count_classes(void* T) {
    (void)T;
    return 1;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE fac_get_class_info(void* T, Steinberg_int32 index, struct Steinberg_PClassInfo* info) {
    (void)T;
    if (!info || index != 0) return Steinberg_kInvalidArgument;
    memset(info, 0, sizeof(*info));
    memcpy(info->cid, kCidProcessor, 16);
    info->cardinality = Steinberg_PClassInfo_ClassCardinality_kManyInstances;
    snprintf(info->category, 32, "Audio Module Class");
    snprintf(info->name,     64, "LAD Pitch");
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE fac_create_instance(void* T, Steinberg_FIDString cid, Steinberg_FIDString iid, void** obj) {
    (void)T;
    if (!cid || !iid || !obj) return Steinberg_kInvalidArgument;
    if (memcmp(cid, kCidProcessor, 16) != 0) return Steinberg_kNoInterface;

    LadPitchPlugin* p = (LadPitchPlugin*)calloc(1, sizeof(LadPitchPlugin));
    if (!p) return Steinberg_kOutOfMemory;
    p->comp.lpVtbl  = &g_comp_vtbl;
    p->proc.lpVtbl  = &g_proc_vtbl;
    p->ctrl.lpVtbl  = &g_ctrl_vtbl;
    p->ref_count    = 1;
    p->sample_rate  = 48000.0;
    p->max_block    = 4096;
    p->pitch_st     = 0.0f;
    p->pitch_lo     = -48.0f;
    p->pitch_hi     =  48.0f;
    p->dry_wet      =  1.0f;

    Steinberg_tresult res = plug_qi(p, iid, obj);
    plug_release(p);
    return res;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE fac_get_class_info2(void* T, Steinberg_int32 index, struct Steinberg_PClassInfo2* info) {
    (void)T;
    if (!info || index != 0) return Steinberg_kInvalidArgument;
    memset(info, 0, sizeof(*info));
    memcpy(info->cid, kCidProcessor, 16);
    info->cardinality = Steinberg_PClassInfo_ClassCardinality_kManyInstances;
    snprintf(info->category,      32, "Audio Module Class");
    snprintf(info->name,          64, "LAD Pitch");
    info->classFlags = 0;
    snprintf(info->subCategories, 128, "Fx|Pitch Shift");
    snprintf(info->vendor,        64, "Light Audio Driver");
    snprintf(info->version,       64, "1.0.0");
    snprintf(info->sdkVersion,    64, "VST 3.7.0");
    return Steinberg_kResultOk;
}

static Steinberg_IPluginFactory2Vtbl g_fac_vtbl = {
    fac_qi, fac_addref, fac_release,
    fac_get_info, fac_count_classes, fac_get_class_info, fac_create_instance,
    fac_get_class_info2
};

__declspec(dllexport) Steinberg_IPluginFactory* SMTG_STDMETHODCALLTYPE GetPluginFactory(void) {
    LadPitchFactory* f = (LadPitchFactory*)calloc(1, sizeof(LadPitchFactory));
    if (!f) return NULL;
    f->iface.lpVtbl = &g_fac_vtbl;
    f->ref_count = 1;
    return (Steinberg_IPluginFactory*)&f->iface;
}

__declspec(dllexport) bool InitDll(void) { return true; }
__declspec(dllexport) bool ExitDll(void) { return true; }

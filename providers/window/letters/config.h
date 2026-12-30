/* The parts of HarfBuzz that the letters of a window need beside those of HB_LEAN. */
#undef HB_NO_BITMAP
#undef HB_NO_FACE_COLLECT_UNICODES
#undef HB_NO_LAYOUT_FEATURE_PARAMS
#undef HB_NO_LAYOUT_UNUSED
#undef HB_NO_METRICS
#undef HB_NO_MMAP
#undef HB_NO_NAME
#undef HB_NO_OPEN
#undef HB_NO_STYLE
#undef HB_NO_VAR
#undef HB_NO_VAR_COMPOSITES
/* A window draws on one thread. */
#define HB_NO_MT
